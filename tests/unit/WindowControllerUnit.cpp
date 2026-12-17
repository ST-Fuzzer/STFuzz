#include <gtest/gtest.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QFile>
#include <QIODevice>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QObject>
#include <QPair>
#include <QPushButton>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <algorithm>
#include <chrono>
#include <functional>
#include <thread>

#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"
#include "gui/PacketsConfigWindow.hpp"
#include "gui/PreviewRunWindow.hpp"
#include "gui/RunNameAndPathWindow.hpp"
#include "gui/StartWindow.hpp"
#include "gui/WindowController.hpp"
#include "utils/ErrorCode.hpp"

using stfuzz::gui::devices_window::DevicesWindow;
using stfuzz::gui::main_window::MainWindow;
using stfuzz::gui::packets_config_window::PacketsConfigWindow;
using stfuzz::gui::preview_run_window::PreviewRunWindow;
using stfuzz::gui::preview_run_window::Section;
using stfuzz::gui::run_name_and_path_window::RunNameAndPathWindow;
using stfuzz::gui::start_window::StartWindow;
using stfuzz::gui::window_controller::WindowController;
using stfuzz::utils::ErrorCode;

namespace stfuzz {
namespace gui {
namespace window_controller {
namespace {

bool HasLabelContaining(QWidget* root, const QString& needle) {
  const auto labels = root->findChildren<QLabel*>();
  return std::any_of(labels.cbegin(), labels.cend(),
                     [&needle](const QLabel* label) {
                       return label->text().contains(needle);
                     });
}

QList<QPair<QString, bool>> SnapshotLabels(QWidget* root) {
  QList<QPair<QString, bool>> snapshot;
  for (QLabel* label : root->findChildren<QLabel*>()) {
    snapshot.append({label->text(), label->isVisible()});
  }
  return snapshot;
}

bool HasLineEditWithText(QWidget* root, const QString& expected) {
  const auto edits = root->findChildren<QLineEdit*>();
  return std::any_of(
      edits.cbegin(), edits.cend(),
      [&expected](const QLineEdit* edit) { return edit->text() == expected; });
}

bool WaitUntil(const std::function<bool()>& predicate,
               std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    QCoreApplication::processEvents();
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  QCoreApplication::processEvents();
  return predicate();
}

QLabel* FindStepStatus(const QList<QPushButton*>& step_buttons, int index) {
  if (index < 0 || index >= step_buttons.size()) {
    return nullptr;
  }
  return step_buttons.at(index)->findChild<QLabel*>(
      QString::fromUtf8("step_status"));
}

QTreeWidgetItem* FindDeviceRow(QWidget* main_window,
                               main_window::DeviceRole role) {
  auto* tree =
      main_window->findChild<QTreeWidget*>(QString::fromUtf8("devices_tree"));
  if (tree == nullptr) {
    return nullptr;
  }
  return tree->topLevelItem(static_cast<int>(role));
}

bool FindDeviceInfo(const QList<devices_window::DeviceInfo>& devices,
                    devices_window::DeviceRole role,
                    devices_window::DeviceInfo& out) {
  for (const devices_window::DeviceInfo& device : devices) {
    if (device.role == role) {
      out = device;
      return true;
    }
  }
  return false;
}

QString ExpectedPortText(const QString& port) {
  return port.isEmpty() ? QString::fromUtf8("\u2014") : port;
}

QString ExpectedLinkText(devices_window::LinkState link) {
  switch (link) {
    case devices_window::LinkState::kConnected:
      return QString::fromUtf8("Connected");
    case devices_window::LinkState::kNotConnected:
      return QString::fromUtf8("Not connected");
    case devices_window::LinkState::kNotUsed:
      return QString::fromUtf8("Not used");
    case devices_window::LinkState::kNotSelected:
      break;
  }
  return QString::fromUtf8("\u2014");
}

QString ExpectedHealthText(const devices_window::DeviceInfo& device) {
  if (device.link != devices_window::LinkState::kConnected) {
    return QString::fromUtf8("\u2014");
  }
  switch (device.health) {
    case devices_window::HealthState::kAlive:
      return QString::fromUtf8("Alive");
    case devices_window::HealthState::kNoResponse:
      return QString::fromUtf8("No response");
    case devices_window::HealthState::kUnknown:
      break;
  }
  return QString::fromUtf8("Unknown");
}

class WindowControllerTest : public ::testing::Test {
 protected:
  MainWindow main_window_;
  WindowController controller_{&main_window_};
};

TEST_F(WindowControllerTest, Initialization) {
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_EQ(controller_.main_window(), &main_window_);
}

TEST_F(WindowControllerTest, OpenWindowAndCloseWindow) {
  auto* dialog_window = new QDialog();

  ErrorCode result = controller_.ShowWindow(dialog_window);
  ASSERT_EQ(result, ErrorCode::kOk);
  EXPECT_TRUE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), dialog_window);

