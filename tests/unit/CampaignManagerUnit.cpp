/**
 * File: CampaignManagerUnit.cpp
 * Test Suite: `CampaignManagerTest`
 * Target: `stfuzz::core::campaign::CampaignManager`
 * Description: Unit tests verifying `CampaignManager` initial state, ordered
 *   frame dispatch, pause/resume/stop lifecycle transitions, restarts with
 *   stats reset, argument and state-transition validation, fatal and non-fatal
 *   send error handling, idempotent `Stop()`, and safe destruction while
 *   paused.
 */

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

  void SetBlockSend(bool block) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      block_send_ = block;
    }
    if (!block) {
      cv_.notify_all();
    }
  }

  void Unblock() { SetBlockSend(false); }

  void SetSendResult(ErrorCode result) {
    std::lock_guard<std::mutex> lock(mutex_);
    send_result_ = result;
  }

  void SetScriptedResults(std::initializer_list<ErrorCode> results) {
    std::lock_guard<std::mutex> lock(mutex_);
    scripted_results_.assign(results.begin(), results.end());
  }

  bool IsInSend() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return in_send_;
  }

  std::vector<std::string> SentFrames() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sent_frames_;
  }

  void Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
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

class CampaignManagerTest : public ::testing::Test {
 protected:
  void TearDown() override { adaptor_.Unblock(); }

  bool WaitForState(CampaignState expected,
                    std::chrono::milliseconds timeout = kDefaultTimeout) {
    return WaitUntil([&] { return manager_.State() == expected; }, timeout);
  }

  FakeAdaptor adaptor_;
  CampaignManager manager_{adaptor_};
};

/**
 * ID: TC-CMP-MGR-001
 * Objective: Verify a newly constructed `CampaignManager` starts in
 *   `CampaignState::kIdle` with all campaign statistics set to zero.
 *
 * Steps:
 *   1. Inspect `manager_.State()` and `manager_.Stats()` on a default
 *      `CampaignManager`.
 *
 * Expected Value:
 *   - `State()` is `CampaignState::kIdle`; `total`, `sent`, and `failed` are
 *     all `0U`.
 */
TEST_F(CampaignManagerTest, InitialStateIsIdleWithZeroStats) {
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);

  const CampaignStats stats = manager_.Stats();
  EXPECT_EQ(stats.total, 0U);
  EXPECT_EQ(stats.sent, 0U);
  EXPECT_EQ(stats.failed, 0U);
}

/**
 * ID: TC-CMP-MGR-002
 * Objective: Verify `Start()` dispatches all queued frames in order and
 *   transitions the campaign to `CampaignState::kFinished`.
 *
 * Steps:
 *   1. Call `manager_.Start({"CMD_1", "CMD_2", "CMD_3"})`.
 *   2. Wait until `manager_.State()` reaches `CampaignState::kFinished`.
 *   3. Inspect `manager_.Stats()` and `adaptor_.SentFrames()`.
 *
 * Expected Value:
 *   - `Start()` returns `ErrorCode::kOk` and state reaches `kFinished`.
 *   - `total == 3U`, `sent == 3U`, `failed == 0U`, and sent frames equal
 *     `{"CMD_1", "CMD_2", "CMD_3"}`.
 */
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

/**
 * ID: TC-CMP-MGR-003
 * Objective: Verify `Pause()` suspends frame dispatch until `Resume()` is
 *   called, after which the remaining frames are sent in order to completion.
 *
 * Steps:
 *   1. Block `adaptor_` sends and call
 *      `manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"})`.
 *   2. Wait until `adaptor_.IsInSend()` is `true`, check the state, and call
 *      `manager_.Pause()`.
 *   3. Unblock `adaptor_`, wait until `manager_.Stats().sent == 1U`, and sleep
 *      `20 ms` to confirm execution stays paused.
 *   4. Call `manager_.Resume()` and wait for `CampaignState::kFinished`.
 *
 * Expected Value:
 *   - State is `kRunning` before `Pause()`, becomes `kPaused`, and remains
 *     paused with only `"FRAME_1"` sent (`sent == 1U`).
 *   - After `Resume()`, state reaches `kFinished` with `total == 3U`,
 *     `sent == 3U`, `failed == 0U`, and sent frames equal
 *     `{"FRAME_1", "FRAME_2", "FRAME_3"}`.
 */
