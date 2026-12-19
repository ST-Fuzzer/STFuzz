/**
 * @file MainController.hpp
 * @brief Glue between the GUI, the device manager and the campaign manager.
 */

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"

namespace stfuzz {
namespace controller {

/** @brief Link status of a device slot. */
enum class LinkState {
  kDisconnected,  ///< No port is connected to the role.
  kConnected,     ///< A port is open for the role.
  kNotUsed,       ///< The role is optional and not in use.
};

/** @brief A serial port found by a scan, as shown to the GUI. */
struct PortInfo {
  std::string name;         ///< Port name, e.g. `COM3` or `/dev/ttyACM0`.
  std::string description;  ///< Device name reported by the system.
  bool supported = false;   ///< True if the vendor ID matches.
};

/** @brief State of one device role, as shown to the GUI. */
struct DeviceInfo {
  core::device_manager::DeviceRole role =
      core::device_manager::DeviceRole::kNone;  ///< Role of this slot.
  std::string port;                             ///< Connected port, if any.
  int baud_rate = 0;                            ///< Baud rate in use.
  std::string device_type;  ///< Device type chosen by the user.
  LinkState link = LinkState::kDisconnected;  ///< Connection status.
};

/** @brief One finished test, as shown to the GUI. */
struct TestInfo {
  std::uint64_t number = 0;  ///< Position of the frame in the campaign, from 1.
  std::string frame;         ///< The frame that was sent.
  std::string status;  ///< "Response", "Timeout", "Error" or "Send failed".
  core::feedback_manager::FeedbackMap feedback;  ///< Feedback by config key.
};

/** @brief Campaign counters, as shown to the GUI. */
struct ResultsInfo {
  std::uint64_t total = 0;      ///< Number of frames in the campaign.
  std::uint64_t done = 0;       ///< Frames processed so far.
  std::uint64_t responses = 0;  ///< Tests with a complete feedback.
  std::uint64_t errors = 0;     ///< Send failures and feedback errors.
  std::uint64_t timeouts = 0;   ///< Tests without a complete feedback.
};

/**
 * @brief Drives device connections and fuzzing campaigns on behalf of the
 *        GUI.
 *
 * The GUI calls the public methods and receives updates through the `on_*`
 * callbacks. Messages passed to the callbacks are English text and the GUI
 * is responsible for translating them. Callbacks are optional and are
 * skipped when empty.
 *
 * Not thread-safe: all calls and callbacks run on the caller's thread.
 *
 * @note The device manager and the campaign manager must outlive the
 *       controller.
 */
class MainController {
 public:
  /**
   * @brief Creates a controller and the device slots (injector, DUT,
   *        sniffer).
   *
   * @param[in,out] devices  Device manager. Not owned.
   * @param[in,out] campaign Campaign manager. Not owned.
   * @param[in]     config   Configuration, read for `vendor_id` used when
   *                         scanning ports.
   */
  MainController(core::device_manager::DeviceManager& devices,
                 core::campaign::CampaignManager& campaign,
                 const core::adaptor::IAdaptorConfig& config);

  /**
   * @brief Sets the packets to send, one frame per line, and updates the
   *        controls.
   *
   * @param[in] text Packets text. Blank lines are ignored.
   */
  void SetPacketsText(const std::string& text);

  /**
   * @brief Rescans serial ports and reports them through `on_ports`.
   *
   * Devices whose port disappeared are removed.
   */
  void RefreshPorts();

  /**
   * @brief Assigns @p role to @p port and opens it.
   *
   * On failure the role is released and the error is logged through
   * `on_log`. On success the slot is updated and reported through
   * `on_device`.
   *
   * @param[in] role      Role to assign.
   * @param[in] port      Port name.
   * @param[in] baud_rate Baud rate to open the port with.
   * @param[in] type      Device type, stored for display.
   */
  void Connect(core::device_manager::DeviceRole role, const std::string& port,
               int baud_rate, const std::string& type);

  /**
   * @brief Stops the campaign, closes the port of @p role and resets its
   *        slot.
   *
   * @param[in] role Role to remove.
   */
  void Remove(core::device_manager::DeviceRole role);

  /**
   * @brief Starts a campaign from the packets text.
   *
   * Does nothing if a campaign is already active. If the injector is not
   * connected or there are no packets, reports "Not started" through
   * `on_run_status`.
   */
  void StartCampaign();

  /** @brief Pauses the running campaign. */
  void PauseCampaign();

  /** @brief Resumes the paused campaign. */
  void ResumeCampaign();

  /** @brief Stops the active campaign. */
  void StopCampaign();

  /** @brief Stops the campaign, removes all devices and clears the packets. */
  void ExitRun();

  /**
   * @brief Rescans ports and reports every device slot through `on_device`.
   *
   * @todo Call after the devices window is created.
   */
  void SendAllDevices();

  /**
   * @brief Reports finished tests through `on_test`, the counters through
   *        `on_results` and the status through `on_run_status`, then
   *        updates the controls.
   *
   * @todo Call periodically (e.g. from a QTimer).
   */
  void Poll();

  /** @brief Receives log messages. */
  std::function<void(const std::string&)> on_log;

  /** @brief Receives the list of ports found by RefreshPorts(). */
  std::function<void(const std::vector<PortInfo>&)> on_ports;

  /** @brief Receives a device slot whenever it changes. */
  std::function<void(const DeviceInfo&)> on_device;

  /** @brief Receives the campaign status and a progress message. */
  std::function<void(const std::string&, const std::string&)> on_run_status;

  /**
   * @brief Receives the enabled state of the campaign controls.
   *
   * Arguments in order: start, pause, resume, stop.
   */
  std::function<void(bool, bool, bool, bool)> on_controls;

  /** @brief Receives each finished test once, with its feedback. */
  std::function<void(const TestInfo&)> on_test;

  /** @brief Receives the campaign counters on every Poll(). */
  std::function<void(const ResultsInfo&)> on_results;

 private:
  /** @brief True while the campaign is running or paused. */
  [[nodiscard]] bool Active() const;

  /** @brief Reports the enabled state of the controls through `on_controls`. */
  void UpdateControls();

  /** @brief Packets as entered by the user, one frame per line. */
  std::string packets_text_;

  /** @brief Vendor ID used to mark ports as supported. */
  std::string vendor_id_;

  /** @brief State of each device slot. */
  std::map<core::device_manager::DeviceRole, DeviceInfo> infos_;

  /** @brief Device manager. Not owned. */
  core::device_manager::DeviceManager& devices_;

  /** @brief Campaign manager. Not owned. */
  core::campaign::CampaignManager& campaign_;
};

}  // namespace controller
}  // namespace stfuzz
