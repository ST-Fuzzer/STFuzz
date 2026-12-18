#include <unistd.h>  // dbg_
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"

#include <string>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

void InjectorStm32WbSerialLink::Attach(void* handle) { handle_ = handle; }

void InjectorStm32WbSerialLink::Detach(void* handle) {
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

  const utils::ErrorCode result = DeviceManager::SendFrame(handle_, frame + "\r");
  if (!utils::IsOk(result)) {
    return result;
  }
  NotifyFrame(FrameDirection::kSent, role, frame);
  { std::string dbg_r; for (int dbg_i = 0; dbg_i < 30 && dbg_r.empty(); ++dbg_i) { usleep(20000); DeviceManager::ReceiveFrame(handle_, &dbg_r); } if (!dbg_r.empty()) { dbg_r += "\n"; (void)!::write(2, dbg_r.data(), dbg_r.size()); } }  // dbg_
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
