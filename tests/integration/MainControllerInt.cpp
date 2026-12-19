// clang-format off
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public  // NOLINT
#include "core/device_manager/DeviceManager.hpp"
#include "core/main_controller/MainController.hpp"
#undef private
#ifdef __clang__
#pragma clang diagnostic pop
#endif
// clang-format on

// clang-format off
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif
// clang-format on

#include <gtest/gtest.h>

namespace stfuzz {
namespace controller {
namespace {

namespace dm = core::device_manager;
namespace cmp = core::campaign;
using core::adaptor::Device;
using core::adaptor::InjectorConfig;
using core::adaptor::Protocol;
using core::adaptor::injector::InjectorController;
using dm::ConnectionState;
using dm::DeviceHealth;
using dm::DeviceManager;
using dm::DeviceRole;
using dm::DeviceState;
using dm::ISerialLink;
using utils::ErrorCode;

constexpr std::size_t kTestPipeBufferSize = std::size_t{100} * 1024;
constexpr std::size_t kLargeBatchCount = 5000;
constexpr std::string_view kSamplePacket = "PKT_0123456789ABCDEF0123456789\n";
constexpr int kDefaultBaud = 115200;
constexpr int kMidBaud = 230400;
constexpr int kHighBaud = 460800;
constexpr std::size_t kDrainChunkSize = 4096;
constexpr std::size_t kReadVerifyMaxBytes = 256;
constexpr auto kDefaultWaitTimeout = std::chrono::seconds(5);

#ifdef _WIN32
void* BadHandle() { return INVALID_HANDLE_VALUE; }

void* OpenTempFile() {
  std::array<char, MAX_PATH> temp_dir{};
  std::array<char, MAX_PATH> temp_file{};
  if (GetTempPathA(MAX_PATH, temp_dir.data()) == 0 ||
      GetTempFileNameA(temp_dir.data(), "stf", 0, temp_file.data()) == 0) {
    return nullptr;
  }
  HANDLE handle = CreateFileA(
      temp_file.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  return handle == INVALID_HANDLE_VALUE ? nullptr : handle;
}

bool MakePipe(void** read_end, void** write_end) {
  HANDLE r = nullptr;
  HANDLE w = nullptr;
  if (CreatePipe(&r, &w, nullptr, static_cast<DWORD>(kTestPipeBufferSize)) ==
      0) {
    return false;
  }
  *read_end = r;
  *write_end = w;
  return true;
}

void CloseTestHandle(void*& handle) {
  if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
    CloseHandle(handle);
    handle = nullptr;
  }
}

bool HasPipeData(void* handle) {
  DWORD available = 0;
  return PeekNamedPipe(static_cast<HANDLE>(handle), nullptr, 0, nullptr,
                       &available, nullptr) != 0 &&
         available > 0;
}

std::string ReadSome(void* handle, std::size_t max_bytes) {
  std::string buffer(max_bytes, '\0');
  DWORD read = 0;
  if (ReadFile(handle, buffer.data(), static_cast<DWORD>(max_bytes), &read,
               nullptr) == 0) {
    return {};
  }
  buffer.resize(read);
  return buffer;
}

bool Rewind(void* handle) {
  return SetFilePointer(handle, 0, nullptr, FILE_BEGIN) !=
         INVALID_SET_FILE_POINTER;
}
#else
void* FdToHandle(int fd) {
  // NOLINTBEGIN(performance-no-int-to-ptr)
  return reinterpret_cast<void*>(static_cast<std::intptr_t>(fd) + 1);
  // NOLINTEND(performance-no-int-to-ptr)
}

int HandleToFd(void* handle) {
  return static_cast<int>(reinterpret_cast<std::intptr_t>(handle) - 1);
}

void* BadHandle() {
  // Keep /dev/null open as O_RDONLY so the OS cannot reuse the fd,
  // while any write attempt deterministically fails with EBADF.
  const int fd = open("/dev/null", O_RDONLY);
  if (fd < 0) {
    return nullptr;
  }
  return FdToHandle(fd);
}

void* OpenTempFile() {
  std::string path = "/tmp/stfuzz_int_test_XXXXXX";
  const int fd = mkstemp(path.data());
  if (fd < 0) {
    return nullptr;
  }
  unlink(path.c_str());
  return FdToHandle(fd);
}

bool MakePipe(void** read_end, void** write_end) {
  std::array<int, 2> fds{};
  if (pipe(fds.data()) != 0) {
    return false;
  }
#ifdef F_SETPIPE_SZ
  if (fcntl(fds[1], F_SETPIPE_SZ, static_cast<int>(kTestPipeBufferSize)) < 0) {
    close(fds[0]);
    close(fds[1]);
    return false;
  }
#ifdef F_GETPIPE_SZ
  const int actual_size = fcntl(fds[1], F_GETPIPE_SZ);
  if (actual_size < 0 || static_cast<std::size_t>(actual_size) >=
                             kLargeBatchCount * kSamplePacket.size()) {
    close(fds[0]);
    close(fds[1]);
    return false;
  }
#endif
#endif
  *read_end = FdToHandle(fds[0]);
  *write_end = FdToHandle(fds[1]);
  return true;
}

void CloseTestHandle(void*& handle) {
  if (handle != nullptr) {
    close(HandleToFd(handle));
    handle = nullptr;
  }
}

bool HasPipeData(void* handle) {
  pollfd pfd{};
  pfd.fd = HandleToFd(handle);
  pfd.events = POLLIN;
  return poll(&pfd, 1, 0) > 0 &&
         (static_cast<std::uint16_t>(pfd.revents) & POLLIN) != 0;
}

std::string ReadSome(void* handle, std::size_t max_bytes) {
  std::string buffer(max_bytes, '\0');
  const ssize_t count = read(HandleToFd(handle), buffer.data(), max_bytes);
  if (count <= 0) {
    return {};
  }
  buffer.resize(static_cast<std::size_t>(count));
  return buffer;
}

bool Rewind(void* handle) {
  return lseek(HandleToFd(handle), 0, SEEK_SET) == 0;
}
#endif

std::string MakeLargePacketBatch() {
  std::string batch;
  batch.reserve(kLargeBatchCount * kSamplePacket.size());
  for (std::size_t i = 0; i < kLargeBatchCount; ++i) {
    batch.append(kSamplePacket);
  }
  return batch;
}

struct ControlsState {
  bool can_start = false;
  bool can_pause = false;
  bool can_resume = false;
  bool can_stop = false;
};

class FakeFeedbackManager final
    : public stfuzz::core::feedback_manager::IFeedbackManager {
 public:
  [[nodiscard]] stfuzz::utils::ErrorCode Collect(
      stfuzz::core::feedback_manager::FeedbackMap& out) override {
    out.clear();
    out["fb_result"] = "OK";
    return stfuzz::utils::ErrorCode::kOk;
  }
};

class MainControllerIntTest : public ::testing::Test {
 protected:
  MainControllerIntTest()
      : config_(Device::kStm32wb55, Protocol::kIeee802154) {}

