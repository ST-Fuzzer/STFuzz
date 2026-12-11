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

enum class CampaignState {
  kIdle,
  kRunning,
  kPaused,
  kStopped,
  kFinished,
  kFailed
};

struct CampaignStats {
  uint64_t total = 0;
  uint64_t sent = 0;
  uint64_t failed = 0;
};

class CampaignManager {
 public:
  explicit CampaignManager(adaptor::IAdaptor& adaptor) : adaptor_(adaptor) {}
  ~CampaignManager() { static_cast<void>(Stop()); }

  utils::ErrorCode Start(std::vector<std::string> frames);
  utils::ErrorCode Pause();
  utils::ErrorCode Resume();
  utils::ErrorCode Stop();

  CampaignState State() const;
  CampaignStats Stats() const;

 private:
  void Run(std::vector<std::string> frames);

  adaptor::IAdaptor& adaptor_;
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  CampaignState state_ = CampaignState::kIdle;
  CampaignStats stats_;
  std::thread worker_;
};

}  // namespace campaign
}  // namespace core
}  // namespace stfuzz
