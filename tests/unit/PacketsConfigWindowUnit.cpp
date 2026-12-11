#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <gtest/gtest.h>

#include <array>

#include "gui/PacketsConfigWindow.hpp"

namespace stfuzz {
namespace gui {
namespace packets_config_window {
namespace {

constexpr const char* kValidPacket1 =
    "TX_start 0x0C,0x01,0x08,0x01,0x22,0x11,0xFF,0xFF,0xB5,0xB6,0xB8 10 5 1 0";
constexpr const char* kValidPacket2 = "TX_start 0x03,0x01,0x08";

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

TEST_F(PacketsConfigWindowTest, ValidPacketsUpdateCountAndEnableDone) {
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  /*Single valid packet*/
  edit->setPlainText(QString::fromUtf8(kValidPacket1));
  EXPECT_EQ(count_label->text(), QString::fromUtf8("1 packet"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_TRUE(done_btn->isEnabled());

  /*Two valid packets with blank lines in between*/
  const QString two_packets = QString::fromUtf8(kValidPacket1) +
                              QString::fromUtf8("\n\n   \n") +
                              QString::fromUtf8(kValidPacket2);
  edit->setPlainText(two_packets);
  EXPECT_EQ(count_label->text(), QString::fromUtf8("2 packets"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_TRUE(done_btn->isEnabled());
}

TEST_F(PacketsConfigWindowTest, DoneEmitsPacketsTextWhenValid) {
  QSignalSpy spy(&window_, &PacketsConfigWindow::DoneRequested);
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  const QString input = QString::fromUtf8(kValidPacket1);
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

TEST_F(PacketsConfigWindowTest, PacketFormatErrorsBlockDoneAndShowMessage) {
  window_.show();
  QSignalSpy spy(&window_, &PacketsConfigWindow::DoneRequested);
  auto* edit = PacketsEdit();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  struct Case {
    const char* input;
    const char* expected_error;
  };

  const std::array<Case, 9> cases = {{
      {"TxStart 0x0C,0x01,0x08", "Packet 1 must start with TX_start."},
      {"TX_start",
       "Packet 1 needs the bytes after TX_start, like 0x0C,0x01,0x08."},
      {"TX_start 0x0C",
       "Packet 1 needs the length and at least one header byte."},
      {"TX_start 0x0C, 0x01",
       "Packet 1 has an empty byte; separate bytes with commas, no spaces."},
      {"TX_start 0C,0x01,0x08",
       "Packet 1 has a byte without the 0x prefix: 0C"},
      {"TX_start 0x0C,0xZZ,0x08",
       "Packet 1 has a byte that is not hexadecimal: 0xZZ"},
      {"TX_start 0x0C,0x1,0x08",
       "Packet 1 has a byte that is not two hexadecimal digits: 0x1"},
      {"TX_start 0x0C,0x01,0x08 1 2 3 4 5",
       "Packet 1 has more than 4 settings after the bytes."},
      {"TX_start 0x0C,0x01,0x08 #10",
       "Packet 1 has a setting that is not a whole number: #10"},
  }};

  for (const auto& test_case : cases) {
    edit->setPlainText(QString::fromUtf8(test_case.input));
    EXPECT_TRUE(error_label->isVisible()) << test_case.input;
    EXPECT_EQ(error_label->text(), QString::fromUtf8(test_case.expected_error))
        << test_case.input;
    EXPECT_TRUE(edit->property("invalid").toBool()) << test_case.input;
    EXPECT_FALSE(done_btn->isEnabled()) << test_case.input;

    done_btn->click();
    EXPECT_EQ(spy.count(), 0);
  }
}

TEST_F(PacketsConfigWindowTest, ErrorHighlightAndRecovery) {
  window_.show();
  auto* edit = PacketsEdit();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  // Second packet has an error
  const QString mixed =
      QString::fromUtf8(kValidPacket1) + QString::fromUtf8("\nTX_start 0x0C");
  edit->setPlainText(mixed);

  EXPECT_TRUE(error_label->isVisible());
  EXPECT_TRUE(error_label->text().startsWith(QString::fromUtf8("Packet 2 ")));
  EXPECT_EQ(edit->extraSelections().size(), 1);
  EXPECT_FALSE(done_btn->isEnabled());

  // Fixing the text clears the error
  edit->setPlainText(QString::fromUtf8(kValidPacket1));
  EXPECT_FALSE(error_label->isVisible());
  EXPECT_TRUE(edit->extraSelections().isEmpty());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_TRUE(done_btn->isEnabled());
}

/*Edge paths Results*/

TEST_F(PacketsConfigWindowTest, RejectsLowercaseTxStartPrefix) {
  window_.show();
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  edit->setPlainText(QString::fromUtf8("tx_start 0X0c,0x01,0xff 5 10 0 -70"));

  EXPECT_EQ(count_label->text(), QString::fromUtf8("1 packet"));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(),
            QString::fromUtf8("Packet 1 must start with TX_start."));
  EXPECT_TRUE(edit->property("invalid").toBool());
  EXPECT_EQ(edit->extraSelections().size(), 1);
  EXPECT_FALSE(done_btn->isEnabled());
}

TEST_F(PacketsConfigWindowTest,
       MultipleErrorsCountAllPacketsAndHighlightFirstErrorOnly) {
  window_.show();
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  const QString three_packets =
      QString::fromUtf8(kValidPacket2) + QString::fromUtf8("\n") +
      QString::fromUtf8("TX_start 0x0C") + QString::fromUtf8("\n") +
      QString::fromUtf8("RX_start 0x0C,0x01");
  edit->setPlainText(three_packets);

  EXPECT_EQ(count_label->text(), QString::fromUtf8("3 packets"));
  EXPECT_TRUE(error_label->isVisible());
  EXPECT_EQ(error_label->text(),
            QString::fromUtf8(
                "Packet 2 needs the length and at least one header byte."));
  EXPECT_EQ(edit->extraSelections().size(), 1);
  EXPECT_FALSE(done_btn->isEnabled());
}

}  // namespace
}  // namespace packets_config_window
}  // namespace gui
}  // namespace stfuzz
