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
  // Plain text is a raw frame, so it skips the command templates.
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

  // Serialize() takes its arguments as a parameter pack, so the count must be
  // fixed at compile time. Pick the call that matches how many args exist.
  // Supports at most arg0..arg2; the first missing one ends the list.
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

stfuzz::utils::ErrorCode InjectorController::Receive(AdaptorMessage& message) {
  std::string frame;
  const stfuzz::utils::ErrorCode result = link_.Receive(kInjectorRole, &frame);
  if (result != stfuzz::utils::ErrorCode::kOk) {
    return result;
  }

  message.code = stfuzz::utils::ErrorCode::kOk;
  message.data = std::move(frame);
  return stfuzz::utils::ErrorCode::kOk;
}

void InjectorController::Update(device_manager::FrameDirection direction,
                                device_manager::DeviceRole role,
                                const std::string& frame) {
  // Only frames coming back from the injector are ours. Everything else on
  // the link (our own sent frames, other devices) is ignored.
  if (direction != device_manager::FrameDirection::kReceived ||
      role != kInjectorRole) {
    return;
  }

  AdaptorMessage message;
  message.code = stfuzz::utils::ErrorCode::kOk;
  message.data = frame;
  Notify(message);
}

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