  void SetUp() override {
    ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_));
    ASSERT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    ASSERT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_, feedback_);
    controller_ =
        std::make_unique<MainController>(devices_, *campaign_, config_);

    controller_->on_log = [this](const std::string& message) {
      logs_.push_back(message);
    };
    controller_->on_ports = [this](const std::vector<PortInfo>& ports) {
      last_ports_ = ports;
      ++ports_callback_count_;
    };
    controller_->on_device = [this](const DeviceInfo& info) {
      last_devices_[info.role] = info;
      ++device_callback_count_;
    };
    controller_->on_run_status = [this](const std::string& status,
                                        const std::string& detail) {
      last_status_ = status;
      last_detail_ = detail;
      ++status_callback_count_;
    };
    controller_->on_controls = [this](bool start, bool pause, bool resume,
                                      bool stop) {
      last_controls_ = ControlsState{start, pause, resume, stop};
      ++controls_callback_count_;
    };
  }

  void TearDown() override {
    if (controller_ && controller_->Active()) {
      StopWithPipeDrain([this] { controller_->StopCampaign(); });
    }
    controller_.reset();
    campaign_.reset();

    std::vector<std::string> open_names;
    open_names.reserve(devices_.open_ports_.size());
    for (const auto& entry : devices_.open_ports_) {
      open_names.push_back(entry.first);
    }
    for (const auto& name : open_names) {
      static_cast<void>(devices_.ClosePort(name));
    }
    CloseTestHandle(write_pipe_);
    CloseTestHandle(read_pipe_);
  }

