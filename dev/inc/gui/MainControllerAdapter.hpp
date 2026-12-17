#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include "core/main_controller/MainController.hpp"
#include "gui/DevicesWindow.hpp"

namespace stfuzz {
namespace gui {
namespace controller_adapter {

class MainControllerAdapter : public QObject {
  Q_OBJECT

 public:
  explicit MainControllerAdapter(controller::MainController& controller,
                                 QObject* parent = nullptr);
  ~MainControllerAdapter() override;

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
  void PortsChanged(const QList<devices_window::PortInfo>& ports);
  void DeviceChanged(const devices_window::DeviceInfo& device);
  void RunStatusChanged(const QString& state, const QString& message);
  void ControlsChanged(bool can_start, bool can_pause, bool can_resume,
                       bool can_stop);

 private:
  controller::MainController& controller_;
  QTimer poll_timer_;
};

}  // namespace controller_adapter
}  // namespace gui
}  // namespace stfuzz
