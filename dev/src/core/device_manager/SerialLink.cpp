#include "core/device_manager/SerialLink.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {
namespace {

constexpr std::chrono::milliseconds kRetryDelay{100};
constexpr const char* kLineBreaks = "\r\n";

}  // namespace

SerialLink::SerialLink(DeviceManager& manager, DeviceRole role)
    : manager_(manager), role_(role), reader_([this] { ReadLoop(); }) {}

SerialLink::~SerialLink() {
  running_ = false;
  reader_.join();
}

stfuzz::utils::ErrorCode SerialLink::Write(const std::string& frame) {
  return manager_.SendFrame(role_, frame);
}

stfuzz::utils::ErrorCode SerialLink::Subscribe(
    ISerialLinkSubscriber* subscriber) {
  if (subscriber == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  std::scoped_lock<std::mutex> lock(subscribers_mutex_);
  if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
      subscribers_.end()) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  subscribers_.push_back(subscriber);
  return stfuzz::utils::ErrorCode::kOk;
}

void SerialLink::Unsubscribe(ISerialLinkSubscriber* subscriber) {
  std::scoped_lock<std::mutex> lock(subscribers_mutex_);
  subscribers_.erase(
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
      subscribers_.end());
}

void SerialLink::ReadLoop() {
  while (running_) {
    std::string chunk;
    const stfuzz::utils::ErrorCode result =
        manager_.ReceiveFrame(role_, &chunk);

    if (result == stfuzz::utils::ErrorCode::kTimeout) {
      continue;
    }

    if (result != stfuzz::utils::ErrorCode::kOk) {
      std::this_thread::sleep_for(kRetryDelay);
      continue;
    }

    buffer_ += chunk;

    for (;;) {
      buffer_.erase(0, buffer_.find_first_not_of(kLineBreaks));
      const std::size_t end = buffer_.find_first_of(kLineBreaks);
      if (end == std::string::npos) {
        break;
      }

      std::vector<ISerialLinkSubscriber*> snapshot;
      {
        std::scoped_lock<std::mutex> lock(subscribers_mutex_);
        snapshot = subscribers_;
      }

      const std::string frame = buffer_.substr(0, end);
      for (ISerialLinkSubscriber* subscriber : snapshot) {
        if (subscriber != nullptr) {
          subscriber->Update(frame);
        }
      }
      buffer_.erase(0, end);
    }
  }
}

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
