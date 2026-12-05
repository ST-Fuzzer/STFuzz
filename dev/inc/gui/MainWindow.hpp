#pragma once

#include <QtCore/qstring.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qwidget.h>

class QCloseEvent;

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
  void SetRunLoaded(bool loaded);
  void SetRunStatus(const QString& state, const QString& message);

  bool run_loaded() const { return run_loaded_; }

 signals:
  void NewRunRequested();
  void RunNameAndPathRequested();
  void DevicesRequested();
  void PacketsRequested();
  void OpenRunRequested(const QString& folder);
  void ExitRunRequested();
  void StartRequested();   // TODO: Review
  void PauseRequested();   // TODO: Review
  void ResumeRequested();  // TODO: Review
  void StopRequested();    // TODO: Review

 public:
  void SetCampaignControls(bool start, bool pause, bool resume,
                           bool stop);  // TODO: Review

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void OnOpenRunClicked();
  void OnExitRunClicked();

  bool run_loaded_ = false;
};

}  // namespace main_window
}  // namespace gui
}  // namespace stfuzz