  dialog_window->close();

  EXPECT_FALSE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), nullptr);
}

TEST_F(WindowControllerTest, OpenMainWindow) {
  auto* dialog_window = new QDialog();

  auto result = controller_.ShowWindow(dialog_window);
  ASSERT_EQ(result, ErrorCode::kOk);
  EXPECT_TRUE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), dialog_window);

  result = controller_.OpenMainWindow();

  ASSERT_EQ(result, ErrorCode::kOk);
  EXPECT_TRUE(main_window_.isVisible());
  EXPECT_EQ(controller_.current_window(), nullptr);
}

TEST_F(WindowControllerTest, NewRunCompleteFlow) {
  auto* status_msg =
      main_window_.findChild<QLabel*>(QString::fromUtf8("status_message"));
  ASSERT_NE(status_msg, nullptr);
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Create or open a run to continue."));

  ASSERT_EQ(controller_.OpenStartWindow(), ErrorCode::kOk);
  auto* start_window = qobject_cast<StartWindow*>(controller_.current_window());
  ASSERT_NE(start_window, nullptr);
  EXPECT_EQ(start_window->isVisible(), true);

  emit start_window->NewRunRequested();

  auto* run_name_window =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(run_name_window, nullptr);
  EXPECT_EQ(run_name_window->isVisible(), true);

  emit run_name_window->ContinueRequested(QString::fromUtf8("TestRun"),
                                          QString::fromUtf8("C:/Runs"));
  auto* state_badge =
      main_window_.findChild<QLabel*>(QString::fromUtf8("state_badge"));
  ASSERT_NE(state_badge, nullptr);
  EXPECT_EQ(state_badge->text(), QString::fromUtf8("Not started"));
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Configure the devices to continue."));

  const QList<QPushButton*> step_buttons =
      main_window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  ASSERT_EQ(step_buttons.size(), 5);
  EXPECT_EQ(FindStepStatus(step_buttons, 0)->text(), QString::fromUtf8("Done"));
  EXPECT_NE(FindStepStatus(step_buttons, 1)->text(), QString::fromUtf8("Done"));

  auto* devices_window =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_window, nullptr);
  EXPECT_EQ(devices_window->isVisible(), true);

  emit devices_window->ContinueRequested();
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Configure the packets to continue."));
  EXPECT_NE(FindStepStatus(step_buttons, 4)->text(), QString::fromUtf8("Done"));

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);

  emit packets_win->DoneRequested(
      QString::fromUtf8("TxStart 0x0F 0x00 0x00 0x01 0x41 #1"));
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Connect the Injector and DUT to start."));
  EXPECT_EQ(FindStepStatus(step_buttons, 4)->text(), QString::fromUtf8("Done"));

  auto* preview_win =
      qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview_win, nullptr);
  EXPECT_EQ(preview_win->isVisible(), true);
  emit preview_win->ContinueWithoutStartingRequested();

  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());
}

