#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"

namespace stfuzz {
namespace controller {

enum class LinkState { kDisconnected, kConnected, kNotUsed };

struct PortInfo {
  std::string name;
  std::string description;
  bool supported = false;
};

struct DeviceInfo {
  core::device_manager::DeviceRole role =
      core::device_manager::DeviceRole::kNone;
  std::string port;
  int baud_rate = 0;
  std::string device_type;
  LinkState link = LinkState::kDisconnected;
};

class MainController {
 public:
  MainController(core::device_manager::DeviceManager& devices,
                 core::campaign::CampaignManager& campaign,
                 const core::adaptor::IAdaptorConfig& config);

  void SetPacketsText(const std::string& text);
  void RefreshPorts();
  void Connect(core::device_manager::DeviceRole role, const std::string& port,
               int baud_rate, const std::string& type);
  void Remove(core::device_manager::DeviceRole role);
  void StartCampaign();
  void PauseCampaign();
  void ResumeCampaign();
  void StopCampaign();
  void ExitRun();
  void SendAllDevices();  // TODO: call after the devices window is created
  void Poll();            // TODO:call periodically (e.g. from a QTimer)

  // TODO: controller -> GUI (English text, the GUI translates).
  std::function<void(const std::string&)> on_log;
  std::function<void(const std::vector<PortInfo>&)> on_ports;
  std::function<void(const DeviceInfo&)> on_device;
  std::function<void(const std::string&, const std::string&)> on_run_status;
  std::function<void(bool, bool, bool, bool)>
      on_controls;  // start, pause, resume, stop

 private:
  bool Active() const;
  void UpdateControls();

  std::string packets_text_;
  std::string vendor_id_;
  std::map<core::device_manager::DeviceRole, DeviceInfo> infos_;

  core::device_manager::DeviceManager& devices_;
  core::campaign::CampaignManager& campaign_;
};

}  // namespace controller
}  // namespace stfuzz
