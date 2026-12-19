#include "app/Application.hpp"

#include <QtCore/qtimer.h>
#include <QtGui/qscreen.h>
#include <QtWidgets/qapplication.h>

#include <array>
#include <memory>

#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "core/main_controller/MainController.hpp"
#include "gui/GuiAdapter.hpp"
#include "gui/MainWindow.hpp"
#include "gui/WindowController.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace app {

stfuzz::utils::ErrorCode Application::Initialize() {
  device_manager_ = std::make_unique<core::device_manager::DeviceManager>();

  core::device_manager::ISerialLink* link = nullptr;
  const stfuzz::utils::ErrorCode status = device_manager_->GetLink(
      core::device_manager::DeviceRole::kInjector, link);
  if (!stfuzz::utils::IsOk(status)) {
    device_manager_.reset();
    return status;
  }

  injector_ = std::make_unique<core::adaptor::injector::InjectorController>(
      config_, *link);
  feedback_ = std::make_unique<core::feedback_manager::InjectorFeedbackManager>(
      *injector_, config_);
  campaign_ =
      std::make_unique<core::campaign::CampaignManager>(*injector_, *feedback_);
  return stfuzz::utils::ErrorCode::kOk;
}

stfuzz::utils::ErrorCode Application::Run() {
  int argc = 1;
  std::array<char, 7> name = {'s', 't', 'f', 'u', 'z', 'z', '\0'};
  std::array<char*, 2> argv = {name.data(), nullptr};
  QApplication qt_app(argc, argv.data());

  gui::main_window::MainWindow main_window;
  QApplication::setWindowIcon(main_window.windowIcon());
  gui::window_controller::WindowController window_controller(&main_window);
  controller::MainController main_controller(*device_manager_, *campaign_,
                                             config_);
  gui::gui_adapter::GuiAdapter adapter(main_controller);
  adapter.AttachMainWindow(&main_window);
  adapter.AttachWindowController(&window_controller);

  main_window.show();
  QTimer::singleShot(0, &main_window, [&main_window] {
    const QScreen* screen = main_window.screen();
    if (screen == nullptr) {
      return;
    }
    const QRect area = screen->availableGeometry();
    const QSize size = main_window.frameGeometry().size();
    main_window.move(area.center().x() - (size.width() / 2),
                     area.center().y() - (size.height() / 2));
  });

  const stfuzz::utils::ErrorCode status = window_controller.OpenStartWindow();
  if (!stfuzz::utils::IsOk(status)) {
    return status;
  }
  return QApplication::exec() == 0 ? stfuzz::utils::ErrorCode::kOk
                                   : stfuzz::utils::ErrorCode::kUnknown;
}

void Application::Shutdown() {
  // Destroy in reverse order of creation: the campaign uses the feedback
  // manager, which uses the injector.
  campaign_.reset();
  feedback_.reset();
  injector_.reset();
  device_manager_.reset();
}

}  // namespace app
}  // namespace stfuzz
