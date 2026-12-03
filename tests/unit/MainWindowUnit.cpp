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

  // Run name and path enabled, all other steps disabled
  EXPECT_TRUE(steps.at(0)->isEnabled());
  for (int i = 1; i < steps.size(); ++i) {
    EXPECT_FALSE(steps.at(i)->isEnabled());
  }
}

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
