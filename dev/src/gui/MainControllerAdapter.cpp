#include "gui/MainControllerAdapter.hpp"

#include <string>
#include <vector>

namespace stfuzz {
namespace gui {
namespace controller_adapter {

namespace {

namespace dw = devices_window;
using CoreRole = core::device_manager::DeviceRole;

CoreRole ToCore(dw::DeviceRole role) {
  switch (role) {
    case dw::DeviceRole::kInjector:
      return CoreRole::kInjector;
    case dw::DeviceRole::kDut:
      return CoreRole::kDut;
    case dw::DeviceRole::kSniffer:
      return CoreRole::kSniffer;
  }
  return CoreRole::kNone;
}

bool FromCore(CoreRole role, dw::DeviceRole& out) {
  switch (role) {
    case CoreRole::kInjector:
      out = dw::DeviceRole::kInjector;
      return true;
    case CoreRole::kDut:
      out = dw::DeviceRole::kDut;
      return true;
    case CoreRole::kSniffer:
      out = dw::DeviceRole::kSniffer;
      return true;
    default:
      return false;
  }
}

dw::LinkState ToGui(controller::LinkState link) {
  switch (link) {
    case controller::LinkState::kConnected:
      return dw::LinkState::kConnected;
    case controller::LinkState::kNotUsed:
      return dw::LinkState::kNotUsed;
    case controller::LinkState::kDisconnected:
      break;
  }
  return dw::LinkState::kNotConnected;
}

}  // namespace

MainControllerAdapter::MainControllerAdapter(controller::MainController& c,
                                             QObject* parent)
    : QObject(parent), controller_(c) {
  controller_.on_log = [this](const std::string& text) {
    emit LogMessage(QString::fromStdString(text));
  };

  controller_.on_ports = [this](const std::vector<controller::PortInfo>& in) {
    QList<dw::PortInfo> ports;
    for (const auto& p : in) {
      dw::PortInfo port;
      port.name = QString::fromStdString(p.name);
      port.description = QString::fromStdString(p.description);
      port.supported = p.supported;
      ports.append(port);
    }
    emit PortsChanged(ports);
  };

  controller_.on_device = [this](const controller::DeviceInfo& in) {
    dw::DeviceInfo device;
    if (!FromCore(in.role, device.role)) {
      return;
    }
    device.port = QString::fromStdString(in.port);
    device.baud_rate = in.baud_rate;
    device.device_type = QString::fromStdString(in.device_type);
    device.link = ToGui(in.link);
    device.health = dw::HealthState::kUnknown;  // controller has no health yet
    emit DeviceChanged(device);
  };

  controller_.on_run_status = [this](const std::string& state,
                                     const std::string& message) {
    emit RunStatusChanged(QString::fromStdString(state),
                          QString::fromStdString(message));
  };

  controller_.on_controls = [this](bool start, bool pause, bool resume,
                                   bool stop) {
    emit ControlsChanged(start, pause, resume, stop);
  };

  QObject::connect(&poll_timer_, &QTimer::timeout, this,
                   [this] { controller_.Poll(); });
  poll_timer_.start(50);  // ms, tune as needed
}

MainControllerAdapter::~MainControllerAdapter() {
  poll_timer_.stop();
  controller_.on_log = nullptr;
  controller_.on_ports = nullptr;
  controller_.on_device = nullptr;
  controller_.on_run_status = nullptr;
  controller_.on_controls = nullptr;
}

void MainControllerAdapter::RefreshPorts() { controller_.RefreshPorts(); }

void MainControllerAdapter::Connect(devices_window::DeviceRole role,
                                    const QString& port, int baud_rate,
                                    const QString& device_type) {
  controller_.Connect(ToCore(role), port.toStdString(), baud_rate,
                      device_type.toStdString());
}

void MainControllerAdapter::Remove(devices_window::DeviceRole role) {
  controller_.Remove(ToCore(role));
}

void MainControllerAdapter::StartCampaign() { controller_.StartCampaign(); }
void MainControllerAdapter::PauseCampaign() { controller_.PauseCampaign(); }
void MainControllerAdapter::ResumeCampaign() { controller_.ResumeCampaign(); }
void MainControllerAdapter::StopCampaign() { controller_.StopCampaign(); }

void MainControllerAdapter::SetPacketsText(const QString& text) {
  controller_.SetPacketsText(text.toStdString());
}

void MainControllerAdapter::ExitRun() { controller_.ExitRun(); }
void MainControllerAdapter::SendAllDevices() { controller_.SendAllDevices(); }

}  // namespace controller_adapter
}  // namespace gui
}  // namespace stfuzz
