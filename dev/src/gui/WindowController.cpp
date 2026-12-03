#include "gui/WindowController.hpp"

#include <QtCore/qdir.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qwidget.h>

#include "gui/MainWindow.hpp"
#include "gui/RunNameAndPathWindow.hpp"
#include "gui/StartWindow.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz::gui::window_controller {

namespace {

using RunNameWindow = run_name_and_path_window::RunNameAndPathWindow;

QString Text(const char* text) { return QString::fromUtf8(text); }

bool IsValidRunFolder(const QString& folder) {
  const QDir dir(folder);
  return dir.exists(Text("config.json")) && dir.exists(Text("results.db"));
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
    connect(main_window_, &main_window::MainWindow::ExitRunRequested, this,
            &WindowController::OnExitRunRequested);
    connect(main_window_, &main_window::MainWindow::OpenRunRequested, this,
            &WindowController::OnOpenRunRequested);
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
                            "that contains config.json and results.db."));
}

void WindowController::OnOpenMainWindowRequested() {
  static_cast<void>(OpenMainWindow());
}

void WindowController::OnNewRunRequested() {
  static_cast<void>(OpenRunNameAndPathWindow());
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
    main_window_->SetRunStatus(Text("Not started"),
                               Text("Configure the devices to continue."));
  }
  // TODO(ahmed): Open the Devices window here once it is added.
  static_cast<void>(OpenMainWindow());
}

void WindowController::OnExitRunRequested() {
  // TODO(ahmed): Save or delete the run once there is a backend.
  run_name_.clear();
  run_folder_.clear();
  if (main_window_ != nullptr) {
    main_window_->SetRunLoaded(false);
  }
}

}  // namespace stfuzz::gui::window_controller
