/**
 * File: GuiAdapterUnit.cpp
 * Test Suite: `GuiAdapterUnitTest`
 * Target: `stfuzz::gui::gui_adapter::GuiAdapter`
 * Description: Unit tests verifying `GuiAdapter`'s standalone contract
 *   without GUI windows, pipes, or active campaigns: null-attachment guards,
 *   callback-to-signal translation, constructor callback registration, and
 *   destructor callback cleanup.
 */

// clang-format off
#include <QtCore/qcoreapplication.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qapplication.h>

#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "core/main_controller/MainController.hpp"
#include "gui/DevicesWindow.hpp"
#include "gui/GuiAdapter.hpp"
#include "utils/ErrorCode.hpp"
// clang-format on

#include <gtest/gtest.h>

namespace stfuzz::gui::gui_adapter {
namespace {

namespace ctrl = stfuzz::controller;
namespace dm = stfuzz::core::device_manager;
namespace cmp = stfuzz::core::campaign;
namespace dw = stfuzz::gui::devices_window;

using dm::DeviceManager;
using dm::DeviceRole;
using dm::ISerialLink;
using stfuzz::core::adaptor::Device;
using stfuzz::core::adaptor::InjectorConfig;
using stfuzz::core::adaptor::Protocol;
using stfuzz::core::adaptor::injector::InjectorController;
using stfuzz::utils::ErrorCode;

constexpr int kDefaultBaud = 115200;
constexpr int kHighBaud = 460800;

QApplication* EnsureQApp() {
  if (QCoreApplication::instance() != nullptr) {
    return qobject_cast<QApplication*>(QCoreApplication::instance());
  }
  static int argc = 1;
  static std::string app_name = "stfuzz_gui_adapter_unit_tests";
  static std::array<char*, 2> argv = {app_name.data(), nullptr};
  static QApplication app(argc, argv.data());
  return &app;
}

void ProcessEventsFor(std::chrono::milliseconds duration) {
  const auto deadline = std::chrono::steady_clock::now() + duration;
  while (std::chrono::steady_clock::now() < deadline) {
    QCoreApplication::processEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  QCoreApplication::processEvents();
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

class GuiAdapterUnitTest : public ::testing::Test {
 protected:
  GuiAdapterUnitTest() : config_(Device::kStm32wb55, Protocol::kIeee802154) {}

  void SetUp() override {
    ASSERT_NE(EnsureQApp(), nullptr);
    ASSERT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    ASSERT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_, feedback_);
    controller_ =
        std::make_unique<ctrl::MainController>(devices_, *campaign_, config_);
    adapter_ = std::make_unique<GuiAdapter>(*controller_);
  }

  void TearDown() override {
    adapter_.reset();
    controller_.reset();
    campaign_.reset();
    adaptor_.reset();
  }

  InjectorConfig config_;
  DeviceManager devices_;
  FakeFeedbackManager feedback_;
  std::unique_ptr<InjectorController> adaptor_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<ctrl::MainController> controller_;
  std::unique_ptr<GuiAdapter> adapter_;
};

/**
 * ID: TC-GUI-ADP-001
 * Objective: Verify `AttachMainWindow()`, `AttachWindowController()`, and
 *   `AttachDevicesWindow()` ignore `nullptr` arguments safely.
 *
 * Steps:
 *   1. Invoke each `Attach*` method on `GuiAdapter` with `nullptr`.
 *
 * Expected Value:
 *   - All three calls complete cleanly without crashing or raising a fatal
 *     failure.
 */
TEST_F(GuiAdapterUnitTest, NullAttachmentsAreSafeNoOps) {
  EXPECT_NO_FATAL_FAILURE(adapter_->AttachMainWindow(nullptr));
  EXPECT_NO_FATAL_FAILURE(adapter_->AttachWindowController(nullptr));
  EXPECT_NO_FATAL_FAILURE(adapter_->AttachDevicesWindow(nullptr));
}

/**
 * ID: TC-GUI-ADP-002
 * Objective: Verify `GuiAdapter` converts all five `MainController` callbacks
 *   into their corresponding Qt signals, maps `LinkState` values accurately,
 *   sets health to `kUnknown`, and drops `DeviceRole::kNone`.
 *
 * Steps:
 *   1. Connect capture lambdas to `LogMessage`, `PortsChanged`,
 *      `DeviceChanged`, `RunStatusChanged`, and `ControlsChanged`.
 *   2. Invoke `controller_->on_log`, `on_ports`, `on_device` (with `kNone`,
 *      `kInjector`/`kConnected`, `kDut`/`kDisconnected`, and
 *      `kSniffer`/`kNotUsed`), `on_run_status`, and `on_controls`.
 *
 * Expected Value:
 *   - Strings, booleans, and port metadata match verbatim; `DeviceChanged`
 *     emits 3 times (ignoring `kNone`), maps `kDisconnected` to
 *     `dw::LinkState::kNotConnected`, and assigns `dw::HealthState::kUnknown`.
 */
TEST_F(GuiAdapterUnitTest,
       CallbackSignalTranslationCoversPortsDevicesLogsStatusAndControls) {
  QString last_log;
  QList<dw::PortInfo> last_ports;
  QList<dw::DeviceInfo> devices_seen;
  QString last_state;
  QString last_message;
  std::array<bool, 4> last_controls{};

  QObject::connect(adapter_.get(), &GuiAdapter::LogMessage, adapter_.get(),
                   [&](const QString& msg) { last_log = msg; });
  QObject::connect(adapter_.get(), &GuiAdapter::PortsChanged, adapter_.get(),
                   [&](const QList<dw::PortInfo>& p) { last_ports = p; });
  QObject::connect(adapter_.get(), &GuiAdapter::DeviceChanged, adapter_.get(),
                   [&](const dw::DeviceInfo& d) { devices_seen.append(d); });
  QObject::connect(adapter_.get(), &GuiAdapter::RunStatusChanged,
                   adapter_.get(), [&](const QString& s, const QString& m) {
                     last_state = s;
                     last_message = m;
                   });
  QObject::connect(adapter_.get(), &GuiAdapter::ControlsChanged, adapter_.get(),
                   [&](bool start, bool pause, bool resume, bool stop) {
                     last_controls = {start, pause, resume, stop};
                   });

  controller_->on_log("Connected on COM10");
  EXPECT_EQ(last_log, QStringLiteral("Connected on COM10"));

  ctrl::PortInfo supported_port;
  supported_port.name = "COM7";
  supported_port.description = "STM32WB55";
  supported_port.supported = true;

  ctrl::PortInfo unsupported_port;
  unsupported_port.name = "COM8";
  unsupported_port.description = "Generic UART";
  unsupported_port.supported = false;

  controller_->on_ports({supported_port, unsupported_port});
  ASSERT_EQ(last_ports.size(), 2);
  EXPECT_EQ(last_ports.at(0).name, QStringLiteral("COM7"));
  EXPECT_EQ(last_ports.at(0).description, QStringLiteral("STM32WB55"));
  EXPECT_TRUE(last_ports.at(0).supported);
  EXPECT_EQ(last_ports.at(1).name, QStringLiteral("COM8"));
  EXPECT_FALSE(last_ports.at(1).supported);

  ctrl::DeviceInfo ignored;
  ignored.role = DeviceRole::kNone;
  ignored.port = "COM99";
  ignored.baud_rate = kDefaultBaud;
  ignored.device_type = "BLE";
  ignored.link = ctrl::LinkState::kConnected;

  ctrl::DeviceInfo injector;
  injector.role = DeviceRole::kInjector;
  injector.port = "COM10";
  injector.baud_rate = kHighBaud;
  injector.device_type = "BLE";
  injector.link = ctrl::LinkState::kConnected;

  ctrl::DeviceInfo dut;
  dut.role = DeviceRole::kDut;
  dut.port = "";
  dut.baud_rate = 0;
  dut.device_type = "";
  dut.link = ctrl::LinkState::kDisconnected;

  ctrl::DeviceInfo sniffer;
  sniffer.role = DeviceRole::kSniffer;
  sniffer.port = "";
  sniffer.baud_rate = 0;
  sniffer.device_type = "";
  sniffer.link = ctrl::LinkState::kNotUsed;

  controller_->on_device(ignored);
  controller_->on_device(injector);
  controller_->on_device(dut);
  controller_->on_device(sniffer);

  ASSERT_EQ(devices_seen.size(), 3);
  EXPECT_EQ(devices_seen.at(0).role, dw::DeviceRole::kInjector);
  EXPECT_EQ(devices_seen.at(0).port, QStringLiteral("COM10"));
  EXPECT_EQ(devices_seen.at(0).baud_rate, kHighBaud);
  EXPECT_EQ(devices_seen.at(0).device_type, QStringLiteral("BLE"));
  EXPECT_EQ(devices_seen.at(0).link, dw::LinkState::kConnected);
  EXPECT_EQ(devices_seen.at(0).health, dw::HealthState::kUnknown);

  EXPECT_EQ(devices_seen.at(1).role, dw::DeviceRole::kDut);
  EXPECT_EQ(devices_seen.at(1).link, dw::LinkState::kNotConnected);
  EXPECT_EQ(devices_seen.at(1).health, dw::HealthState::kUnknown);

  EXPECT_EQ(devices_seen.at(2).role, dw::DeviceRole::kSniffer);
  EXPECT_EQ(devices_seen.at(2).link, dw::LinkState::kNotUsed);
  EXPECT_EQ(devices_seen.at(2).health, dw::HealthState::kUnknown);

  controller_->on_run_status("Running", "Sending frames");
  EXPECT_EQ(last_state, QStringLiteral("Running"));
  EXPECT_EQ(last_message, QStringLiteral("Sending frames"));

  controller_->on_controls(false, true, false, true);
  EXPECT_EQ(last_controls, (std::array<bool, 4>{false, true, false, true}));
}

/**
 * ID: TC-GUI-ADP-011
 * Objective: Verify constructing `GuiAdapter` registers all five
 *   `MainController` callbacks, and destroying it clears them and keeps
 *   subsequent Qt event processing safe without crashes.
 *
 * Steps:
 *   1. Confirm all five callbacks on `controller_` are non-null while
 *      `adapter_` is alive.
 *   2. Reset `adapter_` and pump Qt events for `120 ms`.
 *
 * Expected Value:
 *   - `on_log`, `on_ports`, `on_device`, `on_run_status`, and `on_controls`
 *     are non-null after construction and all `nullptr` after destruction, and
 *     processing Qt events for `120 ms` completes cleanly without crashes.
 */
TEST_F(GuiAdapterUnitTest,
       DestructorClearsControllerCallbacksAndStaysSafeOnEventProcessing) {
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
  EXPECT_NO_FATAL_FAILURE(ProcessEventsFor(std::chrono::milliseconds(120)));
}

}  // namespace
}  // namespace stfuzz::gui::gui_adapter
