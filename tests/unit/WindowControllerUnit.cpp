// testing for window controller
#include <gtest/gtest.h>

#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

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

class WindowControllerTest : public ::testing::Test {
 protected:
  MainWindow main_window_;
  WindowController controller_{&main_window_};
};
/*happy results*/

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

  auto* devices_window =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_window, nullptr);
  EXPECT_EQ(devices_window->isVisible(), true);

  emit devices_window->ContinueRequested();
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Configure the packets to continue."));

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  ASSERT_NE(packets_win, nullptr);

  emit packets_win->DoneRequested(
      QString::fromUtf8("TxStart 0x0F 0x00 0x00 0x01 0x41 #1"));
  EXPECT_EQ(status_msg->text(),
            QString::fromUtf8("Connect the Injector and DUT to start."));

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
  for (auto* edit : run_name_window->findChildren<QLineEdit*>()) {
    EXPECT_FALSE(edit->isEnabled());
  }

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

  // Edit -> Devices
  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  emit preview->EditRequested(Section::kDevices);
  EXPECT_NE(qobject_cast<DevicesWindow*>(controller_.current_window()),
            nullptr);

  // Edit -> Generation (Packets)
  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  emit preview->EditRequested(Section::kGeneration);
  EXPECT_NE(qobject_cast<PacketsConfigWindow*>(controller_.current_window()),
            nullptr);

  ASSERT_EQ(controller_.OpenPreviewWindow(), ErrorCode::kOk);
  preview = qobject_cast<PreviewRunWindow*>(controller_.current_window());
  emit preview->ContinueWithoutStartingRequested();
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

  ASSERT_NE(new_run_btn, nullptr);
  ASSERT_NE(open_run_btn, nullptr);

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
}
/*Error results*/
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
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  emit devices_win->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  emit packets_win->DoneRequested(QString());

  EXPECT_NE(qobject_cast<PreviewRunWindow*>(controller_.current_window()),
            nullptr);
}

TEST_F(WindowControllerTest, ReContinuingDevicesKeepsPacketsStepDone) {
  ASSERT_EQ(controller_.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  auto* name_win =
      qobject_cast<RunNameAndPathWindow*>(controller_.current_window());
  emit name_win->ContinueRequested(QString::fromUtf8("TestRun"),
                                   QString::fromUtf8("C:/Runs"));

  auto* devices_win =
      qobject_cast<DevicesWindow*>(controller_.current_window());
  emit devices_win->ContinueRequested();

  auto* packets_win =
      qobject_cast<PacketsConfigWindow*>(controller_.current_window());
  emit packets_win->DoneRequested(
      QString::fromUtf8("TxStart 0x0F 0x00 0x00 0x01 0x41 #1"));

  auto* preview_win =
      qobject_cast<PreviewRunWindow*>(controller_.current_window());
  emit preview_win->ContinueWithoutStartingRequested();

  emit main_window_.DevicesRequested();
  devices_win = qobject_cast<DevicesWindow*>(controller_.current_window());
  ASSERT_NE(devices_win, nullptr);
  emit devices_win->ContinueRequested();

  const QList<QPushButton*> step_buttons =
      main_window_.findChildren<QPushButton*>(QString::fromUtf8("step"));
  ASSERT_EQ(step_buttons.size(), 5);
  auto* packets_status =
      step_buttons.at(4)->findChild<QLabel*>(QString::fromUtf8("step_status"));
  ASSERT_NE(packets_status, nullptr);
  EXPECT_EQ(packets_status->text(), QString::fromUtf8("Done"));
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
