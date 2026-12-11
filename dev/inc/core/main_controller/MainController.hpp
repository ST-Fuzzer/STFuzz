
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include <map>
#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"

namespace stfuzz {
namespace gui {
namespace window_controller {
class WindowController;
}
}  // namespace gui
}  // namespace stfuzz

namespace stfuzz {
namespace controller {

class MainController : public QObject {
  Q_OBJECT

 public:
  MainController(gui::main_window::MainWindow* main_window,
                 gui::window_controller::WindowController* window_controller,
                 core::device_manager::DeviceManager& devices,
                 core::campaign::CampaignManager& campaign,
                 const core::adaptor::IAdaptorConfig& config,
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
  void Connect(core::device_manager::DeviceRole role, const QString& port,
               int baud_rate, const QString& type);
  void Remove(core::device_manager::DeviceRole role);
  bool Active() const;
  void Poll();
  void UpdateControls();
  void Log(const QString& message);

  gui::main_window::MainWindow* main_window_;
  gui::devices_window::DevicesWindow* window_ = nullptr;
  QTimer timer_;
  QString packets_text_;
  std::string vendor_id_;
  std::map<core::device_manager::DeviceRole, gui::devices_window::DeviceInfo>
      infos_;

  core::device_manager::DeviceManager& devices_;
  core::campaign::CampaignManager& campaign_;
};

}  // namespace controller
}  // namespace stfuzz
