// clang-format off
// The tests inspect private DeviceManager state. Everything DeviceManager.hpp
// depends on is included first, so only DeviceManager's own members are opened.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public  // NOLINT
#include "core/device_manager/DeviceManager.hpp"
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
#include <unistd.h>

#include <cerrno>
#endif
// clang-format on

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {
namespace {
using ::stfuzz::utils::ConnectionState;
using ::stfuzz::utils::DeviceEvent;
using ::stfuzz::utils::DeviceHealth;
using ::stfuzz::utils::DeviceRole;
using ::stfuzz::utils::DeviceState;
using ::stfuzz::utils::ErrorCode;

#ifdef _WIN32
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

bool IsHandleClosed(void* handle) {
  DWORD flags = 0;
  return GetHandleInformation(handle, &flags) == 0;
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

void* OpenTempFile() {
  std::string path = "/tmp/stfuzz_test_XXXXXX";
  const int fd = mkstemp(path.data());
  if (fd < 0) {
    return nullptr;
  }
  unlink(path.c_str());
  return FdToHandle(fd);
}

bool IsHandleClosed(void* handle) {
  return fcntl(HandleToFd(handle), F_GETFD) == -1 && errno == EBADF;
}
#endif

struct RecordedEvent {
  DeviceEvent event;
  DeviceState device;
};

// Subscriber that records received events for testing purposes
class FakeDeviceSubscriber : public IDeviceSubscriber {
 public:
  void Update(DeviceEvent event, const DeviceState& device) override {
    events.push_back({event, device});
  }

  std::vector<RecordedEvent> events;
};

class SelfUnsubscribingDeviceSubscriber : public IDeviceSubscriber {
 public:
  explicit SelfUnsubscribingDeviceSubscriber(DeviceManager* manager)
      : manager_(manager) {}

  void Update(DeviceEvent /*event*/, const DeviceState& /*device*/) override {
    ++call_count;
    manager_->Unsubscribe(this);
  }

  int call_count = 0;

 private:
  DeviceManager* manager_;
};

}  // namespace

class DeviceManagerTest : public ::testing::Test {
 protected:
  void SeedDevice(const std::string& port_name,
                  const std::string& device_name = "STM32 Virtual COM",
                  bool supported = true,
                  ConnectionState conn_state = ConnectionState::kConnected,
                  DeviceRole role = DeviceRole::kNone,
                  DeviceHealth health = DeviceHealth::kUnknown,
                  std::uint32_t baud_rate = 115200) {
    DeviceState state;
    state.port_name = port_name;
    state.device_name = device_name;
    state.supported = supported;
    state.connection_state = conn_state;
    state.role = role;
    state.health = health;
    state.baud_rate = baud_rate;
    manager_.devices_[port_name] = std::move(state);
  }

  static void SeedOpenPortWithTempHandle(DeviceManager& target,
                                         const std::string& port_name,
                                         std::uint32_t applied_baud = 0) {
    void* handle = OpenTempFile();
    ASSERT_NE(handle, nullptr);
    DeviceManager::PortEntry entry;
    entry.handle = handle;
    entry.link = std::make_unique<InjectorStm32WbSerialLink>();
    entry.applied_baud = applied_baud;
    target.open_ports_.emplace(port_name, std::move(entry));
  }

  [[nodiscard]] bool IsPortOpen(const std::string& port_name) const {
    return manager_.open_ports_.find(port_name) != manager_.open_ports_.end();
  }

  void CallUpdateDevice(const DeviceState& found) {
    manager_.UpdateDevice(found);
  }

  static void* GetPortHandle(const DeviceManager& target,
                             const std::string& port_name) {
    return target.open_ports_.at(port_name).handle;
  }

  DeviceManager manager_;
};

/*Happy path tests*/

TEST_F(DeviceManagerTest, InitialStateIsEmptyAndDisconnected) {
  EXPECT_TRUE(manager_.ShowDevices().empty());
  EXPECT_EQ(manager_.GetConnectionState(), ConnectionState::kDisconnected);
}

TEST_F(DeviceManagerTest, InitializesDetachedInjectorLinkInConstructor) {
  ASSERT_NE(manager_.links_.count(DeviceRole::kInjector), 0U);
  ISerialLink* injector_link = manager_.links_.at(DeviceRole::kInjector).get();
  ASSERT_NE(injector_link, nullptr);
  EXPECT_EQ(injector_link->Send(DeviceRole::kInjector, "PING"),
            ErrorCode::kPortNotOpen);
}

TEST_F(DeviceManagerTest, ShowDevicesAndGetDeviceReturnSeededDevices) {
  SeedDevice("COM1", "Board A", true, ConnectionState::kConnected,
             DeviceRole::kDut);
  SeedDevice("COM2", "Board B", true, ConnectionState::kDisconnected,
             DeviceRole::kSniffer);

  const std::vector<DeviceState> devices = manager_.ShowDevices();
  ASSERT_EQ(devices.size(), 2U);
  EXPECT_EQ(manager_.GetConnectionState(), ConnectionState::kConnected);

  DeviceState fetched;
  ASSERT_EQ(manager_.GetDevice(DeviceRole::kDut, &fetched), ErrorCode::kOk);
  EXPECT_EQ(fetched.port_name, "COM1");
  EXPECT_EQ(fetched.device_name, "Board A");
}

TEST_F(DeviceManagerTest, SetRoleAssignsRoleAndReassignsFromPreviousDevice) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1", "Board 1", true);
  SeedDevice("COM2", "Board 2", true);

  // Assign role to COM1
  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut), ErrorCode::kOk);
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.port_name, "COM1");
  EXPECT_EQ(sub.events[0].device.role, DeviceRole::kDut);

  // Reassign role to COM2, should clear role from COM1
  EXPECT_EQ(manager_.SetRole("COM2", DeviceRole::kDut), ErrorCode::kOk);
  ASSERT_EQ(sub.events.size(), 3U);
  EXPECT_EQ(sub.events[1].device.port_name, "COM1");
  EXPECT_EQ(sub.events[1].device.role, DeviceRole::kNone);
  EXPECT_EQ(sub.events[2].device.port_name, "COM2");
  EXPECT_EQ(sub.events[2].device.role, DeviceRole::kDut);
}

