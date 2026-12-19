/**
 * File: GuiAdapterInt.cpp
 * Test Suite: `GuiAdapterIntTest`
 * Target: `stfuzz::gui::gui_adapter::GuiAdapter`
 * Description: Integration tests verifying `GuiAdapter` wiring across
 *   `MainController`, `MainWindow`, `WindowController`, `DevicesWindow`, and
 *   `PacketsConfigWindow`, including device connect/remove/refresh flows,
 *   automatic timer polling (during active runs and on completion), campaign
 *   controls, run exit cleanup, and destructor teardown safety during an
 *   active campaign.
 */

// clang-format off
#include <QtCore/qcoreapplication.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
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

#include "core/main_controller/MainController.hpp"
// clang-format on

#include "gui/DevicesWindow.hpp"
#include "gui/GuiAdapter.hpp"
#include "gui/MainWindow.hpp"
#include "gui/PacketsConfigWindow.hpp"
#include "gui/WindowController.hpp"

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

namespace stfuzz::gui::gui_adapter {
namespace {

namespace ctrl = stfuzz::controller;
namespace dm = stfuzz::core::device_manager;
namespace cmp = stfuzz::core::campaign;
namespace dw = stfuzz::gui::devices_window;
namespace mw = stfuzz::gui::main_window;
namespace pw = stfuzz::gui::packets_config_window;
namespace wc = stfuzz::gui::window_controller;

using dm::ConnectionState;
using dm::DeviceHealth;
using dm::DeviceManager;
using dm::DeviceRole;
using dm::DeviceState;
using dm::ISerialLink;
using stfuzz::core::adaptor::Device;
using stfuzz::core::adaptor::InjectorConfig;
using stfuzz::core::adaptor::Protocol;
using stfuzz::core::adaptor::injector::InjectorController;
using stfuzz::utils::ErrorCode;

constexpr std::size_t kTestPipeBufferSize = std::size_t{100} * 1024;
constexpr std::size_t kLargeBatchCount = 5000;
constexpr std::string_view kSamplePacket = "PKT_0123456789ABCDEF0123456789\n";
constexpr int kDefaultBaud = 115200;
constexpr int kHighBaud = 460800;
constexpr std::size_t kDrainChunkSize = 4096;
constexpr auto kDefaultWaitTimeout = std::chrono::seconds(5);
constexpr auto kPollWaitTimeout = std::chrono::seconds(2);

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
  std::string path = "/tmp/stfuzz_gui_adapter_int_XXXXXX";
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
#endif

QApplication* EnsureQApp() {
  if (QCoreApplication::instance() != nullptr) {
    return qobject_cast<QApplication*>(QCoreApplication::instance());
  }
  static int argc = 1;
  static std::string app_name = "stfuzz_gui_adapter_int_tests";
  static std::array<char*, 2> argv = {app_name.data(), nullptr};
  static QApplication app(argc, argv.data());
  return &app;
}

QString MakeLargePacketBatch() {
  QString batch;
  batch.reserve(static_cast<qsizetype>(kLargeBatchCount) *
                static_cast<qsizetype>(kSamplePacket.size()));
  const QString sample = QString::fromUtf8(
      kSamplePacket.data(), static_cast<qsizetype>(kSamplePacket.size()));
  for (std::size_t i = 0; i < kLargeBatchCount; ++i) {
    batch += sample;
  }
  return batch;
}

QAbstractButton* FindButtonByText(QWidget* root, const QString& label) {
  for (QAbstractButton* btn : root->findChildren<QAbstractButton*>()) {
    QString clean = btn->text();
    clean.remove(QChar(u'&'));
    if (clean.trimmed().compare(label, Qt::CaseInsensitive) == 0) {
      return btn;
    }
  }
  return nullptr;
}

bool FindDeviceInWindow(const dw::DevicesWindow& window, dw::DeviceRole role,
                        dw::DeviceInfo& out) {
  for (const dw::DeviceInfo& info : window.devices()) {
    if (info.role == role) {
      out = info;
      return true;
    }
  }
  return false;
}

void ProcessEventsFor(std::chrono::milliseconds duration) {
  const auto deadline = std::chrono::steady_clock::now() + duration;
  while (std::chrono::steady_clock::now() < deadline) {
    QCoreApplication::processEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  QCoreApplication::processEvents();
}

bool WaitForCondition(const std::function<bool()>& predicate,
                      std::chrono::milliseconds timeout = kPollWaitTimeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    QCoreApplication::processEvents();
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  QCoreApplication::processEvents();
  return predicate();
}

bool WaitForLabelText(QLabel* label, const QString& expected,
                      std::chrono::milliseconds timeout = kPollWaitTimeout) {
  return WaitForCondition(
      [label, &expected] { return label->text() == expected; }, timeout);
}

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

class GuiAdapterIntTest : public ::testing::Test {
 protected:
  GuiAdapterIntTest() : config_(Device::kStm32wb55, Protocol::kIeee802154) {}

  void SetUp() override {
    ASSERT_NE(EnsureQApp(), nullptr);
    ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_));
    ASSERT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    ASSERT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_, feedback_);
    controller_ =
        std::make_unique<ctrl::MainController>(devices_, *campaign_, config_);
    main_window_ = std::make_unique<mw::MainWindow>();
    window_controller_ =
        std::make_unique<wc::WindowController>(main_window_.get());
    adapter_ = std::make_unique<GuiAdapter>(*controller_);
  }

