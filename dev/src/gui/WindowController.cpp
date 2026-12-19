#include "gui/WindowController.hpp"

#include <QtCore/qdir.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtimer.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qwidget.h>

#include <cstddef>

#include "gui/DevicesWindow.hpp"
#include "gui/GuiStyle.hpp"
#include "gui/MainWindow.hpp"
#include "gui/PacketsConfigWindow.hpp"
#include "gui/PreviewRunWindow.hpp"
#include "gui/RunNameAndPathWindow.hpp"
#include "gui/StartWindow.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace gui {
namespace window_controller {

namespace {

using style::Text;

using RunNameWindow = run_name_and_path_window::RunNameAndPathWindow;
using DevicesWin = devices_window::DevicesWindow;
using PacketsWin = packets_config_window::PacketsConfigWindow;
using PreviewWin = preview_run_window::PreviewRunWindow;
preview_run_window::DeviceRole ToPreview(devices_window::DeviceRole role) {
  switch (role) {
    case devices_window::DeviceRole::kInjector:
      return preview_run_window::DeviceRole::kInjector;
    case devices_window::DeviceRole::kDut:
      return preview_run_window::DeviceRole::kDut;
    case devices_window::DeviceRole::kSniffer:
      return preview_run_window::DeviceRole::kSniffer;
  }
  return preview_run_window::DeviceRole::kInjector;
}

preview_run_window::LinkState ToPreview(devices_window::LinkState link) {
  switch (link) {
    case devices_window::LinkState::kNotSelected:
      return preview_run_window::LinkState::kNotSelected;
    case devices_window::LinkState::kConnected:
      return preview_run_window::LinkState::kConnected;
    case devices_window::LinkState::kNotConnected:
      return preview_run_window::LinkState::kNotConnected;
    case devices_window::LinkState::kNotUsed:
      return preview_run_window::LinkState::kNotUsed;
  }
  return preview_run_window::LinkState::kNotSelected;
}

preview_run_window::HealthState ToPreview(devices_window::HealthState health) {
  switch (health) {
    case devices_window::HealthState::kUnknown:
      return preview_run_window::HealthState::kUnknown;
    case devices_window::HealthState::kAlive:
      return preview_run_window::HealthState::kAlive;
    case devices_window::HealthState::kNoResponse:
      return preview_run_window::HealthState::kNoResponse;
  }
  return preview_run_window::HealthState::kUnknown;
}

void ShowDevices(PreviewWin* window,
                 const QList<devices_window::DeviceInfo>& devices) {
  for (const devices_window::DeviceInfo& device : devices) {
    preview_run_window::DeviceStatus status;
    status.link = ToPreview(device.link);
    status.health = ToPreview(device.health);
    if (!device.port.isEmpty()) {
      status.detail =
          device.port + Text(", ") + QString::number(device.baud_rate);
    }
    window->SetDevice(ToPreview(device.role), status);
  }
}

main_window::DeviceRole ToMain(devices_window::DeviceRole role) {
  switch (role) {
    case devices_window::DeviceRole::kInjector:
      return main_window::DeviceRole::kInjector;
    case devices_window::DeviceRole::kDut:
      return main_window::DeviceRole::kDut;
    case devices_window::DeviceRole::kSniffer:
      return main_window::DeviceRole::kSniffer;
  }
  return main_window::DeviceRole::kInjector;
}

QString MainLinkText(devices_window::LinkState link) {
  switch (link) {
    case devices_window::LinkState::kConnected:
      return Text("Connected");
    case devices_window::LinkState::kNotConnected:
      return Text("Not connected");
    case devices_window::LinkState::kNotUsed:
      return Text("Not used");
    case devices_window::LinkState::kNotSelected:
      break;
  }
  return {};
}

QString MainHealthText(const devices_window::DeviceInfo& device) {
  if (device.link != devices_window::LinkState::kConnected) {
    return {};
  }
  switch (device.health) {
    case devices_window::HealthState::kAlive:
      return Text("Alive");
    case devices_window::HealthState::kNoResponse:
      return Text("No response");
    case devices_window::HealthState::kUnknown:
      break;
  }
  return Text("Unknown");
}

void ShowDevicesOnMain(main_window::MainWindow* window,
                       const QList<devices_window::DeviceInfo>& devices) {
  if (window == nullptr) {
    return;
  }
  for (const devices_window::DeviceInfo& device : devices) {
    window->SetDevice(ToMain(device.role), device.port,
                      MainLinkText(device.link), MainHealthText(device));
  }
}

QString PacketsSummary(const QString& packets_text) {
  int count = 0;
  for (const QString& line : packets_text.split(QChar(u'\n'))) {
    if (!line.trimmed().isEmpty()) {
      ++count;
    }
  }
  if (count == 0) {
    return {};
  }
  if (count == 1) {
    return Text("1 packet");
  }
  return Text("%1 packets").arg(count);
}

main_window::RunInfo MakeRunInfo(const QString& name, const QString& folder,
                                 const QString& packets_text) {
  main_window::RunInfo info;
  info.name = name;
  info.folder = folder;
  info.packets_configuration = PacketsSummary(packets_text);
  return info;
}

constexpr int kMonitorMs = 1000;

QString RoleName(devices_window::DeviceRole role) {
  switch (role) {
    case devices_window::DeviceRole::kInjector:
      return Text("Injector");
    case devices_window::DeviceRole::kDut:
      return Text("DUT");
    case devices_window::DeviceRole::kSniffer:
      return Text("Sniffer");
  }
  return {};
}

bool IsRequired(devices_window::DeviceRole role) {
  return role != devices_window::DeviceRole::kSniffer;
}

bool AnyConnected(const QList<devices_window::DeviceInfo>& devices) {
  int connected = 0;
  for (const devices_window::DeviceInfo& device : devices) {
    if (device.link == devices_window::LinkState::kConnected) {
      ++connected;
    }
  }
  return connected > 0;
}

QString LostMessage(const QList<devices_window::DeviceRole>& roles) {
  QStringList names;
  for (const devices_window::DeviceRole role : roles) {
    names.append(RoleName(role));
  }
  const bool one = roles.size() == 1;
  const QString verb =
      one ? Text(" is disconnected.") : Text(" are disconnected.");
  const QString pronoun = one ? Text("it") : Text("them");
  return names.join(Text(" and ")) + verb +
         Text(" The run was stopped. Reconnect ") + pronoun +
         Text(" to continue.");
}

bool IsValidRunFolder(const QString& folder) {
  const QDir dir(folder);
  return dir.exists(Text("results.db"));
}

}  // namespace

WindowController::WindowController(main_window::MainWindow* main_window,
                                   QObject* parent)
    : QObject(parent), main_window_(main_window) {
  connect(&monitor_timer_, &QTimer::timeout, this,
          &WindowController::CheckDevices);
  if (main_window_ != nullptr) {
    connect(main_window_, &main_window::MainWindow::NewRunRequested, this,
            &WindowController::OnNewRunRequested);
    connect(main_window_, &main_window::MainWindow::RunNameAndPathRequested,
            this, &WindowController::OnNewRunRequested);
    connect(main_window_, &main_window::MainWindow::OpenRunRequested, this,
            &WindowController::OnOpenRunRequested);
    connect(main_window_, &main_window::MainWindow::DevicesRequested, this,
            &WindowController::OnDevicesRequested);
    connect(main_window_, &main_window::MainWindow::ExitRunRequested, this,
            &WindowController::OnExitRunRequested);
    connect(main_window_, &main_window::MainWindow::PacketsRequested, this,
            &WindowController::OnPacketsRequested);
  }
}

stfuzz::utils::ErrorCode WindowController::ShowWindow(QDialog* window) {
  if (main_window_ == nullptr) {
    return stfuzz::utils::ErrorCode::kNotInitialized;
  }
  if (window == nullptr) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }
  if (window == current_window_) {
    return stfuzz::utils::ErrorCode::kOk;
  }

