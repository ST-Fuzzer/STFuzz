/**
 * File: PacketsConfigWindowUnit.cpp
 * Test Suite: `PacketsConfigWindowTest`
 * Target: `stfuzz::gui::packets_config_window::PacketsConfigWindow`
 * Description: Unit tests verifying `PacketsConfigWindow` initialization,
 *   live packet counting, `TX_start` packet syntax validation and error
 *   highlighting, recovery behavior, multi-error handling, and user action
 *   signal emissions.
 */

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

/**
 * ID: TC-PKT-WIN-001
 * Objective: Verify a newly constructed `PacketsConfigWindow` initializes the
 *   generation mode radio buttons, empty editor, zero-packet count, hidden
 *   error label, and default button states.
 *
 * Steps:
 *   1. Inspect `PacketsEdit()`, `CountLabel()`, `ErrorLabel()`, `"Cancel"`,
 *      `"Done"`, and the `QRadioButton` controls on a default
 *      `PacketsConfigWindow`.
 *
 * Expected Value:
 *   - All controls exist; `radios.at(0)` is disabled, `radios.at(1)` is
 *     checked, `PacketsEdit()` is empty, `CountLabel()` reads `"0 packets"`,
 *     `ErrorLabel()` is hidden, `"Cancel"` is enabled, and `"Done"` is
 *     disabled.
 */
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

/**
 * ID: TC-PKT-WIN-002
 * Objective: Verify entering valid packet definitions updates the packet count
 *   pluralization (ignoring blank lines) and enables the `"Done"` button.
 *
 * Steps:
 *   1. Set `PacketsEdit()` text to a single valid packet (`kValidPacket1`).
 *   2. Set `PacketsEdit()` text to two valid packets (`kValidPacket1` and
 *      `kValidPacket2`) separated by blank/whitespace lines.
 *
 * Expected Value:
 *   - `CountLabel()` displays `"1 packet"` then `"2 packets"`, `ErrorLabel()`
 *     remains hidden, `invalid` is `false`, and `"Done"` is enabled in both
 *     cases.
 */