TEST_F(WindowControllerTest, BackWardNavigation) {
  ASSERT_EQ(controller_.OpenStartWindow(), ErrorCode::kOk);
  auto* start_window = qobject_cast<StartWindow*>(controller_.current_window());
  ASSERT_NE(start_window, nullptr);
  EXPECT_EQ(start_window->isVisible(), true);

  emit start_window->NewRunRequested();

  auto* run_name_window =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(run_name_window, nullptr);
  EXPECT_EQ(run_name_window->isVisible(), true);

  emit run_name_window->ContinueRequested(QString::fromUtf8("TestRun"),
                                          QString::fromUtf8("C:/Runs"));

  auto* devices_window =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_window, nullptr);
  EXPECT_EQ(devices_window->isVisible(), true);

  emit devices_window->PreviousRequested();

  run_name_window =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(run_name_window, nullptr);
  EXPECT_EQ(run_name_window->isVisible(), true);
  const QList<QLineEdit*> edits = run_name_window->findChildren<QLineEdit*>();
  ASSERT_FALSE(edits.isEmpty());
  EXPECT_FALSE(edits.at(0)->isEnabled());

  emit run_name_window->OpenMainWindowRequested();

  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());

  emit main_window_.DevicesRequested();
  auto* devices_window_back =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_window_back, nullptr);
  emit devices_window_back->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->CancelRequested();

  EXPECT_NE(qobject_cast<DevicesWindow*>(controller_.current_window()),
            nullptr);
}

TEST_F(WindowControllerTest, PreviewWindowEditSections) {
  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  auto* preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview, nullptr);
  emit preview->EditRequested(Section::kRun);
  EXPECT_NE(qobject_cast<RunNameAndPathWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview, nullptr);
  emit preview->EditRequested(Section::kDevices);
  EXPECT_NE(qobject_cast<DevicesWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview, nullptr);
  emit preview->EditRequested(Section::kGeneration);
  EXPECT_NE(qobject_cast<PacketsConfigWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview, nullptr);
  emit preview->ContinueWithoutStartingRequested();
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview, nullptr);
  emit preview->OpenMainWindowRequested();
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());
}

TEST_F(WindowControllerTest, ExitRunRequestedClearsState) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* run_name_window =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(run_name_window, nullptr);
  emit run_name_window->ContinueRequested(QString::fromUtf8("TestRun"),
                                          QString::fromUtf8("C:/Runs"));

  auto* devices_window =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_window, nullptr);
  emit devices_window->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->DoneRequested(
      QString::fromUtf8("TxStart 0x0F 0x00 0x00 0x01 0x41 #1"));

  ASSERT_TRUE(main_window_.run_loaded());

  auto* new_run_btn =
      main_window_.findChild<QPushButton*>(QString::fromUtf8("new_run"));
  auto* open_run_btn =
      main_window_.findChild<QPushButton*>(QString::fromUtf8("open_run"));
  auto* run_packets =
      main_window_.findChild<QLabel*>(QString::fromUtf8("run_packets"));

  ASSERT_NE(new_run_btn, nullptr);
  ASSERT_NE(open_run_btn, nullptr);
  ASSERT_NE(run_packets, nullptr);

  EXPECT_FALSE(new_run_btn->isEnabled());
  EXPECT_FALSE(open_run_btn->isEnabled());

  emit main_window_.ExitRunRequested();

  EXPECT_FALSE(main_window_.run_loaded());
  auto* state_badge =
      main_window_.findChild<QLabel*>(QString::fromUtf8("state_badge"));
  ASSERT_NE(state_badge, nullptr);
  EXPECT_EQ(state_badge->text(), QString::fromUtf8("No run"));

  EXPECT_TRUE(new_run_btn->isEnabled());
  EXPECT_TRUE(open_run_btn->isEnabled());
  EXPECT_EQ(run_packets->text(), QString::fromUtf8("\u2014"));

  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  run_name_window =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(run_name_window, nullptr);
  const QList<QLineEdit*> edits = run_name_window->findChildren<QLineEdit*>();
  ASSERT_FALSE(edits.isEmpty());
  EXPECT_TRUE(edits.at(0)->isEnabled());
  EXPECT_FALSE(
      HasLineEditWithText(run_name_window, QString::fromUtf8("TestRun")));
  EXPECT_FALSE(
      HasLineEditWithText(run_name_window, QString::fromUtf8("C:/Runs")));

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  auto* preview_win =
      qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview_win, nullptr);
  EXPECT_FALSE(HasLabelContaining(preview_win, QString::fromUtf8("TestRun")));
  EXPECT_FALSE(HasLabelContaining(preview_win, QString::fromUtf8("C:/Runs")));
}

