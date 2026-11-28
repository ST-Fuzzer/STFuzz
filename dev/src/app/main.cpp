#include <QtCore/qglobal.h>
#include <QtCore/qnamespace.h>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qapplication.h>

#include "gui/MainWindow.hpp"
#include "gui/WindowController.hpp"
#include "utils/ErrorCode.hpp"

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif

  stfuzz::gui::main_window::MainWindow main_window;
  stfuzz::gui::window_controller::WindowController controller(&main_window);

  main_window.show();
  if (!stfuzz::utils::IsOk(controller.OpenStartWindow())) {
    return 1;
  }
  return QApplication::exec();
}
