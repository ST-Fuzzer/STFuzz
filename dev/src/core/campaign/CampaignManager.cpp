#include "core/campaign/CampaignManager.hpp"

#include <algorithm>
#include <utility>

namespace stfuzz {
namespace core {
namespace campaign {

using utils::ErrorCode;

namespace {

/** @brief Upper bound of reads when discarding old input. */
constexpr int kMaxDrainReads = 1000;

}  // namespace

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
    stats_ = {};
    stats_.total = frames.size();
    results_.clear();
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

std::vector<TestResult> CampaignManager::TakeResults() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<TestResult> taken;
  taken.swap(results_);
  return taken;
}
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void CampaignManager::Run(std::vector<std::string> frames) {
  uint64_t number = 0;
  // Old input is discarded at the start and after a test without feedback.
  bool drain = true;
  for (std::string& frame : frames) {
    // Block while paused, then bail out if stopped.
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return state_ != CampaignState::kPaused; });
      if (state_ == CampaignState::kStopped) {
        return;
      }
    }

    // Receive() returns kTimeout only after about a second of silence, so
    // draining before every frame would slow every test down by that much.
    if (drain) {
      adaptor::AdaptorMessage old;
      for (int i = 0; i < kMaxDrainReads && utils::IsOk(adaptor_.Receive(old));
           ++i) {
      }
      drain = false;
    }

    TestResult result;
    result.number = ++number;
    result.frame = std::move(frame);

    // Send and collect without holding the lock so Pause() and Stop() stay
    // responsive.
    adaptor::AdaptorMessage message;
    message.data = result.frame;
    ErrorCode code = adaptor_.Send(message);
    const bool sent = utils::IsOk(code);
    if (sent) {
      code = feedback_.Collect(result.feedback);
      if (utils::IsOk(code)) {
        result.status = TestStatus::kResponse;
      } else if (code == ErrorCode::kTimeout) {
        result.status = TestStatus::kTimeout;
      } else {
        result.status = TestStatus::kError;
      }
    } else {
      result.status = TestStatus::kSendFailed;
    }
    drain = result.status == TestStatus::kTimeout ||
            result.status == TestStatus::kError;

    // These errors mean the device is gone, so further tests cannot succeed.
    const bool fatal =
        code == ErrorCode::kWriteFailed || code == ErrorCode::kReadFailed ||
        code == ErrorCode::kPortNotOpen || code == ErrorCode::kRoleNotAssigned;

    std::lock_guard<std::mutex> lock(mutex_);
    if (sent) {
      ++stats_.sent;
    } else {
      ++stats_.failed;
    }
    switch (result.status) {
      case TestStatus::kResponse:
        ++stats_.responses;
        break;
      case TestStatus::kTimeout:
        ++stats_.timeouts;
        break;
      case TestStatus::kError:
        ++stats_.errors;
        break;
      case TestStatus::kSendFailed:
        break;
    }
    results_.push_back(std::move(result));
    if (fatal) {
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
