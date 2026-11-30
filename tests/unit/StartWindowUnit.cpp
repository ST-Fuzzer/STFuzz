#include <gtest/gtest.h>

#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>

#include "gui/StartWindow.hpp"

namespace stfuzz {
namespace gui {
namespace start_window {
namespace {

class StartWindowTest : public ::testing::Test {
 protected:
  StartWindow window_;
};

TEST_F(StartWindowTest, InitialState) {
  auto* new_run_btn =
      window_.findChild<QPushButton*>(QString::fromUtf8("new_run"));
  auto* open_run_btn =
      window_.findChild<QPushButton*>(QString::fromUtf8("open_run"));
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));

  ASSERT_NE(new_run_btn, nullptr);
  ASSERT_NE(open_run_btn, nullptr);
  ASSERT_NE(error_label, nullptr);

  EXPECT_TRUE(new_run_btn->isEnabled());
  EXPECT_TRUE(open_run_btn->isEnabled());
  EXPECT_TRUE(error_label->isHidden());
}

TEST_F(StartWindowTest, ClickingNewRunEmitsNewRunRequested) {
  QSignalSpy spy(&window_, &StartWindow::NewRunRequested);
  auto* new_run_btn =
      window_.findChild<QPushButton*>(QString::fromUtf8("new_run"));
  ASSERT_NE(new_run_btn, nullptr);

  new_run_btn->click();

  EXPECT_EQ(spy.count(), 1);
}

TEST_F(StartWindowTest, ShowInvalidRunAndClearError) {
  window_.show();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  ASSERT_NE(error_label, nullptr);
  EXPECT_FALSE(error_label->isVisible());

  window_.ShowInvalidRun();
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(
      error_label->text(),
      QString::fromUtf8("This folder is not a valid run. Choose a folder that "
                        "contains config.json and results.db."));

  window_.ClearError();
  EXPECT_FALSE(error_label->isVisible());
}

TEST_F(StartWindowTest, CloseRequestedEmitsOpenMainWindowRequested) {
  QSignalSpy spy(&window_, &StartWindow::OpenMainWindowRequested);

  emit window_.CloseRequested();

  EXPECT_EQ(spy.count(), 1);
}

}  // namespace
}  // namespace start_window
}  // namespace gui
}  // namespace stfuzz

// TODO(Nader): Test OpenRunRequested once SQLite/storage is implemented.
