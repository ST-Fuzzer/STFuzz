// testing for window controller

#include <gtest/gtest.h>

#include <QApplication>
#include <QDialog>
#include <QWidget>

#include "gui/windowcontroller.hpp"

using stfuzz::gui::window_controller::WindowController;
using stfuzz::utils::ErrorCode;

class WindowControllerTest : public ::testing::Test {
 protected:
  QWidget main_window_;
  WindowController controller_{&main_window_};
};

TEST_F(WindowControllerTest, Inilization) {
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_EQ(controller_.main_window(), &main_window_);
}

TEST_F(WindowControllerTest, OpenMainWindowClosesActiveDialog) {
  QDialog* dialog_window = new QDialog();

  ErrorCode result = controller_.ShowWindow(dialog_window);
  EXPECT_EQ(result, ErrorCode::kOk);
  EXPECT_TRUE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), dialog_window);

  EXPECT_EQ(controller_.OpenMainWindow(), ErrorCode::kOk);
  EXPECT_FALSE(dialog_window->isVisible());
  EXPECT_TRUE(main_window_.isVisible());
  EXPECT_EQ(controller_.current_window(), nullptr);
}

TEST_F(WindowControllerTest, ShowWindowWithNullptr) {
  ErrorCode result = controller_.ShowWindow(nullptr);
  EXPECT_EQ(result, ErrorCode::kInvalidArgument);
  EXPECT_EQ(controller_.current_window(), nullptr);
}

// Test that closing the dialog (x button) shows the main window
TEST_F(WindowControllerTest, ClosingDialogResetsCurrentWindow) {
  QDialog* dialog_window = new QDialog();

  EXPECT_EQ(controller_.OpenMainWindow(), ErrorCode::kOk);

  EXPECT_EQ(controller_.ShowWindow(dialog_window), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), dialog_window);
  EXPECT_TRUE(dialog_window->isVisible());

  dialog_window->close();

  EXPECT_FALSE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_TRUE(main_window_.isVisible());
}

// Test that closing the dialog before showing the main window
TEST_F(WindowControllerTest, ClosingDialogBeforeOpeningMainWindow) {
  QDialog* dialog_window = new QDialog();

  EXPECT_FALSE(main_window_.isVisible());
  EXPECT_EQ(controller_.ShowWindow(dialog_window), ErrorCode::kOk);
  EXPECT_TRUE(dialog_window->isVisible());

  dialog_window->close();

  EXPECT_FALSE(dialog_window->isVisible());
  EXPECT_EQ(controller_.current_window(), nullptr);
  EXPECT_FALSE(main_window_.isVisible());
}

// Test that destroying the dialog resets the current window
TEST_F(WindowControllerTest, DestroyingDialogResetsCurrentWindow) {
  QDialog* dialog_window = new QDialog();

  EXPECT_EQ(controller_.ShowWindow(dialog_window), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), dialog_window);

  delete dialog_window;
  EXPECT_EQ(controller_.current_window(), nullptr);
}

// null main window test
TEST_F(WindowControllerTest, ClosingDialogWithNullMainWindowDoesNotCrash) {
  WindowController null_controller(nullptr);
  QDialog* dialog_window = new QDialog();

  EXPECT_EQ(null_controller.ShowWindow(dialog_window),
            ErrorCode::kNotInitialized);
  dialog_window->reject();

  EXPECT_EQ(null_controller.current_window(), nullptr);
}

TEST_F(WindowControllerTest, ShowWindowSwitchesFromPreviousToNewDialog) {
  QDialog* first_dialog = new QDialog();
  QDialog* second_dialog = new QDialog();

  EXPECT_EQ(controller_.ShowWindow(first_dialog), ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), first_dialog);
  EXPECT_TRUE(first_dialog->isVisible());
  EXPECT_EQ(first_dialog->parentWidget(), &main_window_);

  ErrorCode result = controller_.ShowWindow(second_dialog);
  EXPECT_EQ(result, ErrorCode::kOk);
  EXPECT_EQ(controller_.current_window(), second_dialog);
  EXPECT_TRUE(second_dialog->isVisible());
  EXPECT_FALSE(first_dialog->isVisible());
  EXPECT_EQ(second_dialog->parentWidget(), &main_window_);
}