  void TearDown() override {
    if (campaign_ && (campaign_->State() == cmp::CampaignState::kRunning ||
                      campaign_->State() == cmp::CampaignState::kPaused)) {
      StopWithPipeDrain([this] { controller_->StopCampaign(); });
    }
    adapter_.reset();
    window_controller_.reset();
    main_window_.reset();
    controller_.reset();
    campaign_.reset();
    adaptor_.reset();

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

  void AttachAll() {
    adapter_->AttachMainWindow(main_window_.get());
    adapter_->AttachWindowController(window_controller_.get());
  }

  dw::DevicesWindow* OpenAttachedDevicesWindow() {
    AttachAll();
    if (window_controller_->OpenDevicesWindow() != ErrorCode::kOk) {
      return nullptr;
    }
    return qobject_cast<dw::DevicesWindow*>(
        window_controller_->current_window());
  }

  void ExpectCampaignControls(bool can_start, bool can_pause, bool can_resume,
                              bool can_stop, const char* state_name) {
    const std::array<std::pair<const char*, bool>, 4> expected = {
        {
            {"Start", can_start},
            {"Pause", can_pause},
            {"Resume", can_resume},
            {"Stop", can_stop},
        },
    };
    for (const auto& [label, is_enabled] : expected) {
      QAbstractButton* btn =
          FindButtonByText(main_window_.get(), QString::fromUtf8(label));
      EXPECT_NE(btn, nullptr) << state_name << ": missing button " << label;
      if (btn != nullptr) {
        EXPECT_EQ(btn->isEnabled(), is_enabled)
            << state_name << ": button " << label;
      }
    }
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
  std::unique_ptr<InjectorController> adaptor_;
  FakeFeedbackManager feedback_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<ctrl::MainController> controller_;
  std::unique_ptr<mw::MainWindow> main_window_;
  std::unique_ptr<wc::WindowController> window_controller_;
  std::unique_ptr<GuiAdapter> adapter_;
  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
};

/**
 * ID: TC-GUI-ADP-003
 * Objective: Verify opening `DevicesWindow` via `WindowController` attaches
 *   the window to `GuiAdapter` once and triggers an initial `RefreshPorts()`.
 *
 * Steps:
 *   1. Count `PortsChanged` emissions from `GuiAdapter`.
 *   2. Attach `MainWindow` and `WindowController`, then call
 *      `OpenDevicesWindow()` twice.
 *
 * Expected Value:
 *   - The first `OpenDevicesWindow()` creates `DevicesWindow` and emits
 *     `PortsChanged` once; the second reuses the persistent window without
 *     re-attaching or triggering another initial refresh.
 */
TEST_F(GuiAdapterIntTest,
       WindowControllerOpeningDevicesWindowWiresAndTriggersInitialRefresh) {
  int ports_changed_count = 0;
  QObject::connect(adapter_.get(), &GuiAdapter::PortsChanged, adapter_.get(),
                   [&](const QList<dw::PortInfo>&) { ++ports_changed_count; });

  AttachAll();
  ASSERT_EQ(window_controller_->OpenDevicesWindow(), ErrorCode::kOk);
  auto* first =
      qobject_cast<dw::DevicesWindow*>(window_controller_->current_window());
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(ports_changed_count, 1);

  ASSERT_EQ(window_controller_->OpenDevicesWindow(), ErrorCode::kOk);
  auto* second =
      qobject_cast<dw::DevicesWindow*>(window_controller_->current_window());
  EXPECT_EQ(first, second);
  EXPECT_EQ(ports_changed_count, 1);
}

/**
 * ID: TC-GUI-ADP-004
 * Objective: Verify `DevicesWindow` `ConnectRequested` and `RemoveRequested`
 *   signals flow through `GuiAdapter` and update `DevicesWindow` for all three
 *   device roles.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, then seed `"COM10"`, `"COM11"`, and
 *      `"COM12"`.
 *   2. Emit `ConnectRequested` for `kInjector`, `kDut`, and `kSniffer`.
 *   3. Emit `RemoveRequested` for `kSniffer`, `kDut`, and `kInjector`.
 *
 * Expected Value:
 *   - Connecting updates `devices_window->devices()` to `kConnected` with
 *     matching port, baud rate, and device type for all three roles.
 *   - Removing sets `kSniffer` to `dw::LinkState::kNotUsed` and both
 *     `kInjector` and `kDut` to `dw::LinkState::kNotConnected`, clearing
 *     `kInjector`'s port string.
 */
TEST_F(GuiAdapterIntTest,
       DevicesWindowConnectAndRemoveFlowAcrossAllThreeRoles) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  auto* log_edit = devices_window->findChild<QPlainTextEdit*>();
  ASSERT_NE(log_edit, nullptr);

  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM11", false, "STM32WB55 DUT");
  SeedOpenTempPort("COM12", false, "STM32WB55 Sniffer");

  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM10"), kHighBaud,
                                        QStringLiteral("BLE"));
  emit devices_window->ConnectRequested(dw::DeviceRole::kDut,
                                        QStringLiteral("COM11"), kDefaultBaud,
                                        QStringLiteral("ZigBee"));
  emit devices_window->ConnectRequested(dw::DeviceRole::kSniffer,
                                        QStringLiteral("COM12"), kDefaultBaud,
                                        QString());

