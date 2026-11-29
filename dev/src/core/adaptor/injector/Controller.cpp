#include "core/adaptor/injector/Controller.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

Controller::Controller(device_manager::ISerialLink& link) : link_(link) {}

stfuzz::utils::ErrorCode Controller::Send(const AdaptorMessage& message) {
  const auto* text = std::get_if<std::string>(&message.data);
  if (text == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  return link_.Write(*text);
}

stfuzz::utils::ErrorCode Controller::Subscribe(
    IAdaptorSubscriber* subscriber) {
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

void Controller::Unsubscribe(IAdaptorSubscriber* subscriber) {
  std::scoped_lock<std::mutex> lock(subscribers_mutex_);

  subscribers_.erase(
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
      subscribers_.end());
}

void Controller::OnFrameReceived(std::string_view frame) {
  AdaptorMessage message;
  message.data = std::string(frame);

  Update(message);
}

void Controller::Update(const AdaptorMessage& message) {
  std::vector<IAdaptorSubscriber*> snapshot;
  {
    std::scoped_lock<std::mutex> lock(subscribers_mutex_);
    snapshot = subscribers_;
  }

  for (IAdaptorSubscriber* subscriber : snapshot) {
    subscriber->Update(message);
  }
}

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
