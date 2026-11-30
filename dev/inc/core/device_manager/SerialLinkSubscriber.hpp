#pragma once

#include <string>

namespace stfuzz {
namespace core {
namespace device_manager {

class ISerialLinkSubscriber {
 public:
  virtual ~ISerialLinkSubscriber() = default;

  virtual void Update(const std::string& frame) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
