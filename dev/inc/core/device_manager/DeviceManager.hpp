/**
 * @file DeviceManager.hpp
 * @brief Discovers serial devices, assigns roles and owns their ports.
 */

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

/**
 * @brief Tracks serial devices, assigns them a DeviceRole and opens their
 *        ports.
 *
 * Ports are discovered with ScanPorts() and identified by port name. Each
 * role is held by at most one device. Opening a port for a role that has a
 * serial link configures the port and attaches the link to it. Changes to
 * a device are reported to the subscribers.
 *
 * Works on Windows and Linux. Not thread-safe. Not copyable. Closes all
 * open ports on destruction.
 */
class DeviceManager {
 public:
  /** @brief String key/value configuration. */
  using ConfigMap = std::unordered_map<std::string, std::string>;

  /** @brief Creates the manager with a link for each supported role. */
  DeviceManager();

  /** @brief Closes all open ports. */
  ~DeviceManager();

  DeviceManager(const DeviceManager&) = delete;
  DeviceManager& operator=(const DeviceManager&) = delete;

  /**
   * @brief Scans the system for serial ports and updates the device list.
   *
   * New devices are added and changed ones updated. Devices that are no
   * longer present have their port closed and are marked disconnected.
   * Subscribers are notified of each change.
   *
   * @param[in] config Must contain `vendor_id`, a hexadecimal USB vendor ID
   *                   (with or without `0x`). Devices with this ID are
   *                   marked as supported.
   * @retval ErrorCode::kOk              Scan completed.
   * @retval ErrorCode::kInvalidArgument `vendor_id` is missing or invalid.
   * @retval ErrorCode::kPortScanFailed  The system could not list ports.
   */
  [[nodiscard]] utils::ErrorCode ScanPorts(const ConfigMap& config);

  /** @brief Returns a copy of all known devices. */
  [[nodiscard]] std::vector<DeviceState> ShowDevices() const;

  /**
   * @brief Gets the device holding @p role.
   *
   * @param[in]  role   Role to look up.
   * @param[out] device Receives a copy of the device.
   * @retval ErrorCode::kOk              Device found.
   * @retval ErrorCode::kInvalidArgument @p device is null.
   * @retval ErrorCode::kRoleNotAssigned No device holds @p role.
   */
  [[nodiscard]] utils::ErrorCode GetDevice(DeviceRole role,
                                           DeviceState* device) const;

  /**
   * @brief Returns kConnected if any known device is connected, otherwise
   *        kDisconnected.
   */
  [[nodiscard]] ConnectionState GetConnectionState() const;

  /**
   * @brief Assigns @p role to a device.
   *
   * If another device holds @p role, it loses it. Use DeviceRole::kNone to
   * release the role.
   *
   * @param[in] port_name Port of the device.
   * @param[in] role      Role to assign.
   * @retval ErrorCode::kOk                 Role assigned.
   * @retval ErrorCode::kPortNotFound       Port is unknown.
   * @retval ErrorCode::kDeviceNotSupported Device is not supported and
   *                                        @p role is not kNone.
   */
  [[nodiscard]] utils::ErrorCode SetRole(const std::string& port_name,
                                         DeviceRole role);

  /**
   * @brief Sets the baud rate used when the port is opened.
   *
   * Has no effect on a port that is already open.
   *
   * @param[in] port_name Port of the device.
   * @param[in] config    Must contain `baud_rate`, a positive decimal
   *                      number.
   * @retval ErrorCode::kOk              Baud rate stored.
   * @retval ErrorCode::kPortNotFound    Port is unknown.
   * @retval ErrorCode::kInvalidBaudRate `baud_rate` is invalid.
   * @return Any other error is returned by the configuration lookup.
   */
  [[nodiscard]] utils::ErrorCode SetBaudRate(const std::string& port_name,
                                             const ConfigMap& config);

  /**
   * @brief Sets the health of a device.
   *
   * @param[in] port_name Port of the device.
   * @param[in] health    New health.
   * @retval ErrorCode::kOk           Health set.
   * @retval ErrorCode::kPortNotFound Port is unknown.
   */
  [[nodiscard]] utils::ErrorCode SetHealth(const std::string& port_name,
                                           DeviceHealth health);

