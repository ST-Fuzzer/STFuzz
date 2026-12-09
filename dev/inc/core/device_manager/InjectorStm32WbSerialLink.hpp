#pragma once

#include <string>

#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class InjectorStm32WbSerialLink final : public ISerialLink {
 public:
  explicit InjectorStm32WbSerialLink(void* handle) : handle_(handle) {}

  utils::ErrorCode Send(utils::DeviceRole role,
                        const std::string& frame) override;
  utils::ErrorCode Receive(utils::DeviceRole role, std::string* frame) override;

 private:
  void* handle_;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