  dw::DeviceInfo gui_info;
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kConnected);
  EXPECT_EQ(gui_info.port, QStringLiteral("COM10"));
  EXPECT_EQ(gui_info.baud_rate, kHighBaud);
  EXPECT_EQ(gui_info.device_type, QStringLiteral("BLE"));

  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kConnected);
  EXPECT_EQ(gui_info.port, QStringLiteral("COM11"));
  EXPECT_EQ(gui_info.device_type, QStringLiteral("ZigBee"));

  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kSniffer, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kConnected);
  EXPECT_EQ(gui_info.port, QStringLiteral("COM12"));

  emit devices_window->RemoveRequested(dw::DeviceRole::kSniffer);
  emit devices_window->RemoveRequested(dw::DeviceRole::kDut);
  emit devices_window->RemoveRequested(dw::DeviceRole::kInjector);

  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kSniffer, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotUsed);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  EXPECT_TRUE(gui_info.port.isEmpty());

  EXPECT_FALSE(log_edit->toPlainText().isEmpty());
  emit adapter_->LogMessage(QStringLiteral("test log message"));
  EXPECT_TRUE(
      log_edit->toPlainText().contains(QStringLiteral("test log message")));
}

/**
 * ID: TC-GUI-ADP-005
 * Objective: Verify `DevicesWindow::RefreshPortsRequested` flows through
 *   `GuiAdapter`, emits `PortsChanged` once, and updates `DevicesWindow` when
 *   previously connected devices disappear.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed and connect `"COM03"`
 *      (`kInjector`) and `"COM04"` (`kDut`).
 *   2. Attach a `PortsChanged` counter and emit `RefreshPortsRequested()`.
 *
 * Expected Value:
 *   - `PortsChanged` emits once and `devices_window->devices()` updates both
 *     `kInjector` and `kDut` to `dw::LinkState::kNotConnected`.
 */
