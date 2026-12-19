#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qwidget.h>

#include <array>
#include <cstdint>
#include <vector>

class QCloseEvent;
class QTreeWidgetItem;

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

enum class DeviceRole { kInjector, kDut, kSniffer };

struct Results {
  std::uint64_t done = 0;
  std::uint64_t responses = 0;
  std::uint64_t errors = 0;
  std::uint64_t timeouts = 0;
  std::uint64_t crashes = 0;
};

struct PacketField {
  QString name;
  QString value;
  QString size;
};

struct PacketLayer {
  QString name;
  QList<PacketField> fields;
};

struct PacketView {
  QByteArray bytes;
  QList<PacketLayer> layers;
  QString decimal;
  QString raw;
};

struct TestStep {
  PacketView sent;
  PacketView response;
  bool has_response = false;
  bool show_response = true;
  QList<QString> response_lines;
  QString status;
};

struct TestRecord {
  QString number;
  QString status;
  QList<TestStep> steps;
};

struct RunInfo {
  QString name;
  QString folder;
  QString protocol_and_layer;
  QString packets_configuration;
};

class MainWindow : public QMainWindow {
  Q_OBJECT

 public:
  explicit MainWindow(QWidget* parent = nullptr);

  void SetStepState(Step step, StepState state);
  void SetRunLoaded(bool loaded);
  void SetRunStatus(const QString& state, const QString& message);
  void SetCampaignControls(bool can_start, bool can_pause, bool can_resume,
                           bool can_stop);
  void SetProgress(std::uint64_t done, std::uint64_t total);
  void SetResults(const Results& results);
  void SetRunInfo(const RunInfo& info);
  void SetPacketsText(const QString& text);
  void SetTiming(const QString& elapsed, const QString& rate);
  void SetDevice(DeviceRole role, const QString& port, const QString& link,
                 const QString& health);
  void AppendTest(const QString& test_number, const QString& status);
  void AppendTest(const TestRecord& test);
  void AppendTestStep(const QString& test_number, const TestStep& step,
                      const QString& status);
  void ClearRunLog();
  void AppendEvent(const QString& level, const QString& source,
                   const QString& message);

  bool run_loaded() const { return run_loaded_; }
  bool run_running() const { return running_; }
  bool campaign_active() const { return campaign_active_; }

 signals:
  void NewRunRequested();
  void RunNameAndPathRequested();
  void DevicesRequested();
  void PacketsRequested();
  void OpenRunRequested(const QString& folder);
  void StartRequested();
  void PauseRequested();
  void ResumeRequested();
  void StopRequested();
  void ExitRunRequested();

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void OnOpenRunClicked();
  void OnExitRunClicked();
  void ApplyStepEnabled(Step step);
  void ResetPanels();
  void OnRunItemExpanded(QTreeWidgetItem* item);
  void OnCampaignStarted();

  std::vector<TestRecord> tests_;
  QString packets_text_;
  bool run_loaded_ = false;
  bool running_ = false;
  bool campaign_active_ = false;
  std::array<StepState, 5> step_states_ = {
      StepState::kNotDone, StepState::kLocked, StepState::kLocked,
      StepState::kLocked, StepState::kLocked};
};

}  // namespace main_window
}  // namespace gui
}  // namespace stfuzz
