/**
 * @file CampaignManager.hpp
 * @brief Runs a list of frames through an adaptor on a worker thread and
 *        collects the feedback of each one.
 */

#pragma once
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/adaptor/AdaptorInterface.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace campaign {

/** @brief Lifecycle state of a campaign. */
enum class CampaignState {
  kIdle,      ///< No campaign has been started.
  kRunning,   ///< Frames are being sent.
  kPaused,    ///< Waiting for Resume().
  kStopped,   ///< Ended by Stop().
  kFinished,  ///< All frames were processed.
  kFailed     ///< Ended by a fatal send or receive error.
};

/** @brief Outcome of one test (one frame). */
enum class TestStatus {
  kResponse,   ///< The frame was sent and a complete feedback was collected.
  kTimeout,    ///< The frame was sent but no complete feedback arrived.
  kError,      ///< The frame was sent but collecting the feedback failed.
  kSendFailed  ///< The frame could not be sent.
  kFailed     ///< Ended by a fatal send error.
};

/** @brief Progress counters of a campaign. */
struct CampaignStats {
  uint64_t total = 0;      ///< Number of frames in the campaign.
  uint64_t sent = 0;       ///< Frames sent successfully.
  uint64_t failed = 0;     ///< Frames whose send returned an error.
  uint64_t responses = 0;  ///< Tests that ended with TestStatus::kResponse.
  uint64_t timeouts = 0;   ///< Tests that ended with TestStatus::kTimeout.
  uint64_t errors = 0;     ///< Tests that ended with TestStatus::kError.
};

/** @brief Result of one finished test. */
struct TestResult {
  uint64_t number = 0;  ///< Position of the frame in the campaign, from 1.
  std::string frame;    ///< The frame that was sent.
  TestStatus status = TestStatus::kResponse;  ///< Outcome of the test.
  feedback_manager::FeedbackMap feedback;     ///< Collected feedback, if any.
  uint64_t total = 0;   ///< Number of frames in the campaign.
  uint64_t sent = 0;    ///< Frames sent successfully.
  uint64_t failed = 0;  ///< Frames whose send returned an error.
};

/**
 * @brief Sends frames one by one through an IAdaptor on a worker thread.
 *
 * After each successful send the worker waits for the injector's feedback
 * through the IFeedbackManager, so only one frame is in flight at a time.
 * Before the first frame, and after a test that got no complete feedback,
 * old input is read and discarded so that a late reply is not taken for the
 * reply of the next frame.
 *
 * A campaign can be paused, resumed and stopped. A failed frame is counted
 * and the campaign moves on, unless the error means the device is
 * unreachable (ErrorCode::kWriteFailed, kReadFailed, kPortNotOpen or
 * kRoleNotAssigned), which ends the campaign in CampaignState::kFailed.
 * Pause() and Stop() take effect between frames, so they can be delayed by
 * the feedback timeout.
 *
 * All public methods are thread-safe. Stops and joins the worker on
 * destruction. Not copyable.
 *
 * @note The adaptor and the feedback manager must outlive the manager.
 */
class CampaignManager {
 public:
  /**
   * @brief Creates a manager that sends through @p adaptor and collects
   *        feedback through @p feedback.
   *
   * @param[in,out] adaptor  Adaptor used to send frames and to discard old
   *                         input. Not owned.
   * @param[in,out] feedback Collects the reply to each frame. Not owned.
   */
  CampaignManager(adaptor::IAdaptor& adaptor,
                  feedback_manager::IFeedbackManager& feedback)
      : adaptor_(adaptor), feedback_(feedback) {}

  /** @brief Stops the campaign and joins the worker thread. */
  ~CampaignManager() { static_cast<void>(Stop()); }

  /**
   * @brief Starts a campaign over @p frames.
   *
   * May be called again after a campaign has ended. Statistics are reset.
   *
   * @param[in] frames Frames to send, in order. Must be non-empty and
   *                   contain no empty frame.
   * @retval ErrorCode::kOk              Campaign started.
   * @retval ErrorCode::kInvalidArgument @p frames is empty or has an empty
   *                                     frame.
   * @retval ErrorCode::kInvalidState    A campaign is running or paused.
   */
  [[nodiscard]] utils::ErrorCode Start(std::vector<std::string> frames);

  /**
   * @brief Pauses the campaign after the frame being sent.
   *
   * @retval ErrorCode::kOk           Campaign paused.
   * @retval ErrorCode::kInvalidState Campaign is not running.
   */
  [[nodiscard]] utils::ErrorCode Pause();

  /**
   * @brief Resumes a paused campaign.
   *
   * @retval ErrorCode::kOk           Campaign resumed.
   * @retval ErrorCode::kInvalidState Campaign is not paused.
   */
  [[nodiscard]] utils::ErrorCode Resume();

  /**
   * @brief Stops the campaign and waits for the worker to finish.
   *
   * Safe to call at any time, including when no campaign is active.
   *
   * @retval ErrorCode::kOk Always.
   */
  [[nodiscard]] utils::ErrorCode Stop();

  /** @brief Returns the current state. */
  [[nodiscard]] CampaignState State() const;

  /** @brief Returns a snapshot of the progress counters. */
  [[nodiscard]] CampaignStats Stats() const;

  /**
   * @brief Returns the tests finished since the last call and forgets them.
   *
   * @return Results in test order. Empty if no test has finished.
   */
  [[nodiscard]] std::vector<TestResult> TakeResults();

 private:
  /**
   * @brief Worker thread body: sends @p frames and collects the feedback of
   *        each one until done, stopped or failed.
   *
   * @param[in] frames Frames to send.
   */
  void Run(std::vector<std::string> frames);

  /** @brief Adaptor used to send frames. Not owned. */
  adaptor::IAdaptor& adaptor_;

  /** @brief Collects the reply to each frame. Not owned. */
  feedback_manager::IFeedbackManager& feedback_;

  /** @brief Guards the state, the statistics and the results. */
  mutable std::mutex mutex_;

  /** @brief Wakes the worker on resume or stop. */
  std::condition_variable cv_;

  CampaignState state_ = CampaignState::kIdle;
  CampaignStats stats_;

  /** @brief Finished tests not yet taken by TakeResults(). */
  std::vector<TestResult> results_;

  std::thread worker_;
};

}  // namespace campaign
}  // namespace core
}  // namespace stfuzz
