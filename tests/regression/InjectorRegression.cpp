#include <gtest/gtest.h>

#include <charconv>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "CorpusLoader.hpp"
#include "RegressionEvaluator.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "core/main_controller/MainController.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace controller {
namespace {

using core::adaptor::Device;
using core::adaptor::InjectorConfig;
using core::adaptor::Protocol;
using core::adaptor::injector::InjectorController;
using core::campaign::CampaignManager;
using core::campaign::CampaignState;
using core::device_manager::DeviceManager;
using core::device_manager::DeviceRole;
using core::device_manager::ISerialLink;
using core::feedback_manager::InjectorFeedbackManager;
using utils::ErrorCode;

using Clock = std::chrono::steady_clock;

constexpr auto kCorpusPath = "frames.txt";

#ifdef _WIN32
constexpr auto kPortName = "COM7";
#else
constexpr auto kPortName = "/dev/ttyACM0";
#endif

constexpr auto kPollInterval = std::chrono::milliseconds(50);
constexpr auto kProgressTimeout = std::chrono::seconds(15);

TEST(InjectorRegressionTest, LoadCorpus) {
  std::ifstream input(kCorpusPath);

  ASSERT_TRUE(input.is_open())
      << "Failed to open corpus: " << kCorpusPath;

  std::vector<RegressionCase> cases;

  ASSERT_TRUE(LoadCorpus(input, cases));

  std::cout << "[ REGRESSION ] Loaded " << cases.size()
            << " cases\n";
}

// Backend execution.

void RunCampaign(MainController& controller,
                 CampaignManager& campaign,
                 const std::vector<RegressionCase>& cases,
                 std::vector<TestInfo>& results) {
  controller.on_test = [&results](const TestInfo& result) {
    results.push_back(result);
  };

  std::string packets;

  for (const auto& test_case : cases) {
    packets += test_case.command + '\n';
  }

  controller.SetPacketsText(packets);
  controller.StartCampaign();

  auto last_progress = Clock::now();
  std::size_t previous = results.size();

  while (true) {
    controller.Poll();

    if (results.size() != previous) {
      previous = results.size();
      last_progress = Clock::now();
    }

    if (campaign.State() != CampaignState::kRunning) {
      break;
    }

    if (Clock::now() - last_progress > kProgressTimeout) {
      ADD_FAILURE() << "Regression campaign stopped making progress";
      break;
    }

    std::this_thread::sleep_for(kPollInterval);
  }

  EXPECT_EQ(campaign.Stop(), ErrorCode::kOk);

  controller.Poll();
  controller.on_test = {};

  EXPECT_EQ(campaign.State(), CampaignState::kFinished);
}

void RunRegression(const std::vector<RegressionCase>& cases,
                   std::vector<TestInfo>& results) {
  results.clear();

  const InjectorConfig config(Device::kStm32wb55,
                              Protocol::kIeee802154);

  std::string baud_text;

  ASSERT_EQ(config.GetValue(baud_text, "baud_rate"),
            ErrorCode::kOk);

  int baud_rate = 0;

  const auto* end = baud_text.data() + baud_text.size();
  const auto parsed =
      std::from_chars(baud_text.data(), end, baud_rate);

  ASSERT_EQ(parsed.ec, std::errc{});
  ASSERT_EQ(parsed.ptr, end);
  ASSERT_GT(baud_rate, 0);

  bool connected = false;

  DeviceManager device_manager;

  ISerialLink* link = nullptr;

  ASSERT_EQ(device_manager.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kOk);

  ASSERT_NE(link, nullptr);

  InjectorController injector(config, *link);
  InjectorFeedbackManager feedback(injector, config);
  CampaignManager campaign(injector, feedback);

  MainController controller(device_manager, campaign, config);

  controller.on_device = [&connected](const DeviceInfo& info) {
    if (info.role == DeviceRole::kInjector) {
      connected = info.link == LinkState::kConnected;
    }
  };

  controller.on_log = [](const std::string& message) {
    std::cout << "[ BACKEND ] " << message << '\n';
  };

  controller.RefreshPorts();

  controller.Connect(DeviceRole::kInjector, kPortName,
                     baud_rate, "STM32WB55");

  ASSERT_TRUE(connected)
      << "Failed to connect injector on " << kPortName;

  std::cout << "[ REGRESSION ] Replaying " << cases.size()
            << " cases\n";

  RunCampaign(controller, campaign, cases, results);

  controller.ExitRun();

  EXPECT_FALSE(connected);
}

TEST(InjectorRegressionTest, ReplayCorpus) {
  std::ifstream input(kCorpusPath);

  ASSERT_TRUE(input.is_open())
      << "Failed to open corpus: " << kCorpusPath;

  std::vector<RegressionCase> cases;

  ASSERT_TRUE(LoadCorpus(input, cases));

  std::vector<TestInfo> results;

  RunRegression(cases, results);

  ReportResults(cases, results);
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz