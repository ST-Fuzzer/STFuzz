/**
 * File: PreviewRunWindowUnit.cpp
 * Test Suite: `PreviewRunWindowTest`
 * Target: `stfuzz::gui::preview_run_window::PreviewRunWindow`
 * Description: Unit tests verifying `PreviewRunWindow` initialization, run
 *   summary and per-role device status/health updates, `"Start run"` button
 *   enablement, and section edit, navigation, and close signal emissions.
 */

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qpushbutton.h>
#include <gtest/gtest.h>

#include "gui/PreviewRunWindow.hpp"

namespace stfuzz {
namespace gui {
namespace preview_run_window {
namespace {

class PreviewRunWindowTest : public ::testing::Test {
 protected:
  void SetUp() override { qRegisterMetaType<Section>("Section"); }

  [[nodiscard]] QList<QFrame*> Cards() const {
    return window_.findChildren<QFrame*>(QString::fromUtf8("card"));
  }

  [[nodiscard]] QList<QPushButton*> EditButtons() const {
    return window_.findChildren<QPushButton*>(QString::fromUtf8("edit_button"));
  }

  [[nodiscard]] QLabel* HintLabel() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("hint_label"));
  }

  [[nodiscard]] QList<QLabel*> DotLabels() const {
    return window_.findChildren<QLabel*>(QString::fromUtf8("dot"));
  }

  [[nodiscard]] QList<QLabel*> HealthLabels() const {
    return window_.findChildren<QLabel*>(QString::fromUtf8("health_value"));
  }

  [[nodiscard]] QList<QLabel*> DetailLabels() const {
    return window_.findChildren<QLabel*>(QString::fromUtf8("detail_label"));
  }

  [[nodiscard]] QPushButton* FindButtonByText(const QString& text) const {
    for (QPushButton* button : window_.findChildren<QPushButton*>()) {
      if (button->text() == text) {
        return button;
      }
    }
    return nullptr;
  }