TEST_F(WindowControllerTest, NullMainWindow) {
  WindowController null_controller(nullptr);
  QDialog dialog;

  EXPECT_EQ(null_controller.ShowWindow(&dialog), ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenMainWindow(), ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenStartWindow(), ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenRunNameAndPathWindow(),
            ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenDevicesWindow(), ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenPacketsConfigWindow(),
            ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.OpenPreviewWindow(), ErrorCode::kNotInitialized);
  EXPECT_EQ(null_controller.current_window(), nullptr);
}

TEST_F(WindowControllerTest, ShowWindowWithNullptr) {
  ErrorCode result = controller_.ShowWindow(nullptr);
  EXPECT_EQ(result, ErrorCode::kInvalidArgument);
  EXPECT_EQ(controller_.current_window(), nullptr);
}

TEST_F(WindowControllerTest, ShowWindowSameDialogIsNoOp) {
  auto* dialog = new QDialog();
  ASSERT_EQ(controller_.ShowWindow(dialog), ErrorCode::kOk);

  EXPECT_EQ(controller_.ShowWindow(dialog), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), dialog);
  EXPECT_TRUE(dialog->isVisible());
}

TEST_F(WindowControllerTest, ShowWindowSwitchesFromPreviousToNewDialog) {
  auto* first = new QDialog();

  ASSERT_EQ(controller_.ShowWindow(first), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), first);
  EXPECT_TRUE(first->isVisible());

  auto* second = new QDialog();
  ASSERT_EQ(controller_.ShowWindow(second), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), second);
  EXPECT_TRUE(second->isVisible());
  EXPECT_FALSE(first->isVisible());
}

TEST_F(WindowControllerTest, DestroyingDialogResetsCurrentWindow) {
  auto* dialog = new QDialog();
  ASSERT_EQ(controller_.ShowWindow(dialog), ErrorCode::kOk);

  delete dialog;
  EXPECT_EQ(controller_.current_window(), nullptr);
}

TEST_F(WindowControllerTest, PacketsDoneWithEmptyTextKeepsPacketsPrompt) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);
  emit devices_win->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->DoneRequested(QString());

  EXPECT_NE(qobject_cast<PreviewRunWindow*>(controller_.current_window()),
            nullptr);
  auto* status_msg =
      main_window_.findChild<QLabel*>(QString::fromUtf8("status_message"));
  ASSERT_NE(status_msg, nullptr);
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Configure the packets to continue."));
  const QList<QPushButton*> step_buttons =
      main_window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  ASSERT_EQ(step_buttons.size(), 5);
  EXPECT_EQ(FindStepStatus(step_buttons, 4)->text(), QString::fromUtf8("Done"));
}

TEST_F(WindowControllerTest, ReContinuingDevicesKeepsPacketsStepDone) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);
  emit devices_win->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->DoneRequested(
      QString::fromUtf8("TxStart 0x0F 0x00 0x00 0x01 0x41 #1"));

  auto* preview_win =
      qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview_win, nullptr);
  emit preview_win->ContinueWithoutStartingRequested();

  emit main_window_.DevicesRequested();
  devices_win = qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);
  emit devices_win->ContinueRequested();

  const QList<QPushButton*> step_buttons =
      main_window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  ASSERT_EQ(step_buttons.size(), 5);
  EXPECT_EQ(FindStepStatus(step_buttons, 4)->text(), QString::fromUtf8("Done"));
}

