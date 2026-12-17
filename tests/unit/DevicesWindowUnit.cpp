/**
 * File: DevicesWindowUnit.cpp
 * Test Suite: `DevicesWindowTest`
 * Target: `stfuzz::gui::devices_window::DevicesWindow`
 * Description: Unit tests verifying `DevicesWindow` initialization, table and
 *   role combo sync, port assignment, unsupported and in-use filtering,
 *   selection updates on port refresh, device status updates, connection
 *   logging, and action/navigation signals.
 */

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtTest/qsignalspy.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtablewidget.h>
#include <gtest/gtest.h>

#include "gui/DevicesWindow.hpp"

namespace stfuzz {
namespace gui {
namespace devices_window {
namespace {

class DevicesWindowTest : public ::testing::Test {
 protected:
  void SetUp() override { qRegisterMetaType<DeviceRole>("DeviceRole"); }

  [[nodiscard]] QLabel* StatusLabel() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("status_label"));
  }

  [[nodiscard]] QLabel* RequiredLabel() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("required_label"));
  }

  [[nodiscard]] QLabel* HintLabel() const {
    return window_.findChild<QLabel*>(QString::fromUtf8("hint_label"));
  }

  [[nodiscard]] QLabel* TypeLabel() const {
    const QList<QLabel*> labels =
        window_.findChildren<QLabel*>(QString::fromUtf8("field_label"));
    return labels.size() > 1 ? labels.at(1) : nullptr;
  }

  [[nodiscard]] QTableWidget* DevicesTable() const {
    return window_.findChild<QTableWidget*>();
  }

  [[nodiscard]] QComboBox* RoleCombo() const {
    const QList<QComboBox*> combos = window_.findChildren<QComboBox*>();
    return !combos.isEmpty() ? combos.at(0) : nullptr;
  }

  [[nodiscard]] QComboBox* TypeCombo() const {
    const QList<QComboBox*> combos = window_.findChildren<QComboBox*>();
    return combos.size() > 1 ? combos.at(1) : nullptr;
  }

  [[nodiscard]] QComboBox* PortCombo() const {
    const QList<QComboBox*> combos = window_.findChildren<QComboBox*>();
    return combos.size() > 2 ? combos.at(2) : nullptr;
  }

  [[nodiscard]] QComboBox* BaudCombo() const {
    const QList<QComboBox*> combos = window_.findChildren<QComboBox*>();
    return combos.size() > 3 ? combos.at(3) : nullptr;
  }

  [[nodiscard]] QPlainTextEdit* ConnectionLog() const {
    return window_.findChild<QPlainTextEdit*>();
  }

  [[nodiscard]] QPushButton* FindButtonByText(const QString& text) const {
    for (QPushButton* button : window_.findChildren<QPushButton*>()) {
      if (button->text() == text) {
        return button;
      }
    }
    return nullptr;
  }

  DevicesWindow window_;
};

/**
 * ID: TC-DEV-WIN-001
 * Objective: Verify a newly constructed `DevicesWindow` initializes the 3x7
 *   devices table, role/type/port/baud controls, empty read-only connection
 *   log, and default button states.
 *
 * Steps:
 *   1. Query all labels, `DevicesTable()`, combo boxes, `ConnectionLog()`,
 *      and action/navigation buttons on a default `DevicesWindow`.
 *
 * Expected Value:
 *   - All widgets exist; table has 3 rows and 7 columns with row `0` selected,
 *     `RoleCombo()` is at index `0`, `TypeLabel()` and `TypeCombo()` are
 *     visible, `TypeCombo()` and `PortCombo()` have index `-1`, `BaudCombo()`
 *     has a default text, `ConnectionLog()` is read-only and empty, and only
 *     `"Refresh"`, `"Clear"`, and `"Previous step"` are enabled.
 */