TEST_F(GuiAdapterIntTest, RefreshPortsRequestedPropagatesUnpluggedDevicesToUi) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedOpenTempPort("COM03", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM04", false, "STM32WB55 DUT");
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM03"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit devices_window->ConnectRequested(dw::DeviceRole::kDut,
                                        QStringLiteral("COM04"), kDefaultBaud,
                                        QStringLiteral("ZigBee"));

  dw::DeviceInfo gui_info;
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  ASSERT_EQ(gui_info.link, dw::LinkState::kConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  ASSERT_EQ(gui_info.link, dw::LinkState::kConnected);

  int ports_changed_count = 0;
  QObject::connect(adapter_.get(), &GuiAdapter::PortsChanged, adapter_.get(),
                   [&](const QList<dw::PortInfo>&) { ++ports_changed_count; });

  emit devices_window->RefreshPortsRequested();

  EXPECT_EQ(ports_changed_count, 1);

  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
}

/**
 * ID: TC-GUI-ADP-006
 * Objective: Verify `GuiAdapter::SendAllDevices()` forwards to
 *   `MainController::SendAllDevices()` and pushes the current default states
 *   for all three device roles to `DevicesWindow`.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow` without connecting any devices.
 *   2. Attach a `DeviceChanged` counter, then call
 *      `adapter_->SendAllDevices()`.
 *
 * Expected Value:
 *   - `DeviceChanged` emits 3 times; `kInjector` and `kDut` are
 *     `dw::LinkState::kNotConnected`, and `kSniffer` is
 *     `dw::LinkState::kNotUsed`.
 */
TEST_F(GuiAdapterIntTest, SendAllDevicesPushesCurrentStatesToDevicesWindow) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  int device_changed_count = 0;
  QObject::connect(adapter_.get(), &GuiAdapter::DeviceChanged, adapter_.get(),
                   [&](const dw::DeviceInfo&) { ++device_changed_count; });

  adapter_->SendAllDevices();

  EXPECT_EQ(device_changed_count, 3);
  dw::DeviceInfo gui_info;
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kSniffer, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotUsed);
}

/**
 * ID: TC-GUI-ADP-007
 * Objective: Verify packets configured through `PacketsConfigWindow` flow via
 *   `WindowController` and `GuiAdapter` into `MainController`, and `MainWindow`
 *   updates automatically on completion via `GuiAdapter`'s internal `50 ms`
 * poll timer without calling `controller_->Poll()` manually.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed a temp file on `"COM1"`, and
 *      connect `kInjector`.
 *   2. Open `PacketsConfigWindow` via `WindowController` and emit
 *      `DoneRequested("  CMD_PING  \n\n  CMD_FUZZ  \n")`.
 *   3. Emit `main_window_->StartRequested()` and wait for `state_badge` to
 *      transition to `"Finished"` while pumping Qt events.
 *
 * Expected Value:
 *   - `state_badge` automatically transitions to `"Finished"`,
 *     `status_message` displays `"Sent 2 / 2, failed 0"`, and all four control
 *     buttons match the finished state (`Start` enabled; `Pause`, `Resume`,
 *     and `Stop` disabled).
 */
TEST_F(GuiAdapterIntTest,
       PacketsFromWindowControllerAndAutoPollUpdateMainWindowOnFinish) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  void* temp_file = OpenTempFile();
  ASSERT_NE(temp_file, nullptr);
  SeedReadyPort("COM1", temp_file);

  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));

  ASSERT_EQ(window_controller_->OpenPacketsConfigWindow(), ErrorCode::kOk);
  auto* packets_win = qobject_cast<pw::PacketsConfigWindow*>(
      window_controller_->current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->DoneRequested(
      QStringLiteral("  CMD_PING  \n\n  CMD_FUZZ  \n"));

  auto* state_badge =
      main_window_->findChild<QLabel*>(QStringLiteral("state_badge"));
  auto* status_msg =
      main_window_->findChild<QLabel*>(QStringLiteral("status_message"));
  ASSERT_NE(state_badge, nullptr);
  ASSERT_NE(status_msg, nullptr);

  emit main_window_->StartRequested();

  ASSERT_TRUE(WaitForLabelText(state_badge, QStringLiteral("Finished"),
                               kDefaultWaitTimeout));
  EXPECT_EQ(status_msg->text(), QStringLiteral("Sent 2 / 2, failed 0"));
  ExpectCampaignControls(true, false, false, false, "Finished");
}

