#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

#include <map>
#include <memory>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"

namespace stfuzz {
namespace controller {

class MainController : public QObject {
  Q_OBJECT

 public:
  explicit MainController(gui::main_window::MainWindow* main_window,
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
  void ResetCampaign();
  bool Active() const;
  void Poll();
  void UpdateControls();
  void Log(const QString& message);

  gui::main_window::MainWindow* main_window_;
  QPointer<gui::devices_window::DevicesWindow> window_;
  QTimer timer_;
  QString packets_text_;
  std::map<core::device_manager::DeviceRole, gui::devices_window::DeviceInfo>
      infos_;

  core::device_manager::DeviceManager devices_;
  std::unique_ptr<core::adaptor::injector::InjectorController> injector_;
  std::unique_ptr<core::campaign::CampaignManager> campaign_;
};

}  // namespace controller
}  // namespace stfuzz
