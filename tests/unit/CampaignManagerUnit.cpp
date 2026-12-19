#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorInterface.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz::core::campaign {
namespace {

using ::stfuzz::utils::ErrorCode;

constexpr auto kDefaultTimeout = std::chrono::milliseconds(2000);

template <typename Pred>
bool WaitUntil(Pred pred, std::chrono::milliseconds timeout = kDefaultTimeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (pred()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return pred();
}

class FakeAdaptor final : public adaptor::IAdaptor {
 public:
  ErrorCode Send(const adaptor::AdaptorMessage& message) override {
    std::unique_lock<std::mutex> lock(mutex_);
    if (block_send_) {
      in_send_ = true;
      cv_.wait(lock, [this] { return !block_send_; });
      in_send_ = false;
    }

    if (const auto* frame = std::get_if<std::string>(&message.data)) {
      sent_frames_.push_back(*frame);
    }
    if (!scripted_results_.empty()) {
      const ErrorCode next = scripted_results_.front();
      scripted_results_.pop_front();
      return next;
    }
    return send_result_;
  }

  [[nodiscard]] ErrorCode Receive(
      adaptor::AdaptorMessage& /*message*/) override {
    return ErrorCode::kTimeout;
  }

  void SetBlockSend(bool block) {
    {
      std::scoped_lock lock(mutex_);
      block_send_ = block;
    }
    if (!block) {
      cv_.notify_all();
    }
  }

  void Unblock() { SetBlockSend(false); }

  void SetSendResult(ErrorCode result) {
    std::scoped_lock lock(mutex_);
    send_result_ = result;
  }

  void SetScriptedResults(std::initializer_list<ErrorCode> results) {
    std::scoped_lock lock(mutex_);
    scripted_results_.assign(results.begin(), results.end());
  }

  bool IsInSend() const {
    std::scoped_lock lock(mutex_);
    return in_send_;
  }

  std::vector<std::string> SentFrames() const {
    std::scoped_lock lock(mutex_);
    return sent_frames_;
  }

  void Reset() {
    std::scoped_lock lock(mutex_);
    sent_frames_.clear();
    scripted_results_.clear();
    send_result_ = ErrorCode::kOk;
    block_send_ = false;
    in_send_ = false;
  }

 private:
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::vector<std::string> sent_frames_;
  std::deque<ErrorCode> scripted_results_;
  ErrorCode send_result_ = ErrorCode::kOk;
  bool block_send_ = false;
  bool in_send_ = false;
};

class FakeFeedbackManager final : public feedback_manager::IFeedbackManager {
 public:
  [[nodiscard]] ErrorCode Collect(feedback_manager::FeedbackMap& out) override {
    out.clear();
    out["fb_result"] = "OK";
    return ErrorCode::kOk;
  }
};

class CampaignManagerTest : public ::testing::Test {
 protected:
  void TearDown() override { adaptor_.Unblock(); }

  bool WaitForState(CampaignState expected,
                    std::chrono::milliseconds timeout = kDefaultTimeout) {
    return WaitUntil([&] { return manager_.State() == expected; }, timeout);
  }

  FakeAdaptor adaptor_;
  FakeFeedbackManager feedback_;
  CampaignManager manager_{adaptor_, feedback_};
};

/* Happy Paths */

TEST_F(CampaignManagerTest, InitialStateIsIdleWithZeroStats) {
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 0U);
  EXPECT_EQ(stats.sent, 0U);
  EXPECT_EQ(stats.failed, 0U);
}

TEST_F(CampaignManagerTest, SendAllFramesInOrderAndTransitionToFinished) {
  ASSERT_EQ(manager_.Start({"CMD_1", "CMD_2", "CMD_3"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 3U);
  EXPECT_EQ(stats.sent, 3U);
  EXPECT_EQ(stats.failed, 0U);

  const std::vector<std::string> expected = {"CMD_1", "CMD_2", "CMD_3"};
  EXPECT_EQ(adaptor_.SentFrames(), expected);
}

TEST_F(CampaignManagerTest, PauseAndResumeControlsExecutionAndCompletes) {
  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  EXPECT_EQ(manager_.State(), CampaignState::kRunning);
  ASSERT_EQ(manager_.Pause(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kPaused);

  adaptor_.Unblock();
  ASSERT_TRUE(WaitUntil([&] { return manager_.Stats().sent == 1U; }));

  // Worker must stay blocked on the pause condition until Resume() is called.
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  EXPECT_EQ(manager_.State(), CampaignState::kPaused);
  EXPECT_EQ(manager_.Stats().sent, 1U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"FRAME_1"}));

  ASSERT_EQ(manager_.Resume(), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 3U);
  EXPECT_EQ(stats.sent, 3U);
  EXPECT_EQ(stats.failed, 0U);

  const std::vector<std::string> expected = {"FRAME_1", "FRAME_2", "FRAME_3"};
  EXPECT_EQ(adaptor_.SentFrames(), expected);
}

TEST_F(CampaignManagerTest,
       StopWhileRunningAbortsRemainingFramesAndTransitionsToStopped) {
  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  ErrorCode stop_result = ErrorCode::kInvalidState;
  std::thread stopper([&] { stop_result = manager_.Stop(); });
  ASSERT_TRUE(WaitForState(CampaignState::kStopped));

  adaptor_.Unblock();
  stopper.join();

  EXPECT_EQ(stop_result, ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kStopped);

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 3U);
  EXPECT_EQ(stats.sent, 1U);
  EXPECT_EQ(stats.failed, 0U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"FRAME_1"}));
}