TEST_F(DeviceManagerTest, SetBaudRateUpdatesRateAndNotifiesSubscribers) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1");

  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "921600"}}),
            ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.baud_rate, 921600U);
}

TEST_F(DeviceManagerTest, SetHealthUpdatesHealthAndNotifiesSubscribers) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1");

  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.health, DeviceHealth::kCrashed);
}

TEST_F(DeviceManagerTest,
       OpenPortWhenAlreadyOpenReturnsOkAndClosePortReleases) {
  SeedDevice("COM1");
  SeedOpenPortWithTempHandle(manager_, "COM1");
  ASSERT_TRUE(IsPortOpen("COM1"));

  EXPECT_EQ(manager_.OpenPort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_FALSE(IsPortOpen("COM1"));
}

TEST_F(DeviceManagerTest, ClosePortDetachesHandleFromSerialLink) {
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);

  ISerialLink* link = nullptr;
  ASSERT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  ASSERT_NE(link, nullptr);
  link->Attach(GetPortHandle(manager_, "COM1"));
  ASSERT_EQ(link->Send(DeviceRole::kInjector, "PING"), ErrorCode::kOk);

  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "PING"), ErrorCode::kPortNotOpen);
}

TEST_F(DeviceManagerTest, GetLinkOutputsSerialLinkWhenReady) {
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);

  ISerialLink* link = nullptr;
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  EXPECT_EQ(link, manager_.links_.at(DeviceRole::kInjector).get());
}

TEST_F(DeviceManagerTest, UpdateDeviceAddsNewAndUpdatesChangedDevice) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  DeviceState board;
  board.port_name = "COM1";
  board.device_name = "STM32 Nucleo";
  board.supported = true;
  board.connection_state = ConnectionState::kConnected;

  CallUpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kAdded);

  board.device_name = "STM32 STLink";
  CallUpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 2U);
  EXPECT_EQ(sub.events[1].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[1].device.device_name, "STM32 STLink");
}