  void SeedDeviceOnly(
      const std::string& port_name, const std::string& device_name,
      bool supported,
      ConnectionState conn_state = ConnectionState::kConnected) {
    DeviceState state;
    state.port_name = port_name;
    state.device_name = device_name;
    state.supported = supported;
    state.connection_state = conn_state;
    state.role = DeviceRole::kNone;
    state.health = DeviceHealth::kHealthy;
    state.baud_rate = kDefaultBaud;
    devices_.devices_[port_name] = std::move(state);
  }

  void SeedReadyPort(const std::string& port_name, void*& handle_slot,
                     bool attach_to_injector = true,
                     const std::string& device_name = "STM32WB55 Board",
                     bool supported = true) {
    SeedDeviceOnly(port_name, device_name, supported,
                   ConnectionState::kConnected);

    void* raw_handle = handle_slot;
    handle_slot = nullptr;

    DeviceManager::PortEntry entry;
    entry.handle = raw_handle;
    entry.applied_baud = kDefaultBaud;
    devices_.open_ports_.emplace(port_name, std::move(entry));

    if (attach_to_injector) {
      ISerialLink* link = nullptr;
      ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
      ASSERT_NE(link, nullptr);
      link->Attach(raw_handle);
    }
  }

  void SeedOpenTempPort(const std::string& port_name,
                        bool attach_to_injector = false,
                        const std::string& device_name = "STM32WB55 Board") {
    void* handle = OpenTempFile();
    ASSERT_NE(handle, nullptr);
    SeedReadyPort(port_name, handle, attach_to_injector, device_name, true);
  }

  bool HasLogContaining(const std::string& needle) const {
    return std::any_of(logs_.begin(), logs_.end(),
                       [&needle](const std::string& entry) {
                         return entry.find(needle) != std::string::npos;
                       });
  }

  bool WaitForCampaignState(
      cmp::CampaignState expected,
      std::chrono::milliseconds timeout = kDefaultWaitTimeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
      if (campaign_->State() == expected) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return campaign_->State() == expected;
  }

  void StopWithPipeDrain(const std::function<void()>& stop_action) {
    std::atomic<bool> done{false};
    std::thread drainer([this, &done] {
      while (!done.load()) {
        if (HasPipeData(read_pipe_)) {
          static_cast<void>(ReadSome(read_pipe_, kDrainChunkSize));
        } else {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }
    });
    stop_action();
    done.store(true);
    drainer.join();
  }

  InjectorConfig config_;
  DeviceManager devices_;
  FakeFeedbackManager feedback_;
  std::unique_ptr<InjectorController> adaptor_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<MainController> controller_;
  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;

  std::vector<std::string> logs_;
  std::vector<PortInfo> last_ports_;
  int ports_callback_count_ = 0;
  std::map<DeviceRole, DeviceInfo> last_devices_;
  int device_callback_count_ = 0;
  std::string last_status_;
  std::string last_detail_;
  int status_callback_count_ = 0;
  ControlsState last_controls_{};
  int controls_callback_count_ = 0;
};

/* ==================== 1. Device Management & Callbacks ==================== */

TEST_F(MainControllerIntTest, ConnectUpdatesDeviceManagerAndEmitsCallbacks) {
  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");

  controller_->Connect(DeviceRole::kInjector, "COM10", kHighBaud, "BLE");

  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kConnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].port, "COM10");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].baud_rate, kHighBaud);
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].device_type, "BLE");

  DeviceState dm_state;
  ASSERT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kOk);
  EXPECT_EQ(dm_state.port_name, "COM10");
  EXPECT_EQ(dm_state.baud_rate, static_cast<unsigned int>(kHighBaud));

  EXPECT_TRUE(HasLogContaining("Connected on COM10"));
  ASSERT_EQ(last_devices_.count(DeviceRole::kInjector), 1U);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link, LinkState::kConnected);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].port, "COM10");
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].baud_rate, kHighBaud);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].device_type, "BLE");
}

