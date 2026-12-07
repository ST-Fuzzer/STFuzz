#include "core/device_manager/InjectorStm32WbSerialLink.hpp"

#include <string>

#include "core/device_manager/DeviceManager.hpp"
#include "utils/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

utils::ErrorCode InjectorStm32WbSerialLink::Send(utils::DeviceRole role,
                                                 const std::string& frame) {
  if (role == utils::DeviceRole::kNone || frame.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }

  const utils::ErrorCode result = DeviceManager::SendFrame(handle_, frame);
  if (!utils::IsOk(result)) {
    return result;
  }
  NotifyFrame(FrameDirection::kSent, role, frame);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode InjectorStm32WbSerialLink::Receive(utils::DeviceRole role,
                                                    std::string* frame) {
  if (role == utils::DeviceRole::kNone || frame == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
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
