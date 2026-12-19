#include "core/campaign/CampaignManager.hpp"

#include <algorithm>
#include <utility>

namespace stfuzz {
namespace core {
namespace campaign {

using utils::ErrorCode;

ErrorCode CampaignManager::Start(std::vector<std::string> frames) {
  if (frames.empty() ||
      std::any_of(frames.begin(), frames.end(),
                  [](const std::string& f) { return f.empty(); })) {
    return ErrorCode::kInvalidArgument;
  }

  std::thread old;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == CampaignState::kRunning || state_ == CampaignState::kPaused) {
      return ErrorCode::kInvalidState;
    }
    state_ = CampaignState::kRunning;
    stats_ = {frames.size(), 0, 0};
    old = std::move(worker_);
  }
  // The previous worker has already ended its run. Join it outside the lock.
  if (old.joinable()) {
    old.join();
  }
  worker_ = std::thread(&CampaignManager::Run, this, std::move(frames));
  return ErrorCode::kOk;
}

ErrorCode CampaignManager::Pause() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != CampaignState::kRunning) {
    return ErrorCode::kInvalidState;
  }
  state_ = CampaignState::kPaused;
  return ErrorCode::kOk;
}

ErrorCode CampaignManager::Resume() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != CampaignState::kPaused) {
      return ErrorCode::kInvalidState;
    }
    state_ = CampaignState::kRunning;
  }
  cv_.notify_all();
  return ErrorCode::kOk;
}

ErrorCode CampaignManager::Stop() {
  std::thread old;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == CampaignState::kRunning || state_ == CampaignState::kPaused) {
      state_ = CampaignState::kStopped;
    }
    old = std::move(worker_);
  }
  // Wake a paused worker so it sees the stop request.
  cv_.notify_all();
  if (old.joinable()) {
    old.join();
  }
  return ErrorCode::kOk;
}

CampaignState CampaignManager::State() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

CampaignStats CampaignManager::Stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

void CampaignManager::Run(std::vector<std::string> frames) {
  for (std::string& frame : frames) {
    // Block while paused, then bail out if stopped.
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return state_ != CampaignState::kPaused; });
      if (state_ == CampaignState::kStopped) {
        return;
      }
    }

    // Send without holding the lock so Pause() and Stop() stay responsive.
    adaptor::AdaptorMessage message;
    message.data = std::move(frame);
    const ErrorCode code = adaptor_.Send(message);

    std::lock_guard<std::mutex> lock(mutex_);
    if (utils::IsOk(code)) {
      ++stats_.sent;
      continue;
    }
    ++stats_.failed;
    // These errors mean the device is gone, so further sends cannot succeed.
    if (code == ErrorCode::kWriteFailed || code == ErrorCode::kPortNotOpen ||
        code == ErrorCode::kRoleNotAssigned) {
      state_ = CampaignState::kFailed;
      return;
    }
  }

  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != CampaignState::kStopped) {
    state_ = CampaignState::kFinished;
  }
}

}  // namespace campaign
}  // namespace core
}  // namespace stfuzz