TEST_F(DevicesWindowTest, Initialization) {
  auto* status_label = StatusLabel();
  auto* required_label = RequiredLabel();
  auto* table = DevicesTable();
  auto* role_combo = RoleCombo();
  auto* type_label = TypeLabel();
  auto* type_combo = TypeCombo();
  auto* port_combo = PortCombo();
  auto* baud_combo = BaudCombo();
  auto* log = ConnectionLog();
  auto* hint_label = HintLabel();

  auto* refresh_btn = FindButtonByText(QString::fromUtf8("Refresh"));
  auto* connect_btn = FindButtonByText(QString::fromUtf8("Connect"));
  auto* remove_btn = FindButtonByText(QString::fromUtf8("Remove Selected"));
  auto* check_health_btn = FindButtonByText(QString::fromUtf8("Check health"));
  auto* clear_btn = FindButtonByText(QString::fromUtf8("Clear"));
  auto* previous_btn = FindButtonByText(QString::fromUtf8("Previous step"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));

  ASSERT_NE(status_label, nullptr);
  ASSERT_NE(required_label, nullptr);
  ASSERT_NE(hint_label, nullptr);
  ASSERT_NE(type_label, nullptr);
  ASSERT_NE(table, nullptr);
  ASSERT_NE(role_combo, nullptr);
  ASSERT_NE(type_combo, nullptr);
  ASSERT_NE(port_combo, nullptr);
  ASSERT_NE(baud_combo, nullptr);
  ASSERT_NE(log, nullptr);
  ASSERT_NE(refresh_btn, nullptr);
  ASSERT_NE(connect_btn, nullptr);
  ASSERT_NE(remove_btn, nullptr);
  ASSERT_NE(check_health_btn, nullptr);
  ASSERT_NE(clear_btn, nullptr);
  ASSERT_NE(previous_btn, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  ASSERT_EQ(table->rowCount(), 3);
  ASSERT_EQ(table->columnCount(), 7);
  EXPECT_EQ(table->currentRow(), 0);

  EXPECT_EQ(role_combo->currentIndex(), 0);
  EXPECT_FALSE(type_label->isHidden());
  EXPECT_FALSE(type_combo->isHidden());
  EXPECT_EQ(type_combo->currentIndex(), -1);
  EXPECT_EQ(port_combo->currentIndex(), -1);
  EXPECT_FALSE(baud_combo->currentText().isEmpty());

  EXPECT_TRUE(log->isReadOnly());
  EXPECT_TRUE(log->toPlainText().isEmpty());

  EXPECT_TRUE(refresh_btn->isEnabled());
  EXPECT_FALSE(connect_btn->isEnabled());
  EXPECT_FALSE(remove_btn->isEnabled());
  EXPECT_FALSE(check_health_btn->isEnabled());
  EXPECT_TRUE(clear_btn->isEnabled());
  EXPECT_TRUE(previous_btn->isEnabled());
  EXPECT_FALSE(continue_btn->isEnabled());
}

/**
 * ID: TC-DEV-WIN-002
 * Objective: Verify row selection in `DevicesTable()` and index changes in
 *   `RoleCombo()` remain synchronized and update `TypeLabel()` / `TypeCombo()`
 *   visibility per role.
 *
 * Steps:
 *   1. Select row `1` (DUT) in `DevicesTable()`.
 *   2. Set `RoleCombo()` to index `2` (Sniffer), then back to index `0`
 *      (Injector).
 *
 * Expected Value:
 *   - Row `1` sets `RoleCombo()` to `1` and `TypeLabel()` to `"DUT type"`
 *     (visible); index `2` selects row `2` and hides `TypeLabel()` and
 *     `TypeCombo()`; index `0` selects row `0` and shows `"Injector type"`.
 */
TEST_F(DevicesWindowTest, TableAndRoleComboStayInSync) {
  auto* table = DevicesTable();
  auto* role_combo = RoleCombo();
  auto* type_label = TypeLabel();
  auto* type_combo = TypeCombo();
  ASSERT_NE(table, nullptr);
  ASSERT_NE(role_combo, nullptr);
  ASSERT_NE(type_label, nullptr);
  ASSERT_NE(type_combo, nullptr);

  table->selectRow(1);
  EXPECT_EQ(role_combo->currentIndex(), 1);
  EXPECT_EQ(type_label->text(), QString::fromUtf8("DUT type"));
  EXPECT_FALSE(type_combo->isHidden());

  role_combo->setCurrentIndex(2);
  EXPECT_EQ(table->currentRow(), 2);
  EXPECT_TRUE(type_label->isHidden());
  EXPECT_TRUE(type_combo->isHidden());

  role_combo->setCurrentIndex(0);
  EXPECT_EQ(table->currentRow(), 0);
  EXPECT_EQ(type_label->text(), QString::fromUtf8("Injector type"));
  EXPECT_FALSE(type_label->isHidden());
  EXPECT_FALSE(type_combo->isHidden());
}

/**
 * ID: TC-DEV-WIN-003
 * Objective: Verify `SetPorts()` formats port entries and disables ports
 *   already assigned to another role when switching roles.
 *
 * Steps:
 *   1. Assign `"COM3"` to `DeviceRole::kInjector` via `SetDevice()`, then call
 *      `SetPorts()` with `"COM3"` (`"USB Serial"`) and `"COM4"` (empty
 *      description).
 *   2. Switch `RoleCombo()` to index `1` (DUT).
 *
 * Expected Value:
 *   - For Injector, `"COM3 – USB Serial"` (data `"COM3"`) and `"COM4"` are
 *     listed; for DUT, `"COM3"` displays
 *     `"COM3 – USB Serial  (in use by the Injector)"` and is disabled in the
 *     item model while `"COM4"` remains enabled.
 */
TEST_F(DevicesWindowTest, SetPortsPopulatesAndDisablesInUsePorts) {
  auto* role_combo = RoleCombo();
  auto* port_combo = PortCombo();
  ASSERT_NE(role_combo, nullptr);
  ASSERT_NE(port_combo, nullptr);

  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM3"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kAlive});
  window_.SetPorts({
      {QString::fromUtf8("COM3"), QString::fromUtf8("USB Serial")},
      {QString::fromUtf8("COM4"), QString()},
  });

  // For Injector (owner of COM3), both ports are enabled.
  ASSERT_EQ(port_combo->count(), 2);
  EXPECT_EQ(port_combo->itemText(0),
            QString::fromUtf8("COM3 \u2013 USB Serial"));
  EXPECT_EQ(port_combo->itemData(0).toString(), QString::fromUtf8("COM3"));
  EXPECT_EQ(port_combo->itemText(1), QString::fromUtf8("COM4"));

  // Switch to DUT: COM3 should be marked in-use and disabled.
  role_combo->setCurrentIndex(1);
  ASSERT_EQ(port_combo->count(), 2);
  EXPECT_EQ(
      port_combo->itemText(0),
      QString::fromUtf8("COM3 \u2013 USB Serial  (in use by the Injector)"));

  auto* model = qobject_cast<QStandardItemModel*>(port_combo->model());
  ASSERT_NE(model, nullptr);
  EXPECT_FALSE(model->item(0)->isEnabled());
  EXPECT_TRUE(model->item(1)->isEnabled());
}

/**
 * ID: TC-DEV-WIN-004
 * Objective: Verify `"Connect"` button enablement and `ConnectRequested`
 *   signal payloads for roles requiring a device type (`kInjector`) versus
 *   roles that do not (`kSniffer`).
 *
 * Steps:
 *   1. Populate `"COM5"` via `SetPorts()`, select `"COM5"` while `kInjector`
 *      is active, then select type `"BLE"` and baud `"230400"`, and click
 *      `"Connect"`.
 *   2. Switch `RoleCombo()` to index `2` (`kSniffer`), select `"COM5"`, and
 *      click `"Connect"`.
 *
 * Expected Value:
 *   - `"Connect"` stays disabled for `kInjector` until a type is chosen and
 *     emits `ConnectRequested(kInjector, "COM5", 230400, "BLE")`; for
 *     `kSniffer`, `"Connect"` is enabled with port alone and emits
 *     `ConnectRequested(kSniffer, "COM5", 115200, "")`.
 */
TEST_F(DevicesWindowTest, ConnectButtonEnablementAndSignal) {
  auto* role_combo = RoleCombo();
  auto* type_combo = TypeCombo();
  auto* port_combo = PortCombo();
  auto* baud_combo = BaudCombo();
  auto* connect_btn = FindButtonByText(QString::fromUtf8("Connect"));
  ASSERT_NE(role_combo, nullptr);
  ASSERT_NE(type_combo, nullptr);
  ASSERT_NE(port_combo, nullptr);
  ASSERT_NE(baud_combo, nullptr);
  ASSERT_NE(connect_btn, nullptr);

  window_.SetPorts(
      {{QString::fromUtf8("COM5"), QString::fromUtf8("USB Serial Adapter")}});

  // Injector requires both port and device type.
  port_combo->setCurrentIndex(0);
  EXPECT_FALSE(connect_btn->isEnabled());

  type_combo->setCurrentText(QString::fromUtf8("BLE"));
  baud_combo->setCurrentText(QString::fromUtf8("230400"));
  EXPECT_TRUE(connect_btn->isEnabled());

  QSignalSpy connect_spy(&window_, &DevicesWindow::ConnectRequested);
  connect_btn->click();

  ASSERT_EQ(connect_spy.count(), 1);
  const QList<QVariant> args = connect_spy.takeFirst();
  EXPECT_EQ(args.at(0).value<DeviceRole>(), DeviceRole::kInjector);
  EXPECT_EQ(args.at(1).toString(), QString::fromUtf8("COM5"));
  EXPECT_EQ(args.at(2).toInt(), 230400);
  EXPECT_EQ(args.at(3).toString(), QString::fromUtf8("BLE"));

  // Sniffer does not require a device type and emits an empty type string.
  role_combo->setCurrentIndex(2);
  port_combo->setCurrentIndex(0);
  EXPECT_TRUE(connect_btn->isEnabled());

  connect_btn->click();
  ASSERT_EQ(connect_spy.count(), 1);
  const QList<QVariant> sniffer_args = connect_spy.takeFirst();
  EXPECT_EQ(sniffer_args.at(0).value<DeviceRole>(), DeviceRole::kSniffer);
  EXPECT_EQ(sniffer_args.at(1).toString(), QString::fromUtf8("COM5"));
  EXPECT_EQ(sniffer_args.at(2).toInt(), 115200);
  EXPECT_TRUE(sniffer_args.at(3).toString().isEmpty());
}

/**
 * ID: TC-DEV-WIN-005
 * Objective: Verify `SetDevice()` updates table columns, form combo boxes,
 *   and action button states across connected and disconnected states, and
 *   emits `CheckHealthRequested` and `RemoveRequested` on button clicks.
 *
 * Steps:
 *   1. Call `SetPorts()` with `"COM7"` and `SetDevice()` for `kInjector` with
 *      `LinkState::kConnected` and `HealthState::kAlive`.
 *   2. Click `"Check health"` and `"Remove Selected"`.
 *   3. Call `SetDevice()` for `kInjector` on `"COM7"` with
 *      `LinkState::kNotConnected` and `HealthState::kNoResponse`.
 *
 * Expected Value:
 *   - Connected state populates row `0` (`"ZigBee"`, `"COM7"`, `"57600"`,
 *     `"Connected"`, `"Alive"`), syncs combos, disables `"Connect"`, enables
 *     `"Remove Selected"` and `"Check health"`, and emits both signals for
 *     `kInjector`; disconnected state shows `"Not connected"` /
 *     `"No response"`, re-enables `"Connect"`, and disables `"Check health"`.
 */
TEST_F(DevicesWindowTest, SetDeviceUpdatesTableAndActionButtons) {
  auto* table = DevicesTable();
  auto* type_combo = TypeCombo();
  auto* port_combo = PortCombo();
  auto* baud_combo = BaudCombo();
  auto* connect_btn = FindButtonByText(QString::fromUtf8("Connect"));
  auto* remove_btn = FindButtonByText(QString::fromUtf8("Remove Selected"));
  auto* check_health_btn = FindButtonByText(QString::fromUtf8("Check health"));
  ASSERT_NE(table, nullptr);
  ASSERT_NE(type_combo, nullptr);
  ASSERT_NE(port_combo, nullptr);
  ASSERT_NE(baud_combo, nullptr);
  ASSERT_NE(connect_btn, nullptr);
  ASSERT_NE(remove_btn, nullptr);
  ASSERT_NE(check_health_btn, nullptr);

  window_.SetPorts({{QString::fromUtf8("COM7"), QString()}});
  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM7"), 57600,
                     QString::fromUtf8("ZigBee"), LinkState::kConnected,
                     HealthState::kAlive});

  EXPECT_EQ(table->item(0, 1)->text(), QString::fromUtf8("ZigBee"));
  EXPECT_EQ(table->item(0, 2)->text(), QString::fromUtf8("COM7"));
  EXPECT_EQ(table->item(0, 3)->text(), QString::fromUtf8("57600"));
  EXPECT_EQ(table->item(0, 5)->text(), QString::fromUtf8("Connected"));
  EXPECT_EQ(table->item(0, 6)->text(), QString::fromUtf8("Alive"));

  EXPECT_EQ(type_combo->currentText(), QString::fromUtf8("ZigBee"));
  EXPECT_EQ(port_combo->currentData().toString(), QString::fromUtf8("COM7"));
  EXPECT_EQ(baud_combo->currentText(), QString::fromUtf8("57600"));

  EXPECT_FALSE(connect_btn->isEnabled());
  EXPECT_TRUE(remove_btn->isEnabled());
  EXPECT_TRUE(check_health_btn->isEnabled());

  QSignalSpy health_spy(&window_, &DevicesWindow::CheckHealthRequested);
  check_health_btn->click();
  ASSERT_EQ(health_spy.count(), 1);
  EXPECT_EQ(health_spy.takeFirst().at(0).value<DeviceRole>(),
            DeviceRole::kInjector);

  QSignalSpy remove_spy(&window_, &DevicesWindow::RemoveRequested);
  remove_btn->click();
  ASSERT_EQ(remove_spy.count(), 1);
  EXPECT_EQ(remove_spy.takeFirst().at(0).value<DeviceRole>(),
            DeviceRole::kInjector);

  // Disconnected state with an assigned port
  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM7"), 57600,
                     QString::fromUtf8("ZigBee"), LinkState::kNotConnected,
                     HealthState::kNoResponse});
  EXPECT_EQ(table->item(0, 5)->text(), QString::fromUtf8("Not connected"));
  EXPECT_EQ(table->item(0, 6)->text(), QString::fromUtf8("No response"));
  EXPECT_TRUE(connect_btn->isEnabled());
  EXPECT_TRUE(remove_btn->isEnabled());
  EXPECT_FALSE(check_health_btn->isEnabled());
}

