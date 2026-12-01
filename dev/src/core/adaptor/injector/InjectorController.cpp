#include "core/adaptor/injector/InjectorController.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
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

InjectorController::InjectorController(
    const IAdaptorConfig& config, device_manager::DeviceManager& device_manager)
    : config_(config.Entries()), device_manager_(device_manager) {
  static_cast<void>(device_manager_.Subscribe(this));
}

InjectorController::~InjectorController() {
  device_manager_.Unsubscribe(this);
}

stfuzz::utils::ErrorCode InjectorController::Send(
    const AdaptorMessage& message) {
  if (const auto* text = std::get_if<std::string>(&message.data)) {
    return device_manager_.SendFrame(kInjectorRole, *text);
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

  return device_manager_.SendFrame(kInjectorRole, frame);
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

void InjectorController::Update(device_manager::DeviceEvent event,
                                const device_manager::DeviceState& device) {
  static_cast<void>(event);
  static_cast<void>(device);
}

void InjectorController::Update(device_manager::FrameDirection direction,
                                const device_manager::DeviceState& device,
                                const std::string& frame) {
  if (direction != device_manager::FrameDirection::kReceived ||
      device.role != kInjectorRole) {
    return;
  }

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

}
}
}
}