/**
 * ID: TC-GUI-ADP-008
 * Objective: Verify `MainWindow` campaign control signals (`Start`, `Pause`,
 *   `Resume`, `Stop`) route through `GuiAdapter` and reflect each state and
 *   all four control button states back on `MainWindow`.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed `write_pipe_` on `"COM1"`,
 *      connect `kInjector`, and emit a large packet batch via
 *      `window_controller_->PacketsTextChanged`.
 *   2. Emit `StartRequested()`, `PauseRequested()`, `ResumeRequested()`, and
 *      `StopRequested()` (draining the pipe on stop).
 *
 * Expected Value:
 *   - `state_badge` transitions through `"Running"`, `"Paused"`, `"Running"`,
 *     and `"Stopped"`, and all four buttons (`Start`, `Pause`, `Resume`,
 *     `Stop`) exist and match the expected enabled state at every transition.
 */
TEST_F(GuiAdapterIntTest, MainWindowCampaignControlsDrivePauseResumeAndStop) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedReadyPort("COM1", write_pipe_);
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());

  auto* state_badge =
      main_window_->findChild<QLabel*>(QStringLiteral("state_badge"));
  ASSERT_NE(state_badge, nullptr);

  emit main_window_->StartRequested();
  EXPECT_EQ(state_badge->text(), QStringLiteral("Running"));
  ExpectCampaignControls(false, true, false, true, "Running");

  emit main_window_->PauseRequested();
  EXPECT_EQ(state_badge->text(), QStringLiteral("Paused"));
  ExpectCampaignControls(false, false, true, true, "Paused");

  emit main_window_->ResumeRequested();
  EXPECT_EQ(state_badge->text(), QStringLiteral("Running"));
  ExpectCampaignControls(false, true, false, true, "Resumed");

  StopWithPipeDrain([this] { emit main_window_->StopRequested(); });
  EXPECT_EQ(state_badge->text(), QStringLiteral("Stopped"));
  ExpectCampaignControls(true, false, false, false, "Stopped");
}

/**
 * ID: TC-GUI-ADP-009
 * Objective: Verify emitting `DevicesWindow::RemoveRequested` during an
 *   active campaign updates both `DevicesWindow` and `MainWindow` through
 *   `GuiAdapter`.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed `write_pipe_` on `"COM1"`,
 *      connect `kInjector`, send a large batch, and emit `StartRequested()`.
 *   2. Confirm `state_badge` shows `"Running"`.
 *   3. Emit `devices_window->RemoveRequested(kInjector)` while draining the
 *      pipe.
 *
 * Expected Value:
 *   - `devices_window->devices()` shows `kInjector` as
 *     `dw::LinkState::kNotConnected` with an empty port, `state_badge` leaves
 *     `"Running"`, and all four control buttons on `MainWindow` are disabled.
 */
TEST_F(GuiAdapterIntTest,
       RemoveDuringActiveCampaignStopsCampaignAndResetsDevicesWindow) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedReadyPort("COM1", write_pipe_);
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());

  auto* state_badge =
      main_window_->findChild<QLabel*>(QStringLiteral("state_badge"));
  ASSERT_NE(state_badge, nullptr);

  emit main_window_->StartRequested();
  ASSERT_EQ(state_badge->text(), QStringLiteral("Running"));

  StopWithPipeDrain([devices_window] {
    emit devices_window->RemoveRequested(dw::DeviceRole::kInjector);
  });

  dw::DeviceInfo gui_info;
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  EXPECT_TRUE(gui_info.port.isEmpty());

  auto* start_btn =
      FindButtonByText(main_window_.get(), QStringLiteral("Start"));
  ASSERT_NE(start_btn, nullptr);

  EXPECT_TRUE(WaitForCondition([state_badge, start_btn] {
    return state_badge->text() == QStringLiteral("Stopped") &&
           !start_btn->isEnabled();
  }));
  ExpectCampaignControls(false, false, false, false, "AfterRemove");
}

