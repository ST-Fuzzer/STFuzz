#include "gui/DevicesWindow.hpp"

#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtmetamacros.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtWidgets/qabstractitemview.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qsizepolicy.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qwidget.h>

#include <array>
#include <initializer_list>

#include "gui/FramedDialog.hpp"

namespace stfuzz::gui::devices_window {

namespace {

constexpr const char* kStyleSheet = R"(
QLabel#field_label { color: #425a78; font-size: 13px; }
QLabel#status_label { font-size: 14px; font-weight: bold; }
QLabel#required_label { font-size: 14px; }
QLabel#hint_label { color: #425a78; font-size: 13px; }
QLabel#section_title { font-size: 14px; font-weight: bold; }
QFrame#settings_box { border: 1px solid #bdc5d0; background: white; }
QTableWidget { background: white; color: #03234b; border: 1px solid #8191a5;
               gridline-color: transparent; font-size: 14px; }
QTableWidget::item { padding: 0 10px; }
QTableWidget::item:selected { background: #3cb4e6; color: #03234b; }
QHeaderView::section { background: #03234b; color: white; border: none;
                       padding: 4px 10px; font-weight: bold; }
QComboBox { background: white; color: #03234b; border: 1px solid #8191a5;
            padding: 4px 8px; font-size: 14px; }
QComboBox:disabled { background: #eef0f4; color: #7b8a9e;
                     border: 1px solid #d7dde6; }
QComboBox::drop-down { width: 24px; border: none; background: transparent; }
QPlainTextEdit { background: white; color: #03234b;
                 border: 1px solid #8191a5; font-size: 13px; }
)";

constexpr const char* kGreen = "#3fa66a";
constexpr const char* kPink = "#e6007e";
constexpr const char* kGrey = "#8f9bad";

constexpr int kWindowWidth = 860;
constexpr int kSectionGap = 14;
constexpr int kRowGap = 8;
constexpr int kDotSize = 10;
constexpr int kRowHeight = 30;
constexpr int kTableHeight = 122;
constexpr int kLogHeight = 130;
constexpr int kRoleCount = 3;
constexpr int kRequiredCount = 2;
constexpr int kSnifferRow = 2;
constexpr int kDefaultBaudRate = 115200;
constexpr int kColumnCount = 7;
constexpr int kRoleColumn = 0;
constexpr int kTypeColumn = 1;
constexpr int kPortColumn = 2;
constexpr int kBaudColumn = 3;
constexpr int kRequiredColumn = 4;
constexpr int kLinkColumn = 5;
constexpr int kHealthColumn = 6;
constexpr int kRoleColumnWidth = 100;
constexpr int kTypeColumnWidth = 100;
constexpr int kPortColumnWidth = 90;
constexpr int kBaudColumnWidth = 100;
constexpr int kRequiredColumnWidth = 100;
constexpr int kLinkColumnWidth = 160;
constexpr int kArrowAreaWidth = 24;
constexpr int kArrowHalfWidth = 4;
constexpr int kArrowTop = 2;
constexpr int kArrowBottom = 3;
constexpr int kArrowPointCount = 3;
constexpr const char* kArrowColor = "#03234b";
constexpr const char* kArrowDisabledColor = "#a0acbb";

QString Text(const char* text) { return QString::fromUtf8(text); }

QStringList Texts(std::initializer_list<const char*> texts) {
  QStringList list;
  for (const char* text : texts) {
    list.append(Text(text));
  }
  return list;
}

QLabel* MakeLabel(const char* text, const char* object_name) {
  auto* label = new QLabel(Text(text));
  label->setObjectName(Text(object_name));
  return label;
}

QString Dash() { return Text("\u2014"); }

bool RoleHasType(int role) { return role != kSnifferRow; }

void KeepSizeWhenHidden(QWidget* widget) {
  QSizePolicy policy = widget->sizePolicy();
  policy.setRetainSizeWhenHidden(true);
  widget->setSizePolicy(policy);
}

class ArrowComboBox : public QComboBox {
 public:
  using QComboBox::QComboBox;

 protected:
  void paintEvent(QPaintEvent* event) override {
    QComboBox::paintEvent(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(
        QColor(Text(isEnabled() ? kArrowColor : kArrowDisabledColor)));
    const int center_x = width() - (kArrowAreaWidth / 2) - 1;
    const int center_y = height() / 2;
    const std::array<QPoint, kArrowPointCount> triangle = {
        QPoint(center_x - kArrowHalfWidth, center_y - kArrowTop),
        QPoint(center_x + kArrowHalfWidth, center_y - kArrowTop),
        QPoint(center_x, center_y + kArrowBottom),
    };
    painter.drawPolygon(triangle.data(), static_cast<int>(triangle.size()));
  }
};

QPixmap DotPixmap(const QColor& color) {
  QPixmap pixmap(kDotSize, kDotSize);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(color);
  painter.drawEllipse(0, 0, kDotSize, kDotSize);
  return pixmap;
}

QString LinkText(LinkState link) {
  switch (link) {
    case LinkState::kConnected:
      return Text("Connected");
    case LinkState::kNotConnected:
      return Text("Not connected");
    case LinkState::kNotUsed:
      return Text("Not used");
    case LinkState::kNotSelected:
      break;
  }
  return Text("Not selected");
}

QColor LinkColor(LinkState link) {
  switch (link) {
    case LinkState::kConnected:
      return {Text(kGreen)};
    case LinkState::kNotConnected:
      return {Text(kPink)};
    case LinkState::kNotSelected:
    case LinkState::kNotUsed:
      break;
  }
  return {Text(kGrey)};
}

QString HealthText(HealthState health) {
  switch (health) {
    case HealthState::kAlive:
      return Text("Alive");
    case HealthState::kNoResponse:
      return Text("No response");
    case HealthState::kUnknown:
      break;
  }
  return Dash();
}

QColor HealthColor(HealthState health) {
  switch (health) {
    case HealthState::kAlive:
      return {Text(kGreen)};
    case HealthState::kNoResponse:
      return {Text(kPink)};
    case HealthState::kUnknown:
      break;
  }
  return {Text(kGrey)};
}

QString HintText(bool injector, bool dut) {
  if (!injector && !dut) {
    return Text("Connect the Injector and DUT to continue.");
  }
  if (!injector) {
    return Text("Connect the Injector to continue.");
  }
  if (!dut) {
    return Text("Connect the DUT to continue.");
  }
  return {};
}

QList<DeviceInfo> MakeDevices() {
  QList<DeviceInfo> devices(kRoleCount);
  for (int row = 0; row < kRoleCount; ++row) {
    devices[row].role = static_cast<DeviceRole>(row);
  }
  devices[kSnifferRow].link = LinkState::kNotUsed;
  return devices;
}

}  // namespace

DevicesWindow::DevicesWindow(QWidget* parent)
    : FramedDialog(Text("Devices"), Text(kStyleSheet), parent),
      status_dot_(new QLabel),
      status_label_(MakeLabel("System status: Offline", "status_label")),
      required_label_(MakeLabel("", "required_label")),
      devices_table_(new QTableWidget(kRoleCount, kColumnCount)),
      role_combo_(new ArrowComboBox),
      type_label_(MakeLabel("Injector type", "field_label")),
      type_combo_(new ArrowComboBox),
      port_combo_(new ArrowComboBox),
      baud_combo_(new ArrowComboBox),
      refresh_button_(new QPushButton(Text("Refresh"))),
      connect_button_(new QPushButton(Text("Connect"))),
      remove_button_(new QPushButton(Text("Remove Selected"))),
      check_health_button_(new QPushButton(Text("Check health"))),
      connection_log_(new QPlainTextEdit),
      clear_button_(new QPushButton(Text("Clear"))),
      hint_label_(MakeLabel("", "hint_label")),
      previous_button_(new QPushButton(Text("Previous step"))),
      continue_button_(new QPushButton(Text("Continue"))),
      devices_(MakeDevices()) {
  setFixedWidth(kWindowWidth);

  role_combo_->addItems(Texts({"Injector", "DUT", "Sniffer"}));
  type_combo_->addItems(Texts({"BLE", "ZigBee"}));
  type_combo_->setPlaceholderText(Text("Select type"));
  KeepSizeWhenHidden(type_label_);
  KeepSizeWhenHidden(type_combo_);
  type_combo_->setCurrentIndex(-1);
  port_combo_->setPlaceholderText(Text("Select a port"));
  port_combo_->setCurrentIndex(-1);
  for (const int rate : {9600, 19200, 38400, 57600, 115200, 230400, 460800}) {
    baud_combo_->addItem(QString::number(rate));
  }
  baud_combo_->setCurrentText(QString::number(kDefaultBaudRate));

  devices_table_->setHorizontalHeaderLabels(Texts(
      {"Role", "Type", "Port", "Baud rate", "Required", "Link", "Health"}));
  devices_table_->verticalHeader()->hide();
  devices_table_->verticalHeader()->setDefaultSectionSize(kRowHeight);
  devices_table_->horizontalHeader()->setFixedHeight(kRowHeight);
  QHeaderView* header = devices_table_->horizontalHeader();
  header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  header->setSectionResizeMode(QHeaderView::Fixed);
  header->resizeSection(kRoleColumn, kRoleColumnWidth);
  header->resizeSection(kTypeColumn, kTypeColumnWidth);
  header->resizeSection(kPortColumn, kPortColumnWidth);
  header->resizeSection(kBaudColumn, kBaudColumnWidth);
  header->resizeSection(kRequiredColumn, kRequiredColumnWidth);
  header->resizeSection(kLinkColumn, kLinkColumnWidth);
  header->setSectionResizeMode(kHealthColumn, QHeaderView::Stretch);
  devices_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  devices_table_->setSelectionMode(QAbstractItemView::SingleSelection);
  devices_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  devices_table_->setIconSize(QSize(kDotSize, kDotSize));
  devices_table_->setFocusPolicy(Qt::NoFocus);
  devices_table_->setShowGrid(false);
  devices_table_->setFixedHeight(kTableHeight);
  for (int row = 0; row < kRoleCount; ++row) {
    devices_table_->setItem(row, kRoleColumn,
                            new QTableWidgetItem(role_combo_->itemText(row)));
    devices_table_->setItem(
        row, kRequiredColumn,
        new QTableWidgetItem(Text(row < kRequiredCount ? "Yes" : "Optional")));
    UpdateRow(row);
  }

  status_dot_->setFixedSize(kDotSize, kDotSize);
  connection_log_->setReadOnly(true);
  connection_log_->setPlaceholderText(Text("No events yet."));
  connection_log_->setFixedHeight(kLogHeight);
  continue_button_->setProperty("primary", true);
  continue_button_->setDefault(true);

  auto* status_row = new QHBoxLayout;
  status_row->setSpacing(kRowGap);
  status_row->addWidget(status_dot_);
  status_row->addWidget(status_label_);
  status_row->addStretch(1);
  status_row->addWidget(required_label_);

  auto* settings_grid = new QGridLayout;
  settings_grid->setHorizontalSpacing(kRowGap);
  settings_grid->setVerticalSpacing(2);
  settings_grid->addWidget(MakeLabel("Role", "field_label"), 0, 0);
  settings_grid->addWidget(type_label_, 0, 1);
  settings_grid->addWidget(MakeLabel("Port", "field_label"), 0, 2);
  settings_grid->addWidget(MakeLabel("Baud rate", "field_label"), 0, 3);
  settings_grid->addWidget(role_combo_, 1, 0);
  settings_grid->addWidget(type_combo_, 1, 1);
  settings_grid->addWidget(port_combo_, 1, 2);
  settings_grid->addWidget(baud_combo_, 1, 3);
  settings_grid->addWidget(refresh_button_, 1, 4);
  settings_grid->setColumnStretch(2, 2);

  auto* action_row = new QHBoxLayout;
  action_row->setSpacing(kRowGap);
  action_row->addWidget(connect_button_);
  action_row->addWidget(remove_button_);
  action_row->addWidget(check_health_button_);
  action_row->addStretch(1);

  auto* settings_box = new QFrame;
  settings_box->setObjectName(Text("settings_box"));
  auto* box_layout = new QVBoxLayout(settings_box);
  box_layout->addWidget(
      MakeLabel("Settings for the selected role", "section_title"));
  box_layout->addLayout(settings_grid);
  box_layout->addLayout(action_row);

  auto* log_row = new QHBoxLayout;
  log_row->addWidget(MakeLabel("Connection log", "section_title"));
  log_row->addStretch(1);
  log_row->addWidget(clear_button_);

  auto* footer_row = new QHBoxLayout;
  footer_row->setSpacing(kRowGap);
  footer_row->addWidget(previous_button_);
  footer_row->addStretch(1);
  footer_row->addWidget(hint_label_);
  footer_row->addWidget(continue_button_);

  QVBoxLayout* layout = BodyLayout();
  layout->addLayout(status_row);
  layout->addWidget(devices_table_);
  layout->addSpacing(kSectionGap);
  layout->addWidget(settings_box);
  layout->addSpacing(kSectionGap);
  layout->addLayout(log_row);
  layout->addWidget(connection_log_);
  layout->addSpacing(kSectionGap);
  layout->addLayout(footer_row);

  devices_table_->selectRow(0);
  LoadRoleSettings();
  UpdateControls();

  connect(devices_table_, &QTableWidget::itemSelectionChanged, this,
          &DevicesWindow::OnTableSelectionChanged);
  connect(role_combo_, &QComboBox::currentIndexChanged, this,
          &DevicesWindow::OnRoleChanged);
  connect(type_combo_, &QComboBox::currentIndexChanged, this,
          &DevicesWindow::UpdateControls);
  connect(port_combo_, &QComboBox::currentIndexChanged, this,
          &DevicesWindow::UpdateControls);
  connect(refresh_button_, &QPushButton::clicked, this,
          &DevicesWindow::RefreshPortsRequested);
  connect(connect_button_, &QPushButton::clicked, this,
          &DevicesWindow::OnConnectClicked);
  connect(remove_button_, &QPushButton::clicked, this,
          &DevicesWindow::OnRemoveClicked);
  connect(check_health_button_, &QPushButton::clicked, this,
          &DevicesWindow::OnCheckHealthClicked);
  connect(clear_button_, &QPushButton::clicked, connection_log_,
          &QPlainTextEdit::clear);
  connect(previous_button_, &QPushButton::clicked, this,
          &DevicesWindow::PreviousRequested);
  connect(continue_button_, &QPushButton::clicked, this,
          &DevicesWindow::ContinueRequested);
  connect(this, &FramedDialog::CloseRequested, this,
          &DevicesWindow::OpenMainWindowRequested);
}

void DevicesWindow::SetPorts(const QList<PortInfo>& ports) {
  ports_ = ports;
  RebuildPortCombo(port_combo_->currentData().toString());
  UpdateControls();
}

void DevicesWindow::SetDevice(const DeviceInfo& device) {
  const int row = static_cast<int>(device.role);
  devices_[row] = device;
  UpdateRow(row);
  if (row == SelectedRole()) {
    LoadRoleSettings();
  } else {
    RebuildPortCombo(port_combo_->currentData().toString());
  }
  UpdateControls();
}

void DevicesWindow::AppendLog(const QString& message) {
  connection_log_->appendPlainText(
      QTime::currentTime().toString(Text("HH:mm:ss")) + Text("  ") + message);
}

int DevicesWindow::SelectedRole() const { return role_combo_->currentIndex(); }

int DevicesWindow::PortOwner(const QString& port, int except_role) const {
  for (int role = 0; role < kRoleCount; ++role) {
    if (role != except_role && devices_[role].port == port) {
      return role;
    }
  }
  return -1;
}

bool DevicesWindow::IsConnected(DeviceRole role) const {
  return devices_[static_cast<int>(role)].link == LinkState::kConnected;
}

void DevicesWindow::OnTableSelectionChanged() {
  const int row = devices_table_->currentRow();
  if (row >= 0 && row != SelectedRole()) {
    role_combo_->setCurrentIndex(row);
  }
}

void DevicesWindow::OnRoleChanged(int index) {
  devices_table_->selectRow(index);
  LoadRoleSettings();
  UpdateControls();
}

void DevicesWindow::OnConnectClicked() {
  emit ConnectRequested(
      static_cast<DeviceRole>(SelectedRole()),
      port_combo_->currentData().toString(), baud_combo_->currentText().toInt(),
      RoleHasType(SelectedRole()) ? type_combo_->currentText() : QString());
}

void DevicesWindow::OnRemoveClicked() {
  emit RemoveRequested(static_cast<DeviceRole>(SelectedRole()));
}

void DevicesWindow::OnCheckHealthClicked() {
  emit CheckHealthRequested(static_cast<DeviceRole>(SelectedRole()));
}

void DevicesWindow::LoadRoleSettings() {
  const DeviceInfo& device = devices_[SelectedRole()];
  const QSignalBlocker type_blocker(type_combo_);
  const QSignalBlocker baud_blocker(baud_combo_);
  const bool has_type = RoleHasType(SelectedRole());
  type_label_->setText(role_combo_->currentText() + Text(" type"));
  type_label_->setVisible(has_type);
  type_combo_->setVisible(has_type);
  type_combo_->setCurrentIndex(type_combo_->findText(device.device_type));
  baud_combo_->setCurrentText(QString::number(
      device.baud_rate == 0 ? kDefaultBaudRate : device.baud_rate));
  RebuildPortCombo(device.port);
}

void DevicesWindow::RebuildPortCombo(const QString& wanted_port) {
  const int role = SelectedRole();
  const QSignalBlocker blocker(port_combo_);
  port_combo_->clear();
  auto* model = qobject_cast<QStandardItemModel*>(port_combo_->model());
  for (const PortInfo& port : ports_) {
    QString text = port.name;
    if (!port.description.isEmpty()) {
      text += Text(" ") + QChar(u'\u2013') + Text(" ") + port.description;
    }
    const int owner = PortOwner(port.name, role);
    if (owner >= 0) {
      text +=
          Text("  (in use by the ") + role_combo_->itemText(owner) + Text(")");
    }
    port_combo_->addItem(text, port.name);
    if (owner >= 0 && model != nullptr) {
      model->item(port_combo_->count() - 1)->setEnabled(false);
    }
  }
  port_combo_->setCurrentIndex(port_combo_->findData(wanted_port));
}

void DevicesWindow::UpdateRow(int row) {
  const DeviceInfo& device = devices_[row];
  const bool has_type = RoleHasType(row) && !device.device_type.isEmpty();
  devices_table_->setItem(
      row, kTypeColumn,
      new QTableWidgetItem(has_type ? device.device_type : Dash()));
  devices_table_->setItem(
      row, kPortColumn,
      new QTableWidgetItem(device.port.isEmpty() ? Dash() : device.port));
  devices_table_->setItem(
      row, kBaudColumn,
      new QTableWidgetItem(
          device.baud_rate == 0 ? Dash() : QString::number(device.baud_rate)));

  auto* link_item = new QTableWidgetItem(LinkText(device.link));
  link_item->setIcon(QIcon(DotPixmap(LinkColor(device.link))));
  devices_table_->setItem(row, kLinkColumn, link_item);

  auto* health_item = new QTableWidgetItem(HealthText(device.health));
  health_item->setIcon(QIcon(DotPixmap(HealthColor(device.health))));
  devices_table_->setItem(row, kHealthColumn, health_item);
}

void DevicesWindow::UpdateControls() {
  const DeviceInfo& device = devices_[SelectedRole()];
  const bool connected = device.link == LinkState::kConnected;
  const bool ready =
      (!RoleHasType(SelectedRole()) || type_combo_->currentIndex() >= 0) &&
      port_combo_->currentIndex() >= 0;
  connect_button_->setEnabled(ready && !connected);
  remove_button_->setEnabled(!device.port.isEmpty());
  check_health_button_->setEnabled(connected);

  const bool injector = IsConnected(DeviceRole::kInjector);
  const bool dut = IsConnected(DeviceRole::kDut);
  const bool online = injector && dut;
  const int connected_count =
      static_cast<int>(injector) + static_cast<int>(dut);
  status_dot_->setPixmap(DotPixmap(QColor(Text(online ? kGreen : kPink))));
  status_label_->setText(
      Text(online ? "System status: Online" : "System status: Offline"));
  required_label_->setText(Text("Required devices connected: %1 / %2")
                               .arg(connected_count)
                               .arg(kRequiredCount));
  hint_label_->setText(HintText(injector, dut));
  continue_button_->setEnabled(online);
}

}  // namespace stfuzz::gui::devices_window