  QDialog* previous = current_window_;

  current_window_ = window;

  connect(window, &QDialog::finished, this, [this, window] {
    if (current_window_ == window) {
      current_window_ = nullptr;
      if (!IsPersistent(window)) {
        window->deleteLater();
      }
      main_window_->raise();
      main_window_->activateWindow();
    }
  });

  connect(window, &QObject::destroyed, this, [this, window] {
    if (current_window_ == window) {
      current_window_ = nullptr;
    }
  });

  if (auto* framed = qobject_cast<framed_dialog::FramedDialog*>(window)) {
    framed->SetAnchor(main_window_);
  }
  window->show();

  if (previous != nullptr) {
    previous->hide();
    if (!IsPersistent(previous)) {
      previous->deleteLater();
    }
  }
  return stfuzz::utils::ErrorCode::kOk;
}

stfuzz::utils::ErrorCode WindowController::OpenStartWindow() {
  auto* window = new start_window::StartWindow;
  connect(window, &start_window::StartWindow::OpenRunRequested, this,
          &WindowController::OnOpenRunRequested);
  connect(window, &start_window::StartWindow::OpenMainWindowRequested, this,
          &WindowController::OnOpenMainWindowRequested);
  connect(window, &start_window::StartWindow::NewRunRequested, this,
          &WindowController::OnNewRunRequested);

  const stfuzz::utils::ErrorCode result = ShowWindow(window);
  if (!stfuzz::utils::IsOk(result)) {
    delete window;
  }
  return result;
}

