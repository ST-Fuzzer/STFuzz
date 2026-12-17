/**
 * File: MainControllerUnit.cpp
 * Test Suite: `MainControllerTest`
 * Target: `stfuzz::controller::MainController`
 * Description: Unit tests verifying `MainController` initialization of
 *   `vendor_id` and default role link states, and safe handling of device
 *   operations called before binding a `DevicesWindow`.
 */

// clang-format off
#include <QtCore/qcoreapplication.h>
#include <QtWidgets/qapplication.h>

#include <string>
#include <memory>
#include <array>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "gui/MainWindow.hpp"
#include "gui/WindowController.hpp"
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

#include <gtest/gtest.h>

namespace stfuzz {
namespace controller {
namespace {

namespace dev = gui::devices_window;
namespace dm = core::device_manager;
namespace cmp = core::campaign;
using core::adaptor::Device;
using core::adaptor::InjectorConfig;
using core::adaptor::Protocol;
using core::adaptor::injector::InjectorController;
using dm::DeviceManager;
using dm::DeviceRole;
using dm::ISerialLink;
using utils::ErrorCode;

QApplication* EnsureQApp() {
  if (QCoreApplication::instance() != nullptr) {
    return qobject_cast<QApplication*>(QCoreApplication::instance());
  }
  static int argc = 1;
  static std::string app_name = "stfuzz_unit_tests";
  static std::array<char*, 2> argv = {app_name.data(), nullptr};
  static QApplication app(argc, argv.data());
  return &app;
}

class MainControllerTest : public ::testing::Test {
 protected:
  MainControllerTest()
      : app_(EnsureQApp()),
        config_(Device::kStm32wb55, Protocol::kIeee802154) {}

  void SetUp() override {
    ASSERT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    ASSERT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_);
    main_window_ = std::make_unique<gui::main_window::MainWindow>();
    window_controller_ =
        std::make_unique<gui::window_controller::WindowController>(
            main_window_.get());
    controller_ = std::make_unique<MainController>(
        main_window_.get(), window_controller_.get(), devices_, *campaign_,
        config_);
  }

  QApplication* app_;
  InjectorConfig config_;
  DeviceManager devices_;
  std::unique_ptr<InjectorController> adaptor_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<gui::main_window::MainWindow> main_window_;
  std::unique_ptr<gui::window_controller::WindowController> window_controller_;
  std::unique_ptr<MainController> controller_;
};

/**
 * ID: TC-MAIN-CTRL-001
 * Objective: Verify constructing `MainController` loads `vendor_id` from
 *   config and sets the initial link state for each device role.
 *
 * Steps:
 *   1. Inspect `vendor_id_` and `infos_` for `kInjector`, `kDut`, and
 *      `kSniffer` after creating `MainController` in `SetUp()` with
 *      `vendor_id` set to `"0x0483"`.
 *
 * Expected Value:
 *   - `vendor_id_` equals `"0x0483"`.
 *   - `kInjector` and `kDut` start as `LinkState::kNotSelected`, and
 *     `kSniffer` starts as `LinkState::kNotUsed`.
 */
TEST_F(MainControllerTest, ConstructorLoadsVendorIdAndInitializesRoles) {
  EXPECT_EQ(controller_->vendor_id_, "0x0483");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            dev::LinkState::kNotUsed);
}

/**
 * ID: TC-MAIN-CTRL-002
 * Objective: Verify device operations do not crash when called before a
 *   `DevicesWindow` is bound.
 *
 * Steps:
 *   1. Confirm `window_` is `nullptr`.
 *   2. Call `RefreshPorts()`,
 *      `Connect(DeviceRole::kInjector, "COM1", 115200, "BLE")`, `Poll()`, and
 *      `Remove(DeviceRole::kInjector)`.
 *
 * Expected Value:
 *   - All four calls complete with no fatal failure or crash.
 */
TEST_F(MainControllerTest, OperationsBeforeBindingDevicesWindowDoNotCrash) {
  ASSERT_EQ(controller_->window_, nullptr);

  EXPECT_NO_FATAL_FAILURE({
    controller_->RefreshPorts();
    controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
    controller_->Poll();
    controller_->Remove(DeviceRole::kInjector);
  });
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