  /**
   * @brief Opens a port with exclusive access.
   *
   * If the device's role has a serial link, the port is configured with the
   * device's baud rate (8N1, no flow control) and the link is attached.
   * Opening a port that is already open succeeds.
   *
   * @param[in] port_name Port to open.
   * @retval ErrorCode::kOk             Port is open.
   * @retval ErrorCode::kPortNotFound   Port is unknown.
   * @retval ErrorCode::kPortOpenFailed The system could not open the port.
   * @retval ErrorCode::kPortConfigFailed
   *                                    The port could not be configured.
   * @retval ErrorCode::kInvalidBaudRate
   *                                    The baud rate is not supported.
   */
  [[nodiscard]] utils::ErrorCode OpenPort(const std::string& port_name);

  /**
   * @brief Detaches the links from a port and closes it.
   *
   * @param[in] port_name Port to close.
   * @retval ErrorCode::kOk          Port closed.
   * @retval ErrorCode::kPortNotOpen Port is not open.
   */
  [[nodiscard]] utils::ErrorCode ClosePort(const std::string& port_name);

  /**
   * @brief Writes a whole frame to an open port, blocking until done.
   *
   * @param[in] handle Port handle.
   * @param[in] frame  Bytes to write. Must be non-empty.
   * @retval ErrorCode::kOk              Frame written.
   * @retval ErrorCode::kInvalidArgument @p handle is null or @p frame is
   *                                     empty.
   * @retval ErrorCode::kWriteFailed     The write failed.
   */
  [[nodiscard]] static utils::ErrorCode SendFrame(void* handle,
                                                  const std::string& frame);

  /**
   * @brief Reads the bytes available on an open port.
   *
   * Waits up to the port's read timeout (about one second) for data.
   *
   * @param[in]  handle Port handle.
   * @param[out] frame  Receives the bytes read. Cleared first.
   * @retval ErrorCode::kOk              Data received.
   * @retval ErrorCode::kInvalidArgument @p handle or @p frame is null.
   * @retval ErrorCode::kReadFailed      The read failed.
   * @retval ErrorCode::kTimeout         No data arrived.
   */
  [[nodiscard]] static utils::ErrorCode ReceiveFrame(void* handle,
                                                     std::string* frame);

  /**
   * @brief Registers @p subscriber for device events.
   *
   * Registering the same subscriber twice has no effect.
   *
   * @param[in] subscriber Subscriber. Not owned, must outlive its
   *                       registration.
   * @retval ErrorCode::kOk              Registered.
   * @retval ErrorCode::kInvalidArgument @p subscriber is null.
   */
  [[nodiscard]] utils::ErrorCode Subscribe(IDeviceSubscriber* subscriber);

  /**
   * @brief Removes @p subscriber. Unknown subscribers are ignored.
   *
   * @param[in] subscriber Subscriber to remove.
   */
  void Unsubscribe(IDeviceSubscriber* subscriber);

  /**
   * @brief Gets the serial link for @p role.
   *
   * @param[in]  role Role to look up.
   * @param[out] link Receives the link. Owned by the manager.
   * @retval ErrorCode::kOk                         Link found.
   * @retval ErrorCode::kInvalidArgument            @p role is kNone.
   * @retval ErrorCode::kNotSupportedFunctionality  The role has no link.
   */
  [[nodiscard]] utils::ErrorCode GetLink(DeviceRole role, ISerialLink*& link);

 private:
  /** @brief An open port. */
  struct PortEntry {
    void* handle = nullptr;          ///< Native port handle.
    std::uint32_t applied_baud = 0;  ///< Baud rate the port was opened with.
  };

  /** @brief Closes the native handle of @p entry and resets it. */
  static void ReleasePort(PortEntry* entry);

  /** @brief Adds @p found or updates the stored device, then notifies. */
  void UpdateDevice(const DeviceState& found);

  /** @brief Calls Update() on every subscriber. Safe if one unsubscribes. */
  void NotifySubscribers(DeviceEvent event, const DeviceState& device);

  /** @brief Known devices, by port name. */
  std::map<std::string, DeviceState> devices_;

  /** @brief Open ports, by port name. */
  std::map<std::string, PortEntry> open_ports_;

  /** @brief Registered subscribers. Not owned. */
  std::vector<IDeviceSubscriber*> subscribers_;

  /** @brief Serial link of each role that has one. */
  std::map<DeviceRole, std::unique_ptr<ISerialLink>> links_;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
