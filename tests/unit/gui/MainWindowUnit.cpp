/**
 * File: MainWindowUnit.cpp
 * Test Suite: `MainWindowTest`
 * Target: `stfuzz::gui::main_window::MainWindow`
 * Description: Unit tests verifying `MainWindow` initialization, step state
 *   transitions, run load/unload control toggles, status badge and bar
 *   updates, navigation button signals, and exit-run confirmation flow.
 */

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qpushbutton.h>
#include <gtest/gtest.h>

#include "gui/MainWindow.hpp"

namespace stfuzz {
namespace gui {
namespace main_window {
namespace {

class MainWindowTest : public ::testing::Test {
 protected:
  [[nodiscard]] QPushButton* NewRunButton() const {
    return window_.findChild<QPushButton*>(QString::fromUtf8("new_run"));
  }

  [[nodiscard]] QPushButton* OpenRunButton() const {
    return window_.findChild<QPushButton*>(QString::fromUtf8("open_run"));
  }

  [[nodiscard]] QPushButton* ExitRunButton() const {
    return window_.findChild<QPushButton*>(QString::fromUtf8("exit_run"));
  }

  [[nodiscard]] QList<QPushButton*> StepButtons() const {
    return window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  }

  [[nodiscard]] QLabel* StateBadge() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("state_badge"));
  }

  [[nodiscard]] QLabel* StatusMessage() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("status_message"));
  }

  [[nodiscard]] QLabel* StatusBarState() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("status_state"));
  }

  MainWindow window_;
};

/**
 * ID: TC-MAIN-WIN-001
 * Objective: Verify a newly constructed `MainWindow` starts with no active
 *   run loaded, enables `"New Run"`, `"Open Run"`, and the first step button,
 *   and disables `"Exit Run"` and all subsequent step buttons.
 *
 * Steps:
 *   1. Inspect `window_.run_loaded()`, `NewRunButton()`, `OpenRunButton()`,
 *      `ExitRunButton()`, and the 5 `StepButtons()` on a default `MainWindow`.
 *
 * Expected Value:
 *   - `run_loaded()` is `false`; `new_run`, `open_run`, and `steps.at(0)` are
 *     enabled, while `exit_run` and `steps.at(1..4)` are disabled.
 */