stfuzz::utils::ErrorCode WindowController::OpenRunNameAndPathWindow() {
  auto* window = new RunNameWindow;
  const bool view_only = main_window_ != nullptr && main_window_->run_loaded();
  if (view_only) {
    window->SetRun(run_name_, run_folder_);
  }
  window->SetViewOnly(view_only);
  connect(window, &RunNameWindow::ContinueRequested, this,
          &WindowController::OnRunNameContinued);
  connect(window, &RunNameWindow::OpenMainWindowRequested, this,
          &WindowController::OnOpenMainWindowRequested);

  const stfuzz::utils::ErrorCode result = ShowWindow(window);
  if (!stfuzz::utils::IsOk(result)) {
    delete window;
  }
  return result;
}

stfuzz::utils::ErrorCode WindowController::OpenMainWindow() {
  if (main_window_ == nullptr) {
    return stfuzz::utils::ErrorCode::kNotInitialized;
  }
  if (current_window_ != nullptr) {
    current_window_->hide();
    if (!IsPersistent(current_window_)) {
      current_window_->deleteLater();
    }
    current_window_ = nullptr;
  }
  main_window_->show();
  main_window_->raise();
  main_window_->activateWindow();
  return stfuzz::utils::ErrorCode::kOk;
}

void WindowController::OnOpenRunRequested(const QString& folder) {
  if (IsValidRunFolder(folder)) {
    static_cast<void>(OpenMainWindow());
    return;
  }

  auto* start = qobject_cast<start_window::StartWindow*>(current_window_);
  if (start != nullptr) {
    start->ShowInvalidRun();
    return;
  }
  QMessageBox::warning(main_window_, Text("Open run"),
                       Text("This folder is not a valid run. Choose a folder "
                            "that contains results.db."));
}

void WindowController::OnOpenMainWindowRequested() {
  static_cast<void>(OpenMainWindow());
}

stfuzz::utils::ErrorCode WindowController::OpenDevicesWindow() {
  const bool created = devices_window_ == nullptr;
  if (created) {
    devices_window_ = new DevicesWin;
    connect(devices_window_, &QObject::destroyed, this,
            [this] { devices_window_ = nullptr; });
    DevicesWin* window = devices_window_;
    const auto snapshot = [this, window] {
      devices_snapshot_ = window->devices();
      ShowDevicesOnMain(main_window_, devices_snapshot_);
    };
    connect(window, &DevicesWin::ContinueRequested, this, snapshot);
    connect(window, &DevicesWin::PreviousRequested, this, snapshot);
    connect(window, &DevicesWin::OpenMainWindowRequested, this, snapshot);
    connect(window, &QDialog::finished, this, snapshot);
    connect(window, &DevicesWin::PreviousRequested, this,
            &WindowController::OnDevicesPreviousRequested);
    connect(window, &DevicesWin::OpenMainWindowRequested, this,
            &WindowController::OnOpenMainWindowRequested);
    connect(window, &DevicesWin::ContinueRequested, this,
            &WindowController::OnDevicesContinued);
    connect(window, &DevicesWin::RemoveRequested, this,
            &WindowController::OnDeviceRemovedByUser);
    connect(window, &DevicesWin::ConnectRequested, this, [this] {
      QTimer::singleShot(0, this, &WindowController::UpdateLostBanner);
    });
  }

  const stfuzz::utils::ErrorCode result = ShowWindow(devices_window_);
  if (!stfuzz::utils::IsOk(result)) {
    if (created) {
      delete devices_window_;
    }
    return result;
  }
  if (created) {
    monitor_timer_.start(kMonitorMs);
    emit DevicesWindowOpened(devices_window_);
  }
  UpdateLostBanner();
  return result;
}

