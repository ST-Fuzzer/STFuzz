#pragma once

#include <string>

#include "utils/DeviceTypes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class IDeviceSubscriber {
 public:
  virtual ~IDeviceSubscriber() = default;

  virtual void Update(utils::DeviceEvent event,
                      const utils::DeviceState& device) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
