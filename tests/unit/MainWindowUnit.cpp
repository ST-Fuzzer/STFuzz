/**
 * File: MainWindowUnit.cpp
 * Test Suite: `MainWindowTest`
 * Target: `stfuzz::gui::main_window::MainWindow`
 * Description: Unit tests verifying `MainWindow` initialization, step state
 *   transitions, run loading and reset, status badge and bar updates,
 *   navigation and campaign button signals, campaign lifecycle and auto run
 *   logging, panel updates, and exit-run confirmation flow.
 */

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtreewidget.h>
#include <gtest/gtest.h>

#include "gui/MainWindow.hpp"

namespace stfuzz {
namespace gui {
namespace main_window {
namespace {

void ClickMessageBox(QMessageBox::ButtonRole role) {
  QTimer::singleShot(0, [role]() {
    for (QWidget* widget : QApplication::topLevelWidgets()) {
      auto* box = qobject_cast<QMessageBox*>(widget);
      if (box == nullptr || !box->isVisible()) {
        continue;
      }
      for (QAbstractButton* btn : box->findChildren<QAbstractButton*>()) {
        if (box->buttonRole(btn) == role) {
          btn->click();
          return;
        }
      }
    }
  });
}

class MainWindowTest : public ::testing::Test {
 protected:
  [[nodiscard]] QPushButton* Button(const char* name) const {
    return window_.findChild<QPushButton*>(QString::fromUtf8(name));
  }

  [[nodiscard]] QLabel* Label(const char* name) const {
    return window_.findChild<QLabel*>(QString::fromUtf8(name));
  }

  [[nodiscard]] QList<QPushButton*> StepButtons() const {
    return window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  }

  [[nodiscard]] QTreeWidget* Tree(const char* name) const {
    return window_.findChild<QTreeWidget*>(QString::fromUtf8(name));
  }

