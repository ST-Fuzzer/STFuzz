#pragma once

#include <cstdint>
#include <string>

namespace stfuzz {
namespace core {
namespace device_manager {

enum class DeviceRole : std::uint8_t { kNone, kDut, kInjector, kSniffer };

enum class DeviceHealth : std::uint8_t { kUnknown, kHealthy, kCrashed };

enum class ConnectionState : std::uint8_t { kDisconnected, kConnected };

struct DeviceState {
  std::string port_name;
  std::string device_name;

  DeviceRole role = DeviceRole::kNone;
  DeviceHealth health = DeviceHealth::kUnknown;
  std::uint32_t baud_rate = 115200;
  ConnectionState connection_state = ConnectionState::kDisconnected;

  bool supported = false;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
