#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include <map>

#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"
#include "utils/DeviceTypes.hpp"

namespace stfuzz {
namespace controller {

class MainController : public QObject {
  Q_OBJECT

 public:
  MainController(gui::main_window::MainWindow* main_window,
                 core::device_manager::DeviceManager& devices,
                 core::campaign::CampaignManager& campaign,
                 QObject* parent = nullptr);

  void BindDevicesWindow(gui::devices_window::DevicesWindow* window);
  void SetPacketsText(const QString& text);
  void StartCampaign();
  void PauseCampaign();
  void ResumeCampaign();
  void StopCampaign();
  void ExitRun();

 private:
  void RefreshPorts();
  void Connect(utils::DeviceRole role, const QString& port, int baud_rate,
               const QString& type);
  void Remove(utils::DeviceRole role);
  void StopActive();
  bool Active() const;
  void Poll();
  void UpdateControls();
  void Log(const QString& message);

  gui::main_window::MainWindow* main_window_;
  QPointer<gui::devices_window::DevicesWindow> window_;
  QTimer timer_;
  QString packets_text_;
  std::map<utils::DeviceRole, gui::devices_window::DeviceInfo> infos_;

  core::device_manager::DeviceManager& devices_;
  core::campaign::CampaignManager& campaign_;
};

}  // namespace controller
}  // namespace stfuzz