TEST_F(CampaignManagerTest, PauseAndResumeControlsExecutionAndCompletes) {
  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  EXPECT_EQ(manager_.State(), CampaignState::kRunning);
  ASSERT_EQ(manager_.Pause(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kPaused);

  adaptor_.Unblock();
  ASSERT_TRUE(WaitUntil([&] { return manager_.Stats().sent == 1U; }));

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

/**
 * ID: TC-CMP-MGR-004
 * Objective: Verify calling `Stop()` while a send is in flight aborts the
 *   remaining frames and transitions to `CampaignState::kStopped`.
 *
 * Steps:
 *   1. Block `adaptor_` sends and call
 *      `manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"})`.
 *   2. Wait until `adaptor_.IsInSend()` is `true` and invoke `manager_.Stop()`
 *      on a separate thread.
 *   3. Wait for `CampaignState::kStopped`, unblock `adaptor_`, and join the
 *      stopper thread.
 *
 * Expected Value:
 *   - `Stop()` returns `ErrorCode::kOk` and state is `kStopped`.
 *   - `total == 3U`, `sent == 1U`, `failed == 0U`, and sent frames equal
 *     `{"FRAME_1"}`.
 */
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

/**
 * ID: TC-CMP-MGR-005
 * Objective: Verify `Stop()` wakes a paused worker thread cleanly and
 *   transitions the campaign to `CampaignState::kStopped`.
 *
 * Steps:
 *   1. Block `adaptor_` sends and call `manager_.Start({"FRAME_1",
 * "FRAME_2"})`.
 *   2. Wait until `adaptor_.IsInSend()`, call `manager_.Pause()`, unblock
 *      `adaptor_`, and wait until `manager_.Stats().sent == 1U` in `kPaused`.
 *   3. Call `manager_.Stop()`.
 *
 * Expected Value:
 *   - `Stop()` returns `ErrorCode::kOk`, state becomes `kStopped`,
 *     `stats.sent == 1U`, and sent frames equal `{"FRAME_1"}`.
 */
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

/**
 * ID: TC-CMP-MGR-006
 * Objective: Verify a campaign can be restarted after both `kFinished` and
 *   `kFailed` states and that previous statistics are reset.
 *
 * Steps:
 *   1. Script `{ErrorCode::kOk, ErrorCode::kTimeout}`, run `Start({"A", "B"})`
 *      to `kFinished`, and check `failed`.
 *   2. Reset `adaptor_`, run `Start({"C"})` to `kFinished`, and inspect stats
 *      and sent frames.
 *   3. Reset `adaptor_`, set send result to `ErrorCode::kPortNotOpen`, and run
 *      `Start({"D"})` to `kFailed`.
 *   4. Reset `adaptor_` and run `Start({"E"})` to `kFinished`.
 *
 * Expected Value:
 *   - First run ends in `kFinished` with `failed == 1U`.
 *   - Restart after `kFinished` resets stats (`total == 1U`, `sent == 1U`,
 *     `failed == 0U`) and sends only `{"C"}`.
 *   - Restart after `kFailed` reaches `kFinished` with `sent == 1U` and
 *     `failed == 0U`.
 */
TEST_F(CampaignManagerTest,
       CanRestartCampaignAfterFinishedOrFailedAndResetsStats) {
  adaptor_.SetScriptedResults({ErrorCode::kOk, ErrorCode::kTimeout});
  ASSERT_EQ(manager_.Start({"A", "B"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));
  EXPECT_EQ(manager_.Stats().failed, 1U);

  adaptor_.Reset();
  ASSERT_EQ(manager_.Start({"C"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  const CampaignStats second_stats = manager_.Stats();
  EXPECT_EQ(second_stats.total, 1U);
  EXPECT_EQ(second_stats.sent, 1U);
  EXPECT_EQ(second_stats.failed, 0U);
  EXPECT_EQ(adaptor_.SentFrames(), (std::vector<std::string>{"C"}));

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

/**
 * ID: TC-CMP-MGR-007
 * Objective: Verify a campaign can be restarted after `CampaignState::kStopped`
 *   with statistics properly reset.
 *
 * Steps:
 *   1. Block `adaptor_`, start `{"A", "B", "C"}`, wait until in-send, call
 *      `manager_.Stop()` from a separate thread, wait for `kStopped`, unblock
 *      `adaptor_`, and join the thread.
 *   2. Reset `adaptor_` and run `Start({"D"})` to `kFinished`.
 *
 * Expected Value:
 *   - After stopping, `stats.sent == 1U`.
 *   - After restarting with `{"D"}`, state reaches `kFinished` with
 *     `total == 1U`, `sent == 1U`, `failed == 0U`, and sent frames equal
 *     `{"D"}`.
 */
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

/**
 * ID: TC-CMP-MGR-008
 * Objective: Verify `Start()` rejects an empty frame list or a list containing
 *   an empty string without modifying state, statistics, or sent frames.
 *
 * Steps:
 *   1. Call `manager_.Start({})`.
 *   2. Call `manager_.Start({"FRAME_1", "", "FRAME_3"})`.
 *
 * Expected Value:
 *   - Both calls return `ErrorCode::kInvalidArgument`.
 *   - State remains `CampaignState::kIdle`, `stats.total` stays `0U`, and
 *     `adaptor_.SentFrames()` remains empty.
 */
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

/**
 * ID: TC-CMP-MGR-009
 * Objective: Verify `Start()`, `Pause()`, and `Resume()` return
 *   `ErrorCode::kInvalidState` when called in disallowed campaign states.
 *
 * Steps:
 *   1. While `kIdle`, call `Pause()` and `Resume()`.
 *   2. Block `adaptor_`, start `{"ONLY_FRAME"}`, wait until in-send
 *      (`kRunning`), and call `Start({"ANOTHER"})` and `Resume()`.
 *   3. Call `Pause()` to enter `kPaused`, then call `Start({"ANOTHER"})` and
 *      `Pause()`.
 *   4. Call `Resume()`, unblock `adaptor_`, wait for `kFinished`, and call
 *      `Pause()` and `Resume()`.
 *
 * Expected Value:
 *   - Every disallowed transition returns `ErrorCode::kInvalidState`, while
 *     valid transitions return `ErrorCode::kOk` and complete in `kFinished`.
 */
TEST_F(CampaignManagerTest, InvalidStateTransitionsReturnInvalidState) {
  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);

  adaptor_.SetBlockSend(true);
  ASSERT_EQ(manager_.Start({"ONLY_FRAME"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitUntil([&] { return adaptor_.IsInSend(); }));

  EXPECT_EQ(manager_.Start({"ANOTHER"}), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);

  ASSERT_EQ(manager_.Pause(), ErrorCode::kOk);
  EXPECT_EQ(manager_.Start({"ANOTHER"}), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);

  ASSERT_EQ(manager_.Resume(), ErrorCode::kOk);
  adaptor_.Unblock();
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));

  EXPECT_EQ(manager_.Pause(), ErrorCode::kInvalidState);
  EXPECT_EQ(manager_.Resume(), ErrorCode::kInvalidState);
}

/**
 * ID: TC-CMP-MGR-010
 * Objective: Verify fatal send errors (`kWriteFailed`, `kPortNotOpen`,
 *   `kRoleNotAssigned`) abort remaining frames and mark the campaign as
 *   `CampaignState::kFailed`.
 *
 * Steps:
 *   1. For each error code in `{kWriteFailed, kPortNotOpen, kRoleNotAssigned}`,
 *      create a local `FakeAdaptor` and `CampaignManager`.
 *   2. Script `{ErrorCode::kOk, fatal_code}` and call
 *      `Start({"FRAME_1", "FRAME_2", "FRAME_3"})`.
 *   3. Wait until `State()` reaches `CampaignState::kFailed` and inspect stats
 *      and sent frames.
 *
 * Expected Value:
 *   - Each fatal error transitions to `kFailed` with `total == 3U`,
 *     `sent == 1U`, `failed == 1U`, and sent frames equal
 *     `{"FRAME_1", "FRAME_2"}`.
 */
TEST_F(CampaignManagerTest, FatalSendErrorsAbortCampaignAndMarkFailed) {
  constexpr std::array<ErrorCode, 3> kFatalErrors = {
      ErrorCode::kWriteFailed,
      ErrorCode::kPortNotOpen,
      ErrorCode::kRoleNotAssigned,
  };

  for (const ErrorCode fatal_code : kFatalErrors) {
    SCOPED_TRACE(static_cast<int>(fatal_code));

    FakeAdaptor local_adaptor;
    CampaignManager local_manager(local_adaptor);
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

/**
 * ID: TC-CMP-MGR-011
 * Objective: Verify a non-fatal send error (`kTimeout`) records the failure
 *   and allows the campaign to continue sending remaining frames until
 *   `CampaignState::kFinished`.
 *
 * Steps:
 *   1. Script `{ErrorCode::kOk, ErrorCode::kTimeout, ErrorCode::kOk}` on
 *      `adaptor_`.
 *   2. Call `manager_.Start({"FRAME_1", "FRAME_2", "FRAME_3"})` and wait for
 *      `CampaignState::kFinished`.
 *
 * Expected Value:
 *   - State reaches `kFinished` with `total == 3U`, `sent == 2U`,
 *     `failed == 1U`, and sent frames equal
 *     `{"FRAME_1", "FRAME_2", "FRAME_3"}`.
 */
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

/**
 * ID: TC-CMP-MGR-012
 * Objective: Verify `Stop()` is idempotent and preserves `kIdle`, `kFinished`,
 *   and `kFailed` states when no campaign is active.
 *
 * Steps:
 *   1. Call `manager_.Stop()` while `kIdle`.
 *   2. Run `Start({"FRAME_1"})` to `kFinished`, then call `manager_.Stop()`.
 *   3. Reset `adaptor_`, set send result to `ErrorCode::kWriteFailed`, run
 *      `Start({"FRAME_2"})` to `kFailed`, then call `manager_.Stop()`.
 *
 * Expected Value:
 *   - Each `Stop()` call returns `ErrorCode::kOk` and leaves the state
 *     unchanged (`kIdle`, `kFinished`, and `kFailed` respectively).
 */
TEST_F(CampaignManagerTest, StopIsIdempotentAndPreservesTerminalStates) {
  EXPECT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kIdle);

  ASSERT_EQ(manager_.Start({"FRAME_1"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFinished));
  ASSERT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kFinished);

  adaptor_.Reset();
  adaptor_.SetSendResult(ErrorCode::kWriteFailed);
  ASSERT_EQ(manager_.Start({"FRAME_2"}), ErrorCode::kOk);
  ASSERT_TRUE(WaitForState(CampaignState::kFailed));
  ASSERT_EQ(manager_.Stop(), ErrorCode::kOk);
  EXPECT_EQ(manager_.State(), CampaignState::kFailed);
}

/**
 * ID: TC-CMP-MGR-013
 * Objective: Verify destroying `CampaignManager` while its worker thread is
 *   paused stops the campaign cleanly without deadlocking or crashing.
 *
 * Steps:
 *   1. Allocate a `CampaignManager` instance with `std::make_unique`, block
 *      `adaptor_`, start `{"FRAME_1", "FRAME_2"}`, and wait until
 *      `adaptor_.IsInSend()` is `true`.
 *   2. Call `Pause()`, unblock `adaptor_`, and wait until `stats.sent == 1U`
 *      in `CampaignState::kPaused`.
 *   3. Call `dynamic_manager.reset()`.
 *
 * Expected Value:
 *   - `dynamic_manager.reset()` completes cleanly without hanging or crashing.
 */
TEST_F(CampaignManagerTest, DestructorSafelyStopsPausedCampaign) {
  auto dynamic_manager = std::make_unique<CampaignManager>(adaptor_);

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