TEST_F(MainControllerIntTest,
       PortReleasedByOneRoleCanBeReassignedToAnotherRole) {
  SeedOpenTempPort("COM10", true, "STM32WB55 Board A");
  SeedOpenTempPort("COM11", false, "STM32WB55 Board B");

  controller_->Connect(DeviceRole::kInjector, "COM10", kDefaultBaud, "BLE");
  ASSERT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kConnected);

  controller_->Remove(DeviceRole::kInjector);
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.empty());
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);

  DeviceState dm_state;
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kRoleNotAssigned);

  SeedOpenTempPort("COM10", false, "STM32WB55 Board A");
  controller_->Connect(DeviceRole::kDut, "COM10", kDefaultBaud, "ZigBee");

  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link, LinkState::kConnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].port, "COM10");
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].device_type, "ZigBee");
  EXPECT_EQ(last_devices_[DeviceRole::kDut].link, LinkState::kConnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].port, "COM10");
}

TEST_F(MainControllerIntTest,
       MultiDeviceFullSetupAndRemovalManageAllThreeRoles) {
  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM11", false, "STM32WB55 DUT");
  SeedOpenTempPort("COM12", false, "STM32WB55 Sniffer");

  controller_->Connect(DeviceRole::kSniffer, "COM12", kDefaultBaud, "");
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            LinkState::kConnected);
  EXPECT_EQ(last_devices_[DeviceRole::kSniffer].port, "COM12");

  controller_->Connect(DeviceRole::kInjector, "COM10", kDefaultBaud, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kConnected);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].port, "COM10");

  controller_->Connect(DeviceRole::kDut, "COM11", kDefaultBaud, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link, LinkState::kConnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].port, "COM11");

  // Removing Sniffer resets its link state to kNotUsed.
  controller_->Remove(DeviceRole::kSniffer);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            LinkState::kNotUsed);
  EXPECT_EQ(last_devices_[DeviceRole::kSniffer].link, LinkState::kNotUsed);

  // Removing DUT resets its link state to kDisconnected.
  controller_->Remove(DeviceRole::kDut);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].link, LinkState::kDisconnected);
}

TEST_F(MainControllerIntTest, SendAllDevicesEmitsCurrentStateForAllThreeRoles) {
  device_callback_count_ = 0;
  last_devices_.clear();

  controller_->SendAllDevices();

  EXPECT_EQ(device_callback_count_, 3);
  ASSERT_EQ(last_devices_.size(), 3U);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].role, DeviceRole::kInjector);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].role, DeviceRole::kDut);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].link, LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kSniffer].role, DeviceRole::kSniffer);
  EXPECT_EQ(last_devices_[DeviceRole::kSniffer].link, LinkState::kNotUsed);
}

TEST_F(MainControllerIntTest,
       RefreshPortsRemovesUnpluggedDevicesAndNotifiesCallbacks) {
  SeedOpenTempPort("COM03", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM04", false, "STM32WB55 DUT");
  controller_->Connect(DeviceRole::kInjector, "COM03", kDefaultBaud, "BLE");
  controller_->Connect(DeviceRole::kDut, "COM04", kMidBaud, "ZigBee");

  controller_->RefreshPorts();

  DeviceState dm_state;
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kRoleNotAssigned);
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kDut, &dm_state),
            ErrorCode::kRoleNotAssigned);

  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].link, LinkState::kDisconnected);
}