/**
 * ID: TC-DEV-WIN-006
 * Objective: Verify `StatusLabel()`, `RequiredLabel()`, `HintLabel()`, and
 *   `"Continue"` button enablement update dynamically based on whether both
 *   required roles (`kInjector` and `kDut`) are connected.
 *
 * Steps:
 *   1. Connect only `kInjector`, then also connect `kSniffer`.
 *   2. Reset `kInjector` to `LinkState::kNotSelected` and connect only `kDut`.
 *   3. Connect both `kInjector` and `kDut`.
 *
 * Expected Value:
 *   - With only `kInjector` (with or without `kSniffer`), status is
 *     `"Offline"`, count is `"1 / 2"`, hint mentions `"DUT"`, and
 *     `"Continue"` is disabled; with only `kDut`, count is `"1 / 2"` and hint
 *     mentions `"Injector"`; with both connected, status is `"Online"`, count
 *     is `"2 / 2"`, hint is empty, and `"Continue"` is enabled.
 */
TEST_F(DevicesWindowTest, OnlineStatusHintsAndContinueButton) {
  auto* status_label = StatusLabel();
  auto* required_label = RequiredLabel();
  auto* hint_label = HintLabel();
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(status_label, nullptr);
  ASSERT_NE(required_label, nullptr);
  ASSERT_NE(hint_label, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  // Only Injector connected -> still offline, needs DUT.
  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM1"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kUnknown});
  EXPECT_TRUE(status_label->text().contains(QString::fromUtf8("Offline"),
                                            Qt::CaseInsensitive));
  EXPECT_TRUE(required_label->text().contains(QString::fromUtf8("1 / 2")));
  EXPECT_TRUE(hint_label->text().contains(QString::fromUtf8("DUT")));
  EXPECT_FALSE(hint_label->text().contains(QString::fromUtf8("Injector")));
  EXPECT_FALSE(continue_btn->isEnabled());

  // Connecting Sniffer alone does not satisfy required devices.
  window_.SetDevice({DeviceRole::kSniffer, QString::fromUtf8("COM9"), 115200,
                     QString(), LinkState::kConnected, HealthState::kUnknown});
  EXPECT_TRUE(required_label->text().contains(QString::fromUtf8("1 / 2")));
  EXPECT_FALSE(continue_btn->isEnabled());

  // Only DUT connected -> needs Injector.
  window_.SetDevice({DeviceRole::kInjector, QString(), 0, QString(),
                     LinkState::kNotSelected, HealthState::kUnknown});
  window_.SetDevice({DeviceRole::kDut, QString::fromUtf8("COM2"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kUnknown});
  EXPECT_TRUE(required_label->text().contains(QString::fromUtf8("1 / 2")));
  EXPECT_TRUE(hint_label->text().contains(QString::fromUtf8("Injector")));
  EXPECT_FALSE(hint_label->text().contains(QString::fromUtf8("DUT")));
  EXPECT_FALSE(continue_btn->isEnabled());

  // Both Injector and DUT connected -> Online and Continue enabled.
  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM1"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kUnknown});
  EXPECT_TRUE(status_label->text().contains(QString::fromUtf8("Online"),
                                            Qt::CaseInsensitive));
  EXPECT_TRUE(required_label->text().contains(QString::fromUtf8("2 / 2")));
  EXPECT_TRUE(hint_label->text().isEmpty());
  EXPECT_TRUE(continue_btn->isEnabled());
}

/**
 * ID: TC-DEV-WIN-007
 * Objective: Verify `SetPorts()` labels unsupported ports as not supported and
 *   disables them in `PortCombo()`.
 *
 * Steps:
 *   1. Call `SetPorts()` with supported `"COM1"` (`"STLink"`) and unsupported
 *      `"COM2"` (`"Unknown USB"`).
 *   2. Check item texts and enabled states in `PortCombo()`.
 *
 * Expected Value:
 *   - `"COM2"` displays `"COM2 – Unknown USB  (not supported)"` and is disabled
 *     in the item model, while `"COM1"` stays enabled.
 */
TEST_F(DevicesWindowTest, GraysOutUnsupportedPorts) {
  auto* port_combo = PortCombo();
  ASSERT_NE(port_combo, nullptr);

  window_.SetPorts({
      {QString::fromUtf8("COM1"), QString::fromUtf8("STLink"), true},
      {QString::fromUtf8("COM2"), QString::fromUtf8("Unknown USB"), false},
  });

  ASSERT_EQ(port_combo->count(), 2);
  EXPECT_EQ(port_combo->itemText(1),
            QString::fromUtf8("COM2 \u2013 Unknown USB  (not supported)"));

  auto* model = qobject_cast<QStandardItemModel*>(port_combo->model());
  ASSERT_NE(model, nullptr);
  EXPECT_TRUE(model->item(0)->isEnabled());
  EXPECT_FALSE(model->item(1)->isEnabled());
}

/**
 * ID: TC-DEV-WIN-008
 * Objective: Verify updating another role with `SetDevice()` disables the port
 *   it uses without clearing the current role's selected port.
 *
 * Steps:
 *   1. Call `SetPorts()` with `"COM3"` and `"COM4"`, then select `"COM3"`
 *      while viewing `kInjector` (row `0`).
 *   2. Call `SetDevice()` to assign `"COM4"` to `kDut` as connected and alive.
 *
 * Expected Value:
 *   - `"COM3"` remains selected and enabled for `kInjector`, while `"COM4"`
 *     displays `"COM4  (in use by the DUT)"` and is disabled in the item
 *     model.
 */
TEST_F(DevicesWindowTest, SetDeviceForOtherRoleUpdatesPortAvailability) {
  auto* port_combo = PortCombo();
  ASSERT_NE(port_combo, nullptr);

  window_.SetPorts({
      {QString::fromUtf8("COM3"), QString()},
      {QString::fromUtf8("COM4"), QString()},
  });
  ASSERT_EQ(port_combo->count(), 2);

  // Currently viewing Injector (row 0); select COM3
  port_combo->setCurrentIndex(0);
  EXPECT_EQ(port_combo->currentData().toString(), QString::fromUtf8("COM3"));

  // Update DUT (row 1) to use COM4 while Injector is still selected
  window_.SetDevice({DeviceRole::kDut, QString::fromUtf8("COM4"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kAlive});

  // COM3 stays selected for Injector, while COM4 becomes disabled
  EXPECT_EQ(port_combo->currentData().toString(), QString::fromUtf8("COM3"));
  EXPECT_EQ(port_combo->itemText(1),
            QString::fromUtf8("COM4  (in use by the DUT)"));

  auto* model = qobject_cast<QStandardItemModel*>(port_combo->model());
  ASSERT_NE(model, nullptr);
  EXPECT_TRUE(model->item(0)->isEnabled());
  EXPECT_FALSE(model->item(1)->isEnabled());
}

/**
 * ID: TC-DEV-WIN-009
 * Objective: Verify calling `SetPorts()` again keeps the selected port when
 *   it is still present and clears the selection when it disappears.
 *
 * Steps:
 *   1. Populate `"COM1"` and `"COM2"`, set type to `"BLE"`, and select
 *      `"COM2"`.
 *   2. Call `SetPorts()` with only `"COM2"`.
 *   3. Call `SetPorts()` with only `"COM3"`.
 *
 * Expected Value:
 *   - When `"COM2"` is still listed, it stays selected and `"Connect"` stays
 *     enabled; when only `"COM3"` is listed, `PortCombo()` resets to index
 *     `-1` and `"Connect"` is disabled.
 */
TEST_F(DevicesWindowTest, RefreshPortsPreservesOrClearsCurrentSelection) {
  auto* type_combo = TypeCombo();
  auto* port_combo = PortCombo();
  auto* connect_btn = FindButtonByText(QString::fromUtf8("Connect"));
  ASSERT_NE(type_combo, nullptr);
  ASSERT_NE(port_combo, nullptr);
  ASSERT_NE(connect_btn, nullptr);

  window_.SetPorts({
      {QString::fromUtf8("COM1"), QString()},
      {QString::fromUtf8("COM2"), QString()},
  });
  type_combo->setCurrentText(QString::fromUtf8("BLE"));
  port_combo->setCurrentIndex(1);  // Select COM2
  ASSERT_TRUE(connect_btn->isEnabled());

  // Refresh with COM2 still present -> selection and Connect state preserved
  window_.SetPorts({{QString::fromUtf8("COM2"), QString()}});
  EXPECT_EQ(port_combo->currentData().toString(), QString::fromUtf8("COM2"));
  EXPECT_TRUE(connect_btn->isEnabled());

  // Refresh without COM2 -> selection cleared and Connect disabled
  window_.SetPorts({{QString::fromUtf8("COM3"), QString()}});
  EXPECT_EQ(port_combo->currentIndex(), -1);
  EXPECT_FALSE(connect_btn->isEnabled());
}

/**
 * ID: TC-DEV-WIN-010
 * Objective: Verify `AppendLog()` appends timestamped messages to
 *   `ConnectionLog()` and clicking `"Clear"` empties the log.
 *
 * Steps:
 *   1. Call `window_.AppendLog("Injector connected")` and inspect
 *      `ConnectionLog()->toPlainText()`.
 *   2. Click the `"Clear"` button.
 *
 * Expected Value:
 *   - Log text contains a timestamp colon (`':'`) and ends with
 *     `"  Injector connected"`, then becomes empty after clicking `"Clear"`.
 */
TEST_F(DevicesWindowTest, AppendLogAndClear) {
  auto* log = ConnectionLog();
  auto* clear_btn = FindButtonByText(QString::fromUtf8("Clear"));
  ASSERT_NE(log, nullptr);
  ASSERT_NE(clear_btn, nullptr);

  window_.AppendLog(QString::fromUtf8("Injector connected"));
  const QString text = log->toPlainText();
  EXPECT_TRUE(text.endsWith(QString::fromUtf8("  Injector connected")));
  EXPECT_TRUE(text.contains(QChar::fromLatin1(':')));

  clear_btn->click();
  EXPECT_TRUE(log->toPlainText().isEmpty());
}

/**
 * ID: TC-DEV-WIN-011
 * Objective: Verify `"Refresh"`, `"Previous step"`, `"Continue"` (when
 *   required devices are connected), and `CloseRequested` emit their
 *   corresponding window signals.
 *
 * Steps:
 *   1. Attach `QSignalSpy` instances to `RefreshPortsRequested`,
 *      `PreviousRequested`, `ContinueRequested`, and
 *      `OpenMainWindowRequested`.
 *   2. Click `"Refresh"` and `"Previous step"`, connect `kInjector` and `kDut`
 *      and click `"Continue"`, then emit `window_.CloseRequested()`.
 *
 * Expected Value:
 *   - Each of the four signals is emitted exactly once (`count() == 1`).
 */
TEST_F(DevicesWindowTest, NavigationAndCloseSignals) {
  auto* refresh_btn = FindButtonByText(QString::fromUtf8("Refresh"));
  auto* previous_btn = FindButtonByText(QString::fromUtf8("Previous step"));
  auto* continue_btn = FindButtonByText(QString::fromUtf8("Continue"));
  ASSERT_NE(refresh_btn, nullptr);
  ASSERT_NE(previous_btn, nullptr);
  ASSERT_NE(continue_btn, nullptr);

  QSignalSpy refresh_spy(&window_, &DevicesWindow::RefreshPortsRequested);
  QSignalSpy previous_spy(&window_, &DevicesWindow::PreviousRequested);
  QSignalSpy continue_spy(&window_, &DevicesWindow::ContinueRequested);
  QSignalSpy close_spy(&window_, &DevicesWindow::OpenMainWindowRequested);

  refresh_btn->click();
  EXPECT_EQ(refresh_spy.count(), 1);

  previous_btn->click();
  EXPECT_EQ(previous_spy.count(), 1);

  window_.SetDevice({DeviceRole::kInjector, QString::fromUtf8("COM1"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kUnknown});
  window_.SetDevice({DeviceRole::kDut, QString::fromUtf8("COM2"), 115200,
                     QString::fromUtf8("BLE"), LinkState::kConnected,
                     HealthState::kUnknown});
  continue_btn->click();
  EXPECT_EQ(continue_spy.count(), 1);

  emit window_.CloseRequested();
  EXPECT_EQ(close_spy.count(), 1);
}

}  // namespace
}  // namespace devices_window
}  // namespace gui
}  // namespace stfuzz
