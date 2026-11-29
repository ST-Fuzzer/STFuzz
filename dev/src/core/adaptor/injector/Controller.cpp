#include "core/adaptor/injector/Controller.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

namespace stfuzz {
namespace core {
namespace adaptor {

Controller::Controller(const IAdaptorConfig& config, ISerialLink& link,
                       stfuzz::utils::SerDes& serdes)
    : config_(config.Entries()), link_(link), serdes_(serdes) {}

stfuzz::utils::ErrorCode Controller::Send(const AdaptorMessage& message) {
  if (const auto* text = std::get_if<std::string>(&message.data)) {
    return link_.Write(*text);
  }

  const auto* payload = std::get_if<ConfigMap>(&message.data);
  if (payload == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  std::string frame;
  const stfuzz::utils::ErrorCode result =
      serdes_.Serialize(frame, config_, *payload);
  if (result != stfuzz::utils::ErrorCode::kOk) {
    return result;
  }

  return link_.Write(frame);
}

stfuzz::utils::ErrorCode Controller::Subscribe(
    IAdaptorSubscriber* subscriber) {
  if (subscriber == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  std::lock_guard<std::mutex> lock(subscribers_mutex_);

  if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
      subscribers_.end()) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  subscribers_.push_back(subscriber);
  return stfuzz::utils::ErrorCode::kOk;
}

void Controller::Unsubscribe(IAdaptorSubscriber* subscriber) {
  std::lock_guard<std::mutex> lock(subscribers_mutex_);

  subscribers_.erase(
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
      subscribers_.end());
}

stfuzz::utils::ErrorCode Controller::OnFrameReceived(std::string_view frame) {
  AdaptorMessage message;
  message.code = serdes_.Deserialize(message.data, config_, frame);

  if (message.code != stfuzz::utils::ErrorCode::kOk) {
    message.data = std::string{};
  }

  Update(message);
  return message.code;
}

void Controller::Update(const AdaptorMessage& message) {
  std::vector<IAdaptorSubscriber*> snapshot;
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    snapshot = subscribers_;
  }

  for (IAdaptorSubscriber* subscriber : snapshot) {
    subscriber->Update(message);
  }
}

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