TEST_F(CampaignManagerTest,
       StopWhilePausedWakesWorkerCleanlyAndTransitionsToStopped) {
  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"FRAME_1", "FRAME_2"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  ASSERT_EQ(manager_.Pause(), ErrorCode::kOk);
  adaptor_.Unblock();

  ASSERT_TRUE(WaitUntil([&] { return manager_.Stats().sent == 1U; }));
  ASSERT_EQ(manager_.State(), CampaignState::kPaused);

  ASSERT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kStopped);
  EXPECT_EQ(manager_.Stats().sent, 1U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"FRAME_1"}));
}

TEST_F(CampaignManagerTest,
       CanRestartCampaignAfterFinishedOrFailedAndResetsStats) {
  // 1) Run to kFinished with one non-fatal failure.
  adaptor_.SetScriptedResults({ErrorCode::kOk, ErrorCode::kTimeout});
  ASSERT_EQ(manager_.Start({"A", "B"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));
  EXPECT_EQ(manager_.Stats().failed, 1U);

  // 2) Restart after kFinished resets stats and sends new frames.
  adaptor_.Reset();
  ASSERT_EQ(manager_.Start({"C"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats second_stats = manager_.Stats();
  EXPECT_EQ(second_stats.total, 1U);
  EXPECT_EQ(second_stats.sent, 1U);
  EXPECT_EQ(second_stats.failed, 0U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"C"}));

  // 3) Fail, then restart after kFailed.
  adaptor_.Reset();
  adaptor_.SetSendResult(ErrorCode::kPortNotOpen);
  ASSERT_EQ(manager_.Start({"D"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFailed));

  adaptor_.Reset();
  ASSERT_EQ(manager_.Start({"E"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));
  EXPECT_EQ(manager_.Stats().sent, 1U);
  EXPECT_EQ(manager_.Stats().failed, 0U);
}

TEST_F(CampaignManagerTest, CanRestartCampaignAfterStoppedAndResetsStats) {
  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"A", "B", "C"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  std::thread stopper([&] { static_cast<void>(manager_.Stop()); });
  ASSERT_TRUE(WaitForState(CampaignState::kStopped));
  adaptor_.Unblock();
  stopper.join();
  EXPECT_EQ(manager_.Stats().sent, 1U);

  adaptor_.Reset();
  ASSERT_EQ(manager_.Start({"D"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 1U);
  EXPECT_EQ(stats.sent, 1U);
  EXPECT_EQ(stats.failed, 0U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"D"}));
}

/* Error Paths */

// if (frames.empty() || std::any_of(..., empty))
TEST_F(CampaignManagerTest, StartRejectsEmptyListOrEmptyFrameElement) {
  EXPECT_EQ(manager_.Start({}), ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);
  EXPECT_EQ(manager_.Stats().total, 0U);

  EXPECT_EQ(manager_.Start({"FRAME_1", "", "FRAME_3"}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);
  EXPECT_EQ(manager_.Stats().total, 0U);
  EXPECT_TRUE(adaptor_.SentFrames().empty());
}

// if (state_ == kRunning || state_ == kPaused) / Pause / Resume guards
TEST_F(CampaignManagerTest, InvalidStateTransitionsReturnInvalidState) {
  // While kIdle: Pause and Resume are invalid.
  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);

  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"ONLY_FRAME"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  // While kRunning: Start and Resume are invalid.
  EXPECT_EQ(manager_.Start({"ANOTHER"}), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);

  // While kPaused: Start and Pause are invalid.
  ASSERT_EQ(manager_.Pause(), ErrorCode::kOk);
  EXPECT_EQ(manager_.Start({"ANOTHER"}), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);

  ASSERT_EQ(manager_.Resume(), ErrorCode::kOk);
  adaptor_.Unblock();
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  // While kFinished: Pause and Resume are invalid.
  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);
}

// if (code == kWriteFailed || code == kPortNotOpen || code == kRoleNotAssigned)
TEST_F(CampaignManagerTest, FatalSendErrorsAbortCampaignAndMarkFailed) {
  constexpr std::array<ErrorCode, 3> kFatalErrors = {
      ErrorCode::kWriteFailed,
      ErrorCode::kPortNotOpen,
      ErrorCode::kRoleNotAssigned,
  };

  for (const ErrorCode fatal_code : kFatalErrors) {
    SCOPED_TRACE(static_cast<int>(fatal_code));

    FakeAdaptor local_adaptor;
    FakeFeedbackManager local_feedback;
    CampaignManager local_manager(local_adaptor, local_feedback);
    local_adaptor.SetScriptedResults({ErrorCode::kOk, fatal_code});

    ASSERT_EQ(local_manager.Start({"FRAME_1", "FRAME_2", "FRAME_3"}),
              ErrorCode::kOk);
    ASSERT_TRUE(WaitUntil(
        [&] { return local_manager.State() == CampaignState::kFailed; }));

    const CampaignStats stats = local_manager.Stats();
    EXPECT_EQ(stats.total, 3U);
    EXPECT_EQ(stats.sent, 1U);
    EXPECT_EQ(stats.failed, 1U);
    EXPECT_EQ(local_adaptor.SentFrames(),
              (std::vector<std::string>{"FRAME_1", "FRAME_2"}));
  }
}

// Non-fatal send errors record failure and continue to kFinished.
TEST_F(CampaignManagerTest,
       NonFatalSendErrorRecordsFailureAndContinuesToFinished) {
  adaptor_.SetScriptedResults(
      {ErrorCode::kOk, ErrorCode::kTimeout, ErrorCode::kOk});

  ASSERT_EQ(manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 3U);
  EXPECT_EQ(stats.sent, 2U);
  EXPECT_EQ(stats.failed, 1U);
  EXPECT_EQ(adaptor_.SentFrames(),
            (std::vector<std::string>{"FRAME_1", "FRAME_2", "FRAME_3"}));
}

/* Edge Paths */

// if (state_ == kRunning || state_ == kPaused) inside Stop()
TEST_F(CampaignManagerTest, StopIsIdempotentAndPreservesTerminalStates) {
  // Stop while kIdle stays kIdle.
  EXPECT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);

  // Stop after kFinished preserves kFinished.
  ASSERT_EQ(manager_.Start({"FRAME_1"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));
  ASSERT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kFinished);

  // Stop after kFailed preserves kFailed.
  adaptor_.Reset();
  adaptor_.SetSendResult(ErrorCode::kWriteFailed);
  ASSERT_EQ(manager_.Start({"FRAME_2"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFailed));
  ASSERT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kFailed);
}

// ~CampaignManager() calls Stop() while worker is paused.
TEST_F(CampaignManagerTest, DestructorSafelyStopsPausedCampaign) {
  auto dynamic_manager = std::make_unique<CampaignManager>(adaptor_, feedback_);

  adaptor_.SetBlockSend(true);
  ASSERT_EQ(dynamic_manager->Start({"FRAME_1", "FRAME_2"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  ASSERT_EQ(dynamic_manager->Pause(), ErrorCode::kOk);
  adaptor_.Unblock();

  ASSERT_TRUE(WaitUntil([&] { return dynamic_manager->Stats().sent == 1U; }));
  ASSERT_EQ(dynamic_manager->State(), CampaignState::kPaused);

  dynamic_manager.reset();
}

}  // namespace
}  // namespace stfuzz::core::campaign