/**
 * ID: TC-GUI-ADP-010
 * Objective: Verify `MainWindow::ExitRunRequested` resets all devices in
 *   `DevicesWindow`, updates `state_badge` out of `"Running"`, and disables
 *   all campaign controls on `MainWindow`.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed `write_pipe_` on `"COM1"` and a
 *      temp file on `"COM2"`, connect `kInjector` and `kDut`, send a large
 *      batch, and emit `StartRequested()`.
 *   2. Confirm `state_badge` shows `"Running"`.
 *   3. Emit `main_window_->ExitRunRequested()` while draining the pipe.
 *
 * Expected Value:
 *   - `kInjector` and `kDut` are `kNotConnected`, `kSniffer` is `kNotUsed`,
 *     `state_badge` leaves `"Running"`, and all four campaign buttons (`Start`,
 *     `Pause`, `Resume`, `Stop`) exist and are disabled.
 */
TEST_F(GuiAdapterIntTest,
       ExitRunRequestedStopsCampaignResetsDevicesAndDisablesControls) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedReadyPort("COM1", write_pipe_);
  SeedOpenTempPort("COM2", false, "STM32WB55 DUT");
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit devices_window->ConnectRequested(dw::DeviceRole::kDut,
                                        QStringLiteral("COM2"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());

  auto* state_badge =
      main_window_->findChild<QLabel*>(QStringLiteral("state_badge"));
  ASSERT_NE(state_badge, nullptr);

  emit main_window_->StartRequested();
  ASSERT_EQ(state_badge->text(), QStringLiteral("Running"));

  StopWithPipeDrain([this] { emit main_window_->ExitRunRequested(); });

  dw::DeviceInfo gui_info;
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kInjector, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kDut, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotConnected);
  ASSERT_TRUE(
      FindDeviceInWindow(*devices_window, dw::DeviceRole::kSniffer, gui_info));
  EXPECT_EQ(gui_info.link, dw::LinkState::kNotUsed);

  EXPECT_TRUE(WaitForCondition([state_badge] {
    return state_badge->text() == QStringLiteral("Stopped");
  }));
  ExpectCampaignControls(false, false, false, false, "ExitRun");
}

/**
 * ID: TC-GUI-ADP-012
 * Objective: Verify `GuiAdapter`'s internal `50 ms` poll timer keeps updating
 *   `MainWindow` status statistics and maintains consistent control button
 *   states while a campaign remains in `kRunning`.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed `write_pipe_` on `"COM1"`,
 *      connect `kInjector`, and emit a large packet batch via
 *      `window_controller_->PacketsTextChanged`.
 *   2. Connect a counter to `GuiAdapter::RunStatusChanged` and emit
 *      `main_window_->StartRequested()`.
 *   3. Wait until the pipe contains data, pump Qt events for `150 ms`, and
 *      snapshot `status_message` and `run_status_count`.
 *   4. Drain one `4096`-byte chunk from `read_pipe_` so additional packets are
 *      sent while the campaign remains `kRunning`, then pump Qt events without
 *      calling `controller_->Poll()` manually.
 *   5. Stop the campaign cleanly with pipe draining.
 *
 * Expected Value:
 *   - `status_message` changes and `RunStatusChanged` emits again while
 *     `campaign_->State()` remains `kRunning`, `state_badge` stays `"Running"`,
 *     and all four buttons match the `Running` state (`Start` disabled,
 *     `Pause` enabled, `Resume` disabled, `Stop` enabled).
 */
TEST_F(GuiAdapterIntTest, AutoPollUpdatesUiDuringRunningCampaign) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedReadyPort("COM1", write_pipe_);
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());

  int run_status_count = 0;
  QObject::connect(adapter_.get(), &GuiAdapter::RunStatusChanged,
                   adapter_.get(),
                   [&](const QString&, const QString&) { ++run_status_count; });

  auto* state_badge =
      main_window_->findChild<QLabel*>(QStringLiteral("state_badge"));
  auto* status_msg =
      main_window_->findChild<QLabel*>(QStringLiteral("status_message"));
  ASSERT_NE(state_badge, nullptr);
  ASSERT_NE(status_msg, nullptr);

  emit main_window_->StartRequested();
  ASSERT_EQ(campaign_->State(), cmp::CampaignState::kRunning);
  EXPECT_EQ(state_badge->text(), QStringLiteral("Running"));
  ExpectCampaignControls(false, true, false, true, "RunningStart");

  ASSERT_TRUE(WaitForCondition([this] { return HasPipeData(read_pipe_); }));
  ProcessEventsFor(std::chrono::milliseconds(150));
  ASSERT_EQ(campaign_->State(), cmp::CampaignState::kRunning);

  const QString status_before_drain = status_msg->text();
  const int run_status_before_drain = run_status_count;

  ASSERT_TRUE(HasPipeData(read_pipe_));
  ASSERT_FALSE(ReadSome(read_pipe_, kDrainChunkSize).empty());

  ASSERT_TRUE(WaitForCondition(
      [&] { return status_msg->text() != status_before_drain; }));
  EXPECT_GT(run_status_count, run_status_before_drain);
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kRunning);
  EXPECT_EQ(state_badge->text(), QStringLiteral("Running"));
  EXPECT_FALSE(status_msg->text().isEmpty());
  ExpectCampaignControls(false, true, false, true, "RunningAfterPoll");

  StopWithPipeDrain([this] { emit main_window_->StopRequested(); });
}

