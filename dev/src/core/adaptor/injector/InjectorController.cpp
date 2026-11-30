#include "core/adaptor/injector/InjectorController.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

InjectorController::InjectorController(const IAdaptorConfig& config,
                                       device_manager::ISerialLink& link)
    : config_(config.Entries()), link_(link) {
  static_cast<void>(link_.Subscribe(this));
}

InjectorController::~InjectorController() { link_.Unsubscribe(this); }

stfuzz::utils::ErrorCode InjectorController::Send(
    const AdaptorMessage& message) {
  if (const auto* text = std::get_if<std::string>(&message.data)) {
    return link_.Write(*text);
  }

  const auto* payload = std::get_if<ConfigMap>(&message.data);
  if (payload == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  const auto command_it = payload->find("command");
  if (command_it == payload->end()) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }

  std::string frame;
  stfuzz::utils::ErrorCode result = stfuzz::utils::ErrorCode::kInvalidArgument;

  const auto arg0 = payload->find("arg0");
  const auto arg1 = payload->find("arg1");
  const auto arg2 = payload->find("arg2");

  if (arg0 == payload->end()) {
    result =
        stfuzz::utils::SerDes::Serialize(frame, config_, command_it->second);
  } else if (arg1 == payload->end()) {
    result = stfuzz::utils::SerDes::Serialize(frame, config_,
                                              command_it->second, arg0->second);
  } else if (arg2 == payload->end()) {
    result = stfuzz::utils::SerDes::Serialize(
        frame, config_, command_it->second, arg0->second, arg1->second);
  } else {
    result = stfuzz::utils::SerDes::Serialize(frame, config_,
                                              command_it->second, arg0->second,
                                              arg1->second, arg2->second);
  }

  if (result != stfuzz::utils::ErrorCode::kOk) {
    return result;
  }

  return link_.Write(frame);
}

stfuzz::utils::ErrorCode InjectorController::Subscribe(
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

void InjectorController::Unsubscribe(IAdaptorSubscriber* subscriber) {
  std::scoped_lock<std::mutex> lock(subscribers_mutex_);
  subscribers_.erase(
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
      subscribers_.end());
}

void InjectorController::Update(const std::string& frame) {
  AdaptorMessage message;
  message.code = stfuzz::utils::ErrorCode::kOk;
  message.data = frame;
  Notify(message);
}

void InjectorController::Notify(const AdaptorMessage& message) {
  std::vector<IAdaptorSubscriber*> snapshot;
  {
    std::scoped_lock<std::mutex> lock(subscribers_mutex_);
    snapshot = subscribers_;
  }

  for (IAdaptorSubscriber* subscriber : snapshot) {
    subscriber->Update(message);
  }
}

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
