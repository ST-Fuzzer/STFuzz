#pragma once

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class DeviceManager {
 public:
  using ConfigMap = std::unordered_map<std::string, std::string>;

  DeviceManager() = default;
  ~DeviceManager();

  DeviceManager(const DeviceManager&) = delete;
  DeviceManager& operator=(const DeviceManager&) = delete;

  [[nodiscard]] utils::ErrorCode ScanPorts(const ConfigMap& config);
  [[nodiscard]] std::vector<DeviceState> ShowDevices() const;
  [[nodiscard]] utils::ErrorCode GetDevice(DeviceRole role,
                                           DeviceState* device) const;
  [[nodiscard]] ConnectionState GetConnectionState() const;

  [[nodiscard]] utils::ErrorCode SetRole(const std::string& port_name,
                                         DeviceRole role);
  [[nodiscard]] utils::ErrorCode SetBaudRate(const std::string& port_name,
                                             const ConfigMap& config);
  [[nodiscard]] utils::ErrorCode SetHealth(const std::string& port_name,
                                           DeviceHealth health);

  [[nodiscard]] utils::ErrorCode OpenPort(const std::string& port_name,
                                          const ConfigMap& config);
  [[nodiscard]] utils::ErrorCode ClosePort(const std::string& port_name);

  [[nodiscard]] utils::ErrorCode SendFrame(DeviceRole role,
                                           const std::string& frame);
  [[nodiscard]] utils::ErrorCode ReceiveFrame(DeviceRole role,
                                              std::string* frame);

  [[nodiscard]] utils::ErrorCode Subscribe(IDeviceSubscriber* subscriber);
  void Unsubscribe(IDeviceSubscriber* subscriber);

 private:
  [[nodiscard]] utils::ErrorCode FindOpenPort(DeviceRole role,
                                              void** handle) const;
  void UpdateDevice(const DeviceState& found);
  void NotifySubscribers(DeviceEvent event, const DeviceState& device);

  std::map<std::string, DeviceState> devices_;
  std::map<std::string, void*> open_ports_;
  std::vector<IDeviceSubscriber*> subscribers_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
