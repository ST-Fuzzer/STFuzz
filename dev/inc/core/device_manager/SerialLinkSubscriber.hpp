/**
 * @file SerialLinkSubscriber.hpp
 * @brief Observer interface for frames passing through an ISerialLink.
 */

#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

/** @brief Direction of a frame relative to this application. */
enum class FrameDirection {
  kSent,      ///< Written to the device.
  kReceived,  ///< Read from the device.
};

/** @brief Receives the frames that pass through an ISerialLink. */
class ISerialLinkSubscriber {
 public:
  virtual ~ISerialLinkSubscriber() = default;

  /**
   * @brief Called for every frame sent or received on the link.
   *
   * Runs on the thread that sent or received the frame.
   *
   * @param[in] direction Direction of the frame.
   * @param[in] role      Device the frame belongs to.
   * @param[in] frame     Frame content.
   */
  virtual void Update(FrameDirection direction, DeviceRole role,
                      const std::string& frame) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
