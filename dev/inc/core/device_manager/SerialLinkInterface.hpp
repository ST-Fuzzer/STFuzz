#pragma once

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class ISerialLink {
 public:
  virtual ~ISerialLink() = default;

  virtual void Attach(void* handle) = 0;
  virtual void Detach(void* handle) = 0;

  [[nodiscard]] virtual utils::ErrorCode Send(DeviceRole role,
                                              const std::string& frame) = 0;
  [[nodiscard]] virtual utils::ErrorCode Receive(DeviceRole role,
                                                 std::string* frame) {
    static_cast<void>(role);
    static_cast<void>(frame);
    return utils::ErrorCode::kNotSupportedFunctionality;
  }

  void Subscribe(ISerialLinkSubscriber* subscriber) {
    if (subscriber == nullptr) {
      return;
    }
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) ==
        subscribers_.end()) {
      subscribers_.push_back(subscriber);
    }
  }

  void Unsubscribe(ISerialLinkSubscriber* subscriber) {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    subscribers_.erase(
        std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
        subscribers_.end());
  }

 protected:
  void NotifyFrame(FrameDirection direction, DeviceRole role,
                   const std::string& frame) {
    std::vector<ISerialLinkSubscriber*> snapshot;
    {
      std::lock_guard<std::mutex> lock(subscribers_mutex_);
      snapshot = subscribers_;
    }
    for (ISerialLinkSubscriber* subscriber : snapshot) {
      subscriber->Update(direction, role, frame);
    }
  }

 private:
  std::mutex subscribers_mutex_;
  std::vector<ISerialLinkSubscriber*> subscribers_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