/* ==================== 2. Campaign Orchestration & Callbacks ================
 */

TEST_F(MainControllerIntTest,
       ParsesMultilinePacketsAndSendsEndToEndThroughInjector) {
  void* temp_file = OpenTempFile();
  ASSERT_NE(temp_file, nullptr);
  void* file_view = temp_file;
  SeedReadyPort("COM1", temp_file);

  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->SetPacketsText("  CMD_PING  \n\n  CMD_FUZZ  \n");
  controller_->StartCampaign();

  ASSERT_TRUE(WaitForCampaignState(cmp::CampaignState::kFinished));
  controller_->Poll();

  EXPECT_FALSE(controller_->Active());
  EXPECT_EQ(last_status_, "Finished");
  EXPECT_EQ(last_detail_, "Sent 2 / 2, failed 0");
  EXPECT_TRUE(last_controls_.can_start);
  EXPECT_FALSE(last_controls_.can_stop);

  ASSERT_TRUE(Rewind(file_view));
  EXPECT_EQ(ReadSome(file_view, kReadVerifyMaxBytes), "\nCMD_PING\rCMD_FUZZ\r");
}

TEST_F(MainControllerIntTest,
       CampaignLifecycleUpdatesRunStatusAndControlsCallbacks) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());

  controller_->StartCampaign();
  EXPECT_EQ(last_status_, "Running");
  EXPECT_FALSE(last_controls_.can_start);
  EXPECT_TRUE(last_controls_.can_pause);
  EXPECT_FALSE(last_controls_.can_resume);
  EXPECT_TRUE(last_controls_.can_stop);

  controller_->PauseCampaign();
  EXPECT_EQ(last_status_, "Paused");
  EXPECT_FALSE(last_controls_.can_start);
  EXPECT_FALSE(last_controls_.can_pause);
  EXPECT_TRUE(last_controls_.can_resume);
  EXPECT_TRUE(last_controls_.can_stop);

  controller_->ResumeCampaign();
  EXPECT_EQ(last_status_, "Running");
  EXPECT_TRUE(last_controls_.can_pause);
  EXPECT_FALSE(last_controls_.can_resume);

  StopWithPipeDrain([this] { controller_->StopCampaign(); });
  EXPECT_EQ(last_status_, "Stopped");
  EXPECT_TRUE(last_controls_.can_start);
  EXPECT_FALSE(last_controls_.can_pause);
  EXPECT_FALSE(last_controls_.can_resume);
  EXPECT_FALSE(last_controls_.can_stop);

  controller_->Remove(DeviceRole::kInjector);
}

TEST_F(MainControllerIntTest, RemoveStopsActiveCampaignAndResetsDevice) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());
  controller_->StartCampaign();
  ASSERT_TRUE(controller_->Active());

  StopWithPipeDrain([this] { controller_->Remove(DeviceRole::kInjector); });

  EXPECT_FALSE(controller_->Active());
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.empty());
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);

  DeviceState dm_state;
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kRoleNotAssigned);
}

/* ==================== 3. Error & Edge Paths ================================
 */

TEST_F(MainControllerIntTest,
       ConnectFailureLogsErrorAndKeepsDeviceDisconnected) {
  // Case 1: Port does not exist in DeviceManager -> SetRole fails.
  controller_->Connect(DeviceRole::kInjector, "COM404", kDefaultBaud, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.empty());
  EXPECT_EQ(device_callback_count_, 0);
  EXPECT_TRUE(HasLogContaining("Connect failed"));

  // Case 2: Port exists in DeviceManager, SetRole succeeds, OpenPort fails.
  logs_.clear();
  SeedDeviceOnly("COM10", "Broken Board", /*supported=*/true);
  controller_->Connect(DeviceRole::kInjector, "COM10", kDefaultBaud, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.empty());
  EXPECT_EQ(device_callback_count_, 0);
  EXPECT_TRUE(HasLogContaining("Connect failed"));

  DeviceState dm_state;
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kRoleNotAssigned);
}