TEST_F(WindowControllerTest, DevicesWindowIsPersistentAndEmitsOpenedOnce) {
  int opened_count = 0;
  DevicesWindow* opened_window = nullptr;
  QObject::connect(&controller_, &WindowController::DevicesWindowOpened,
                   &controller_, [&](DevicesWindow* window) {
                     ++opened_count;
                     opened_window = window;
                   });

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* first = qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(opened_count, 1);
  EXPECT_EQ(opened_window, first);

  first->close();
  QCoreApplication::processEvents();
  EXPECT_EQ(controller_.current_window(), nullptr);

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* second = qobject_cast<DevicesWindow*>(controller_.current_window());
  EXPECT_EQ(second, first);
  EXPECT_EQ(opened_count, 1);

  ASSERT_EQ(controller_.OpenMainWindow(), ErrorCode::kOk);
  QCoreApplication::processEvents();
  EXPECT_EQ(controller_.current_window(), nullptr);

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* third = qobject_cast<DevicesWindow*>(controller_.current_window());
  EXPECT_EQ(third, first);
  EXPECT_EQ(opened_count, 1);

  ASSERT_EQ(controller_.OpenPacketsConfigWindow(), ErrorCode::kOk);
  QCoreApplication::processEvents();
  ASSERT_NE(qobject_cast<PacketsConfigWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* fourth = qobject_cast<DevicesWindow*>(controller_.current_window());
  EXPECT_EQ(fourth, first);
  EXPECT_EQ(opened_count, 1);

  delete first;
  EXPECT_EQ(controller_.current_window(), nullptr);

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* recreated = qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(recreated, nullptr);
  EXPECT_EQ(opened_count, 2);
  EXPECT_EQ(opened_window, recreated);
}

TEST_F(WindowControllerTest, DevicesWindowSignalsUpdateDevicesOnMainWindow) {
  main_window_.SetRunLoaded(true);
  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);

  auto* injector_row =
      FindDeviceRow(&main_window_, main_window::DeviceRole::kInjector);
  auto* sniffer_row =
      FindDeviceRow(&main_window_, main_window::DeviceRole::kSniffer);
  ASSERT_NE(injector_row, nullptr);
  ASSERT_NE(sniffer_row, nullptr);

  auto seed_stale_device = [&] {
    main_window_.SetDevice(
        main_window::DeviceRole::kInjector, QString::fromUtf8("COM99"),
        QString::fromUtf8("Connected"), QString::fromUtf8("Alive"));
    ASSERT_EQ(injector_row->text(1), QString::fromUtf8("COM99"));
  };

  auto check_synced = [&](const char* trigger) {
    SCOPED_TRACE(trigger);
    const QList<devices_window::DeviceInfo> snapshot = devices_win->devices();
    devices_window::DeviceInfo injector;
    devices_window::DeviceInfo sniffer;
    EXPECT_TRUE(FindDeviceInfo(snapshot, devices_window::DeviceRole::kInjector,
                               injector));
    EXPECT_TRUE(FindDeviceInfo(snapshot, devices_window::DeviceRole::kSniffer,
                               sniffer));
    EXPECT_NE(injector.link, devices_window::LinkState::kConnected);
    EXPECT_EQ(injector_row->text(1), ExpectedPortText(injector.port));
    EXPECT_EQ(injector_row->text(2), ExpectedLinkText(injector.link));
    EXPECT_EQ(injector_row->text(3), ExpectedHealthText(injector));
    EXPECT_EQ(sniffer_row->text(2), ExpectedLinkText(sniffer.link));
  };

  seed_stale_device();
  emit devices_win->ContinueRequested();
  check_synced("ContinueRequested");

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  seed_stale_device();
  emit devices_win->PreviousRequested();
  check_synced("PreviousRequested");

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  seed_stale_device();
  emit devices_win->OpenMainWindowRequested();
  check_synced("OpenMainWindowRequested");

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  seed_stale_device();
  devices_win->close();
  QCoreApplication::processEvents();
  check_synced("finished");
}

TEST_F(WindowControllerTest,
       MonitorTimerDoesNotRefreshWithoutConnectedDevices) {
  main_window_.SetRunLoaded(true);
  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);

  int refresh_count = 0;
  QObject::connect(devices_win, &DevicesWindow::RefreshPortsRequested,
                   devices_win, [&] { ++refresh_count; });

  ASSERT_EQ(controller_.OpenMainWindow(), ErrorCode::kOk);
  main_window_.SetDevice(
      main_window::DeviceRole::kInjector, QString::fromUtf8("COM99"),
      QString::fromUtf8("Connected"), QString::fromUtf8("Alive"));

  auto* injector_row =
      FindDeviceRow(&main_window_, main_window::DeviceRole::kInjector);
  ASSERT_NE(injector_row, nullptr);
  ASSERT_EQ(injector_row->text(1), QString::fromUtf8("COM99"));

  ASSERT_TRUE(WaitUntil(
      [&] { return injector_row->text(1) != QString::fromUtf8("COM99"); },
      std::chrono::milliseconds(2500)));
  EXPECT_EQ(refresh_count, 0);
}

