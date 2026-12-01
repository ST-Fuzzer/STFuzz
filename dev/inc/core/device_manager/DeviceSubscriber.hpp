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

class IDeviceSubscriber {
 public:
  virtual ~IDeviceSubscriber() = default;

  virtual void Update(DeviceEvent event, const DeviceState& device) = 0;

  virtual void Update(FrameDirection direction, const DeviceState& device,
                      const std::string& frame) {
    static_cast<void>(direction);
    static_cast<void>(device);
    static_cast<void>(frame);
  }
};

}
}
}