TEST_F(DeviceManagerTest,
       ScanPortsAcceptsValidHexFormatsAndDisconnectsMissing) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM999", "Ghost Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kHealthy);
  SeedOpenPortWithTempHandle(manager_, "COM999");

  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x0483"}}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0X0483"}}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0483"}}), ErrorCode::kOk);

  const auto it = std::find_if(sub.events.begin(), sub.events.end(),
                               [](const RecordedEvent& e) {
                                 return e.device.port_name == "COM999" &&
                                        e.event == DeviceEvent::kDisconnected;
                               });
  ASSERT_NE(it, sub.events.end());
  EXPECT_EQ(it->device.connection_state, ConnectionState::kDisconnected);
  EXPECT_EQ(it->device.health, DeviceHealth::kUnknown);
  EXPECT_FALSE(IsPortOpen("COM999"));
}

/*Error paths tests*/

// if (target == devices_.end())
TEST_F(DeviceManagerTest, OperationsOnUnknownPortReturnPortNotFound) {
  EXPECT_EQ(manager_.SetRole("COM404", DeviceRole::kDut),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetBaudRate("COM404", {{"baud_rate", "115200"}}),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetHealth("COM404", DeviceHealth::kHealthy),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.OpenPort("COM404"), ErrorCode::kPortNotFound);
}

// if (role != DeviceRole::kNone && !target->second.supported)
TEST_F(DeviceManagerTest, SetRoleRejectsUnsupportedDevice) {
  SeedDevice("COM1", "Unsupported USB", false);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut),
            ErrorCode::kDeviceNotSupported);
}

// if (device == nullptr) -> if (match == devices_.end())
TEST_F(DeviceManagerTest, GetDeviceReturnsErrorsForNullOrUnassignedRole) {
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);

  DeviceState device;
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, &device),
            ErrorCode::kRoleNotAssigned);
}

// if (!utils::IsOk(status)) -> if (view.empty() || raw_value == 0 || raw_value
// > 0xFFFFU)
TEST_F(DeviceManagerTest, ScanPortsRejectsMissingOrInvalidVendorId) {
  EXPECT_NE(manager_.ScanPorts({}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", ""}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x10000"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "ZZZZ"}}),
            ErrorCode::kInvalidArgument);
}

// if (!utils::IsOk(status)) -> if (res.ec != std::errc() || res.ptr != last ||
// parsed == 0)
TEST_F(DeviceManagerTest, SetBaudRateRejectsMissingOrInvalidRates) {
  SeedDevice("COM1");

  EXPECT_NE(manager_.SetBaudRate("COM1", {}), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "0"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "-9600"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "abc"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "115200abc"}}),
            ErrorCode::kInvalidBaudRate);
}

// if (open fails) -> if (port == open_ports_.end())
TEST_F(DeviceManagerTest, OpenAndClosePortErrorPaths) {
  SeedDevice("COM999");
  EXPECT_EQ(manager_.OpenPort("COM999"), ErrorCode::kPortOpenFailed);
  EXPECT_EQ(manager_.ClosePort("COM999"), ErrorCode::kPortNotOpen);
}

// if (role == kNone || link == nullptr) -> kRoleNotAssigned -> kPortNotOpen ->
// kPortConfigFailed -> kInvalidBaudRate
TEST_F(DeviceManagerTest, GetLinkValidationAndConfigErrors) {
  ISerialLink* link = nullptr;
  EXPECT_EQ(manager_.GetLink(DeviceRole::kNone, link),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kRoleNotAssigned);

  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kUnknown, 115200);
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kPortNotOpen);

  SeedOpenPortWithTempHandle(manager_, "COM1", 0);
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kPortConfigFailed);

  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kUnknown, 0);
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kInvalidBaudRate);
}

/*Subscription tests*/

// if (subscriber == nullptr) -> if (std::find(...) == subscribers_.end())
TEST_F(DeviceManagerTest, SubscribeRejectsNullptrAndIgnoresDuplicates) {
  EXPECT_EQ(manager_.Subscribe(nullptr), ErrorCode::kInvalidArgument);

  FakeDeviceSubscriber sub;
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(sub.events.size(), 1U);
}

