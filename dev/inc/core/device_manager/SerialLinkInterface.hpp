#pragma once

#include <string>

#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class ISerialLink {
 public:
  virtual ~ISerialLink() = default;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Write(
      const std::string& frame) = 0;
  [[nodiscard]] virtual stfuzz::utils::ErrorCode Subscribe(
      ISerialLinkSubscriber* subscriber) = 0;
  virtual void Unsubscribe(ISerialLinkSubscriber* subscriber) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
