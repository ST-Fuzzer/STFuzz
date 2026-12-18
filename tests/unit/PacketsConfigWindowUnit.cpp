#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <gtest/gtest.h>

#include "gui/PacketsConfigWindow.hpp"

namespace stfuzz {
namespace gui {
namespace packets_config_window {
namespace {

constexpr const char* kPacket1 = "CMD_PING";
constexpr const char* kPacket2 = "CMD_FUZZ";

class PacketsConfigWindowTest : public ::testing::Test {
 protected:
  [[nodiscard]] QPlainTextEdit* PacketsEdit() const {
    return window_.findChild<QPlainTextEdit*>();
  }

  [[nodiscard]] QLabel* CountLabel() const {
    const QList<QLabel*> labels =
        window_.findChildren<QLabel*>(QString::fromUtf8("field_label"));
    return labels.size() >= 2 ? labels.at(1) : nullptr;
  }

  [[nodiscard]] QLabel* ErrorLabel() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("error_label"));
  }

  [[nodiscard]] QPushButton* FindButtonByText(const QString& text) const {
    for (auto* btn : window_.findChildren<QPushButton*>()) {
      if (btn->text() == text) {
        return btn;
      }
    }
    return nullptr;
  }

  PacketsConfigWindow window_;
};

/*Happy results*/
TEST_F(PacketsConfigWindowTest, Initialization) {
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* cancel_btn = FindButtonByText(QString::fromUtf8("Cancel"));
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  const QList<QRadioButton*> radios = window_.findChildren<QRadioButton*>();

  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(cancel_btn, nullptr);
  ASSERT_NE(done_btn, nullptr);
  ASSERT_EQ(radios.size(), 2);

  EXPECT_FALSE(radios.at(0)->isEnabled());
  EXPECT_TRUE(radios.at(1)->isChecked());
  EXPECT_TRUE(edit->toPlainText().isEmpty());
  EXPECT_EQ(count_label->text(), QString::fromUtf8("0 packets"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_TRUE(cancel_btn->isEnabled());
  EXPECT_FALSE(done_btn->isEnabled());
}

TEST_F(PacketsConfigWindowTest, PacketsUpdateCountAndEnableDone) {
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  /*Single packet*/
  edit->setPlainText(QString::fromUtf8(kPacket1));
  EXPECT_EQ(count_label->text(), QString::fromUtf8("1 packet"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_TRUE(done_btn->isEnabled());

  /*Two packets with blank lines in between*/
  const QString two_packets = QString::fromUtf8(kPacket1) +
                              QString::fromUtf8("\n\n   \n") +
                              QString::fromUtf8(kPacket2);
  edit->setPlainText(two_packets);
  EXPECT_EQ(count_label->text(), QString::fromUtf8("2 packets"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_TRUE(done_btn->isEnabled());
}

TEST_F(PacketsConfigWindowTest, DoneEmitsPacketsText) {
  QSignalSpy spy(&window_, &PacketsConfigWindow::DoneRequested);
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  const QString input = QString::fromUtf8(kPacket1);
  window_.SetPacketsText(input);
  EXPECT_EQ(edit->toPlainText(), input);
  EXPECT_EQ(count_label->text(), QString::fromUtf8("1 packet"));
  ASSERT_TRUE(done_btn->isEnabled());

  done_btn->click();

  ASSERT_EQ(spy.count(), 1);
  EXPECT_EQ(spy.takeFirst().at(0).toString(), input);
}

TEST_F(PacketsConfigWindowTest, CancelAndCloseEmitExpectedSignals) {
  QSignalSpy cancel_spy(&window_, &PacketsConfigWindow::CancelRequested);
  QSignalSpy close_spy(&window_, &PacketsConfigWindow::OpenMainWindowRequested);

  auto* cancel_btn = FindButtonByText(QString::fromUtf8("Cancel"));
  ASSERT_NE(cancel_btn, nullptr);
  cancel_btn->click();
  EXPECT_EQ(cancel_spy.count(), 1);

  emit window_.CloseRequested();
  EXPECT_EQ(close_spy.count(), 1);
}

/*Error paths Results*/
TEST_F(PacketsConfigWindowTest, WhitespaceOnlyKeepsDoneDisabledWithoutError) {
  window_.show();
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  edit->setPlainText(QString::fromUtf8("   \n\t\n  "));

  EXPECT_EQ(count_label->text(), QString::fromUtf8("0 packets"));
  EXPECT_FALSE(error_label->isVisible());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_FALSE(done_btn->isEnabled());
}

}  // namespace
}  // namespace packets_config_window
}  // namespace gui
}  // namespace stfuzz
