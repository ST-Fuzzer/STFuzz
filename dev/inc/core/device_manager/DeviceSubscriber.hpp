/**
 * @file DeviceSubscriber.hpp
 * @brief Observer interface for device changes reported by DeviceManager.
 */

#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

/** @brief Receives device events from a DeviceManager. */
class IDeviceSubscriber {
 public:
  virtual ~IDeviceSubscriber() = default;

  /**
   * @brief Called when a device is added, updated or disconnected.
   *
   * Runs on the thread that triggered the change. Implementations may
   * unsubscribe from inside this call.
   *
   * @param[in] event  What happened.
   * @param[in] device State of the device after the change.
   */
  virtual void Update(DeviceEvent event, const DeviceState& device) = 0;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
