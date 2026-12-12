#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

#include "gui/FramedDialog.hpp"

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QWidget;

namespace stfuzz {
namespace gui {
namespace devices_window {

enum class DeviceRole { kInjector, kDut, kSniffer };

enum class LinkState { kNotSelected, kConnected, kNotConnected, kNotUsed };

enum class HealthState { kUnknown, kAlive, kNoResponse };

struct PortInfo {
  QString name;
  QString description;
  bool supported = true;
};

struct DeviceInfo {
  DeviceRole role = DeviceRole::kInjector;
  QString port;
  int baud_rate = 0;
  QString device_type;
  LinkState link = LinkState::kNotSelected;
  HealthState health = HealthState::kUnknown;
};

class DevicesWindow : public framed_dialog::FramedDialog {
  Q_OBJECT

 public:
  explicit DevicesWindow(QWidget* parent = nullptr);

  void SetPorts(const QList<PortInfo>& ports);
  void SetDevice(const DeviceInfo& device);
  void AppendLog(const QString& message);
  [[nodiscard]] const QList<DeviceInfo>& devices() const { return devices_; }
  void ShowProblem(const QString& message);
  void ClearProblem();

 signals:
  void RefreshPortsRequested();
  void ConnectRequested(DeviceRole role, const QString& port, int baud_rate,
                        const QString& device_type);
  void RemoveRequested(DeviceRole role);
  void CheckHealthRequested(DeviceRole role);
  void PreviousRequested();
  void ContinueRequested();
  void OpenMainWindowRequested();

 private:
  void OnTableSelectionChanged();
  void OnRoleChanged(int index);
  void OnConnectClicked();
  void OnRemoveClicked();
  void OnCheckHealthClicked();
  void LoadRoleSettings();
  void RebuildPortCombo(const QString& wanted_port);
  void UpdateRow(int row);
  void UpdateControls();
  [[nodiscard]] int SelectedRole() const;
  [[nodiscard]] int PortOwner(const QString& port, int except_role) const;
  [[nodiscard]] bool IsConnected(DeviceRole role) const;

  QLabel* status_dot_;
  QLabel* status_label_;
  QLabel* required_label_;
  QTableWidget* devices_table_;
  QComboBox* role_combo_;
  QLabel* type_label_;
  QComboBox* type_combo_;
  QComboBox* port_combo_;
  QComboBox* baud_combo_;
  QPushButton* refresh_button_;
  QPushButton* connect_button_;
  QPushButton* remove_button_;
  QPushButton* check_health_button_;
  QPlainTextEdit* connection_log_;
  QPushButton* clear_button_;
  QLabel* hint_label_;
  QPushButton* previous_button_;
  QPushButton* continue_button_;
  QList<DeviceInfo> devices_;
  QList<PortInfo> ports_;
  QLabel* banner_label_;
};

}  // namespace devices_window
}  // namespace gui
}  // namespace stfuzz
