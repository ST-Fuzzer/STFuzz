#pragma once

#include <QtCore/qstring.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qwidget.h>

namespace stfuzz {
namespace gui {
namespace main_window {

enum class Step {
  kRunNameAndPath,
  kDevices,
  kProtocolAndLayer,
  kNetworkSettings,
  kPacketsConfiguration
};

enum class StepState { kNotDone, kDone, kLocked };

class MainWindow : public QMainWindow {
  Q_OBJECT

 public:
  explicit MainWindow(QWidget* parent = nullptr);

  void SetStepState(Step step, StepState state);

 signals:
  void NewRunRequested();
  void RunNameAndPathRequested();
  void DevicesRequested();
  void OpenRunRequested(const QString& folder);

 private:
  void OnOpenRunClicked();
};

}  // namespace main_window
}  // namespace gui
}  // namespace stfuzz
