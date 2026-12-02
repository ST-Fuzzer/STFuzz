#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class IDeviceSubscriber {
 public:
  virtual ~IDeviceSubscriber() = default;

  virtual void Update(DeviceEvent event, const DeviceState& device) = 0;
  
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