stfuzz::utils::ErrorCode WindowController::OpenPacketsConfigWindow() {
  auto* window = new PacketsWin;
  window->SetPacketsText(packets_text_);
  connect(window, &PacketsWin::CancelRequested, this,
          &WindowController::OnPacketsPreviousRequested);
  connect(window, &PacketsWin::DoneRequested, this,
          &WindowController::OnPacketsDone);
  connect(window, &PacketsWin::OpenMainWindowRequested, this,
          &WindowController::OnOpenMainWindowRequested);

  const stfuzz::utils::ErrorCode result = ShowWindow(window);
  if (!stfuzz::utils::IsOk(result)) {
    delete window;
  }
  return result;
}

stfuzz::utils::ErrorCode WindowController::OpenPreviewWindow() {
  auto* window = new PreviewWin;
  window->SetRun(run_name_, run_folder_);
  ShowDevices(window, devices_snapshot_);
  connect(window, &PreviewWin::EditRequested, this,
          [this](preview_run_window::Section section) {
            switch (section) {
              case preview_run_window::Section::kRun:
                static_cast<void>(OpenRunNameAndPathWindow());
                break;
              case preview_run_window::Section::kDevices:
                static_cast<void>(OpenDevicesWindow());
                break;
              case preview_run_window::Section::kGeneration:
                static_cast<void>(OpenPacketsConfigWindow());
                break;
              case preview_run_window::Section::kProtocolAndLayer:
              case preview_run_window::Section::kNetwork:
                break;
            }
          });
  connect(window, &PreviewWin::ContinueWithoutStartingRequested, this,
          &WindowController::OnOpenMainWindowRequested);
  connect(window, &PreviewWin::StartRequested, this, [this] {
    if (stfuzz::utils::IsOk(OpenMainWindow())) {
      emit StartRunRequested();
    }
  });
  connect(window, &PreviewWin::OpenMainWindowRequested, this,
          &WindowController::OnOpenMainWindowRequested);

  const stfuzz::utils::ErrorCode result = ShowWindow(window);
  if (!stfuzz::utils::IsOk(result)) {
    delete window;
  }
  return result;
}
void WindowController::UpdateRunStatus() {
  if (main_window_ == nullptr || !main_window_->run_loaded()) {
    return;
  }
  QString message = Text("Connect the Injector and DUT to start.");
  if (!devices_continued_) {
    message = Text("Configure the devices to continue.");
  } else if (packets_text_.isEmpty()) {
    message = Text("Configure the packets to continue.");
  }
  main_window_->SetRunStatus(Text("Not started"), message);
}
void WindowController::OnDevicesContinued() {
  if (main_window_ != nullptr) {
    // TODO(ahmed): Mark Devices as done once the backend reports the Injector
    // and DUT connected.
    main_window_->SetStepState(main_window::Step::kDevices,
                               main_window::StepState::kNotDone);
    // Milestone one skips these two steps, so they are shown as done.
    main_window_->SetStepState(main_window::Step::kProtocolAndLayer,
                               main_window::StepState::kDone);
    main_window_->SetStepState(main_window::Step::kNetworkSettings,
                               main_window::StepState::kDone);
    if (packets_text_.isEmpty()) {
      main_window_->SetStepState(main_window::Step::kPacketsConfiguration,
                                 main_window::StepState::kNotDone);
    }
  }
  devices_continued_ = true;
  UpdateRunStatus();
  static_cast<void>(OpenPacketsConfigWindow());
}

void WindowController::OnPacketsRequested() {
  static_cast<void>(OpenPacketsConfigWindow());
}

void WindowController::OnPacketsPreviousRequested() {
  static_cast<void>(OpenDevicesWindow());
}

void WindowController::OnPacketsDone(const QString& packets_text) {
  packets_text_ = packets_text;
  emit PacketsTextChanged(packets_text_);
  if (main_window_ != nullptr) {
    main_window_->SetStepState(main_window::Step::kPacketsConfiguration,
                               main_window::StepState::kDone);
  }
  if (main_window_ != nullptr) {
    main_window_->SetPacketsText(packets_text_);
    main_window_->SetRunInfo(
        MakeRunInfo(run_name_, run_folder_, packets_text_));
  }
  UpdateRunStatus();
  static_cast<void>(OpenPreviewWindow());
}

void WindowController::OnRunNameContinued(const QString& run_name,
                                          const QString& folder) {
  run_name_ = run_name;
  run_folder_ = folder;
  if (main_window_ != nullptr) {
    main_window_->SetRunLoaded(true);
    main_window_->SetRunInfo(
        MakeRunInfo(run_name_, run_folder_, packets_text_));
    main_window_->SetStepState(main_window::Step::kRunNameAndPath,
                               main_window::StepState::kDone);
    main_window_->SetStepState(main_window::Step::kDevices,
                               main_window::StepState::kNotDone);
  }
  UpdateRunStatus();
  static_cast<void>(OpenDevicesWindow());
}

