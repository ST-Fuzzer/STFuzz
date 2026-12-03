#pragma once

#include <cstdint>
#include <string>

namespace stfuzz {
namespace core {
namespace device_manager {

enum class DeviceRole : std::uint8_t { kNone, kDut, kInjector, kSniffer };

enum class DeviceHealth : std::uint8_t { kUnknown, kHealthy, kCrashed };

enum class ConnectionState : std::uint8_t { kDisconnected, kConnected };

enum class DeviceEvent : std::uint8_t { kAdded, kUpdated, kDisconnected };

struct DeviceState {
  std::string port_name;
  std::string device_name;
  bool supported = false;
  DeviceRole role = DeviceRole::kNone;
  DeviceHealth health = DeviceHealth::kUnknown;
  ConnectionState connection_state = ConnectionState::kDisconnected;
  std::uint32_t baud_rate = 115200;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
