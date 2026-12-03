#include "core/device_manager/STWBSerialLink.hpp"

#include <string>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

utils::ErrorCode STWBSerialLink::Send(DeviceRole role,
                                      const std::string& frame) {
  if (role == DeviceRole::kNone || frame.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }

  const utils::ErrorCode result = DeviceManager::SendFrame(handle_, frame);
  if (!utils::IsOk(result)) {
    return result;
  }
  NotifyFrame(FrameDirection::kSent, role, frame);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode STWBSerialLink::Receive(DeviceRole role, std::string* frame) {
  if (role == DeviceRole::kNone || frame == nullptr) {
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
