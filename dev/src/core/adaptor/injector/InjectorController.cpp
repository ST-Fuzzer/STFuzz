#include "core/adaptor/injector/InjectorController.hpp"

#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <variant>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

namespace {

constexpr device_manager::DeviceRole kInjectorRole =
    device_manager::DeviceRole::kInjector;

}

InjectorController::InjectorController(const IAdaptorConfig& config,
                                       device_manager::ISerialLink& link)
    : config_(config.Entries()), link_(link) {
  link_.Subscribe(this);
}

InjectorController::~InjectorController() { link_.Unsubscribe(this); }

stfuzz::utils::ErrorCode InjectorController::Send(
    const AdaptorMessage& message) {
  if (const auto* text = std::get_if<std::string>(&message.data)) {
    return link_.Send(kInjectorRole, *text);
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

  return link_.Send(kInjectorRole, frame);
}

void InjectorController::SetMessageHandler(MessageHandler handler) {
  std::scoped_lock<std::mutex> lock(handler_mutex_);
  handler_ = std::move(handler);
}

void InjectorController::Update(device_manager::FrameDirection direction,
                                device_manager::DeviceRole role,
                                const std::string& frame) {
  if (direction != device_manager::FrameDirection::kReceived ||
      role != kInjectorRole) {
    return;
  }

  AdaptorMessage message;
  message.code = stfuzz::utils::ErrorCode::kOk;
  message.data = frame;
  Notify(message);
}

void InjectorController::Notify(const AdaptorMessage& message) {
  MessageHandler handler;
  {
    std::scoped_lock<std::mutex> lock(handler_mutex_);
    handler = handler_;
  }
  if (handler) {
    handler(message);
  }
}

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
