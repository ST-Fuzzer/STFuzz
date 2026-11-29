#include "core/device_manager/SerialLink.hpp"

#include <string>

namespace stfuzz {
namespace core {
namespace device_manager {

SerialLink::SerialLink(DeviceManager& manager, DeviceRole role)
    : manager_(manager), role_(role) {}

stfuzz::utils::ErrorCode SerialLink::Write(const std::string& frame) {
  return manager_.SendFrame(role_, frame);
}

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
