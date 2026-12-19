#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace feedback_manager {
namespace {

using adaptor::Device;
using adaptor::InjectorConfig;
using adaptor::Protocol;
using stfuzz::utils::ErrorCode;

class FakeAdaptor final : public adaptor::IAdaptor {
 public:
  ErrorCode Send(const adaptor::AdaptorMessage& /*message*/) override {
    return ErrorCode::kOk;
  }

  ErrorCode Receive(adaptor::AdaptorMessage& message) override {
    ++receive_calls;
    if (queue.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      return ErrorCode::kTimeout;
    }
    adaptor::AdaptorMessage next = std::move(queue.front());
    queue.pop_front();
    message = std::move(next);
    return message.code;
  }

  std::deque<adaptor::AdaptorMessage> queue;
  int receive_calls = 0;
};

void ConfigureFeedback(InjectorConfig& config,
                       const std::string& timeout_ms = "50") {
  ASSERT_EQ(config.SetParameter("fb_timeout_ms", timeout_ms), ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("fb_result", "RES: <>"), ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("fb_last_tx_result", "LAST_TX: <>"),
            ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("fb_tx_timeout", "TX_TIMEOUT: <>"),
            ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("fb_tx_complete", "TX_COMPLETE: <>"),
            ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("fb_tx_complete_failed", "TX_FAILED: <>"),
            ErrorCode::kOk);
}

/* Happy Paths */

TEST(InjectorFeedbackManagerTest, CollectParsesCompleteReplyAndExtraKeys) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ConfigureFeedback(config);
  FakeAdaptor adaptor;
  InjectorFeedbackManager manager(adaptor, config);

  adaptor.queue.push_back({
      ErrorCode::kOk,
      std::string("\r\n"
                  "   \t  \r\n"
                  "UNKNOWN: ignore me\r\n"
                  "  RES:   OK  \r\n"
                  "TX_FAILED: 2\r\n"
                  "TX_COMPLETE: 1\r\n"
                  "TX_TIMEOUT: 3\r\n"
                  "LAST_TX: 0\r\n"),
  });

  FeedbackMap out;
  ASSERT_EQ(manager.Collect(out), ErrorCode::kOk);
  EXPECT_EQ(adaptor.receive_calls, 1);
  ASSERT_EQ(out.size(), 5U);
  EXPECT_EQ(out.at("fb_result"), "OK");
  EXPECT_EQ(out.at("fb_tx_complete_failed"), "2");
  EXPECT_EQ(out.at("fb_tx_complete"), "1");
  EXPECT_EQ(out.at("fb_tx_timeout"), "3");
  EXPECT_EQ(out.at("fb_last_tx_result"), "0");
}

TEST(InjectorFeedbackManagerTest,
     CollectAccumulatesFragmentsSkipsTimeoutsAndNonStringPayloads) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ConfigureFeedback(config, "200");
  FakeAdaptor adaptor;
  InjectorFeedbackManager manager(adaptor, config);

  adaptor.queue.push_back({ErrorCode::kOk, std::string("LAST_TX: 1\r\nRE")});
  adaptor.queue.push_back({ErrorCode::kTimeout, std::monostate{}});
  adaptor.queue.push_back(
      {ErrorCode::kOk, std::vector<std::uint8_t>{0x01, 0x02}});
  adaptor.queue.push_back({ErrorCode::kOk, std::monostate{}});
  adaptor.queue.push_back({ErrorCode::kOk, std::string("S: PASS\r\n")});

  FeedbackMap out;
  ASSERT_EQ(manager.Collect(out), ErrorCode::kOk);
  EXPECT_EQ(adaptor.receive_calls, 5);
  ASSERT_EQ(out.size(), 2U);
  EXPECT_EQ(out.at("fb_last_tx_result"), "1");
  EXPECT_EQ(out.at("fb_result"), "PASS");
}

TEST(InjectorFeedbackManagerTest, CollectClearsPreviousOutput) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ConfigureFeedback(config);
  FakeAdaptor adaptor;
  InjectorFeedbackManager manager(adaptor, config);

  adaptor.queue.push_back({ErrorCode::kOk, std::string("RES: OK\n")});

  FeedbackMap out{{"stale", "old"}};
  ASSERT_EQ(manager.Collect(out), ErrorCode::kOk);
  EXPECT_EQ(out.find("stale"), out.end());
  ASSERT_EQ(out.size(), 1U);
  EXPECT_EQ(out.at("fb_result"), "OK");
}

/* Error Paths */

TEST(InjectorFeedbackManagerTest, CollectPropagatesReceiveErrorImmediately) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ConfigureFeedback(config, "200");
  FakeAdaptor adaptor;
  InjectorFeedbackManager manager(adaptor, config);

  adaptor.queue.push_back({ErrorCode::kReadFailed, std::monostate{}});

  FeedbackMap out{{"stale", "old"}};
  EXPECT_EQ(manager.Collect(out), ErrorCode::kReadFailed);
  EXPECT_EQ(adaptor.receive_calls, 1);
  EXPECT_TRUE(out.empty());
}

TEST(InjectorFeedbackManagerTest, CollectTimesOutWhenOnlyPartialReplyArrives) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ConfigureFeedback(config, "50");
  FakeAdaptor adaptor;
  InjectorFeedbackManager manager(adaptor, config);

  adaptor.queue.push_back({ErrorCode::kOk, std::string("TX_TIMEOUT: 1\n")});

  FeedbackMap out;
  const auto start = std::chrono::steady_clock::now();
  const ErrorCode code = manager.Collect(out);
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - start);

  EXPECT_EQ(code, ErrorCode::kTimeout);
  EXPECT_LT(elapsed.count(), 1000);
  EXPECT_EQ(out.find("fb_result"), out.end());
  ASSERT_EQ(out.count("fb_tx_timeout"), 1U);
  EXPECT_EQ(out.at("fb_tx_timeout"), "1");
}

/* Edge Paths */

TEST(InjectorFeedbackManagerTest, InvalidTimeoutFallsBackToPositiveDefault) {
  for (const char* bad_timeout : {"0", "-10", "abc"}) {
    InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
    ConfigureFeedback(config, bad_timeout);
    FakeAdaptor adaptor;
    InjectorFeedbackManager manager(adaptor, config);

    adaptor.queue.push_back({ErrorCode::kOk, std::string("RES: OK\n")});

    FeedbackMap out;
    ASSERT_EQ(manager.Collect(out), ErrorCode::kOk);
    EXPECT_EQ(out.at("fb_result"), "OK");
  }
}

}  // namespace
}  // namespace feedback_manager
}  // namespace core
}  // namespace stfuzz
