/**
 * File: RunNameAndPathWindowUnit.cpp
 * Test Suite: `RunNameAndPathWindowTest`
 * Target: `stfuzz::gui::run_name_and_path_window::RunNameAndPathWindow`
 * Description: Unit tests verifying `RunNameAndPathWindow` initialization,
 *   live path preview updates, run name validation rules and error recovery,
 *   and `ContinueRequested` and `OpenMainWindowRequested` signal emissions.
 */

#include <gtest/gtest.h>

#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>

#include "gui/RunNameAndPathWindow.hpp"

namespace stfuzz {
namespace gui {
namespace run_name_and_path_window {
namespace {

class RunNameAndPathWindowTest : public ::testing::Test {
 protected:
  [[nodiscard]] QLineEdit* RunNameEdit() const {
    const auto edits = window_.findChildren<QLineEdit*>();
    return !edits.isEmpty() ? edits.at(0) : nullptr;
  }

  [[nodiscard]] QLineEdit* FolderEdit() const {
    const auto edits = window_.findChildren<QLineEdit*>();
    return edits.size() >= 2 ? edits.at(1) : nullptr;
  }

  [[nodiscard]] QPushButton* FindButtonByText(const QString& text) const {
    for (auto* btn : window_.findChildren<QPushButton*>()) {
      if (btn->text() == text) {
        return btn;
      }
    }
    return nullptr;
  }

