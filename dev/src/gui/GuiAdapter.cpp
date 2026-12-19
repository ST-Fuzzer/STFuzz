#include "gui/GuiAdapter.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "gui/MainWindow.hpp"
#include "gui/WindowController.hpp"

namespace stfuzz {
namespace gui {
namespace gui_adapter {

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

QString RoleText(dw::DeviceRole role) {
  switch (role) {
    case dw::DeviceRole::kInjector:
      return QStringLiteral("Injector");
    case dw::DeviceRole::kDut:
      return QStringLiteral("DUT");
    case dw::DeviceRole::kSniffer:
      return QStringLiteral("Sniffer");
  }
  return QStringLiteral("Device");
}

constexpr qint64 kMsPerSecond = 1000;
constexpr qint64 kSecondsPerMinute = 60;
constexpr qint64 kSecondsPerHour = 3600;
constexpr int kTimeFieldWidth = 2;
constexpr int kDecimalBase = 10;

QString FormatElapsed(qint64 ms) {
  const qint64 seconds = ms / kMsPerSecond;
  return QStringLiteral("%1:%2:%3")
      .arg(seconds / kSecondsPerHour, kTimeFieldWidth, kDecimalBase,
           QLatin1Char('0'))
      .arg(seconds / kSecondsPerMinute % kSecondsPerMinute, kTimeFieldWidth,
           kDecimalBase, QLatin1Char('0'))
      .arg(seconds % kSecondsPerMinute, kTimeFieldWidth, kDecimalBase,
           QLatin1Char('0'));
}

QString FormatRate(std::uint64_t packets, qint64 ms) {
  if (ms <= 0 || packets == 0) {
    return {};
  }
  const double per_second = static_cast<double>(packets) *
                            static_cast<double>(kMsPerSecond) /
                            static_cast<double>(ms);
  return QString::number(per_second, 'f', 1) + QStringLiteral(" pkt/s");
}

}  // namespace

GuiAdapter::GuiAdapter(controller::MainController& c, QObject* parent)
    : QObject(parent), controller_(c) {
  controller_.on_log = [this](const std::string& text) {
    const QString message = QString::fromStdString(text);
    if (connecting_ && message.startsWith(QStringLiteral("Connected on "))) {
      return;
    }
    emit LogMessage(message);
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
    device.health = dw::HealthState::kUnknown;
    LogDeviceChange(device);
    emit DeviceChanged(device);
  };

  controller_.on_run_status = [this](const std::string& state,
                                     const std::string& message) {
    const QString run_state = QString::fromStdString(state);
    LogRunState(run_state);
    UpdateTiming(run_state);
    emit RunStatusChanged(QString::fromStdString(state),
                          QString::fromStdString(message));
  };

  controller_.on_controls = [this](bool start, bool pause, bool resume,
                                   bool stop) {
    emit ControlsChanged(start, pause, resume, stop);
  };

  controller_.on_results = [this](const controller::ResultsInfo& in) {
    test_counts_.responses = in.responses;
    test_counts_.errors = in.errors;
    test_counts_.timeouts = in.timeouts;
    emit ProgressChanged(in.done / frames_per_test_,
                         in.total / frames_per_test_);
    emit ResultsChanged(test_counts_);
  };

  controller_.on_test = [this](const controller::TestInfo& in) {
    OnFrameFinished(in.number, in.status, in.frame, in.feedback);
  };

  QObject::connect(&poll_timer_, &QTimer::timeout, this,
                   [this] { controller_.Poll(); });
  poll_timer_.start(50);
}

GuiAdapter::~GuiAdapter() {
  poll_timer_.stop();
  controller_.on_log = nullptr;
  controller_.on_ports = nullptr;
  controller_.on_device = nullptr;
  controller_.on_run_status = nullptr;
  controller_.on_controls = nullptr;
  controller_.on_results = nullptr;
  controller_.on_test = nullptr;
}

namespace {

constexpr int kRankResponse = 0;
constexpr int kRankTimeout = 1;
constexpr int kRankError = 2;
constexpr int kRankSendFailed = 3;
constexpr int kHexBase = 16;
constexpr unsigned int kMaxByte = 0xFF;

bool ParseBytes(const std::string& text, QByteArray& bytes) {
  QString flat = QString::fromStdString(text);
  flat.replace(QChar(u','), QChar(u' '));
  const QStringList tokens =
      flat.simplified().split(QChar(u' '), Qt::SkipEmptyParts);
  bytes.clear();
  for (qsizetype i = 0; i < tokens.size(); ++i) {
    bool ok = false;
    unsigned int value = 0;
    if (tokens.at(i).startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
      value = tokens.at(i).mid(2).toUInt(&ok, kHexBase);
    }
    if (ok && value <= kMaxByte) {
      bytes.append(static_cast<char>(value));
    } else if (i != 0) {
      return false;
    }
  }
  return !bytes.isEmpty();
}

bool ParseDecimalByte(const std::string& text, unsigned int& value) {
  bool ok = false;
  value = QString::fromStdString(text).trimmed().toUInt(&ok);
  return ok && value <= kMaxByte;
}

main_window::TestStep StepFromFrame(
    const std::string& frame,
    const std::unordered_map<std::string, std::string>& feedback) {
  main_window::TestStep step;
  if (!ParseBytes(frame, step.sent.bytes)) {
    step.sent.bytes.clear();
    step.sent.raw = QString::fromStdString(frame);
  }
  const std::map<std::string, std::string> ordered(feedback.begin(),
                                                   feedback.end());
  for (const auto& [key, value] : ordered) {
    unsigned int result = 0;
    if (key == "fb_result" && ParseDecimalByte(value, result)) {
      const QByteArray single(1, static_cast<char>(result));
      if (!step.has_response) {
        step.response.bytes = single;
        step.has_response = true;
      }
      if (step.response.bytes == single) {
        step.response.decimal = QString::number(result);
        continue;
      }
    }
    QByteArray bytes;
    if (!step.has_response && ParseBytes(value, bytes)) {
      step.response.bytes = bytes;
      step.has_response = true;
    } else {
      const QString text = QString::fromStdString(value);
      step.response_lines.append(key == "fb_result"
                                     ? text
                                     : QString::fromStdString(key) +
                                           QStringLiteral(": ") + text);
    }
  }
  return step;
}

int StatusRank(const std::string& status) {
  if (status == "Send failed") {
    return kRankSendFailed;
  }
  if (status == "Error") {
    return kRankError;
  }
  if (status == "Timeout") {
    return kRankTimeout;
  }
  return kRankResponse;
}

}  // namespace

namespace {

main_window::TestStep StepWithStatus(
    const std::string& frame, const std::string& status,
    const std::unordered_map<std::string, std::string>& feedback) {
  main_window::TestStep step = StepFromFrame(frame, feedback);
  step.status = QString::fromStdString(status);
  return step;
}

}  // namespace

void GuiAdapter::OnFrameFinished(
    std::uint64_t number, const std::string& status, const std::string& frame,
    const std::unordered_map<std::string, std::string>& feedback) {
  if (number == 1) {
    steps_in_test_ = 0;
    worst_status_.clear();
    test_counts_.done = 0;
  }
  if (steps_in_test_ == 0 || StatusRank(status) > StatusRank(worst_status_)) {
    worst_status_ = status;
  }
  packets_done_ = number;
  ++steps_in_test_;
  const bool test_done = steps_in_test_ >= frames_per_test_;
  emit TestStepFinished(QString::number(test_counts_.done + 1),
                        StepWithStatus(frame, status, feedback),
                        test_done ? QString::fromStdString(worst_status_)
                                  : QStringLiteral("Running"));
  if (!test_done) {
    return;
  }
  ++test_counts_.done;
  emit ResultsChanged(test_counts_);
  steps_in_test_ = 0;
  worst_status_.clear();
}

void GuiAdapter::RefreshPorts() { controller_.RefreshPorts(); }

void GuiAdapter::Connect(devices_window::DeviceRole role, const QString& port,
                         int baud_rate, const QString& device_type) {
  connecting_ = true;
  controller_.Connect(ToCore(role), port.toStdString(), baud_rate,
                      device_type.toStdString());
  connecting_ = false;
}

void GuiAdapter::Remove(devices_window::DeviceRole role) {
  controller_.Remove(ToCore(role));
}

void GuiAdapter::StartCampaign() { controller_.StartCampaign(); }
void GuiAdapter::PauseCampaign() { controller_.PauseCampaign(); }
void GuiAdapter::ResumeCampaign() { controller_.ResumeCampaign(); }
void GuiAdapter::StopCampaign() { controller_.StopCampaign(); }

void GuiAdapter::SetPacketsText(const QString& text) {
  std::uint64_t count = 0;
  for (const QString& line : text.split(QChar(u'\n'), Qt::SkipEmptyParts)) {
    if (!line.trimmed().isEmpty()) {
      ++count;
    }
  }
  frames_per_test_ = std::max<std::uint64_t>(count, 1);
  controller_.SetPacketsText(text.toStdString());
}

void GuiAdapter::LogDeviceChange(const dw::DeviceInfo& device) {
  const int key = static_cast<int>(device.role);
  const dw::DeviceInfo before = last_devices_.value(key);
  last_devices_[key] = device;
  const bool was_connected = before.link == dw::LinkState::kConnected;
  const bool is_connected = device.link == dw::LinkState::kConnected;
  if (is_connected && !was_connected) {
    emit LogMessage(RoleText(device.role) + QStringLiteral(" connected on ") +
                    device.port);
  } else if (was_connected && !is_connected) {
    emit LogMessage(RoleText(device.role) +
                    QStringLiteral(" disconnected from ") + before.port);
  }
}

void GuiAdapter::LogRunState(const QString& state) {
  const QString before = last_run_state_;
  last_run_state_ = state;
  if (state == before) {
    return;
  }
  const bool was_active =
      before == QStringLiteral("Running") || before == QStringLiteral("Paused");
  const bool ended = state == QStringLiteral("Finished") ||
                     state == QStringLiteral("Stopped") ||
                     state == QStringLiteral("Failed");
  if (state == QStringLiteral("Paused")) {
    emit EventMessage(QStringLiteral("Run paused"));
  } else if (state == QStringLiteral("Running")) {
    emit EventMessage(before == QStringLiteral("Paused")
                          ? QStringLiteral("Run resumed")
                          : QStringLiteral("Run started"));
  } else if (ended && !was_active) {
    emit EventMessage(QStringLiteral("Run started"));
  }
}

void GuiAdapter::UpdateTiming(const QString& state) {
  const bool running = state == QStringLiteral("Running");
  const bool paused = state == QStringLiteral("Paused");
  const bool ended = state == QStringLiteral("Finished") ||
                     state == QStringLiteral("Stopped") ||
                     state == QStringLiteral("Failed");
  if (!running && !paused && !ended) {
    return;
  }
  if (state != timing_state_) {
    const bool was_active = timing_state_ == QStringLiteral("Running") ||
                            timing_state_ == QStringLiteral("Paused");
    if (running && timing_state_ != QStringLiteral("Paused")) {
      accumulated_ms_ = 0;
      packets_done_ = 0;
      last_elapsed_.clear();
      last_rate_.clear();
    } else if (ended && !was_active) {
      accumulated_ms_ = 0;
    }
    if (clock_running_) {
      accumulated_ms_ += run_clock_.elapsed();
      clock_running_ = false;
    }
    if (running) {
      run_clock_.start();
      clock_running_ = true;
    }
    timing_state_ = state;
  }
  const qint64 elapsed_ms =
      accumulated_ms_ + (clock_running_ ? run_clock_.elapsed() : 0);
  const QString elapsed = FormatElapsed(elapsed_ms);
  const QString rate = FormatRate(packets_done_, elapsed_ms);
  if (elapsed == last_elapsed_ && rate == last_rate_) {
    return;
  }
  last_elapsed_ = elapsed;
  last_rate_ = rate;
  emit TimingChanged(elapsed, rate);
}

void GuiAdapter::ExitRun() { controller_.ExitRun(); }
void GuiAdapter::SendAllDevices() { controller_.SendAllDevices(); }

void GuiAdapter::AttachMainWindow(main_window::MainWindow* window) const {
  using MainWin = main_window::MainWindow;
  if (window == nullptr) {
    return;
  }
  QObject::connect(this, &GuiAdapter::TimingChanged, window,
                   &MainWin::SetTiming);
  QObject::connect(window, &MainWin::StartRequested, this,
                   &GuiAdapter::StartCampaign);
  QObject::connect(window, &MainWin::PauseRequested, this,
                   &GuiAdapter::PauseCampaign);
  QObject::connect(window, &MainWin::ResumeRequested, this,
                   &GuiAdapter::ResumeCampaign);
  QObject::connect(window, &MainWin::StopRequested, this,
                   &GuiAdapter::StopCampaign);
  QObject::connect(window, &MainWin::ExitRunRequested, this,
                   &GuiAdapter::ExitRun);
  QObject::connect(this, &GuiAdapter::RunStatusChanged, window,
                   &MainWin::SetRunStatus);
  QObject::connect(this, &GuiAdapter::ControlsChanged, window,
                   &MainWin::SetCampaignControls);
  QObject::connect(this, &GuiAdapter::ProgressChanged, window,
                   &MainWin::SetProgress);
  QObject::connect(this, &GuiAdapter::ResultsChanged, window,
                   &MainWin::SetResults);
  QObject::connect(this, &GuiAdapter::TestStepFinished, window,
                   &MainWin::AppendTestStep);
  QObject::connect(
      this, &GuiAdapter::LogMessage, window, [window](const QString& message) {
        const bool failed =
            message.contains(QStringLiteral("failed"), Qt::CaseInsensitive);
        window->AppendEvent(
            failed ? QStringLiteral("ERROR") : QStringLiteral("INFO"),
            QStringLiteral("Controller"), message);
      });
  QObject::connect(this, &GuiAdapter::EventMessage, window,
                   [window](const QString& message) {
                     window->AppendEvent(QStringLiteral("INFO"),
                                         QStringLiteral("Run"), message);
                   });
}

void GuiAdapter::AttachWindowController(
    window_controller::WindowController* controller) const {
  using Controller = window_controller::WindowController;
  if (controller == nullptr) {
    return;
  }
  QObject::connect(controller, &Controller::DevicesWindowOpened, this,
                   &GuiAdapter::AttachDevicesWindow);
  QObject::connect(controller, &Controller::PacketsTextChanged, this,
                   &GuiAdapter::SetPacketsText);
  QObject::connect(controller, &Controller::StartRunRequested, this,
                   &GuiAdapter::StartCampaign);
}

void GuiAdapter::AttachDevicesWindow(devices_window::DevicesWindow* window) {
  using DevicesWin = devices_window::DevicesWindow;
  if (window == nullptr) {
    return;
  }
  QObject::connect(window, &DevicesWin::RefreshPortsRequested, this,
                   &GuiAdapter::RefreshPorts);
  QObject::connect(window, &DevicesWin::ConnectRequested, this,
                   &GuiAdapter::Connect);
  QObject::connect(window, &DevicesWin::RemoveRequested, this,
                   &GuiAdapter::Remove);
  QObject::connect(this, &GuiAdapter::PortsChanged, window,
                   &DevicesWin::SetPorts);
  QObject::connect(this, &GuiAdapter::DeviceChanged, window,
                   &DevicesWin::SetDevice);
  QObject::connect(this, &GuiAdapter::LogMessage, window,
                   &DevicesWin::AppendLog);
  RefreshPorts();
}

}  // namespace gui_adapter
}  // namespace gui
}  // namespace stfuzz