TEST_F(WindowControllerTest, OpenRunWithValidFolderOpensMainWindow) {
  QTemporaryDir temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  QFile db_file(temp_dir.filePath(QString::fromUtf8("results.db")));
  ASSERT_TRUE(db_file.open(QIODevice::WriteOnly));
  db_file.close();

  ASSERT_EQ(controller_.OpenStartWindow(), ErrorCode::kOk);
  auto* start_win = qobject_cast<StartWindow*>(controller_.current_window());
  ASSERT_NE(start_win, nullptr);

  emit start_win->OpenRunRequested(temp_dir.path());
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());

  ASSERT_EQ(controller_.OpenPacketsConfigWindow(), ErrorCode::kOk);
  emit main_window_.OpenRunRequested(temp_dir.path());
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());
}

TEST_F(WindowControllerTest,
       OpenRunWithInvalidFolderOnStartWindowCallsShowInvalidRun) {
  QTemporaryDir temp_dir;
  ASSERT_TRUE(temp_dir.isValid());

  ASSERT_EQ(controller_.OpenStartWindow(), ErrorCode::kOk);
  auto* start_win = qobject_cast<StartWindow*>(controller_.current_window());
  ASSERT_NE(start_win, nullptr);

  const auto before = SnapshotLabels(start_win);
  emit start_win->OpenRunRequested(temp_dir.path());

  EXPECT_EQ(controller_.current_window(), start_win);
  EXPECT_EQ(main_window_.findChild<QMessageBox*>(), nullptr);
  EXPECT_NE(SnapshotLabels(start_win), before);
}

TEST_F(WindowControllerTest,
       OpenRunWithInvalidFolderOutsideStartWindowShowsWarning) {
  QTemporaryDir temp_dir;
  ASSERT_TRUE(temp_dir.isValid());

  bool saw_warning = false;
  QString title;
  QString text;
  QTimer::singleShot(0, &main_window_, [&] {
    auto* box = main_window_.findChild<QMessageBox*>();
    if (box == nullptr) {
      box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    }
    if (box != nullptr) {
      saw_warning = true;
      title = box->windowTitle();
      text = box->text();
      box->close();
    }
  });

  emit main_window_.OpenRunRequested(temp_dir.path());

  EXPECT_TRUE(saw_warning);
  EXPECT_EQ(title, QString::fromUtf8("Open run"));
  EXPECT_TRUE(text.contains(QString::fromUtf8("results.db")));
}

TEST_F(WindowControllerTest, PacketsDoneEmitsSignalAndUpdatesPacketsSummary) {
  QString emitted_text;
  int emit_count = 0;
  QObject::connect(&controller_, &WindowController::PacketsTextChanged,
                   &controller_, [&](const QString& text) {
                     emitted_text = text;
                     ++emit_count;
                   });

  auto* run_packets =
      main_window_.findChild<QLabel*>(QString::fromUtf8("run_packets"));
  ASSERT_NE(run_packets, nullptr);

  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  ASSERT_EQ(controller_.OpenPacketsConfigWindow(), ErrorCode::kOk);
  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  const QString whitespace = QString::fromUtf8("   \n\t\n  ");
  emit packets_win->DoneRequested(whitespace);
  EXPECT_EQ(emit_count, 1);
  EXPECT_EQ(emitted_text, whitespace);
  EXPECT_EQ(run_packets->text(), QString::fromUtf8("\u2014"));

  ASSERT_EQ(controller_.OpenPacketsConfigWindow(), ErrorCode::kOk);
  packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  const QString single = QString::fromUtf8("CMD_1");
  emit packets_win->DoneRequested(single);
  EXPECT_EQ(emit_count, 2);
  EXPECT_EQ(emitted_text, single);
  EXPECT_EQ(run_packets->text(), QString::fromUtf8("1 packet"));

  ASSERT_EQ(controller_.OpenPacketsConfigWindow(), ErrorCode::kOk);
  packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  const QString multi = QString::fromUtf8("  CMD_1  \n\n   \nCMD_2\nCMD_3\n");
  emit packets_win->DoneRequested(multi);
  EXPECT_EQ(emit_count, 3);
  EXPECT_EQ(emitted_text, multi);
  EXPECT_EQ(run_packets->text(), QString::fromUtf8("3 packets"));
}

