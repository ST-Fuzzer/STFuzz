#include "core/main_controller/MainController.hpp"

#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace stfuzz {
namespace controller {

namespace {

namespace dm = core::device_manager;
namespace cmp = core::campaign;
using dm::DeviceRole;
using utils::ErrorCode;

/** @brief Returns the status text shown to the GUI for @p state. */
std::string StateText(cmp::CampaignState state) {
  switch (state) {
    case cmp::CampaignState::kRunning:
      return "Running";
    case cmp::CampaignState::kPaused:
      return "Paused";
    case cmp::CampaignState::kStopped:
      return "Stopped";
    case cmp::CampaignState::kFinished:
      return "Finished";
    case cmp::CampaignState::kFailed:
      return "Failed";
    case cmp::CampaignState::kIdle:
      break;
  }
  return "Not started";
}

/** @brief Returns the status text shown to the GUI for @p status. */
std::string StatusText(cmp::TestStatus status) {
  switch (status) {
    case cmp::TestStatus::kResponse:
      return "Response";
    case cmp::TestStatus::kTimeout:
      return "Timeout";
    case cmp::TestStatus::kError:
      return "Error";
    case cmp::TestStatus::kSendFailed:
      break;
  }
  return "Send failed";
}

/** @brief Returns @p s without leading and trailing whitespace. */
std::string Trim(const std::string& s) {
  const size_t first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return "";
  }
  const size_t last = s.find_last_not_of(" \t\r\n");
  return s.substr(first, last - first + 1);
}

/** @brief Returns true if @p text has at least one non-blank line. */
bool HasPackets(const std::string& text) {
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (!Trim(line).empty()) {
      return true;
    }
  }
  return false;
}

}  // namespace

MainController::MainController(dm::DeviceManager& devices,
                               cmp::CampaignManager& campaign,
                               const core::adaptor::IAdaptorConfig& config)
    : devices_(devices), campaign_(campaign) {
  static_cast<void>(config.GetValue(vendor_id_, "vendor_id"));

  for (const DeviceRole role :
       {DeviceRole::kInjector, DeviceRole::kDut, DeviceRole::kSniffer}) {
    infos_[role].role = role;
  }
  // The sniffer is optional.
  infos_[DeviceRole::kSniffer].link = LinkState::kNotUsed;
}

void MainController::SendAllDevices() {
  RefreshPorts();
  if (!on_device) {
    return;
  }
  for (const auto& entry : infos_) {
    on_device(entry.second);
  }
}

void MainController::SetPacketsText(const std::string& text) {
  packets_text_ = text;
  UpdateControls();
}

void MainController::RefreshPorts() {
  const dm::DeviceManager::ConfigMap config{{"vendor_id", vendor_id_}};
  if (!utils::IsOk(devices_.ScanPorts(config))) {
    if (on_log) {
      on_log("Port scan failed.");
    }
    return;
  }
  std::vector<PortInfo> ports;
  std::set<std::string> present;
  for (const dm::DeviceState& device : devices_.ShowDevices()) {
    if (device.connection_state != dm::ConnectionState::kConnected) {
      continue;
    }
    PortInfo port;
    port.name = device.port_name;
    port.description = device.device_name;
    port.supported = device.supported;
    present.insert(port.name);
    ports.push_back(port);
  }

  // Drop slots whose port was unplugged.
  for (const auto& entry : infos_) {
    if (!entry.second.port.empty() && present.count(entry.second.port) == 0) {
      Remove(entry.first);
    }
  }

  if (on_ports) {
    on_ports(ports);
  }
}

void MainController::Connect(DeviceRole role, const std::string& port,
                             int baud_rate, const std::string& type) {
  ErrorCode code = devices_.SetRole(port, role);
  const bool role_assigned = utils::IsOk(code);

  if (utils::IsOk(code)) {
    code =
        devices_.SetBaudRate(port, {{"baud_rate", std::to_string(baud_rate)}});
  }
  if (utils::IsOk(code)) {
    code = devices_.OpenPort(port);
  }
  if (!utils::IsOk(code)) {
    // Roll back the role so a failed connect leaves no half-assigned port.
    if (role_assigned) {
      static_cast<void>(devices_.SetRole(port, DeviceRole::kNone));
    }
    if (on_log) {
      on_log("Connect failed (error " + std::to_string(static_cast<int>(code)) +
             ").");
    }
    return;
  }
  DeviceInfo& info = infos_[role];
  info.port = port;
  info.baud_rate = baud_rate;
  info.device_type = type;
  info.link = LinkState::kConnected;
  if (on_log) {
    on_log("Connected on " + port);
  }
  if (on_device) {
    on_device(info);
  }
}

