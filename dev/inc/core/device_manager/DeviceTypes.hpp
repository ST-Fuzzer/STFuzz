/**
 * @file DeviceTypes.hpp
 * @brief Types describing the devices tracked by DeviceManager.
 */

#pragma once

#include <cstdint>
#include <string>

namespace stfuzz {
namespace core {
namespace device_manager {

/** @brief Part a device plays in a fuzzing run. */
enum class DeviceRole : std::uint8_t {
  kNone,      ///< No role assigned.
  kDut,       ///< Device under test.
  kInjector,  ///< Sends the fuzzed frames.
  kSniffer    ///< Observes the traffic.
};

/** @brief Last known health of a device. */
enum class DeviceHealth : std::uint8_t {
  kUnknown,  ///< Not checked, or the device is disconnected.
  kHealthy,  ///< Responding normally.
  kCrashed   ///< Stopped responding.
};

/** @brief Whether a device is currently present. */
enum class ConnectionState : std::uint8_t {
  kDisconnected,  ///< Not found by the last scan.
  kConnected      ///< Found by the last scan.
};

/** @brief Kind of change reported to an IDeviceSubscriber. */
enum class DeviceEvent : std::uint8_t {
  kAdded,        ///< A new device was found.
  kUpdated,      ///< A known device changed.
  kDisconnected  ///< A known device is no longer present.
};

/** @brief Snapshot of one serial device. */
struct DeviceState {
  std::string port_name;
  std::string device_name;
  bool supported = false;
  DeviceRole role = DeviceRole::kNone;
  DeviceHealth health = DeviceHealth::kUnknown;
  ConnectionState connection_state = ConnectionState::kDisconnected;
  std::uint32_t baud_rate = 921600;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
