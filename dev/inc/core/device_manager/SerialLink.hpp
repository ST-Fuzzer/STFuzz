#pragma once

#include <string>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

// Writes frames to whichever port the manager has assigned to a role.
class SerialLink final : public ISerialLink {
 public:
  SerialLink(DeviceManager& manager, DeviceRole role);

  [[nodiscard]] stfuzz::utils::ErrorCode Write(
      const std::string& frame) override;

 private:
  DeviceManager& manager_;
  const DeviceRole role_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
