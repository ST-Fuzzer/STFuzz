#include "core/device_manager/InjectorStm32WbSerialLink.hpp"

#include <string>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

void InjectorStm32WbSerialLink::Attach(void* handle) {
  handle_ = handle;
  static_cast<void>(DeviceManager::SendFrame(handle_, "\n"));
}

void InjectorStm32WbSerialLink::Detach(void* handle) {
  // DeviceManager detaches every link on close, so ignore other ports.
  if (handle_ == handle) {
    handle_ = nullptr;
  }
}

utils::ErrorCode InjectorStm32WbSerialLink::Send(DeviceRole role,
                                                 const std::string& frame) {
  if (role == DeviceRole::kNone || frame.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }
  if (handle_ == nullptr) {
    return utils::ErrorCode::kPortNotOpen;
  }

  const utils::ErrorCode result =
      DeviceManager::SendFrame(handle_, frame + "\r");
  if (!utils::IsOk(result)) {
    return result;
  }
  // Only frames that were actually written are reported.
  NotifyFrame(FrameDirection::kSent, role, frame);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode InjectorStm32WbSerialLink::Receive(DeviceRole role,
                                                    std::string* frame) {
  if (role == DeviceRole::kNone || frame == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }
  if (handle_ == nullptr) {
    return utils::ErrorCode::kPortNotOpen;
  }

  const utils::ErrorCode result = DeviceManager::ReceiveFrame(handle_, frame);
  if (!utils::IsOk(result)) {
    return result;
  }
  NotifyFrame(FrameDirection::kReceived, role, *frame);
  return utils::ErrorCode::kOk;
}
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
