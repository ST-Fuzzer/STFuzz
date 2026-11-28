#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "utils/ErrorCode.hpp"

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

class DeviceManager {
 public:
  DeviceManager() = default;
  ~DeviceManager();

  DeviceManager(const DeviceManager&) = delete;
  DeviceManager& operator=(const DeviceManager&) = delete;

  [[nodiscard]] utils::ErrorCode ScanPorts();

  [[nodiscard]] std::vector<DeviceState> ShowDevices() const;
  [[nodiscard]] utils::ErrorCode GetDevice(DeviceRole role,
                                           DeviceState* device) const;
  [[nodiscard]] ConnectionState GetConnectionState() const;

  [[nodiscard]] utils::ErrorCode SetRole(const std::string& port_name,
                                         DeviceRole role);
  [[nodiscard]] utils::ErrorCode SetBaudRate(const std::string& port_name,
                                             std::uint32_t rate);
  [[nodiscard]] utils::ErrorCode SetHealth(const std::string& port_name,
                                           DeviceHealth health);

  [[nodiscard]] utils::ErrorCode OpenPort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode ClosePort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode SendFrame(DeviceRole role,
                                           const std::string& frame);
  [[nodiscard]] utils::ErrorCode ReceiveFrame(DeviceRole role,
                                              std::string* frame);

  [[nodiscard]] utils::ErrorCode Subscribe(IDeviceSubscriber* subscriber);
  void Unsubscribe(IDeviceSubscriber* subscriber);

 private:
  void UpdateDevice(const DeviceState& found);
  void NotifySubscribers(DeviceEvent event, const DeviceState& device);
  [[nodiscard]] utils::ErrorCode FindOpenPort(DeviceRole role,
                                              void** handle) const;

  std::vector<IDeviceSubscriber*> subscribers_;
  std::map<std::string, DeviceState> devices_;
  std::map<std::string, void*> open_ports_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