  MainWindow window_;
};

/**
 * ID: TC-MAIN-WIN-001
 * Objective: Verify a newly constructed `MainWindow` starts with no active
 *   run loaded, enables `"new_run"`, `"open_run"`, and the first step, and
 *   disables `"exit_run"`, `"start"`, `"stop"`, and later steps.
 *
 * Steps:
 *   1. Inspect `window_.run_loaded()`, toolbar buttons (`"new_run"`,
 *      `"open_run"`, `"exit_run"`, `"start"`, `"stop"`), and `StepButtons()`
 *      on a default `MainWindow`.
 *
 * Expected Value:
 *   - `run_loaded()` is `false`; all 5 step buttons exist.
 *   - `"new_run"`, `"open_run"`, and `Step::kRunNameAndPath` are enabled,
 *     while `"exit_run"`, `"start"`, `"stop"`, `Step::kDevices`, and
 *     `Step::kPacketsConfiguration` are disabled.
 */
TEST_F(MainWindowTest, Initialization) {
  auto* new_btn = Button("new_run");
  auto* open_btn = Button("open_run");
  auto* exit_btn = Button("exit_run");
  auto* start_btn = Button("start");
  auto* stop_btn = Button("stop");
  const QList<QPushButton*> steps = StepButtons();

  ASSERT_NE(new_btn, nullptr);
  ASSERT_NE(open_btn, nullptr);
  ASSERT_NE(exit_btn, nullptr);
  ASSERT_NE(start_btn, nullptr);
  ASSERT_NE(stop_btn, nullptr);
  ASSERT_EQ(steps.size(), 5);

  EXPECT_FALSE(window_.run_loaded());
  EXPECT_TRUE(new_btn->isEnabled());
  EXPECT_TRUE(open_btn->isEnabled());
  EXPECT_FALSE(exit_btn->isEnabled());
  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_FALSE(stop_btn->isEnabled());

  EXPECT_TRUE(steps.at(static_cast<int>(Step::kRunNameAndPath))->isEnabled());
  EXPECT_FALSE(steps.at(static_cast<int>(Step::kDevices))->isEnabled());
  EXPECT_FALSE(
      steps.at(static_cast<int>(Step::kPacketsConfiguration))->isEnabled());
}

/**
 * ID: TC-MAIN-WIN-002
 * Objective: Verify `SetStepState()` updates both the target step button's
 *   enabled state and its `step_status` label across `kNotDone`, `kDone`, and
 *   `kLocked`.
 *
 * Steps:
 *   1. Call `window_.SetStepState(Step::kDevices, StepState::kNotDone)`,
 *      `StepState::kDone`, and `StepState::kLocked` sequentially.
 *
 * Expected Value:
 *   - `kNotDone` enables `Step::kDevices` with status `"Not done"`; `kDone`
 *     keeps it enabled with `"Done"`; `kLocked` disables it with `"Locked"`.
 */
TEST_F(MainWindowTest, SetStepState) {
  const QList<QPushButton*> steps = StepButtons();
  ASSERT_EQ(steps.size(), 5);

  auto* devices_step = steps.at(static_cast<int>(Step::kDevices));
  auto* status_1 =
      devices_step->findChild<QLabel*>(QString::fromUtf8("step_status"));
  ASSERT_NE(status_1, nullptr);

  window_.SetStepState(Step::kDevices, StepState::kNotDone);
  EXPECT_TRUE(devices_step->isEnabled());
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Not done"));

  window_.SetStepState(Step::kDevices, StepState::kDone);
  EXPECT_TRUE(devices_step->isEnabled());
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Done"));

  window_.SetStepState(Step::kDevices, StepState::kLocked);
  EXPECT_FALSE(devices_step->isEnabled());
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Locked"));
}

/**
 * ID: TC-MAIN-WIN-003
 * Objective: Verify `SetRunLoaded()` toggles toolbar run actions (`"new_run"`,
 *   `"open_run"`, `"exit_run"`) and resets controls, steps, results, and
 *   trees when unloading a run.
 *
 * Steps:
 *   1. Populate `Step::kDevices` (`kDone`), campaign controls, results
 *      (`done = 10`), `kInjector` device (`"COM1"`), and a run tree entry,
 *      then call `window_.SetRunLoaded(true)`.
 *   2. Call `window_.SetRunLoaded(false)`.
 *
 * Expected Value:
 *   - With `true`, `run_loaded()` is `true`, `"new_run"` and `"open_run"` are
 *     disabled, and `"exit_run"` and `Step::kDevices` are enabled.
 *   - With `false`, `run_loaded()` is `false`, `"new_run"`, `"open_run"`, and
 *     `Step::kRunNameAndPath` are enabled, `"exit_run"`, `"start"`,
 *     `Step::kDevices`, and `Step::kPacketsConfiguration` are disabled,
 *     `"res_done"` resets to `"—"` (`"\u2014"`), `"run_tree"` is empty, and
 *     the first device row status resets to `"Not selected"`.
 */
TEST_F(MainWindowTest, SetRunLoadedAndReset) {
  auto* new_btn = Button("new_run");
  auto* open_btn = Button("open_run");
  auto* exit_btn = Button("exit_run");
  auto* start_btn = Button("start");
  auto* done_lbl = Label("res_done");
  auto* run_tree = Tree("run_tree");
  auto* devices_tree = Tree("devices_tree");
  const QList<QPushButton*> steps = StepButtons();

  ASSERT_NE(new_btn, nullptr);
  ASSERT_NE(open_btn, nullptr);
  ASSERT_NE(exit_btn, nullptr);
  ASSERT_NE(start_btn, nullptr);
  ASSERT_NE(done_lbl, nullptr);
  ASSERT_NE(run_tree, nullptr);
  ASSERT_NE(devices_tree, nullptr);
  ASSERT_EQ(steps.size(), 5);

  window_.SetStepState(Step::kDevices, StepState::kDone);
  window_.SetCampaignControls(true, false, false, false);
  Results results{};
  results.done = 10;
  window_.SetResults(results);
  window_.SetDevice(DeviceRole::kInjector, QString::fromUtf8("COM1"),
                    QString::fromUtf8("Connected"),
                    QString::fromUtf8("Healthy"));
  window_.AppendTest(QString::fromUtf8("1"), QString::fromUtf8("Passed"));
  window_.SetRunLoaded(true);

  ASSERT_TRUE(window_.run_loaded());
  EXPECT_FALSE(new_btn->isEnabled());
  EXPECT_FALSE(open_btn->isEnabled());
  EXPECT_TRUE(exit_btn->isEnabled());
  EXPECT_TRUE(steps.at(static_cast<int>(Step::kDevices))->isEnabled());

  window_.SetRunLoaded(false);

  ASSERT_FALSE(window_.run_loaded());
  EXPECT_TRUE(new_btn->isEnabled());
  EXPECT_TRUE(open_btn->isEnabled());
  EXPECT_FALSE(exit_btn->isEnabled());
  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_TRUE(steps.at(static_cast<int>(Step::kRunNameAndPath))->isEnabled());
  EXPECT_FALSE(steps.at(static_cast<int>(Step::kDevices))->isEnabled());
  EXPECT_FALSE(
      steps.at(static_cast<int>(Step::kPacketsConfiguration))->isEnabled());
  EXPECT_EQ(done_lbl->text(), QString::fromUtf8("\u2014"));
  EXPECT_EQ(run_tree->topLevelItemCount(), 0);
  EXPECT_EQ(devices_tree->topLevelItem(0)->text(2),
            QString::fromUtf8("Not selected"));
}

/**
 * ID: TC-MAIN-WIN-004
 * Objective: Verify `SetRunStatus()` updates the header state badge, main
 *   status message, and status bar state label.
 *
 * Steps:
 *   1. Call `window_.SetRunStatus("Ready", "All required steps configured.")`.
 *
 * Expected Value:
 *   - `"state_badge"` displays `"Ready"`, `"status_message"` displays
 *     `"All required steps configured."`, and `"status_state"` displays
 *     `"State: Ready"`.
 */
TEST_F(MainWindowTest, SetRunStatus) {
  auto* badge = Label("state_badge");
  auto* message = Label("status_message");
  auto* bar_state = Label("status_state");
  ASSERT_NE(badge, nullptr);
  ASSERT_NE(message, nullptr);
  ASSERT_NE(bar_state, nullptr);

  window_.SetRunStatus(QString::fromUtf8("Ready"),
                       QString::fromUtf8("All required steps configured."));

  EXPECT_EQ(badge->text(), QString::fromUtf8("Ready"));
  EXPECT_EQ(message->text(),
            QString::fromUtf8("All required steps configured."));
  EXPECT_EQ(bar_state->text(), QString::fromUtf8("State: Ready"));
}

/**
 * ID: TC-MAIN-WIN-005
 * Objective: Verify clicking `"new_run"`, enabled wizard step buttons, and
 *   campaign control buttons emits their corresponding signals.
 *
 * Steps:
 *   1. Attach `QSignalSpy` instances to `NewRunRequested`,
 *      `RunNameAndPathRequested`, `DevicesRequested`, `PacketsRequested`,
 *      `StartRequested`, `PauseRequested`, `ResumeRequested`, and
 *      `StopRequested`.
 *   2. Click `"new_run"` and `Step::kRunNameAndPath`, then set
 *      `Step::kDevices` and `Step::kPacketsConfiguration` to `kNotDone` and
 *      click both.
 *   3. Call `window_.SetCampaignControls(true, true, true, true)` and click
 *      `"start"`, `"pause"`, `"resume"`, and `"stop"`.
 *
 * Expected Value:
 *   - Each of the eight signals is emitted exactly once (`count() == 1`).
 */
TEST_F(MainWindowTest, ButtonSignals) {
  auto* new_btn = Button("new_run");
  auto* start_btn = Button("start");
  auto* pause_btn = Button("pause");
  auto* resume_btn = Button("resume");
  auto* stop_btn = Button("stop");
  const QList<QPushButton*> steps = StepButtons();

  ASSERT_NE(new_btn, nullptr);
  ASSERT_NE(start_btn, nullptr);
  ASSERT_NE(pause_btn, nullptr);
  ASSERT_NE(resume_btn, nullptr);
  ASSERT_NE(stop_btn, nullptr);
  ASSERT_EQ(steps.size(), 5);

  QSignalSpy new_run_spy(&window_, &MainWindow::NewRunRequested);
  QSignalSpy run_step_spy(&window_, &MainWindow::RunNameAndPathRequested);
  QSignalSpy devices_step_spy(&window_, &MainWindow::DevicesRequested);
  QSignalSpy packets_step_spy(&window_, &MainWindow::PacketsRequested);
  QSignalSpy start_spy(&window_, &MainWindow::StartRequested);
  QSignalSpy pause_spy(&window_, &MainWindow::PauseRequested);
  QSignalSpy resume_spy(&window_, &MainWindow::ResumeRequested);
  QSignalSpy stop_spy(&window_, &MainWindow::StopRequested);

  ASSERT_TRUE(new_btn->isEnabled());
  new_btn->click();
  EXPECT_EQ(new_run_spy.count(), 1);

  auto* run_step = steps.at(static_cast<int>(Step::kRunNameAndPath));
  ASSERT_TRUE(run_step->isEnabled());
  run_step->click();
  EXPECT_EQ(run_step_spy.count(), 1);

  window_.SetStepState(Step::kDevices, StepState::kNotDone);
  auto* devices_step = steps.at(static_cast<int>(Step::kDevices));
  ASSERT_TRUE(devices_step->isEnabled());
  devices_step->click();
  EXPECT_EQ(devices_step_spy.count(), 1);

  window_.SetStepState(Step::kPacketsConfiguration, StepState::kNotDone);
  auto* packets_step = steps.at(static_cast<int>(Step::kPacketsConfiguration));
  ASSERT_TRUE(packets_step->isEnabled());
  packets_step->click();
  EXPECT_EQ(packets_step_spy.count(), 1);

  window_.SetCampaignControls(true, true, true, true);
  ASSERT_TRUE(start_btn->isEnabled());
  ASSERT_TRUE(pause_btn->isEnabled());
  ASSERT_TRUE(resume_btn->isEnabled());
  ASSERT_TRUE(stop_btn->isEnabled());

  start_btn->click();
  pause_btn->click();
  resume_btn->click();
  stop_btn->click();

  EXPECT_EQ(start_spy.count(), 1);
  EXPECT_EQ(pause_spy.count(), 1);
  EXPECT_EQ(resume_spy.count(), 1);
  EXPECT_EQ(stop_spy.count(), 1);
}

/**
 * ID: TC-MAIN-WIN-006
 * Objective: Verify starting and ending a campaign toggles control buttons and
 *   locks/unlocks the packets step while automatically creating, expanding,
 *   and updating the run log entry.
 *
 * Steps:
 *   1. Set `Step::kPacketsConfiguration` to `kDone` and call
 *      `SetPacketsText()` with two packet lines.
 *   2. Call `SetRunStatus("Running", "Running...")` and
 *      `SetCampaignControls(false, true, false, true)`.
 *   3. Expand the top-level item in `"run_tree"`.
 *   4. Call `SetRunStatus("Finished", "Done.")` and
 *      `SetCampaignControls(true, false, false, false)`.
 *
 * Expected Value:
 *   - While running, `"start"` and `Step::kPacketsConfiguration` are disabled,
 *     `"pause"` and `"stop"` are enabled, and `"run_tree"` adds 1 item with
 *     status `"Running"`.
 *   - Expanding the item populates 2 child steps.
 *   - When finished, `Step::kPacketsConfiguration` is re-enabled and the run
 *     tree item status updates to `"Finished"`.
 */
TEST_F(MainWindowTest, CampaignLifecycleAndAutoRunLog) {
  auto* start_btn = Button("start");
  auto* pause_btn = Button("pause");
  auto* stop_btn = Button("stop");
  auto* run_tree = Tree("run_tree");
  const QList<QPushButton*> steps = StepButtons();

  ASSERT_NE(start_btn, nullptr);
  ASSERT_NE(pause_btn, nullptr);
  ASSERT_NE(stop_btn, nullptr);
  ASSERT_NE(run_tree, nullptr);
  ASSERT_EQ(steps.size(), 5);

  auto* packets_step = steps.at(static_cast<int>(Step::kPacketsConfiguration));
  window_.SetStepState(Step::kPacketsConfiguration, StepState::kDone);
  window_.SetPacketsText(QString::fromUtf8("PKT 0x01,0x02\nPKT 0xAA,0xBB\n"));

  window_.SetRunStatus(QString::fromUtf8("Running"),
                       QString::fromUtf8("Running..."));
  window_.SetCampaignControls(false, true, false, true);

  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_TRUE(pause_btn->isEnabled());
  EXPECT_TRUE(stop_btn->isEnabled());
  EXPECT_FALSE(packets_step->isEnabled());
  ASSERT_EQ(run_tree->topLevelItemCount(), 1);
  EXPECT_EQ(run_tree->topLevelItem(0)->text(2), QString::fromUtf8("Running"));

  run_tree->topLevelItem(0)->setExpanded(true);
  EXPECT_EQ(run_tree->topLevelItem(0)->childCount(), 2);

  window_.SetRunStatus(QString::fromUtf8("Finished"),
                       QString::fromUtf8("Done."));
  window_.SetCampaignControls(true, false, false, false);

  EXPECT_TRUE(packets_step->isEnabled());
  EXPECT_EQ(run_tree->topLevelItem(0)->text(2), QString::fromUtf8("Finished"));
}

/**
 * ID: TC-MAIN-WIN-007
 * Objective: Verify the summary, progress, timing, devices, and event panels
 *   update correctly when their setter methods are called.
 *
 * Steps:
 *   1. Call `SetProgress(50, 200)`, `SetResults()` with `done = 1250`,
 *      `SetRunInfo()` with `name = "TestRun"`, and
 *      `SetTiming("00:00:30", "20 pkt/s")`.
 *   2. Call `SetDevice()` for `DeviceRole::kInjector` on `"COM3"` and
 *      `AppendEvent("ERROR", "App", "Failed")`.
 *
 * Expected Value:
 *   - `"progress_bar"` value is `25`, `"res_done"` is `"1,250"`, `"run_name"`
 *     is `"TestRun"`, and `"status_rate"` is `"Rate: 20 pkt/s"`.
 *   - The first `"devices_tree"` item shows `"COM3"` in column `1`, and
 *     `"event_tree"` has `3` top-level items.
 */
TEST_F(MainWindowTest, PanelsSmokeTest) {
  auto* bar =
      window_.findChild<QProgressBar*>(QString::fromUtf8("progress_bar"));
  auto* done_lbl = Label("res_done");
  auto* run_name = Label("run_name");
  auto* status_rate = Label("status_rate");
  auto* devices_tree = Tree("devices_tree");
  auto* event_tree = Tree("event_tree");

  ASSERT_NE(bar, nullptr);
  ASSERT_NE(done_lbl, nullptr);
  ASSERT_NE(run_name, nullptr);
  ASSERT_NE(status_rate, nullptr);
  ASSERT_NE(devices_tree, nullptr);
  ASSERT_NE(event_tree, nullptr);

  window_.SetProgress(50, 200);
  EXPECT_EQ(bar->value(), 25);

  Results results{};
  results.done = 1250;
  window_.SetResults(results);
  EXPECT_EQ(done_lbl->text(), QString::fromUtf8("1,250"));

  RunInfo info;
  info.name = QString::fromUtf8("TestRun");
  window_.SetRunInfo(info);
  EXPECT_EQ(run_name->text(), QString::fromUtf8("TestRun"));

  window_.SetTiming(QString::fromUtf8("00:00:30"),
                    QString::fromUtf8("20 pkt/s"));
  EXPECT_EQ(status_rate->text(), QString::fromUtf8("Rate: 20 pkt/s"));

  window_.SetDevice(DeviceRole::kInjector, QString::fromUtf8("COM3"),
                    QString::fromUtf8("Connected"),
                    QString::fromUtf8("Healthy"));
  EXPECT_EQ(devices_tree->topLevelItem(0)->text(1), QString::fromUtf8("COM3"));

  window_.AppendEvent(QString::fromUtf8("ERROR"), QString::fromUtf8("App"),
                      QString::fromUtf8("Failed"));
  EXPECT_EQ(event_tree->topLevelItemCount(), 3);
}

/**
 * ID: TC-MAIN-WIN-008
 * Objective: Verify closing `MainWindow` without an active run emits no
 *   signal, while clicking `"exit_run"` with a loaded run emits
 *   `ExitRunRequested` only when the confirmation dialog is accepted.
 *
 * Steps:
 *   1. Call `window_.close()` while no run is loaded.
 *   2. Call `window_.SetRunLoaded(true)`, schedule clicking the dialog button
 *      with `QMessageBox::AcceptRole`, and click `"exit_run"`.
 *   3. Schedule clicking `QMessageBox::RejectRole` and click `"exit_run"`
 *      again.
 *
 * Expected Value:
 *   - `window_.close()` returns `true` with `exit_spy.count() == 0`.
 *   - Accepting the prompt emits `ExitRunRequested` once
 *     (`exit_spy.count() == 1`); rejecting it leaves the count at `1`.
 */
TEST_F(MainWindowTest, ExitRun) {
  auto* exit_btn = Button("exit_run");
  ASSERT_NE(exit_btn, nullptr);
  QSignalSpy exit_spy(&window_, &MainWindow::ExitRunRequested);

  ASSERT_TRUE(window_.close());
  EXPECT_EQ(exit_spy.count(), 0);

  window_.SetRunLoaded(true);
  ASSERT_TRUE(exit_btn->isEnabled());

  ClickMessageBox(QMessageBox::AcceptRole);
  exit_btn->click();
  EXPECT_EQ(exit_spy.count(), 1);

  ClickMessageBox(QMessageBox::RejectRole);
  exit_btn->click();
  EXPECT_EQ(exit_spy.count(), 1);
}

}  // namespace
}  // namespace main_window
}  // namespace gui
}  // namespace stfuzz

// TODO(Nader): Add unit tests once remaining MainWindow features are
// implemented:
// - Protocol/layer (step 3) and network settings (step 4) signals.
// - Save run button and Run/Event log verbosity filtering.
