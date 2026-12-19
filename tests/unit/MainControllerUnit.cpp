// clang-format off
#include <memory>
#include <string>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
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
using dm::DeviceManager;
using dm::DeviceRole;
using dm::ISerialLink;
using utils::ErrorCode;

constexpr int kDefaultBaud = 115200;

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

class MainControllerTest : public ::testing::Test {
 protected:
  MainControllerTest() : config_(Device::kStm32wb55, Protocol::kIeee802154) {}

  void SetUp() override {
    ASSERT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    ASSERT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_, feedback_);
    controller_ =
        std::make_unique<MainController>(devices_, *campaign_, config_);
  }

  InjectorConfig config_;
  DeviceManager devices_;
  FakeFeedbackManager feedback_;
  std::unique_ptr<InjectorController> adaptor_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<MainController> controller_;
};

TEST_F(MainControllerTest, ConstructorLoadsVendorIdAndInitializesRoles) {
  EXPECT_EQ(controller_->vendor_id_, "0x0483");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            LinkState::kDisconnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            LinkState::kDisconnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            LinkState::kNotUsed);
  EXPECT_FALSE(controller_->Active());
}

TEST_F(MainControllerTest, OperationsBeforeBindingCallbacksDoNotCrash) {
  EXPECT_NO_FATAL_FAILURE({
    controller_->RefreshPorts();
    controller_->Connect(DeviceRole::kInjector, "COM1", kDefaultBaud, "BLE");
    controller_->SetPacketsText("FRAME_1\nFRAME_2");
    controller_->StartCampaign();
    controller_->PauseCampaign();
    controller_->ResumeCampaign();
    controller_->StopCampaign();
    controller_->Poll();
    controller_->Remove(DeviceRole::kInjector);
  });
}

TEST_F(MainControllerTest, ConstructorReadsCustomVendorIdFromConfig) {
  InjectorConfig custom_config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(custom_config.SetParameter("vendor_id", "0x1234"), ErrorCode::kOk);

  MainController local_controller(devices_, *campaign_, custom_config);

  EXPECT_EQ(local_controller.vendor_id_, "0x1234");
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