  PreviewRunWindow window_;
};

/**
 * ID: TC-PREV-WIN-001
 * Objective: Verify a newly constructed `PreviewRunWindow` creates 5 section
 *   cards with edit buttons, hides all 3 device detail labels, shows the hint
 *   label, and enables `"Continue without starting"` while keeping
 *   `"Start run"` disabled.
 *
 * Steps:
 *   1. Query `Cards()`, `EditButtons()`, `HintLabel()`, `DetailLabels()`, and
 *      the `"Continue without starting"` and `"Start run"` buttons on a
 *      default `PreviewRunWindow`.
 *
 * Expected Value:
 *   - 5 cards, 5 edit buttons, and 3 hidden detail labels exist; `hint_label`
 *     is visible, `"Continue without starting"` is enabled, and `"Start run"`
 *     is disabled.
 */
TEST_F(PreviewRunWindowTest, Initialization) {
  const QList<QFrame*> cards = Cards();
  const QList<QPushButton*> edits = EditButtons();
  auto* hint_label = HintLabel();
  auto* continue_btn =
      FindButtonByText(QString::fromUtf8("Continue without starting"));
  auto* start_btn = FindButtonByText(QString::fromUtf8("Start run"));

  ASSERT_EQ(cards.size(), 5);
  ASSERT_EQ(edits.size(), 5);
  ASSERT_NE(hint_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);
  ASSERT_NE(start_btn, nullptr);

  EXPECT_TRUE(continue_btn->isEnabled());
  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_FALSE(hint_label->isHidden());

  const QList<QLabel*> details = DetailLabels();
  ASSERT_EQ(details.size(), 3);
  for (QLabel* detail : details) {
    EXPECT_TRUE(detail->isHidden());
  }
}

/**
 * ID: TC-PREV-WIN-002
 * Objective: Verify `SetRun()` updates the run name and folder path labels
 *   inside the run summary card.
 *
 * Steps:
 *   1. Locate the `field_value` labels inside `Cards().at(0)` and call
 *      `window_.SetRun("ble_fuzz_01", "/tmp/runs/ble_fuzz_01")`.
 *
 * Expected Value:
 *   - The first two `field_value` labels display `"ble_fuzz_01"` and
 *     `"/tmp/runs/ble_fuzz_01"` respectively.
 */
TEST_F(PreviewRunWindowTest, SetRunUpdatesNameAndFolder) {
  const QList<QFrame*> cards = Cards();
  ASSERT_EQ(cards.size(), 5);

  const QList<QLabel*> run_values =
      cards.at(0)->findChildren<QLabel*>(QString::fromUtf8("field_value"));
  ASSERT_GE(run_values.size(), 2);

  window_.SetRun(QString::fromUtf8("ble_fuzz_01"),
                 QString::fromUtf8("/tmp/runs/ble_fuzz_01"));

  EXPECT_EQ(run_values.at(0)->text(), QString::fromUtf8("ble_fuzz_01"));
  EXPECT_EQ(run_values.at(1)->text(),
            QString::fromUtf8("/tmp/runs/ble_fuzz_01"));
}

/**
 * ID: TC-PREV-WIN-003
 * Objective: Verify `SetDevice()` updates per-role connection status, indicator
 *   dot, health state, detail text, hint visibility, and `"Start run"` button
 *   enablement across `kInjector`, `kSniffer`, and `kDut`.
 *
 * Steps:
 *   1. Call `SetDevice()` for `kInjector` (`kConnected`, `kAlive`,
 *      `"COM3 @ 115200"`), then for `kSniffer` (`kConnected`, `kUnknown`,
 *      empty detail).
 *   2. Call `SetDevice()` for `kDut` (`kConnected`, `kNoResponse`, empty
 *      detail).
 *
 * Expected Value:
 *   - `kInjector` populates row `0` (`"Connected"`, `"good"` dot/health,
 *     `"Alive"`, visible `"COM3 @ 115200"`) while keeping `"Start run"`
 *     disabled and `hint_label` visible; adding `kSniffer` keeps `"Start run"`
 *     disabled; connecting `kDut` sets row `1` (`"Connected"`, `"No response"`,
 *     `"bad"` health, hidden detail), enables `"Start run"`, and hides
 *     `hint_label`.
 */
TEST_F(PreviewRunWindowTest, SetDeviceUpdatesStatusHealthDetailAndStartButton) {
  const QList<QFrame*> cards = Cards();
  ASSERT_EQ(cards.size(), 5);

  const QList<QLabel*> status_labels =
      cards.at(1)->findChildren<QLabel*>(QString::fromUtf8("field_value"));
  const QList<QLabel*> dots = DotLabels();
  const QList<QLabel*> healths = HealthLabels();
  const QList<QLabel*> details = DetailLabels();
  auto* hint_label = HintLabel();
  auto* start_btn = FindButtonByText(QString::fromUtf8("Start run"));

  ASSERT_EQ(status_labels.size(), 3);
  ASSERT_EQ(dots.size(), 3);
  ASSERT_EQ(healths.size(), 3);
  ASSERT_EQ(details.size(), 3);
  ASSERT_NE(hint_label, nullptr);
  ASSERT_NE(start_btn, nullptr);

  window_.SetDevice(DeviceRole::kInjector,
                    {LinkState::kConnected, HealthState::kAlive,
                     QString::fromUtf8("COM3 @ 115200")});
  EXPECT_EQ(status_labels.at(0)->text(), QString::fromUtf8("Connected"));
  EXPECT_EQ(dots.at(0)->property("state").toString(),
            QString::fromUtf8("good"));
  EXPECT_EQ(healths.at(0)->text(), QString::fromUtf8("Alive"));
  EXPECT_EQ(healths.at(0)->property("state").toString(),
            QString::fromUtf8("good"));
  EXPECT_EQ(details.at(0)->text(), QString::fromUtf8("COM3 @ 115200"));
  EXPECT_FALSE(details.at(0)->isHidden());
  EXPECT_FALSE(start_btn->isEnabled());
  EXPECT_FALSE(hint_label->isHidden());

  window_.SetDevice(DeviceRole::kSniffer,
                    {LinkState::kConnected, HealthState::kUnknown, QString()});
  EXPECT_FALSE(start_btn->isEnabled());

  window_.SetDevice(DeviceRole::kDut, {LinkState::kConnected,
                                       HealthState::kNoResponse, QString()});
  EXPECT_EQ(status_labels.at(1)->text(), QString::fromUtf8("Connected"));
  EXPECT_EQ(healths.at(1)->text(), QString::fromUtf8("No response"));
  EXPECT_EQ(healths.at(1)->property("state").toString(),
            QString::fromUtf8("bad"));
  EXPECT_TRUE(details.at(1)->isHidden());
  EXPECT_TRUE(start_btn->isEnabled());
  EXPECT_TRUE(hint_label->isHidden());
}

/**
 * ID: TC-PREV-WIN-004
 * Objective: Verify section edit buttons, `"Continue without starting"`,
 *   `"Start run"` (once required devices are connected), and `CloseRequested`
 *   emit their corresponding signals.
 *
 * Steps:
 *   1. Attach `QSignalSpy` instances to `EditRequested`,
 *      `ContinueWithoutStartingRequested`, `StartRequested`, and
 *      `OpenMainWindowRequested`.
 *   2. Click `EditButtons().at(0)`, `EditButtons().at(1)`, and
 *      `"Continue without starting"`.
 *   3. Connect `kInjector` and `kDut` via `SetDevice()`, click `"Start run"`,
 *      and emit `window_.CloseRequested()`.
 *
 * Expected Value:
 *   - Emits `EditRequested(Section::kRun)`, `EditRequested(Section::kDevices)`,
 *     `ContinueWithoutStartingRequested`, `StartRequested`, and
 *     `OpenMainWindowRequested` once each.
 */
TEST_F(PreviewRunWindowTest, SignalsEmission) {
  const QList<QPushButton*> edits = EditButtons();
  auto* continue_btn =
      FindButtonByText(QString::fromUtf8("Continue without starting"));
  auto* start_btn = FindButtonByText(QString::fromUtf8("Start run"));
  ASSERT_EQ(edits.size(), 5);
  ASSERT_NE(continue_btn, nullptr);
  ASSERT_NE(start_btn, nullptr);

  QSignalSpy edit_spy(&window_, &PreviewRunWindow::EditRequested);
  QSignalSpy continue_spy(&window_,
                          &PreviewRunWindow::ContinueWithoutStartingRequested);
  QSignalSpy start_spy(&window_, &PreviewRunWindow::StartRequested);
  QSignalSpy close_spy(&window_, &PreviewRunWindow::OpenMainWindowRequested);

  edits.at(0)->click();
  ASSERT_EQ(edit_spy.count(), 1);
  EXPECT_EQ(edit_spy.takeFirst().at(0).value<Section>(), Section::kRun);

  edits.at(1)->click();
  ASSERT_EQ(edit_spy.count(), 1);
  EXPECT_EQ(edit_spy.takeFirst().at(0).value<Section>(), Section::kDevices);

  continue_btn->click();
  EXPECT_EQ(continue_spy.count(), 1);

  window_.SetDevice(DeviceRole::kInjector,
                    {LinkState::kConnected, HealthState::kAlive, QString()});
  window_.SetDevice(DeviceRole::kDut,
                    {LinkState::kConnected, HealthState::kAlive, QString()});
  start_btn->click();
  EXPECT_EQ(start_spy.count(), 1);

  emit window_.CloseRequested();
  EXPECT_EQ(close_spy.count(), 1);
}

}  // namespace
}  // namespace preview_run_window
}  // namespace gui
}  // namespace stfuzz

// TODO(Nader): Add unit tests once remaining PreviewRunWindow setters/updates
// are implemented:
// - Protocol and layer card values.
// - Network settings card values (addresses, PAN ID, channel).
// - Generation method/packet count and Run state/progress bar updates.
