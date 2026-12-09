#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class DeviceManager {
 public:
  using ConfigMap = std::unordered_map<std::string, std::string>;

  DeviceManager();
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

  [[nodiscard]] utils::ErrorCode OpenPort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode ClosePort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode Subscribe(IDeviceSubscriber* subscriber);
  void Unsubscribe(IDeviceSubscriber* subscriber);
  [[nodiscard]] static utils::ErrorCode SendFrame(void* handle,
                                                  const std::string& frame);
  [[nodiscard]] static utils::ErrorCode ReceiveFrame(void* handle,
                                                     std::string* frame);

  [[nodiscard]] ISerialLink& GetLink(DeviceRole role) {
    return *links_.at(role);
  }

 private:
  struct PortEntry {
    void* handle = nullptr;
    std::uint32_t applied_baud = 0;
    std::unique_ptr<ISerialLink> link;
  };

  [[nodiscard]] utils::ErrorCode AcquireLink(DeviceRole role,
                                             ISerialLink** link);
  static void ReleasePort(PortEntry* entry);
  void UpdateDevice(const DeviceState& found);
  void NotifySubscribers(DeviceEvent event, const DeviceState& device);

  std::map<std::string, DeviceState> devices_;
  std::map<std::string, PortEntry> open_ports_;
  std::vector<IDeviceSubscriber*> subscribers_;
  std::map<DeviceRole, std::unique_ptr<ISerialLink>> links_;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
