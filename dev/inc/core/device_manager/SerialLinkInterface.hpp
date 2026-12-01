#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class ISerialLink {
 public:
  virtual ~ISerialLink() = default;

  [[nodiscard]] virtual utils::ErrorCode Send(DeviceRole role,
                                              const std::string& frame) = 0;
  [[nodiscard]] virtual utils::ErrorCode Receive(DeviceRole role,
                                                 std::string* frame) = 0;
};
}
}
}