TEST_F(MainWindowTest, Initialization) {
  auto* new_btn = NewRunButton();
  auto* open_btn = OpenRunButton();
  auto* exit_btn = ExitRunButton();
  const QList<QPushButton*> steps = StepButtons();

  ASSERT_NE(new_btn, nullptr);
  ASSERT_NE(open_btn, nullptr);
  ASSERT_NE(exit_btn, nullptr);
  ASSERT_EQ(steps.size(), 5);

  EXPECT_FALSE(window_.run_loaded());
  EXPECT_TRUE(new_btn->isEnabled());
  EXPECT_TRUE(open_btn->isEnabled());
  EXPECT_FALSE(exit_btn->isEnabled());

  EXPECT_TRUE(steps.at(0)->isEnabled());
  for (int i = 1; i < steps.size(); ++i) {
    EXPECT_FALSE(steps.at(i)->isEnabled());
  }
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
 *   - `kNotDone` enables `steps.at(1)` with status `"Not done"`; `kDone` keeps
 *     it enabled with `"Done"`; `kLocked` disables it with `"Locked"`.
 */
TEST_F(MainWindowTest, SetStepState) {
  const QList<QPushButton*> steps = StepButtons();
  ASSERT_EQ(steps.size(), 5);

  window_.SetStepState(Step::kDevices, StepState::kNotDone);
  EXPECT_TRUE(steps.at(1)->isEnabled());
  auto* status_1 =
      steps.at(1)->findChild<QLabel*>(QString::fromUtf8("step_status"));
  ASSERT_NE(status_1, nullptr);
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Not done"));

  window_.SetStepState(Step::kDevices, StepState::kDone);
  EXPECT_TRUE(steps.at(1)->isEnabled());
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Done"));

  window_.SetStepState(Step::kDevices, StepState::kLocked);
  EXPECT_FALSE(steps.at(1)->isEnabled());
  EXPECT_EQ(status_1->text(), QString::fromUtf8("Locked"));
}

/**
 * ID: TC-MAIN-WIN-003
 * Objective: Verify `SetRunLoaded()` toggles toolbar run actions (`new_run`,
 *   `open_run`, `exit_run`) and resets step button enablement when unloading a
 *   run.
 *
 * Steps:
 *   1. Mark `Step::kDevices` as `kDone` and call `window_.SetRunLoaded(true)`.
 *   2. Call `window_.SetRunLoaded(false)`.
 *
 * Expected Value:
 *   - With `true`, `run_loaded()` is `true`, `new_run` and `open_run` are
 *     disabled, `exit_run` is enabled, and `steps.at(1)` remains enabled; with
 *     `false`, `run_loaded()` is `false`, `new_run`, `open_run`, and
 *     `steps.at(0)` are enabled, and `exit_run` and `steps.at(1..4)` are
 *     disabled.
 */
TEST_F(MainWindowTest, SetRunLoaded) {
  auto* new_btn = NewRunButton();
  auto* open_btn = OpenRunButton();
  auto* exit_btn = ExitRunButton();
  const QList<QPushButton*> steps = StepButtons();
  ASSERT_NE(new_btn, nullptr);
  ASSERT_NE(open_btn, nullptr);
  ASSERT_NE(exit_btn, nullptr);
  ASSERT_EQ(steps.size(), 5);

  window_.SetStepState(Step::kDevices, StepState::kDone);
  window_.SetRunLoaded(true);

  EXPECT_TRUE(window_.run_loaded());
  EXPECT_FALSE(new_btn->isEnabled());
  EXPECT_FALSE(open_btn->isEnabled());
  EXPECT_TRUE(exit_btn->isEnabled());
  EXPECT_TRUE(steps.at(1)->isEnabled());

  window_.SetRunLoaded(false);

  EXPECT_FALSE(window_.run_loaded());
  EXPECT_TRUE(new_btn->isEnabled());
  EXPECT_TRUE(open_btn->isEnabled());
  EXPECT_FALSE(exit_btn->isEnabled());
  EXPECT_TRUE(steps.at(0)->isEnabled());
  for (int i = 1; i < steps.size(); ++i) {
    EXPECT_FALSE(steps.at(i)->isEnabled());
  }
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
 *   - `StateBadge()` displays `"Ready"`, `StatusMessage()` displays
 *     `"All required steps configured."`, and `StatusBarState()` displays
 *     `"State: Ready"`.
 */
TEST_F(MainWindowTest, SetRunStatus) {
  auto* badge = StateBadge();
  auto* message = StatusMessage();
  auto* bar_state = StatusBarState();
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
 * Objective: Verify clicking `NewRunButton()` and enabled wizard step
 *   buttons emits their corresponding navigation signals.
 *
 * Steps:
 *   1. Attach `QSignalSpy` instances to `NewRunRequested`,
 *      `RunNameAndPathRequested`, `DevicesRequested`, and `PacketsRequested`.
 *   2. Click `NewRunButton()` and `steps.at(0)`, then unlock and click
 *      `steps.at(1)` (`kDevices`) and `steps.at(4)` (`kPacketsConfiguration`).
 *
 * Expected Value:
 *   - Each of the four signals is emitted exactly once (`count() == 1`).
 */
TEST_F(MainWindowTest, ButtonSignals) {
  auto* new_btn = NewRunButton();
  const QList<QPushButton*> steps = StepButtons();
  ASSERT_NE(new_btn, nullptr);
  ASSERT_EQ(steps.size(), 5);

  QSignalSpy new_run_spy(&window_, &MainWindow::NewRunRequested);
  QSignalSpy run_step_spy(&window_, &MainWindow::RunNameAndPathRequested);
  QSignalSpy devices_step_spy(&window_, &MainWindow::DevicesRequested);
  QSignalSpy packets_step_spy(&window_, &MainWindow::PacketsRequested);

  new_btn->click();
  EXPECT_EQ(new_run_spy.count(), 1);

  steps.at(0)->click();
  EXPECT_EQ(run_step_spy.count(), 1);

  window_.SetStepState(Step::kDevices, StepState::kNotDone);
  steps.at(1)->click();
  EXPECT_EQ(devices_step_spy.count(), 1);

  window_.SetStepState(Step::kPacketsConfiguration, StepState::kNotDone);
  steps.at(4)->click();
  EXPECT_EQ(packets_step_spy.count(), 1);
}

/**
 * ID: TC-MAIN-WIN-006
 * Objective: Verify closing `MainWindow` without an active run succeeds
 *   without emitting `ExitRunRequested`, whereas clicking `"Exit Run"` with a
 *   loaded run prompts for confirmation and emits `ExitRunRequested` once
 *   accepted.
 *
 * Steps:
 *   1. Call `window_.close()` while no run is loaded.
 *   2. Call `window_.SetRunLoaded(true)`, schedule confirmation of the active
 *      `QMessageBox`, and click `ExitRunButton()`.
 *
 * Expected Value:
 *   - `window_.close()` returns `true` with `exit_spy.count() == 0`; after
 *     confirming the prompt on `"Exit Run"`, `ExitRunRequested` is emitted
 *     once (`exit_spy.count() == 1`).
 */
TEST_F(MainWindowTest, ExitRun) {
  auto* exit_btn = ExitRunButton();
  ASSERT_NE(exit_btn, nullptr);

  QSignalSpy exit_spy(&window_, &MainWindow::ExitRunRequested);

  EXPECT_TRUE(window_.close());
  EXPECT_EQ(exit_spy.count(), 0);

  window_.SetRunLoaded(true);
  QTimer::singleShot(0, []() {
    for (QWidget* widget : QApplication::topLevelWidgets()) {
      if (auto* box = qobject_cast<QMessageBox*>(widget)) {
        if (box->isVisible() && box->defaultButton() != nullptr) {
          box->defaultButton()->click();
        }
      }
    }
  });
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
// - Execution toolbar buttons (Start, Pause, Resume, Stop, Save run).
// - Devices & health tree, Results summary, Run info, Progress bar, and
// Run/Event logs updates.
