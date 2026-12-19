#include <gtest/gtest.h>

#include <charconv>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <istream>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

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

// Stage 1: Regression corpus.

struct RegressionCase {
  std::string id;
  std::string expected;
  std::string command;
};

std::string Trim(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");

  if (first == std::string::npos) {
    return {};
  }

  const auto last = text.find_last_not_of(" \t\r\n");

  return text.substr(first, last - first + 1);
}

::testing::AssertionResult LoadCorpus(std::istream& input,
                                      std::vector<RegressionCase>& cases) {
  std::unordered_set<std::string> ids;
  std::vector<RegressionCase> loaded;
  std::string line;
  std::size_t line_number = 0;

  while (std::getline(input, line)) {
    ++line_number;

    if (Trim(line).empty()) {
      continue;
    }

    std::istringstream row(line);
    RegressionCase test_case;

    if (!std::getline(row, test_case.id, '|') ||
        !std::getline(row, test_case.expected, '|') ||
        !std::getline(row, test_case.command)) {
      return ::testing::AssertionFailure()
             << "Invalid corpus format at line " << line_number;
    }

    test_case.id = Trim(test_case.id);
    test_case.expected = Trim(test_case.expected);
    test_case.command = Trim(test_case.command);

    if (test_case.id.empty() || test_case.expected.empty() ||
        test_case.command.empty()) {
      return ::testing::AssertionFailure()
             << "Missing corpus field at line " << line_number;
    }

    if (test_case.expected != "TX_SUCCESS") {
      return ::testing::AssertionFailure()
             << "Unsupported expected outcome at line " << line_number;
    }

    if (!ids.insert(test_case.id).second) {
      return ::testing::AssertionFailure()
             << "Duplicate regression ID: " << test_case.id;
    }

    loaded.push_back(std::move(test_case));
  }

  if (input.bad() || !input.eof()) {
    return ::testing::AssertionFailure() << "Failed to read corpus";
  }

  if (loaded.empty()) {
    return ::testing::AssertionFailure() << "Regression corpus is empty";
  }

  cases = std::move(loaded);

  return ::testing::AssertionSuccess();
}

TEST(InjectorRegressionTest, LoadCorpus) {
  std::ifstream input(kCorpusPath);

  ASSERT_TRUE(input.is_open()) << "Failed to open corpus: " << kCorpusPath;

  std::vector<RegressionCase> cases;

  ASSERT_TRUE(LoadCorpus(input, cases));

  std::cout << "[ REGRESSION ] Loaded " << cases.size() << " cases\n";
}

// Stage 2: Backend execution.

void RunCampaign(MainController& controller, CampaignManager& campaign,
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

  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  std::string baud_text;

  ASSERT_EQ(config.GetValue(baud_text, "baud_rate"), ErrorCode::kOk);

  int baud_rate = 0;

  const auto* end = baud_text.data() + baud_text.size();
  const auto parsed = std::from_chars(baud_text.data(), end, baud_rate);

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

  controller.Connect(DeviceRole::kInjector, kPortName, baud_rate, "STM32WB55");

  ASSERT_TRUE(connected) << "Failed to connect injector on " << kPortName;

  std::cout << "[ REGRESSION ] Replaying " << cases.size() << " cases\n";

  RunCampaign(controller, campaign, cases, results);

  controller.ExitRun();

  EXPECT_FALSE(connected);
}

// Stage 3: Regression evaluation and reporting.

std::string EvaluateResult(const RegressionCase& test_case,
                           const TestInfo& result) {
  if (result.frame != test_case.command) {
    return "FRAME_MISMATCH";
  }

  if (result.status != "Response") {
    return result.status;
  }

  const auto matches = [&](const char* key, const char* expected,
                           bool required = true) {
    const auto entry = result.feedback.find(key);

    return entry == result.feedback.end() ? !required
                                          : entry->second == expected;
  };

  const bool tx_ok =
      matches("fb_result", "0") && matches("fb_last_tx_result", "0x00") &&
      matches("fb_tx_complete", "1") && matches("fb_tx_timeout", "0", false) &&
      matches("fb_tx_complete_failed", "0", false);

  return tx_ok ? "TX_SUCCESS" : "TX_NOT_CONFIRMED";
}

void ReportResults(const std::vector<RegressionCase>& cases,
                   const std::vector<TestInfo>& results) {
  std::vector<const TestInfo*> by_number(cases.size(), nullptr);

  std::size_t position = 0;

  EXPECT_EQ(results.size(), cases.size());

  for (const auto& result : results) {
    ++position;

    EXPECT_EQ(result.number, position);

    if (result.number == 0 || result.number > cases.size()) {
      ADD_FAILURE() << "Invalid result number: " << result.number;
      continue;
    }

    auto& slot = by_number[static_cast<std::size_t>(result.number - 1)];

    if (slot != nullptr) {
      ADD_FAILURE() << "Duplicate result number: " << result.number;
      continue;
    }

    slot = &result;
  }

  std::size_t passed = 0;
  std::size_t failed = 0;
  std::size_t missing = 0;

  std::cout << "\n========== Regression Results ==========\n"
            << "Case | Expected | Actual | Verdict\n";

  for (std::size_t i = 0; i < cases.size(); ++i) {
    const auto& test_case = cases[i];
    const auto* result = by_number[i];

    SCOPED_TRACE(test_case.id);

    if (result == nullptr) {
      ++missing;

      ADD_FAILURE() << "No result returned for regression case";

      std::cout << test_case.id << " | " << test_case.expected
                << " | NO_RESULT | FAIL\n";

      continue;
    }

    const auto actual = EvaluateResult(test_case, *result);
    const bool ok = actual == test_case.expected;

    if (ok) {
      ++passed;
    } else {
      ++failed;
    }

    EXPECT_EQ(actual, test_case.expected)
        << ::testing::PrintToString(result->feedback);

    std::cout << test_case.id << " | " << test_case.expected << " | " << actual
              << " | " << (ok ? "PASS" : "FAIL") << '\n';
  }

  std::cout << "\n========== Regression Summary ==========\n"
            << "Total:           " << cases.size() << '\n'
            << "Passed:          " << passed << '\n'
            << "Failed:          " << failed << '\n'
            << "Missing results: " << missing << '\n'
            << "Overall:         "
            << (::testing::Test::HasFailure() ? "FAILED" : "PASSED")
            << "\n========================================\n";
}

TEST(InjectorRegressionTest, ReplayCorpus) {
  std::ifstream input(kCorpusPath);

  ASSERT_TRUE(input.is_open()) << "Failed to open corpus: " << kCorpusPath;

  std::vector<RegressionCase> cases;

  ASSERT_TRUE(LoadCorpus(input, cases));

  std::vector<TestInfo> results;

  RunRegression(cases, results);
  ReportResults(cases, results);
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
