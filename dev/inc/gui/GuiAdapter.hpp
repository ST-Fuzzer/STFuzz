#pragma once

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include "core/main_controller/MainController.hpp"
#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"
#include "gui/WindowController.hpp"

namespace stfuzz {
namespace gui {
namespace gui_adapter {

class GuiAdapter : public QObject {
  Q_OBJECT

 public:
  explicit GuiAdapter(controller::MainController& controller,
                      QObject* parent = nullptr);
  ~GuiAdapter() override;

  void AttachMainWindow(main_window::MainWindow* window) const;
  void AttachWindowController(
      window_controller::WindowController* controller) const;
  void AttachDevicesWindow(devices_window::DevicesWindow* window);

 public slots:
  void RefreshPorts();
  void Connect(devices_window::DeviceRole role, const QString& port,
               int baud_rate, const QString& device_type);
  void Remove(devices_window::DeviceRole role);
  void StartCampaign();
  void PauseCampaign();
  void ResumeCampaign();
  void StopCampaign();
  void SetPacketsText(const QString& text);
  void ExitRun();
  void SendAllDevices();

 signals:
  void LogMessage(const QString& message);
  void EventMessage(const QString& message);
  void TimingChanged(const QString& elapsed, const QString& rate);
  void PortsChanged(const QList<devices_window::PortInfo>& ports);
  void DeviceChanged(const devices_window::DeviceInfo& device);
  void RunStatusChanged(const QString& state, const QString& message);
  void ControlsChanged(bool can_start, bool can_pause, bool can_resume,
                       bool can_stop);
  void ProgressChanged(quint64 done, quint64 total);
  void ResultsChanged(const main_window::Results& results);
  void TestStepFinished(const QString& number,
                        const main_window::TestStep& step,
                        const QString& status);

 private:
  controller::MainController& controller_;
  QTimer poll_timer_;
  void OnFrameFinished(
      std::uint64_t number, const std::string& status, const std::string& frame,
      const std::unordered_map<std::string, std::string>& feedback);

  std::uint64_t frames_per_test_ = 1;
  std::uint64_t steps_in_test_ = 0;
  std::string worst_status_;
  main_window::Results test_counts_;
  void LogDeviceChange(const devices_window::DeviceInfo& device);
  void LogRunState(const QString& state);
  QHash<int, devices_window::DeviceInfo> last_devices_;
  QString last_run_state_;
  void UpdateTiming(const QString& state);
  QElapsedTimer run_clock_;
  qint64 accumulated_ms_ = 0;
  bool clock_running_ = false;
  std::uint64_t packets_done_ = 0;
  QString timing_state_;
  QString last_elapsed_;
  QString last_rate_;
  bool connecting_ = false;
};

}  // namespace gui_adapter
}  // namespace gui
}  // namespace stfuzz
