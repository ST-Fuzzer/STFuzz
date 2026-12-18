/**
 * @file CampaignManager.hpp
 * @brief Runs a list of frames through an adaptor on a worker thread.
 */

#pragma once
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/adaptor/AdaptorInterface.hpp"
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
  kFailed     ///< Ended by a fatal send error.
};

/** @brief Progress counters of a campaign. */
struct CampaignStats {
  uint64_t total = 0;   ///< Number of frames in the campaign.
  uint64_t sent = 0;    ///< Frames sent successfully.
  uint64_t failed = 0;  ///< Frames whose send returned an error.
};

/**
 * @brief Sends frames one by one through an IAdaptor on a worker thread.
 *
 * A campaign can be paused, resumed and stopped. A failed frame is counted
 * and the campaign moves on, unless the error means the device is
 * unreachable (ErrorCode::kWriteFailed, kPortNotOpen or kRoleNotAssigned),
 * which ends the campaign in CampaignState::kFailed.
 *
 * All public methods are thread-safe. Stops and joins the worker on
 * destruction. Not copyable.
 *
 * @note The adaptor must outlive the manager.
 */
class CampaignManager {
 public:
  /**
   * @brief Creates a manager that sends through @p adaptor.
   *
   * @param[in,out] adaptor Adaptor used to send frames. Not owned.
   */
  explicit CampaignManager(adaptor::IAdaptor& adaptor) : adaptor_(adaptor) {}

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

 private:
  /**
   * @brief Worker thread body: sends @p frames until done, stopped or failed.
   *
   * @param[in] frames Frames to send.
   */
  void Run(std::vector<std::string> frames);

  /** @brief Adaptor used to send frames. Not owned. */
  adaptor::IAdaptor& adaptor_;

  /** @brief Guards the state and the statistics. */
  mutable std::mutex mutex_;

  /** @brief Wakes the worker on resume or stop. */
  std::condition_variable cv_;

  CampaignState state_ = CampaignState::kIdle;
  CampaignStats stats_;
  std::thread worker_;
};

}  // namespace campaign
}  // namespace core
}  // namespace stfuzz
