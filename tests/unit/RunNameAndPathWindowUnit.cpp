// testing for RunNameAndPathWindow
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

/* happy results */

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

TEST_F(RunNameAndPathWindowTest, CloseRequestedEmitsOpenMainWindowRequested) {
  QSignalSpy spy(&window_, &RunNameAndPathWindow::OpenMainWindowRequested);

  emit window_.CloseRequested();

  EXPECT_EQ(spy.count(), 1);
}

/* Error results */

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
      QString::fromUtf8("Run|1"),
  };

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
      QString::fromUtf8("COM3.log"), QString::fromUtf8("lpt1"),
  };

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
