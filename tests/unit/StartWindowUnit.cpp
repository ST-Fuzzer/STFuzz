/**
 * File: StartWindowUnit.cpp
 * Test Suite: `StartWindowTest`
 * Target: `stfuzz::gui::start_window::StartWindow`
 * Description: Unit tests verifying `StartWindow` initial widget states,
 *   `NewRunRequested` and `OpenMainWindowRequested` signal emissions, and
 *   invalid run error display and clearing.
 */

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

/**
 * ID: TC-START-WIN-001
 * Objective: Verify a newly constructed `StartWindow` enables the run
 *   action buttons and keeps the error label hidden.
 *
 * Steps:
 *   1. Locate the `new_run`, `open_run`, and `error_label` child widgets
 *      on a default `StartWindow`.
 *
 * Expected Value:
 *   - All widgets exist; `new_run` and `open_run` are enabled, and
 *     `error_label` is hidden.
 */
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

/**
 * ID: TC-START-WIN-002
 * Objective: Verify clicking the `new_run` button emits the
 *   `NewRunRequested` signal once.
 *
 * Steps:
 *   1. Attach a `QSignalSpy` to `StartWindow::NewRunRequested` and click
 *      the `new_run` button.
 *
 * Expected Value:
 *   - `NewRunRequested` is emitted exactly once (`spy.count() == 1`).
 */
TEST_F(StartWindowTest, ClickingNewRunEmitsNewRunRequested) {
  QSignalSpy spy(&window_, &StartWindow::NewRunRequested);
  auto* new_run_btn =
      window_.findChild<QPushButton*>(QString::fromUtf8("new_run"));
  ASSERT_NE(new_run_btn, nullptr);

  new_run_btn->click();

  EXPECT_EQ(spy.count(), 1);
}

/**
 * ID: TC-START-WIN-003
 * Objective: Verify `ShowInvalidRun()` displays a non-empty error message
 *   and `ClearError()` hides `error_label` again.
 *
 * Steps:
 *   1. Show `StartWindow` and verify `error_label` is initially hidden.
 *   2. Call `ShowInvalidRun()`, then call `ClearError()`.
 *
 * Expected Value:
 *   - `error_label` becomes visible with non-empty text after
 *     `ShowInvalidRun()` and is hidden after `ClearError()`.
 */
TEST_F(StartWindowTest, ShowInvalidRunAndClearError) {
  window_.show();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  ASSERT_NE(error_label, nullptr);
  EXPECT_FALSE(error_label->isVisible());

  window_.ShowInvalidRun();
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_FALSE(error_label->text().isEmpty());

  window_.ClearError();
  EXPECT_FALSE(error_label->isVisible());
}

/**
 * ID: TC-START-WIN-004
 * Objective: Verify emitting `CloseRequested` on `StartWindow` forwards
 *   the `OpenMainWindowRequested` signal.
 *
 * Steps:
 *   1. Attach a `QSignalSpy` to `StartWindow::OpenMainWindowRequested`
 *      and emit `CloseRequested()`.
 *
 * Expected Value:
 *   - `OpenMainWindowRequested` is emitted exactly once
 *     (`spy.count() == 1`).
 */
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