void MainController::Remove(DeviceRole role) {
  StopCampaign();
  DeviceInfo& info = infos_[role];
  if (!info.port.empty()) {
    static_cast<void>(devices_.ClosePort(info.port));
    static_cast<void>(devices_.SetRole(info.port, DeviceRole::kNone));
  }
  info = DeviceInfo{};
  info.role = role;
  if (role == DeviceRole::kSniffer) {
    info.link = LinkState::kNotUsed;
  }
  if (on_device) {
    on_device(info);
  }
}

void MainController::StartCampaign() {
  if (Active()) {
    return;
  }

  // One frame per non-blank line.
  std::vector<std::string> frames;
  std::istringstream lines(packets_text_);
  std::string line;
  while (std::getline(lines, line)) {
    const std::string frame = Trim(line);
    if (!frame.empty()) {
      frames.push_back(frame);
    }
  }

  if (infos_[DeviceRole::kInjector].link != LinkState::kConnected ||
      frames.empty()) {
    if (on_run_status) {
      on_run_status("Not started",
                    "Connect the Injector and configure the packets.");
    }
    return;
  }

  if (!utils::IsOk(campaign_.Start(std::move(frames)))) {
    return;
  }
  Poll();
}

void MainController::PauseCampaign() {
  static_cast<void>(campaign_.Pause());
  Poll();
}

void MainController::ResumeCampaign() {
  static_cast<void>(campaign_.Resume());
  Poll();
}

void MainController::StopCampaign() {
  if (Active()) {
    static_cast<void>(campaign_.Stop());
  }
  Poll();
}

void MainController::ExitRun() {
  for (const auto& entry : infos_) {
    Remove(entry.first);
  }
  packets_text_.clear();
  UpdateControls();
}

bool MainController::Active() const {
  const cmp::CampaignState state = campaign_.State();
  return state == cmp::CampaignState::kRunning ||
         state == cmp::CampaignState::kPaused;
}

void MainController::Poll() {
  // Forward each finished test exactly once. The results are taken even
  // without a callback so they do not pile up.
  for (cmp::TestResult& result : campaign_.TakeResults()) {
    if (!on_test) {
      continue;
    }
    TestInfo test;
    test.number = result.number;
    test.frame = std::move(result.frame);
    test.status = StatusText(result.status);
    test.feedback = std::move(result.feedback);
    on_test(test);
  }

  const cmp::CampaignState state = campaign_.State();
  if (state != cmp::CampaignState::kIdle && on_run_status) {
    const cmp::CampaignStats stats = campaign_.Stats();
    if (on_results) {
      ResultsInfo results;
      results.total = stats.total;
      results.done = stats.sent + stats.failed;
      results.responses = stats.responses;
      results.errors = stats.failed + stats.errors;
      results.timeouts = stats.timeouts;
      on_results(results);
    }
    if (on_run_status) {
      on_run_status(StateText(state), "Sent " + std::to_string(stats.sent) +
                                          " / " + std::to_string(stats.total) +
                                          ", failed " +
                                          std::to_string(stats.failed));
    }
  }
  UpdateControls();
}

void MainController::UpdateControls() {
  if (!on_controls) {
    return;
  }
  const cmp::CampaignState state = campaign_.State();
  const bool injector_connected =
      infos_[DeviceRole::kInjector].link == LinkState::kConnected;

  on_controls(!Active() && injector_connected && HasPackets(packets_text_),
              state == cmp::CampaignState::kRunning,
              state == cmp::CampaignState::kPaused, Active());
}

}  // namespace controller
}  // namespace stfuzz
