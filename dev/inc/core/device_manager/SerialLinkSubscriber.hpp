#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

enum class FrameDirection {
  kSent,
  kReceived,
};

class ISerialLinkSubscriber {
 public:
  virtual ~ISerialLinkSubscriber() = default;

  virtual void Update(FrameDirection direction, DeviceRole role,
                      const std::string& frame) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