TEST_F(DeviceManagerTest, UnsubscribeStopsNotificationsAndIgnoresNullptr) {
  FakeDeviceSubscriber sub1;
  FakeDeviceSubscriber sub2;
  ASSERT_EQ(manager_.Subscribe(&sub1), ErrorCode::kOk);
  ASSERT_EQ(manager_.Subscribe(&sub2), ErrorCode::kOk);

  manager_.Unsubscribe(&sub1);
  manager_.Unsubscribe(nullptr);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);

  EXPECT_TRUE(sub1.events.empty());
  EXPECT_EQ(sub2.events.size(), 1U);
}

// if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
// subscribers_.end())
TEST_F(DeviceManagerTest, SubscriberCanSafelyUnsubscribeDuringUpdate) {
  SelfUnsubscribingDeviceSubscriber sub(&manager_);
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);
  EXPECT_EQ(sub.call_count, 1);
}

/*Edge paths tests*/

// if (target->second.role == role) / if (baud_rate != rate) / if (health !=
// health)
TEST_F(DeviceManagerTest, SettingSameStateDoesNotEmitDuplicateNotifications) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kHealthy, 115200);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "115200"}}),
            ErrorCode::kOk);
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);

  EXPECT_TRUE(sub.events.empty());
}

// if (role != DeviceRole::kNone && !target->second.supported)
TEST_F(DeviceManagerTest, SettingNoneRoleOnUnsupportedDeviceSucceeds) {
  SeedDevice("COM1", "Unsupported USB", false, ConnectionState::kConnected,
             DeviceRole::kDut);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kNone), ErrorCode::kOk);
}

// if (device_name == found.device_name && supported == found.supported &&
// connection_state == kConnected)
TEST_F(DeviceManagerTest, UnchangedConnectedDeviceDoesNotEmitUpdate) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1", "STM32 Nucleo", true, ConnectionState::kConnected);

  DeviceState unchanged;
  unchanged.port_name = "COM1";
  unchanged.device_name = "STM32 Nucleo";
  unchanged.supported = true;
  unchanged.connection_state = ConnectionState::kConnected;

  CallUpdateDevice(unchanged);
  EXPECT_TRUE(sub.events.empty());
}

// if (!present && device.connection_state == ConnectionState::kConnected)
TEST_F(DeviceManagerTest,
       AlreadyDisconnectedDeviceDoesNotEmitSecondDisconnect) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM998", "Already Gone", true, ConnectionState::kDisconnected);

  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x0483"}}), ErrorCode::kOk);

  const auto it = std::find_if(sub.events.begin(), sub.events.end(),
                               [](const RecordedEvent& e) {
                                 return e.device.port_name == "COM998" &&
                                        e.event == DeviceEvent::kDisconnected;
                               });
  EXPECT_EQ(it, sub.events.end());
}

TEST_F(DeviceManagerTest, ClosePortOnlyDetachesMatchingPortHandle) {
  SeedDevice("COM1", "Injector Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kHealthy, 115200);
  SeedDevice("COM2", "Other Board", true, ConnectionState::kConnected,
             DeviceRole::kNone, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);
  SeedOpenPortWithTempHandle(manager_, "COM2", 115200);

  ISerialLink* link = nullptr;
  ASSERT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  ASSERT_NE(link, nullptr);
  link->Attach(GetPortHandle(manager_, "COM1"));

  EXPECT_EQ(manager_.ClosePort("COM2"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "STILL_ATTACHED"),
            ErrorCode::kOk);

  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "DETACHED"),
            ErrorCode::kPortNotOpen);
}

TEST_F(DeviceManagerTest, DestructorReleasesRemainingOpenPorts) {
  void* raw_handle = nullptr;
  {
    DeviceManager temp_manager;
    SeedOpenPortWithTempHandle(temp_manager, "COM1");
    raw_handle = GetPortHandle(temp_manager, "COM1");
  }  // ~DeviceManager() runs here and closes raw_handle

  EXPECT_TRUE(IsHandleClosed(raw_handle));
}

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
