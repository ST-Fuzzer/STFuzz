#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/DeviceTypes.hpp"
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
  [[nodiscard]] std::vector<utils::DeviceState> ShowDevices() const;
  [[nodiscard]] utils::ErrorCode GetDevice(utils::DeviceRole role,
                                           utils::DeviceState* device) const;
  [[nodiscard]] utils::ConnectionState GetConnectionState() const;

  [[nodiscard]] utils::ErrorCode SetRole(const std::string& port_name,
                                         utils::DeviceRole role);
  [[nodiscard]] utils::ErrorCode SetBaudRate(const std::string& port_name,
                                             const ConfigMap& config);
  [[nodiscard]] utils::ErrorCode SetHealth(const std::string& port_name,
                                           utils::DeviceHealth health);

  [[nodiscard]] utils::ErrorCode OpenPort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode ClosePort(const std::string& port_name);
  [[nodiscard]] utils::ErrorCode Subscribe(IDeviceSubscriber* subscriber);
  void Unsubscribe(IDeviceSubscriber* subscriber);
  [[nodiscard]] static utils::ErrorCode SendFrame(void* handle,
                                                  const std::string& frame);
  [[nodiscard]] static utils::ErrorCode ReceiveFrame(void* handle,
                                                     std::string* frame);
  [[nodiscard]] utils::ErrorCode AcquireLink(utils::DeviceRole role,
                                             ISerialLink** link);

 private:
  struct PortEntry {
    void* handle = nullptr;
    std::uint32_t applied_baud = 0;
    std::unique_ptr<ISerialLink> link;
  };

  static void ReleasePort(PortEntry* entry);
  void UpdateDevice(const utils::DeviceState& found);
  void NotifySubscribers(utils::DeviceEvent event,
                         const utils::DeviceState& device);

  std::map<std::string, utils::DeviceState> devices_;
  std::map<std::string, PortEntry> open_ports_;
  std::vector<IDeviceSubscriber*> subscribers_;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
