#include "core/main_controller/MainController.hpp"

#include <string>
#include <utility>
#include <vector>

#include "gui/GuiStyle.hpp"

namespace stfuzz {
namespace controller {

namespace {

namespace dev = gui::devices_window;
namespace dm = core::device_manager;
namespace cmp = core::campaign;
using gui::style::Text;
using utils::ErrorCode;

constexpr const char* kVendorId =
    "0x0483";  // TODO: your device's USB vendor id
constexpr int kPollMs = 200;
constexpr int kSnifferIndex = 2;

dm::DeviceRole ToManagerRole(dev::DeviceRole role) {
  switch (role) {
    case dev::DeviceRole::kInjector:
      return dm::DeviceRole::kInjector;
    case dev::DeviceRole::kDut:
      return dm::DeviceRole::kDut;
    case dev::DeviceRole::kSniffer:
      return dm::DeviceRole::kSniffer;
  }
  return dm::DeviceRole::kNone;
}

QString StateText(cmp::CampaignState state) {
  switch (state) {
    case cmp::CampaignState::kRunning:
      return Text("Running");
    case cmp::CampaignState::kPaused:
      return Text("Paused");
    case cmp::CampaignState::kStopped:
      return Text("Stopped");
    case cmp::CampaignState::kFinished:
      return Text("Finished");
    case cmp::CampaignState::kFailed:
      return Text("Failed");
    case cmp::CampaignState::kIdle:
      break;
  }
  return Text("Not started");
}

}  // namespace

MainController::MainController(gui::main_window::MainWindow* main_window,
                               QObject* parent)
    : QObject(parent), main_window_(main_window) {
  for (std::size_t i = 0; i < infos_.size(); ++i) {
    infos_[i].role = static_cast<dev::DeviceRole>(i);
  }
  infos_[kSnifferIndex].link = dev::LinkState::kNotUsed;

  using gui::main_window::MainWindow;
  connect(main_window_, &MainWindow::StartRequested, this,
          &MainController::StartCampaign);
  connect(main_window_, &MainWindow::PauseRequested, this,
          &MainController::PauseCampaign);
  connect(main_window_, &MainWindow::ResumeRequested, this,
          &MainController::ResumeCampaign);
  connect(main_window_, &MainWindow::StopRequested, this,
          &MainController::StopCampaign);
  connect(main_window_, &MainWindow::ExitRunRequested, this,
          &MainController::ExitRun);
  connect(&timer_, &QTimer::timeout, this, &MainController::Poll);
}

void MainController::BindDevicesWindow(dev::DevicesWindow* window) {
  window_ = window;
  connect(window, &dev::DevicesWindow::RefreshPortsRequested, this,
          &MainController::RefreshPorts);
  connect(window, &dev::DevicesWindow::ConnectRequested, this,
          &MainController::Connect);
  connect(window, &dev::DevicesWindow::RemoveRequested, this,
          &MainController::Remove);
  RefreshPorts();
  for (const dev::DeviceInfo& info : infos_) {
    window->SetDevice(info);
  }
}

void MainController::SetPacketsText(const QString& text) {
  packets_text_ = text;
  UpdateControls();
}

void MainController::RefreshPorts() {
  if (Active()) {
    Log(Text("Stop the campaign first."));
    return;
  }
  ResetCampaign();  // ScanPorts may close ports
  const dm::DeviceManager::ConfigMap config{{"vendor_id", kVendorId}};
  if (!utils::IsOk(devices_.ScanPorts(config))) {
    Log(Text("Port scan failed."));
    return;
  }
  QList<dev::PortInfo> ports;
  for (const dm::DeviceState& device : devices_.ShowDevices()) {
    dev::PortInfo port;
    port.name = QString::fromStdString(device.port_name);
    port.description = QString::fromStdString(device.device_name);
    ports.append(port);
  }
  if (window_ != nullptr) {
    window_->SetPorts(ports);
  }
}

void MainController::Connect(dev::DeviceRole role, const QString& port,
                             int baud_rate, const QString& type) {
  if (Active()) {
    Log(Text("Stop the campaign first."));
    return;
  }
  const std::string name = port.toStdString();
  ErrorCode code = devices_.SetRole(name, ToManagerRole(role));
  if (utils::IsOk(code)) {
    code =
        devices_.SetBaudRate(name, {{"baud_rate", std::to_string(baud_rate)}});
  }
  if (utils::IsOk(code)) {
    code = devices_.OpenPort(name);
  }
  if (!utils::IsOk(code)) {
    Log(Text("Connect failed (error %1).").arg(static_cast<int>(code)));
    return;
  }
  dev::DeviceInfo& info = infos_[static_cast<std::size_t>(role)];
  info.port = port;
  info.baud_rate = baud_rate;
  info.device_type = type;
  info.link = dev::LinkState::kConnected;
  Log(Text("Connected on ") + port);
  if (window_ != nullptr) {
    window_->SetDevice(info);
  }
}

void MainController::Remove(dev::DeviceRole role) {
  if (Active()) {
    Log(Text("Stop the campaign first."));
    return;
  }
  dev::DeviceInfo& info = infos_[static_cast<std::size_t>(role)];
  ReleaseDevice(info);
  if (window_ != nullptr) {
    window_->SetDevice(info);
  }
}

void MainController::ReleaseDevice(dev::DeviceInfo& info) {
  ResetCampaign();  // must happen before the port (and its link) is closed
  if (!info.port.isEmpty()) {
    const std::string port = info.port.toStdString();
    static_cast<void>(devices_.ClosePort(port));
    static_cast<void>(devices_.SetRole(port, dm::DeviceRole::kNone));
  }
  const dev::DeviceRole role = info.role;
  info = dev::DeviceInfo{};
  info.role = role;
  if (role == dev::DeviceRole::kSniffer) {
    info.link = dev::LinkState::kNotUsed;
  }
}

void MainController::StartCampaign() {
  if (Active()) return;

  std::vector<std::string> frames;  // one frame per non-empty line
  for (const QString& line :
       packets_text_.split(QChar(u'\n'), Qt::SkipEmptyParts)) {
    const QString frame = line.trimmed();
    if (!frame.isEmpty()) frames.push_back(frame.toStdString());
  }

  dm::ISerialLink* link = nullptr;
  const ErrorCode code = devices_.AcquireLink(dm::DeviceRole::kInjector, &link);
  if (!utils::IsOk(code) || frames.empty()) {
    main_window_->SetRunStatus(
        Text("Not started"),
        Text("Connect the Injector and configure the packets."));
    return;
  }

  ResetCampaign();
  const core::adaptor::InjectorConfig config(
      core::adaptor::Device::kStm32wb55, core::adaptor::Protocol::kIeee802154);
  injector_ = std::make_unique<core::adaptor::injector::InjectorController>(
      config, *link);
  campaign_ = std::make_unique<cmp::CampaignManager>(*injector_);
  if (!utils::IsOk(campaign_->Start(std::move(frames)))) return;
  timer_.start(kPollMs);
  Poll();
}

void MainController::PauseCampaign() {
  if (campaign_) static_cast<void>(campaign_->Pause());
  Poll();
}

void MainController::ResumeCampaign() {
  if (campaign_) static_cast<void>(campaign_->Resume());
  Poll();
}

void MainController::StopCampaign() {
  if (campaign_) static_cast<void>(campaign_->Stop());
  Poll();
}

void MainController::ExitRun() {
  ResetCampaign();
  for (dev::DeviceInfo& info : infos_) ReleaseDevice(info);
  packets_text_.clear();
  UpdateControls();
}

void MainController::ResetCampaign() {
  timer_.stop();
  campaign_.reset();  // stops and joins the worker
  injector_.reset();
}

bool MainController::Active() const {
  if (!campaign_) return false;
  const cmp::CampaignState state = campaign_->State();
  return state == cmp::CampaignState::kRunning ||
         state == cmp::CampaignState::kPaused;
}

void MainController::Poll() {
  if (campaign_) {
    const cmp::CampaignStats stats = campaign_->Stats();
    main_window_->SetRunStatus(StateText(campaign_->State()),
                               Text("Sent %1 / %2, failed %3")
                                   .arg(stats.sent)
                                   .arg(stats.total)
                                   .arg(stats.failed));
  }
  if (!Active()) timer_.stop();
  UpdateControls();
}

void MainController::UpdateControls() {
  const cmp::CampaignState state =
      campaign_ ? campaign_->State() : cmp::CampaignState::kIdle;
  main_window_->SetCampaignControls(!Active() && !packets_text_.isEmpty(),
                                    state == cmp::CampaignState::kRunning,
                                    state == cmp::CampaignState::kPaused,
                                    Active());
}

void MainController::Log(const QString& message) {
  if (window_ != nullptr) window_->AppendLog(message);
}

}  // namespace controller
}  // namespace stfuzz