  RunNameAndPathWindow window_;
};

/**
 * ID: TC-RUN-WIN-001
 * Objective: Verify a newly constructed `RunNameAndPathWindow` populates
 *   default run name and folder fields, enables actions, hides errors, and
 *   computes the initial path preview.
 *
 * Steps:
 *   1. Inspect `RunNameEdit()`, `FolderEdit()`, `"Browse"`, `"Continue"`,
 *      `path_preview`, and `error_label` on a default `RunNameAndPathWindow`.
 *
 * Expected Value:
 *   - All controls exist; `name_edit` and `folder_edit` are non-empty,
 *     `name_edit` and `continue_btn` are enabled, `error_label` is hidden, and
 *     `path_preview` equals `<folder>/<name>`.
 */
TEST_F(RunNameAndPathWindowTest, Initialization) {
  auto* name_edit = RunNameEdit();
  auto* folder_edit = FolderEdit();
  auto* browse_btn = FindButtonByText(QString::fromUtf8("Browse"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  auto* path_preview =
      window_.findChild<QLabel*>(QString::fromUtf8("path_preview"));
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));

  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(folder_edit, nullptr);
  ASSERT_NE(browse_btn, nullptr);
  ASSERT_NE(continue_btn, nullptr);
  ASSERT_NE(path_preview, nullptr);
  ASSERT_NE(error_label, nullptr);

  EXPECT_FALSE(name_edit->text().isEmpty());
  EXPECT_TRUE(name_edit->isEnabled());
  EXPECT_FALSE(folder_edit->text().isEmpty());
  EXPECT_TRUE(continue_btn->isEnabled());
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_EQ(path_preview->text(),
            folder_edit->text() + QDir::separator() + name_edit->text());
}

/**
 * ID: TC-RUN-WIN-002
 * Objective: Verify typing a run name into `RunNameEdit()` updates the
 *   `path_preview` label in real time.
 *
 * Steps:
 *   1. Set `RunNameEdit()` text to `"Run1"`.
 *
 * Expected Value:
 *   - `path_preview` updates to `<folder>/Run1`.
 */
TEST_F(RunNameAndPathWindowTest, TypingNameUpdatesPathPreviewLive) {
  auto* name_edit = RunNameEdit();
  auto* folder_edit = FolderEdit();
  auto* path_preview =
      window_.findChild<QLabel*>(QString::fromUtf8("path_preview"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(folder_edit, nullptr);
  ASSERT_NE(path_preview, nullptr);

  name_edit->setText(QString::fromUtf8("Run1"));

  EXPECT_EQ(path_preview->text(), folder_edit->text() + QDir::separator() +
                                      QString::fromUtf8("Run1"));
}

/**
 * ID: TC-RUN-WIN-003
 * Objective: Verify `SetRun()` updates both the run name and folder inputs as
 *   well as the combined `path_preview` label.
 *
 * Steps:
 *   1. Call `window_.SetRun("IEEE_Fuzz", "D:/Runs")`.
 *
 * Expected Value:
 *   - `RunNameEdit()` is `"IEEE_Fuzz"`, `FolderEdit()` is `"D:/Runs"`, and
 *     `path_preview` displays `"D:/Runs/IEEE_Fuzz"`.
 */
TEST_F(RunNameAndPathWindowTest, SetRunUpdatesFieldsAndPathPreview) {
  window_.SetRun(QString::fromUtf8("IEEE_Fuzz"), QString::fromUtf8("D:/Runs"));

  auto* name_edit = RunNameEdit();
  auto* folder_edit = FolderEdit();
  auto* path_preview =
      window_.findChild<QLabel*>(QString::fromUtf8("path_preview"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(folder_edit, nullptr);
  ASSERT_NE(path_preview, nullptr);

  EXPECT_EQ(name_edit->text(), QString::fromUtf8("IEEE_Fuzz"));
  EXPECT_EQ(folder_edit->text(), QString::fromUtf8("D:/Runs"));
  EXPECT_EQ(path_preview->text(), QString::fromUtf8("D:/Runs") +
                                      QDir::separator() +
                                      QString::fromUtf8("IEEE_Fuzz"));
}

/**
 * ID: TC-RUN-WIN-004
 * Objective: Verify clicking `"Continue"` emits `ContinueRequested` with
 *   leading and trailing whitespace trimmed from the run name.
 *
 * Steps:
 *   1. Call `window_.SetRun("  My_Run_01  ", "C:/Runs")` and click
 *      `"Continue"`.
 *
 * Expected Value:
 *   - `ContinueRequested` is emitted once with `("My_Run_01", "C:/Runs")`.
 */
TEST_F(RunNameAndPathWindowTest, ContinueEmitsTrimmedNameAndFolder) {
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  window_.SetRun(QString::fromUtf8("  My_Run_01  "),
                 QString::fromUtf8("C:/Runs"));

  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(continue_btn, nullptr);
  continue_btn->click();

  ASSERT_EQ(spy.count(), 1);
  const QList<QVariant> args = spy.takeFirst();
  EXPECT_EQ(args.at(0).toString(), QString::fromUtf8("My_Run_01"));
  EXPECT_EQ(args.at(1).toString(), QString::fromUtf8("C:/Runs"));
}

/**
 * ID: TC-RUN-WIN-005
 * Objective: Verify replacing an invalid run name with a valid one clears the
 *   error banner, resets the `invalid` property, and re-enables submission.
 *
 * Steps:
 *   1. Show the window, clear `RunNameEdit()` to trigger validation failure,
 *      then enter `"ValidRun"` and click `"Continue"`.
 *
 * Expected Value:
 *   - `error_label` hides, `invalid` becomes `false`, and `ContinueRequested`
 *     is emitted once (`spy.count() == 1`).
 */
TEST_F(RunNameAndPathWindowTest,
       FixingInvalidNameClearsErrorAndAllowsContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  name_edit->setText(QString());
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_TRUE(name_edit->property("invalid").toBool());

  name_edit->setText(QString::fromUtf8("ValidRun"));
  EXPECT_FALSE(error_label->isVisible());
  EXPECT_FALSE(name_edit->property("invalid").toBool());

  continue_btn->click();
  EXPECT_EQ(spy.count(), 1);
}

/**
 * ID: TC-RUN-WIN-006
 * Objective: Verify emitting `CloseRequested` on `RunNameAndPathWindow`
 *   forwards the `OpenMainWindowRequested` signal.
 *
 * Steps:
 *   1. Attach a `QSignalSpy` to `OpenMainWindowRequested` and emit
 *      `window_.CloseRequested()`.
 *
 * Expected Value:
 *   - `OpenMainWindowRequested` is emitted once (`spy.count() == 1`).
 */
TEST_F(RunNameAndPathWindowTest, CloseRequestedEmitsOpenMainWindowRequested) {
  QSignalSpy spy(&window_, &RunNameAndPathWindow::OpenMainWindowRequested);

  emit window_.CloseRequested();

  EXPECT_EQ(spy.count(), 1);
}

/**
 * ID: TC-RUN-WIN-007
 * Objective: Verify empty or whitespace-only run names display a required-field
 *   error and prevent `ContinueRequested` from firing.
 *
 * Steps:
 *   1. Show the window, set `RunNameEdit()` to `""` and then `"    "`,
 *      clicking `"Continue"` after each change.
 *
 * Expected Value:
 *   - Both attempts show `"Run name is required"`, set `invalid == true`, and
 *     emit zero `ContinueRequested` signals.
 */
TEST_F(RunNameAndPathWindowTest, EmptyOrWhitespaceNameBlocksContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  name_edit->setText(QString());
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(), QString::fromUtf8("Run name is required"));
  EXPECT_TRUE(name_edit->property("invalid").toBool());
  continue_btn->click();
  EXPECT_EQ(spy.count(), 0);

  name_edit->setText(QString::fromUtf8("    "));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(), QString::fromUtf8("Run name is required"));
  continue_btn->click();
  EXPECT_EQ(spy.count(), 0);
}

/**
 * ID: TC-RUN-WIN-008
 * Objective: Verify run name length validation rejects 41 characters and
 *   accepts the 40-character boundary.
 *
 * Steps:
 *   1. Set `RunNameEdit()` to 41 `'a'` characters and click `"Continue"`.
 *   2. Set `RunNameEdit()` to 40 `'a'` characters and click `"Continue"`.
 *
 * Expected Value:
 *   - 41 characters shows `"Run name must be 40 characters or fewer"` and
 *     blocks submission; 40 characters hides the error and emits
 *     `ContinueRequested` once.
 */
TEST_F(RunNameAndPathWindowTest, MaxLengthValidationAndBoundary) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  // 41 characters -> rejected
  name_edit->setText(QString(41, QChar(u'a')));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(),
            QString::fromUtf8("Run name must be 40 characters or fewer"));
  continue_btn->click();
  EXPECT_EQ(spy.count(), 0);

  // 40 characters -> accepted
  name_edit->setText(QString(40, QChar(u'a')));
  EXPECT_FALSE(error_label->isVisible());
  continue_btn->click();
  EXPECT_EQ(spy.count(), 1);
}

/**
 * ID: TC-RUN-WIN-009
 * Objective: Verify run names containing forbidden filesystem characters
 *   (`\ / : * ? " < > |`) are rejected and block `ContinueRequested`.
 *
 * Steps:
 *   1. Iterate over samples containing each forbidden character in
 *      `RunNameEdit()` and click `"Continue"` for each.
 *
 * Expected Value:
 *   - Every sample displays the forbidden-characters error message and emits
 *     zero `ContinueRequested` signals.
 */
TEST_F(RunNameAndPathWindowTest, ForbiddenCharactersBlockContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  const QStringList forbidden_samples = {
      QString::fromUtf8("Run\\1"), QString::fromUtf8("Run/1"),
      QString::fromUtf8("Run:1"),  QString::fromUtf8("Run*1"),
      QString::fromUtf8("Run?1"),  QString::fromUtf8("Run\"1"),
      QString::fromUtf8("Run<1"),  QString::fromUtf8("Run>1"),
      QString::fromUtf8("Run|1")};

  for (const QString& sample : forbidden_samples) {
    name_edit->setText(sample);
    EXPECT_TRUE(error_label->isVisible());
    EXPECT_EQ(error_label->text(),
              QString::fromUtf8(
                  "Run name cannot contain any of these: \\ / : * ? \" < > |"));
    continue_btn->click();
    EXPECT_EQ(spy.count(), 0);
  }
}

/**
 * ID: TC-RUN-WIN-010
 * Objective: Verify run names containing ASCII control characters are
 *   rejected and block `ContinueRequested`.
 *
 * Steps:
 *   1. Set `RunNameEdit()` to `"Run\x01Name"` and click `"Continue"`.
 *
 * Expected Value:
 *   - Displays `"Run name cannot contain control characters"` and emits zero
 *     `ContinueRequested` signals.
 */
TEST_F(RunNameAndPathWindowTest, ControlCharactersBlockContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  name_edit->setText(QString::fromUtf8("Run\x01Name"));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(),
            QString::fromUtf8("Run name cannot contain control characters"));
  continue_btn->click();
  EXPECT_EQ(spy.count(), 0);
}

/**
 * ID: TC-RUN-WIN-011
 * Objective: Verify run names ending with a period (`.`) are rejected and
 *   block `ContinueRequested`.
 *
 * Steps:
 *   1. Set `RunNameEdit()` to `"TestRun."` and click `"Continue"`.
 *
 * Expected Value:
 *   - Displays `"Run name cannot end with a period"` and emits zero
 *     `ContinueRequested` signals.
 */
TEST_F(RunNameAndPathWindowTest, TrailingPeriodBlocksContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  name_edit->setText(QString::fromUtf8("TestRun."));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(),
            QString::fromUtf8("Run name cannot end with a period"));
  continue_btn->click();
  EXPECT_EQ(spy.count(), 0);
}

/**
 * ID: TC-RUN-WIN-012
 * Objective: Verify reserved Windows device names (case-insensitive, with or
 *   without extensions) are rejected while non-reserved names like `"COM10"`
 *   succeed.
 *
 * Steps:
 *   1. Test reserved names (`"CON"`, `"prn"`, `"Aux.txt"`, `"NUL"`, `"com1"`,
 *      `"LPT9"`, `"COM3.log"`, `"lpt1"`) and click `"Continue"` for each.
 *   2. Enter `"COM10"` and click `"Continue"`.
 *
 * Expected Value:
 *   - Reserved names display the exact error message `"This name is reserved
 *     by Windows (CON, PRN, AUX, NUL, COM1-9, LPT1-9)"` and block submission;
 *     `"COM10"` clears the error and emits `ContinueRequested` once.
 */
TEST_F(RunNameAndPathWindowTest, ReservedWindowsDeviceNamesBlockContinue) {
  window_.show();
  QSignalSpy spy(&window_, &RunNameAndPathWindow::ContinueRequested);
  auto* name_edit = RunNameEdit();
  auto* error_label =
      window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(name_edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  const QStringList reserved = {
      QString::fromUtf8("CON"),      QString::fromUtf8("prn"),
      QString::fromUtf8("Aux.txt"),  QString::fromUtf8("NUL"),
      QString::fromUtf8("com1"),     QString::fromUtf8("LPT9"),
      QString::fromUtf8("COM3.log"), QString::fromUtf8("lpt1")};

  for (const QString& bad : reserved) {
    name_edit->setText(bad);
    EXPECT_TRUE(error_label->isVisible());
    EXPECT_EQ(
        error_label->text(),
        QString::fromUtf8("This name is reserved by Windows (CON, PRN, AUX, "
                          "NUL, COM1-9, LPT1-9)"));
    continue_btn->click();
    EXPECT_EQ(spy.count(), 0);
  }

  // Similar names that are not reserved should pass
  name_edit->setText(QString::fromUtf8("COM10"));
  EXPECT_FALSE(error_label->isVisible());
  continue_btn->click();
  EXPECT_EQ(spy.count(), 1);
}

}  // namespace
}  // namespace run_name_and_path_window
}  // namespace gui
}  // namespace stfuzz

// TODO(Nader): Test Browse button and editable folder path once
// database/storage is implemented.
