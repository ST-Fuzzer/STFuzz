#include "gui/WindowController.hpp"

#include <QtCore/qdir.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qshortcut.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qwidget.h>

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
bool IsValidRunFolder(const QString& folder) {
  const QDir dir(folder);
  return dir.exists(Text("results.db"));
}

}  // namespace

WindowController::WindowController(main_window::MainWindow* main_window,
                                   QObject* parent)
    : QObject(parent), main_window_(main_window) {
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
    // TEMPORARY-WALKTHROUGH-PREVIEW-BEGIN
    // TODO(ahmed): Remove these shortcuts when the earlier windows are done.
    // Ctrl+Shift+P opens Preview as milestone one shows it (no devices).
    // Ctrl+Shift+D opens Preview with the Injector and DUT connected.
    auto* show_preview = new QShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), main_window_);
    show_preview->setContext(Qt::ApplicationShortcut);
    connect(show_preview, &QShortcut::activated, this, [this] {
      run_name_ = Text("Run 1");
      run_folder_ = Text(R"(C:\Users\Engineer\AppData\Local\ST.fuzz\Runs)");
      static_cast<void>(OpenPreviewWindow());
    });
    auto* show_connected = new QShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D), main_window_);
    show_connected->setContext(Qt::ApplicationShortcut);
    connect(show_connected, &QShortcut::activated, this, [this] {
      run_name_ = Text("Run 1");
      run_folder_ = Text(R"(C:\Users\Engineer\AppData\Local\ST.fuzz\Runs)");
      static_cast<void>(OpenPreviewWindow());
      auto* preview = qobject_cast<PreviewWin*>(current_window_);
      if (preview == nullptr) {
        return;
      }
      preview_run_window::DeviceStatus injector;
      injector.link = preview_run_window::LinkState::kConnected;
      injector.health = preview_run_window::HealthState::kAlive;
      injector.detail = Text("COM3, 115200");
      preview->SetDevice(preview_run_window::DeviceRole::kInjector, injector);
      preview_run_window::DeviceStatus dut;
      dut.link = preview_run_window::LinkState::kConnected;
      dut.health = preview_run_window::HealthState::kAlive;
      dut.detail = Text("COM4, 115200");
      preview->SetDevice(preview_run_window::DeviceRole::kDut, dut);
    });
    // TEMPORARY-WALKTHROUGH-PREVIEW-END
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

  window->setParent(main_window_, window->windowFlags());
  current_window_ = window;

  connect(window, &QDialog::finished, this, [this, window] {
    if (current_window_ == window) {
      current_window_ = nullptr;
      window->deleteLater();
      main_window_->raise();
      main_window_->activateWindow();
    }
  });

  connect(window, &QObject::destroyed, this, [this, window] {
    if (current_window_ == window) {
      current_window_ = nullptr;
    }
  });

  window->open();

  if (previous != nullptr) {
    previous->hide();
    previous->deleteLater();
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
    current_window_->deleteLater();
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
  auto* window = new DevicesWin;
  connect(window, &DevicesWin::PreviousRequested, this,
          &WindowController::OnDevicesPreviousRequested);
  connect(window, &DevicesWin::OpenMainWindowRequested, this,
          &WindowController::OnOpenMainWindowRequested);
  connect(window, &DevicesWin::ContinueRequested, this,
          &WindowController::OnDevicesContinued);
  // TEMPORARY-WALKTHROUGH-BEGIN
  // TODO(ahmed): Remove this shortcut once Devices is connected to the backend.
  // Ctrl+Shift+S skips the Devices window, as if Continue was pressed.
  auto* skip_devices =
      new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), window);
  connect(skip_devices, &QShortcut::activated, window,
          &DevicesWin::ContinueRequested);
  // TEMPORARY-WALKTHROUGH-END

  const stfuzz::utils::ErrorCode result = ShowWindow(window);
  if (!stfuzz::utils::IsOk(result)) {
    delete window;
    return result;
  }
  emit DevicesWindowOpened(window);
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
    // TODO(ahmed): Start the run once there is a backend.
    static_cast<void>(OpenMainWindow());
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

void WindowController::OnNewRunRequested() {
  static_cast<void>(OpenRunNameAndPathWindow());
}

}  // namespace window_controller
}  // namespace gui
}  // namespace stfuzz
