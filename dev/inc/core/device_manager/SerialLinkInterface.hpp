#pragma once

#include <string>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class ISerialLink {
 public:
  virtual ~ISerialLink() = default;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Write(
      const std::string& frame) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