void WindowController::OnExitRunRequested() {
  // TODO(ahmed): Save or delete the run once there is a backend.
  run_name_.clear();
  run_folder_.clear();
  packets_text_.clear();
  devices_continued_ = false;
  devices_snapshot_.clear();
  lost_roles_.clear();
  UpdateLostBanner();
  if (main_window_ != nullptr) {
    main_window_->SetRunLoaded(false);
  }
}

void WindowController::OnDevicesRequested() {
  static_cast<void>(OpenDevicesWindow());
}

void WindowController::OnDevicesPreviousRequested() {
  static_cast<void>(OpenRunNameAndPathWindow());
}

WindowController::~WindowController() {
  monitor_timer_.stop();
  delete devices_window_;
  delete current_window_;
}

bool WindowController::IsPersistent(const QDialog* window) const {
  return window != nullptr && devices_window_ != nullptr &&
         window == devices_window_;
}

bool WindowController::RunIsActive() const {
  if (main_window_ == nullptr) {
    return false;
  }
  const auto* badge = main_window_->findChild<QLabel*>(Text("state_badge"));
  if (badge == nullptr) {
    return false;
  }
  return badge->text() == Text("Running") || badge->text() == Text("Paused");
}

void WindowController::CheckDevices() {
  if (devices_window_ == nullptr) {
    return;
  }
  const bool run_active = RunIsActive();
  if (devices_window_->isVisible() ||
      AnyConnected(devices_window_->devices())) {
    emit devices_window_->RefreshPortsRequested();
  }

  const QList<devices_window::DeviceInfo> devices = devices_window_->devices();
  QList<devices_window::DeviceRole> lost;
  for (const devices_window::DeviceInfo& device : devices) {
    const auto index = static_cast<std::size_t>(device.role);
    const bool connected = device.link == devices_window::LinkState::kConnected;
    if (last_connected_.at(index) && !connected) {
      lost.append(device.role);
    }
    last_connected_.at(index) = connected;
  }
  devices_snapshot_ = devices;
  ShowDevicesOnMain(main_window_, devices_snapshot_);

  if (run_active && !lost.isEmpty()) {
    OnDevicesLost(lost);
  }
}

void WindowController::OnDeviceRemovedByUser(devices_window::DeviceRole role) {
  last_connected_.at(static_cast<std::size_t>(role)) = false;
  lost_roles_.removeAll(role);
}

void WindowController::OnDevicesLost(
    const QList<devices_window::DeviceRole>& roles) {
  bool required_lost = false;
  bool sniffer_lost = false;
  for (const devices_window::DeviceRole role : roles) {
    if (IsRequired(role)) {
      required_lost = true;
      if (!lost_roles_.contains(role)) {
        lost_roles_.append(role);
      }
    } else {
      sniffer_lost = true;
    }
  }
  if (sniffer_lost) {
    ShowSnifferLost();
  }
  if (required_lost) {
    static_cast<void>(OpenDevicesWindow());
  }
}

void WindowController::UpdateLostBanner() {
  if (devices_window_ == nullptr) {
    return;
  }
  QList<devices_window::DeviceRole> still_lost;
  for (const devices_window::DeviceRole role : lost_roles_) {
    const devices_window::DeviceInfo& info =
        devices_window_->devices().at(static_cast<int>(role));
    if (info.link != devices_window::LinkState::kConnected) {
      still_lost.append(role);
    }
  }
  lost_roles_ = still_lost;
  if (lost_roles_.isEmpty()) {
    devices_window_->ClearProblem();
  } else {
    devices_window_->ShowProblem(LostMessage(lost_roles_));
  }
}

void WindowController::ShowSnifferLost() {
  if (main_window_ == nullptr) {
    return;
  }
  auto* box = new QMessageBox(
      QMessageBox::Warning, Text("Sniffer disconnected"),
      Text("The Sniffer was disconnected, so the run was stopped. Reconnect "
           "it in the Devices window, or start the run without it."),
      QMessageBox::Ok, main_window_);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->open();
}

void WindowController::OnNewRunRequested() {
  static_cast<void>(OpenRunNameAndPathWindow());
}

}  // namespace window_controller
}  // namespace gui
}  // namespace stfuzz