TEST_F(WindowControllerTest, MainWindowAndStartWindowDirectSignals) {
  emit main_window_.RunNameAndPathRequested();
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  const QList<QLineEdit*> edits = name_win->findChildren<QLineEdit*>();
  ASSERT_FALSE(edits.isEmpty());
  EXPECT_TRUE(edits.at(0)->isEnabled());

  emit main_window_.PacketsRequested();
  EXPECT_NE(qobject_cast<PacketsConfigWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenStartWindow(), ErrorCode::kOk);
  auto* start_win = qobject_cast<StartWindow*>(controller_.current_window());
  ASSERT_NE(start_win, nullptr);
  emit start_win->OpenMainWindowRequested();
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());
}

TEST_F(WindowControllerTest,
       RunNameWindowEditableBeforeLoadAndPopulatedInViewOnlyMode) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  QList<QLineEdit*> edits = name_win->findChildren<QLineEdit*>();
  ASSERT_FALSE(edits.isEmpty());
  EXPECT_TRUE(edits.at(0)->isEnabled());

  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));
  ASSERT_TRUE(main_window_.run_loaded());

  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  name_win = qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  edits = name_win->findChildren<QLineEdit*>();
  ASSERT_FALSE(edits.isEmpty());
  EXPECT_FALSE(edits.at(0)->isEnabled());
  EXPECT_TRUE(HasLineEditWithText(name_win, QString::fromUtf8("TestRun")));
  EXPECT_TRUE(HasLineEditWithText(name_win, QString::fromUtf8("C:/Runs")));
}

TEST_F(WindowControllerTest, PreviewWindowDisplaysRunInfo) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  ASSERT_NE(name_win, nullptr);
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  auto* preview_win =
      qobject_cast<PreviewRunWindow*>(controller_.current_window());
  ASSERT_NE(preview_win, nullptr);
  EXPECT_TRUE(HasLabelContaining(preview_win, QString::fromUtf8("TestRun")));
  EXPECT_TRUE(HasLabelContaining(preview_win, QString::fromUtf8("C:/Runs")));
}

TEST_F(WindowControllerTest, UpdateRunStatusIsNoOpWhenNoRunLoaded) {
  auto* state_badge =
      main_window_.findChild<QLabel*>(QString::fromUtf8("state_badge"));
  auto* status_msg =
      main_window_.findChild<QLabel*>(QString::fromUtf8("status_message"));
  ASSERT_NE(state_badge, nullptr);
  ASSERT_NE(status_msg, nullptr);

  const QString initial_badge = state_badge->text();
  const QString initial_msg = status_msg->text();

  ASSERT_EQ(controller_.OpenDevicesWindow(), ErrorCode::kOk);
  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);
  emit devices_win->ContinueRequested();

  EXPECT_EQ(state_badge->text(), initial_badge);
  EXPECT_EQ(status_msg->text(), initial_msg);

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);
  emit packets_win->DoneRequested(QString::fromUtf8("CMD_1"));

  EXPECT_EQ(state_badge->text(), initial_badge);
  EXPECT_EQ(status_msg->text(), initial_msg);
}

}  // namespace
}  // namespace window_controller
}  // namespace gui
}  // namespace stfuzz

// TODO(Nader): Add remaining integration tests once future WindowController
// flows are implemented:
// - OpenRun flow and all its associated state transitions.
// - Edit -> Devices flow from PreviewRunWindow with mocked Injector and DUT
// connections.
// - Protocol & Layer and Network configuration flows and state updates.