/**
 * ID: TC-GUI-ADP-013
 * Objective: Verify destroying `GuiAdapter` while a campaign is actively
 *   running clears all `MainController` callbacks and prevents crashes or
 *   accesses to destroyed Qt objects during subsequent event processing and
 *   controller polling/stopping.
 *
 * Steps:
 *   1. Open an attached `DevicesWindow`, seed `write_pipe_` on `"COM1"`,
 *      connect `kInjector`, send a large batch, emit `StartRequested()`, and
 *      wait until pipe data is written.
 *   2. Reset `adapter_`, verify all five callbacks are `nullptr`, then reset
 *      `window_controller_` and `main_window_`.
 *   3. Pump Qt events for `120 ms`, drain one chunk from `read_pipe_`, call
 *      `controller_->Poll()`, pump Qt events for `60 ms`, and stop the
 *      campaign via `StopWithPipeDrain`.
 *
 * Expected Value:
 *   - All five callbacks are `nullptr` immediately after `adapter_.reset()`,
 *     subsequent Qt event processing, `Poll()`, and `StopCampaign()` complete
 *     cleanly without crashing, and `campaign_->State()` is `kStopped` after
 *     stopping.
 */
TEST_F(GuiAdapterIntTest, DestroyingAdapterDuringActiveCampaignIsSafe) {
  dw::DevicesWindow* devices_window = OpenAttachedDevicesWindow();
  ASSERT_NE(devices_window, nullptr);

  SeedReadyPort("COM1", write_pipe_);
  emit devices_window->ConnectRequested(dw::DeviceRole::kInjector,
                                        QStringLiteral("COM1"), kDefaultBaud,
                                        QStringLiteral("BLE"));
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());
  emit main_window_->StartRequested();
  ASSERT_EQ(campaign_->State(), cmp::CampaignState::kRunning);
  ASSERT_TRUE(WaitForCondition([this] { return HasPipeData(read_pipe_); }));

  ASSERT_NE(controller_->on_log, nullptr);
  ASSERT_NE(controller_->on_ports, nullptr);
  ASSERT_NE(controller_->on_device, nullptr);
  ASSERT_NE(controller_->on_run_status, nullptr);
  ASSERT_NE(controller_->on_controls, nullptr);

  adapter_.reset();

  EXPECT_EQ(controller_->on_log, nullptr);
  EXPECT_EQ(controller_->on_ports, nullptr);
  EXPECT_EQ(controller_->on_device, nullptr);
  EXPECT_EQ(controller_->on_run_status, nullptr);
  EXPECT_EQ(controller_->on_controls, nullptr);

  window_controller_.reset();
  main_window_.reset();

  EXPECT_NO_FATAL_FAILURE(ProcessEventsFor(std::chrono::milliseconds(120)));
  if (HasPipeData(read_pipe_)) {
    static_cast<void>(ReadSome(read_pipe_, kDrainChunkSize));
  }
  EXPECT_NO_FATAL_FAILURE(controller_->Poll());
  EXPECT_NO_FATAL_FAILURE(ProcessEventsFor(std::chrono::milliseconds(60)));

  StopWithPipeDrain([this] { controller_->StopCampaign(); });
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kStopped);
}

}  // namespace
}  // namespace stfuzz::gui::gui_adapter
