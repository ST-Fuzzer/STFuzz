#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include <array>
#include <cstddef>

#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"
#include "utils/ErrorCode.hpp"

class QDialog;
class QWidget;

namespace stfuzz {
namespace gui {
namespace window_controller {

inline constexpr std::size_t kDeviceRoleCount = 3;

class WindowController : public QObject {
  Q_OBJECT

 public:
  explicit WindowController(main_window::MainWindow* main_window,
                            QObject* parent = nullptr);

  [[nodiscard]] stfuzz::utils::ErrorCode ShowWindow(QDialog* window);

  [[nodiscard]] stfuzz::utils::ErrorCode OpenStartWindow();

  [[nodiscard]] stfuzz::utils::ErrorCode OpenRunNameAndPathWindow();

  [[nodiscard]] stfuzz::utils::ErrorCode OpenDevicesWindow();

  [[nodiscard]] stfuzz::utils::ErrorCode OpenPacketsConfigWindow();

  [[nodiscard]] stfuzz::utils::ErrorCode OpenPreviewWindow();

  [[nodiscard]] stfuzz::utils::ErrorCode OpenMainWindow();

  QWidget* main_window() const { return main_window_; }
  QDialog* current_window() const { return current_window_; }

  // Runs once a second. Rescans while a device is connected, and reacts when
  // a device disappears during a run.
  void CheckDevices();

 signals:
  void PacketsTextChanged(const QString& packets_text);
  void DevicesWindowOpened(devices_window::DevicesWindow* window);

 private:
  void OnOpenRunRequested(const QString& folder);
  void OnNewRunRequested();
  void OnRunNameContinued(const QString& run_name, const QString& folder);
  void OnDevicesPreviousRequested();
  void OnDevicesRequested();
  void OnDevicesContinued();
  void OnPacketsRequested();
  void OnPacketsPreviousRequested();
  void OnPacketsDone(const QString& packets_text);
  void OnExitRunRequested();
  void OnOpenMainWindowRequested();
  void UpdateRunStatus();
  void OnDeviceRemovedByUser(devices_window::DeviceRole role);
  void OnDevicesLost(const QList<devices_window::DeviceRole>& roles);
  void UpdateLostBanner();
  void ShowSnifferLost();
  [[nodiscard]] bool RunIsActive() const;
  [[nodiscard]] bool IsPersistent(const QDialog* window) const;

  main_window::MainWindow* main_window_;
  QDialog* current_window_ = nullptr;
  QString run_name_;
  QString run_folder_;
  QString packets_text_;
  bool devices_continued_ = false;
  QList<devices_window::DeviceInfo> devices_snapshot_;
  devices_window::DevicesWindow* devices_window_ = nullptr;
  QTimer monitor_timer_;
  std::array<bool, kDeviceRoleCount> last_connected_{};
  QList<devices_window::DeviceRole> lost_roles_;
};

}  // namespace window_controller
}  // namespace gui
}  // namespace stfuzz