TEST_F(PacketsConfigWindowTest, ValidPacketsUpdateCountAndEnableDone) {
  auto* edit = PacketsEdit();
  auto* count_label = CountLabel();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(count_label, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  edit->setPlainText(QString::fromUtf8(kValidPacket1));
  EXPECT_EQ(count_label->text(), QString::fromUtf8("1 packet"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_TRUE(done_btn->isEnabled());

  const QString two_packets = QString::fromUtf8(kValidPacket1) +
                              QString::fromUtf8("\n\n   \n") +
                              QString::fromUtf8(kValidPacket2);
  edit->setPlainText(two_packets);
  EXPECT_EQ(count_label->text(), QString::fromUtf8("2 packets"));
  EXPECT_TRUE(error_label->isHidden());
  EXPECT_TRUE(done_btn->isEnabled());
}

/**
 * ID: TC-PKT-WIN-003
 * Objective: Verify `SetPacketsText()` populates the editor and clicking
 *   `"Done"` emits `DoneRequested` with the valid packets text.
 *
 * Steps:
 *   1. Call `window_.SetPacketsText(kValidPacket1)` and click `"Done"`.
 *
 * Expected Value:
 *   - Editor reflects the input with `"1 packet"`, `"Done"` is enabled, and
 *     `DoneRequested` is emitted once carrying the exact input string.
 */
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

/**
 * ID: TC-PKT-WIN-004
 * Objective: Verify clicking `"Cancel"` and emitting `CloseRequested` emit
 *   `CancelRequested` and `OpenMainWindowRequested` respectively.
 *
 * Steps:
 *   1. Click the `"Cancel"` button, then emit `window_.CloseRequested()`.
 *
 * Expected Value:
 *   - `CancelRequested` and `OpenMainWindowRequested` are each emitted once
 *     (`count() == 1`).
 */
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

/**
 * ID: TC-PKT-WIN-005
 * Objective: Verify whitespace-only editor content keeps `"Done"` disabled
 *   with zero packets and does not trigger an error banner.
 *
 * Steps:
 *   1. Show `PacketsConfigWindow` and set `PacketsEdit()` text to
 *      `"   \n\t\n  "`.
 *
 * Expected Value:
 *   - `CountLabel()` reads `"0 packets"`, `ErrorLabel()` is not visible,
 *     `invalid` is `false`, and `"Done"` remains disabled.
 */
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

/**
 * ID: TC-PKT-WIN-006
 * Objective: Verify malformed `TX_start` packet syntax displays specific
 *   validation error messages, marks the editor invalid, disables `"Done"`,
 *   and blocks `DoneRequested`.
 *
 * Steps:
 *   1. Show `PacketsConfigWindow` and feed 9 invalid packet inputs covering a
 *      wrong command prefix (`"TxStart"`), missing bytes after `TX_start`,
 *      missing header byte, empty byte from spaces after a comma, missing `0x`
 *      prefix, non-hex byte, non-two-digit hex byte, more than 4 trailing
 *      settings, and a non-whole-number setting (`"#10"`).
 *   2. Click `"Done"` after each invalid input.
 *
 * Expected Value:
 *   - Every case shows `ErrorLabel()` with its exact diagnostic message, sets
 *     `invalid == true`, disables `"Done"`, and emits zero `DoneRequested`
 *     signals.
 */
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

/**
 * ID: TC-PKT-WIN-007
 * Objective: Verify an invalid line highlights the offending packet in the
 *   editor and fixing the input clears both the highlight and error banner.
 *
 * Steps:
 *   1. Show `PacketsConfigWindow` and enter `kValidPacket1` followed by an
 *      invalid second packet (`"TX_start 0x0C"`).
 *   2. Replace the editor text with `kValidPacket1` alone.
 *
 * Expected Value:
 *   - With the invalid second packet, `ErrorLabel()` starts with
 *     `"Packet 2 "`, `extraSelections().size()` is `1`, and `"Done"` is
 *     disabled; once fixed, `ErrorLabel()` hides, `extraSelections()` is
 *     empty, `invalid` is `false`, and `"Done"` is enabled.
 */
TEST_F(PacketsConfigWindowTest, ErrorHighlightAndRecovery) {
  window_.show();
  auto* edit = PacketsEdit();
  auto* error_label = ErrorLabel();
  auto* done_btn = FindButtonByText(QString::fromUtf8("Done"));
  ASSERT_NE(edit, nullptr);
  ASSERT_NE(error_label, nullptr);
  ASSERT_NE(done_btn, nullptr);

  const QString mixed =
      QString::fromUtf8(kValidPacket1) + QString::fromUtf8("\nTX_start 0x0C");
  edit->setPlainText(mixed);

  EXPECT_TRUE(error_label->isVisible());
  EXPECT_TRUE(error_label->text().startsWith(QString::fromUtf8("Packet 2 ")));
  EXPECT_EQ(edit->extraSelections().size(), 1);
  EXPECT_FALSE(done_btn->isEnabled());

  edit->setPlainText(QString::fromUtf8(kValidPacket1));
  EXPECT_FALSE(error_label->isVisible());
  EXPECT_TRUE(edit->extraSelections().isEmpty());
  EXPECT_FALSE(edit->property("invalid").toBool());
  EXPECT_TRUE(done_btn->isEnabled());
}

/**
 * ID: TC-PKT-WIN-008
 * Objective: Verify command prefix validation is case-sensitive and rejects a
 *   lowercase `"tx_start"` prefix while still counting the line as a packet.
 *
 * Steps:
 *   1. Show `PacketsConfigWindow` and set `PacketsEdit()` text to
 *      `"tx_start 0X0c,0x01,0xff 5 10 0 -70"`.
 *
 * Expected Value:
 *   - `CountLabel()` displays `"1 packet"`.
 *   - `ErrorLabel()` is visible with `"Packet 1 must start with TX_start."`,
 *     `invalid` is `true`, `extraSelections().size()` is `1`, and `"Done"`
 *     is disabled.
 */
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

/**
 * ID: TC-PKT-WIN-009
 * Objective: Verify when multiple packets contain syntax errors, all packets
 *   are counted while only the first invalid packet is reported and
 *   highlighted.
 *
 * Steps:
 *   1. Show `PacketsConfigWindow` and enter `kValidPacket2`, an invalid second
 *      packet (`"TX_start 0x0C"`), and an invalid third packet
 *      (`"RX_start 0x0C,0x01"`).
 *
 * Expected Value:
 *   - `CountLabel()` displays `"3 packets"`.
 *   - `ErrorLabel()` is visible with
 *     `"Packet 2 needs the length and at least one header byte."`,
 *     `extraSelections().size()` is `1`, and `"Done"` is disabled.
 */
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