TEST_F(MainControllerIntTest, StartCampaignRejectsMissingInjector) {
  controller_->SetPacketsText("FRAME_1\nFRAME_2");
  EXPECT_FALSE(last_controls_.can_start);

  controller_->StartCampaign();

  EXPECT_FALSE(controller_->Active());
  EXPECT_EQ(last_status_, "Not started");
  EXPECT_FALSE(last_detail_.empty());
}

TEST_F(MainControllerIntTest, StartCampaignRejectsWhitespaceOnlyPackets) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");

  controller_->SetPacketsText("   \n  \n ");
  EXPECT_FALSE(last_controls_.can_start);

  controller_->StartCampaign();

  EXPECT_FALSE(controller_->Active());
  EXPECT_EQ(last_status_, "Not started");
  EXPECT_FALSE(last_detail_.empty());
}

TEST_F(MainControllerIntTest,
       WriteFailureReportsFailedStatusAndResetsControls) {
  void* bad = BadHandle();
  SeedReadyPort("COM1", bad);
  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->SetPacketsText("FRAME_1\nFRAME_2");

  controller_->StartCampaign();
  ASSERT_TRUE(WaitForCampaignState(cmp::CampaignState::kFailed));
  controller_->Poll();

  EXPECT_FALSE(controller_->Active());
  EXPECT_EQ(last_status_, "Failed");
  EXPECT_EQ(last_detail_, "Sent 0 / 2, failed 1");
  EXPECT_TRUE(last_controls_.can_start);
  EXPECT_FALSE(last_controls_.can_stop);
}

TEST_F(MainControllerIntTest, RefreshPortsHandlesInvalidVendorIdGracefully) {
  SeedDeviceOnly("COM10", "Unknown Board", /*supported=*/false);
  controller_->vendor_id_ = "INVALID_HEX";

  EXPECT_NO_FATAL_FAILURE(controller_->RefreshPorts());
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
}

TEST_F(MainControllerIntTest, StartCampaignWhileAlreadyActiveIsIgnored) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());
  controller_->StartCampaign();
  ASSERT_TRUE(controller_->Active());

  controller_->SetPacketsText("SINGLE_FRAME");
  controller_->StartCampaign();
  EXPECT_EQ(campaign_->Stats().total, kLargeBatchCount);

  StopWithPipeDrain([this] { controller_->Remove(DeviceRole::kInjector); });
}

TEST_F(MainControllerIntTest, ExitRunCleansUpAllDevicesAndClearsPackets) {
  SeedReadyPort("COM1", write_pipe_);
  SeedOpenTempPort("COM2", false, "STM32WB55 DUT");

  controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
  controller_->Connect(DeviceRole::kDut, "COM2", kDefaultBaud, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());
  controller_->StartCampaign();
  ASSERT_TRUE(controller_->Active());

  StopWithPipeDrain([this] { controller_->ExitRun(); });

  EXPECT_FALSE(controller_->Active());
  EXPECT_TRUE(controller_->packets_text_.empty());
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            LinkState::kDisconnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            LinkState::kNotUsed);
  EXPECT_EQ(last_devices_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kDut].link, LinkState::kDisconnected);
  EXPECT_EQ(last_devices_[DeviceRole::kSniffer].link, LinkState::kNotUsed);
  EXPECT_FALSE(last_controls_.can_start);
  EXPECT_FALSE(last_controls_.can_pause);
  EXPECT_FALSE(last_controls_.can_resume);
  EXPECT_FALSE(last_controls_.can_stop);
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
