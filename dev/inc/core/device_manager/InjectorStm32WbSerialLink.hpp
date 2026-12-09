#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class InjectorStm32WbSerialLink final : public ISerialLink {
 public:
  InjectorStm32WbSerialLink() = default;

  void Attach(void* handle) override;
  void Detach(void* handle) override;

  utils::ErrorCode Send(DeviceRole role, const std::string& frame) override;
  utils::ErrorCode Receive(DeviceRole role, std::string* frame) override;

 private:
  void* handle_ = nullptr;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
