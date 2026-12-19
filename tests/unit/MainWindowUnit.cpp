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
  QTimer::singleShot(0, [role] {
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

  // Add an old entry first to verify starting a campaign clears the run log.
  window_.AppendTest(QString::fromUtf8("1"), QString::fromUtf8("Passed"));
  ASSERT_EQ(run_tree->topLevelItemCount(), 1);

  // Starting campaign locks Packets step and clears previous run log entries.
  window_.SetRunStatus(QString::fromUtf8("Running"),
                       QString::fromUtf8("Running..."));
  window_.SetCampaignControls(false, true, false, true);

  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_TRUE(pause_btn->isEnabled());
  EXPECT_TRUE(stop_btn->isEnabled());
  EXPECT_FALSE(packets_step->isEnabled());
  EXPECT_EQ(run_tree->topLevelItemCount(), 0);

  // Ending campaign unlocks Packets step.
  window_.SetRunStatus(QString::fromUtf8("Finished"),
                       QString::fromUtf8("Done."));
  window_.SetCampaignControls(true, false, false, false);

  EXPECT_TRUE(packets_step->isEnabled());
}

TEST_F(MainWindowTest, RunLogAppendExpandAndClear) {
  auto* run_tree = Tree("run_tree");
  auto* count_label = Label("run_log_count");
  auto* empty_label = Label("run_log_empty");
  ASSERT_NE(run_tree, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(empty_label, nullptr);

  EXPECT_EQ(run_tree->topLevelItemCount(), 0);
  EXPECT_FALSE(empty_label->isHidden());

  TestRecord record;
  record.number = QString::fromUtf8("1");
  record.status = QString::fromUtf8("Passed");

  TestStep step1;
  step1.sent.bytes = QByteArray::fromHex("0C0108");
  step1.show_response = true;
  step1.has_response = true;
  step1.response.bytes = QByteArray::fromHex("0102");

  TestStep step2;
  step2.sent.bytes = QByteArray::fromHex("AABB");
  step2.show_response = true;
  step2.has_response = false;

  record.steps.push_back(step1);
  record.steps.push_back(step2);

  window_.AppendTest(record);

  ASSERT_EQ(run_tree->topLevelItemCount(), 1);
  EXPECT_TRUE(count_label->text().contains(QString::fromUtf8("1")));
  EXPECT_TRUE(empty_label->isHidden());

  // Expanding the row populates its step children and their packet details.
  auto* item = run_tree->topLevelItem(0);
  item->setExpanded(true);
  ASSERT_EQ(item->childCount(), 2);
  EXPECT_EQ(item->child(0)->childCount(), 2);
  EXPECT_EQ(item->child(1)->childCount(), 2);

  window_.ClearRunLog();

  EXPECT_EQ(run_tree->topLevelItemCount(), 0);
  EXPECT_TRUE(count_label->text().contains(QString::fromUtf8("0")));
  EXPECT_FALSE(empty_label->isHidden());
}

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
  EXPECT_EQ(event_tree->topLevelItemCount(), 1);
}

TEST_F(MainWindowTest, EventLogVerbosityShowsOnlyProblems) {
  auto* tree = window_.findChild<QTreeWidget*>(QString::fromUtf8("event_tree"));
  auto* verbosity =
      window_.findChild<QWidget*>(QString::fromUtf8("event_verbosity"));
  auto* count = Label("event_log_count");
  ASSERT_NE(tree, nullptr);
  ASSERT_NE(verbosity, nullptr);
  ASSERT_NE(count, nullptr);
  const int base = tree->topLevelItemCount();

  window_.AppendEvent(QString::fromUtf8("INFO"), QString::fromUtf8("App"),
                      QString::fromUtf8("Started"));
  window_.AppendEvent(QString::fromUtf8("ERROR"), QString::fromUtf8("App"),
                      QString::fromUtf8("Failed"));
  verbosity->setProperty("currentIndex", 1);
  EXPECT_TRUE(tree->topLevelItem(base)->isHidden());
  EXPECT_FALSE(tree->topLevelItem(base + 1)->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("1 entries"));

  window_.AppendEvent(QString::fromUtf8("INFO"), QString::fromUtf8("App"),
                      QString::fromUtf8("Later"));
  EXPECT_TRUE(tree->topLevelItem(base + 2)->isHidden());

  verbosity->setProperty("currentIndex", 0);
  EXPECT_FALSE(tree->topLevelItem(base)->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("%1 entries").arg(base + 3));
}

TEST_F(MainWindowTest, RunLogVerbosityShowsOnlyProblemTests) {
  auto* tree = window_.findChild<QTreeWidget*>(QString::fromUtf8("run_tree"));
  auto* verbosity =
      window_.findChild<QWidget*>(QString::fromUtf8("run_verbosity"));
  auto* count = Label("run_log_count");
  ASSERT_NE(tree, nullptr);
  ASSERT_NE(verbosity, nullptr);
  ASSERT_NE(count, nullptr);

  window_.AppendTest(QString::fromUtf8("1"), QString::fromUtf8("Response"));
  window_.AppendTest(QString::fromUtf8("2"), QString::fromUtf8("Timeout"));
  verbosity->setProperty("currentIndex", 1);
  EXPECT_FALSE(tree->topLevelItem(0)->isHidden());
  EXPECT_TRUE(tree->topLevelItem(1)->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("1 entries"));

  verbosity->setProperty("currentIndex", 0);
  EXPECT_FALSE(tree->topLevelItem(1)->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("2 entries"));
}

TEST_F(MainWindowTest, RunLogVerbosityFiltersStepsByStepStatus) {
  auto* tree = window_.findChild<QTreeWidget*>(QString::fromUtf8("run_tree"));
  auto* verbosity =
      window_.findChild<QWidget*>(QString::fromUtf8("run_verbosity"));
  auto* count = Label("run_log_count");
  ASSERT_NE(tree, nullptr);
  ASSERT_NE(verbosity, nullptr);
  ASSERT_NE(count, nullptr);

  TestStep good;
  good.sent.bytes = QByteArray::fromHex("0102");
  good.status = QString::fromUtf8("Response");
  TestStep bad = good;
  bad.status = QString::fromUtf8("Timeout");

  TestRecord mixed;
  mixed.number = QString::fromUtf8("1");
  mixed.status = QString::fromUtf8("Timeout");
  mixed.steps.push_back(good);
  mixed.steps.push_back(bad);
  window_.AppendTest(mixed);

  TestRecord clean;
  clean.number = QString::fromUtf8("2");
  clean.status = QString::fromUtf8("Response");
  clean.steps.push_back(good);
  window_.AppendTest(clean);

  verbosity->setProperty("currentIndex", 1);
  EXPECT_TRUE(tree->topLevelItem(0)->isHidden());
  auto* item = tree->topLevelItem(1);
  EXPECT_FALSE(item->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("1 entries"));

  item->setExpanded(true);
  ASSERT_EQ(item->childCount(), 2);
  EXPECT_TRUE(item->child(0)->isHidden());
  EXPECT_FALSE(item->child(1)->isHidden());

  verbosity->setProperty("currentIndex", 0);
  EXPECT_FALSE(tree->topLevelItem(0)->isHidden());
  EXPECT_FALSE(item->child(0)->isHidden());
  EXPECT_EQ(count->text(), QString::fromUtf8("2 entries"));
}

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
