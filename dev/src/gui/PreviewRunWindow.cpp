#include "gui/PreviewRunWindow.hpp"

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qsizepolicy.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qwidget.h>

#include <array>
#include <cstddef>

#include "gui/FramedDialog.hpp"

namespace stfuzz {
namespace gui {
namespace preview_run_window {

namespace {

constexpr const char* kStyleSheet = R"(
QFrame#card { background: white; border: 1px solid #bdc5d0; }
QFrame#card_header { background: #03234b; border: none; }
QLabel#card_title { color: white; font-size: 14px; font-weight: bold; }
QLabel#field_label { color: #425a78; font-size: 13px; }
QLabel#field_value { color: #03234b; font-size: 13px; }
QLabel#role_label { color: #03234b; font-size: 14px; font-weight: bold; }
QLabel#detail_label { color: #425a78; font-size: 12px; }
QLabel#hint_label { color: #e6007e; font-size: 13px; }
QLabel#dot { color: #7b8a9e; font-size: 14px; }
QLabel#dot[state="good"] { color: #2ea36b; }
QLabel#dot[state="bad"] { color: #e6007e; }
QLabel#health_value { color: #425a78; font-size: 13px; }
QLabel#health_value[state="good"] { color: #2ea36b; }
QLabel#health_value[state="bad"] { color: #e6007e; }
QLabel#field_label[muted="true"] { color: #a9b4c3; }
QLabel#field_value[muted="true"] { color: #a9b4c3; }
QProgressBar { border: 1px solid #8191a5; background: white; max-height: 12px; }
QProgressBar::chunk { background: #3cb4e6; }
QPushButton#edit_button { min-width: 48px; padding: 3px 10px; font-size: 13px; }
)";

constexpr const char* kDash = "\xE2\x80\x94";
constexpr const char* kDot = "\xE2\x97\x8F";
constexpr const char* kStateGood = "good";
constexpr const char* kStateBad = "bad";
constexpr const char* kStateIdle = "idle";
constexpr std::array<const char*, 3> kRoleNames = {"Injector", "DUT",
                                                   "Sniffer"};

constexpr int kWindowWidth = 900;
constexpr int kCardGap = 12;
constexpr int kCardPadding = 12;
constexpr int kHeaderPadding = 6;
constexpr int kBodyPaddingTop = 10;
constexpr int kBorderWidth = 1;
constexpr int kRowGap = 6;
constexpr int kColumnGap = 12;
constexpr int kLabelColumnWidth = 170;
constexpr int kRoleColumnWidth = 80;
constexpr int kHealthColumnWidth = 100;
constexpr int kDotGap = 8;
constexpr int kProgressWidth = 200;
constexpr int kMilestoneTests = 1;
constexpr int kStatusColumn = 1;
constexpr int kRowsPerDevice = 2;

QString Text(const char* text) { return QString::fromUtf8(text); }

QLabel* MakeLabel(const QString& text, const char* object_name) {
  auto* label = new QLabel(text);
  label->setObjectName(Text(object_name));
  return label;
}

void Repolish(QWidget* widget) {
  widget->style()->unpolish(widget);
  widget->style()->polish(widget);
}

void SetState(QWidget* widget, const char* state) {
  widget->setProperty("state", Text(state));
  Repolish(widget);
}

void SetMuted(QWidget* widget, bool muted) {
  widget->setProperty("muted", muted);
  Repolish(widget);
}

QGridLayout* MakeGrid(QWidget* body, int stretch_column) {
  auto* grid = new QGridLayout(body);
  grid->setContentsMargins(kCardPadding, kBodyPaddingTop, kCardPadding,
                           kCardPadding);
  grid->setHorizontalSpacing(kColumnGap);
  grid->setVerticalSpacing(kRowGap);
  grid->setColumnStretch(stretch_column, 1);
  grid->setAlignment(Qt::AlignTop);
  return grid;
}

QLabel* AddField(QGridLayout* grid, int row, const char* label,
                 const QString& value) {
  grid->addWidget(MakeLabel(Text(label), "field_label"), row, 0);
  QLabel* value_label = MakeLabel(value, "field_value");
  grid->addWidget(value_label, row, 1);
  return value_label;
}

const char* LinkText(LinkState link) {
  switch (link) {
    case LinkState::kNotSelected:
      return "Not selected";
    case LinkState::kConnected:
      return "Connected";
    case LinkState::kNotConnected:
      return "Not connected";
    case LinkState::kNotUsed:
      return "Not used";
  }
  return "";
}

const char* LinkStateName(LinkState link) {
  switch (link) {
    case LinkState::kConnected:
      return kStateGood;
    case LinkState::kNotConnected:
      return kStateBad;
    case LinkState::kNotSelected:
    case LinkState::kNotUsed:
      break;
  }
  return kStateIdle;
}

const char* HealthText(HealthState health) {
  switch (health) {
    case HealthState::kAlive:
      return "Alive";
    case HealthState::kNoResponse:
      return "No response";
    case HealthState::kUnknown:
      break;
  }
  return kDash;
}

const char* HealthStateName(HealthState health) {
  switch (health) {
    case HealthState::kAlive:
      return kStateGood;
    case HealthState::kNoResponse:
      return kStateBad;
    case HealthState::kUnknown:
      break;
  }
  return kStateIdle;
}

}  // namespace

PreviewRunWindow::PreviewRunWindow(QWidget* parent)
    : FramedDialog(Text("Preview run"), Text(kStyleSheet), parent) {
  setFixedWidth(kWindowWidth);

  for (std::size_t i = 0; i < edit_buttons_.size(); ++i) {
    edit_buttons_[i] = new QPushButton(Text("Edit"));
    edit_buttons_[i]->setObjectName(Text("edit_button"));
    const auto section = static_cast<Section>(i);
    connect(edit_buttons_[i], &QPushButton::clicked, this,
            [this, section] { emit EditRequested(section); });
  }

  auto* cards = new QGridLayout;
  cards->setHorizontalSpacing(kCardGap);
  cards->setVerticalSpacing(kCardGap);
  cards->setColumnStretch(0, 1);
  cards->setColumnStretch(1, 1);
  cards->addWidget(BuildRunCard(), 0, 0, 1, 2);
  cards->addWidget(BuildDevicesCard(), 1, 0);
  cards->addWidget(BuildProtocolCard(), 1, 1);
  cards->addWidget(BuildNetworkCard(), 2, 0);
  cards->addWidget(BuildGenerationCard(), 2, 1);

  QVBoxLayout* layout = BodyLayout();
  layout->addLayout(cards);
  layout->addSpacing(kCardGap);
  layout->addWidget(BuildFooter());

  SetDevice(DeviceRole::kInjector, DeviceStatus{});
  SetDevice(DeviceRole::kDut, DeviceStatus{});
  DeviceStatus sniffer;
  sniffer.link = LinkState::kNotUsed;
  SetDevice(DeviceRole::kSniffer, sniffer);

  SetSectionEnabled(Section::kProtocolAndLayer, false);
  SetSectionEnabled(Section::kNetwork, false);

  connect(this, &FramedDialog::CloseRequested, this,
          &PreviewRunWindow::OpenMainWindowRequested);
}

void PreviewRunWindow::SetRun(const QString& run_name, const QString& folder) {
  run_name_label_->setText(run_name);
  folder_label_->setText(folder);
}

void PreviewRunWindow::SetDevice(DeviceRole role, const DeviceStatus& status) {
  const auto index = static_cast<std::size_t>(role);
  links_[index] = status.link;
  DeviceRow& row = device_rows_[index];
  row.status->setText(Text(LinkText(status.link)));
  SetState(row.dot, LinkStateName(status.link));
  row.health->setText(Text(HealthText(status.health)));
  SetState(row.health, HealthStateName(status.health));
  row.detail->setText(status.detail);
  row.detail->setVisible(!status.detail.isEmpty());
  UpdateStartButton();
  adjustSize();
}

void PreviewRunWindow::SetSectionEnabled(Section section, bool enabled) {
  const auto index = static_cast<std::size_t>(section);
  edit_buttons_[index]->setEnabled(enabled);
  for (QLabel* label : card_bodies_[index]->findChildren<QLabel*>()) {
    SetMuted(label, !enabled);
  }
}

QFrame* PreviewRunWindow::MakeCard(Section section, const char* title,
                                   QWidget* body) {
  const auto index = static_cast<std::size_t>(section);
  card_bodies_[index] = body;

  auto* header = new QFrame;
  header->setObjectName(Text("card_header"));
  auto* header_row = new QHBoxLayout(header);
  header_row->setContentsMargins(kCardPadding, kHeaderPadding, kCardPadding,
                                 kHeaderPadding);
  header_row->addWidget(MakeLabel(Text(title), "card_title"));
  header_row->addStretch(1);
  header_row->addWidget(edit_buttons_[index]);

  auto* card = new QFrame;
  card->setObjectName(Text("card"));
  auto* column = new QVBoxLayout(card);
  column->setContentsMargins(kBorderWidth, kBorderWidth, kBorderWidth,
                             kBorderWidth);
  column->setSpacing(0);
  column->addWidget(header);
  column->addWidget(body, 1);
  return card;
}

QFrame* PreviewRunWindow::BuildRunCard() {
  auto* body = new QWidget;
  QGridLayout* grid = MakeGrid(body, 1);
  grid->setColumnMinimumWidth(0, kLabelColumnWidth);
  run_name_label_ = AddField(grid, 0, "Run name", QString());
  folder_label_ = AddField(grid, 1, "Folder", QString());
  folder_label_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  AddField(grid, 2, "State", Text("Not started"));

  grid->addWidget(MakeLabel(Text("Progress"), "field_label"), 3, 0);
  auto* bar = new QProgressBar;
  bar->setRange(0, kMilestoneTests);
  bar->setValue(0);
  bar->setTextVisible(false);
  bar->setFixedWidth(kProgressWidth);
  auto* progress_row = new QHBoxLayout;
  progress_row->addWidget(bar);
  progress_row->addWidget(MakeLabel(
      Text("0 / ") + QString::number(kMilestoneTests), "field_value"));
  progress_row->addStretch(1);
  grid->addLayout(progress_row, 3, 1);
  return MakeCard(Section::kRun, "Run", body);
}

QFrame* PreviewRunWindow::BuildDevicesCard() {
  auto* body = new QWidget;
  QGridLayout* grid = MakeGrid(body, kStatusColumn);
  grid->setColumnMinimumWidth(0, kRoleColumnWidth);
  grid->setColumnMinimumWidth(3, kHealthColumnWidth);
  for (std::size_t i = 0; i < device_rows_.size(); ++i) {
    const int row = static_cast<int>(i) * kRowsPerDevice;
    DeviceRow& device = device_rows_[i];
    device.dot = MakeLabel(Text(kDot), "dot");
    device.status = MakeLabel(QString(), "field_value");
    device.health = MakeLabel(QString(), "health_value");
    device.detail = MakeLabel(QString(), "detail_label");

    auto* status_row = new QHBoxLayout;
    status_row->setSpacing(kDotGap);
    status_row->addWidget(device.dot);
    status_row->addWidget(device.status);
    status_row->addStretch(1);

    grid->addWidget(MakeLabel(Text(kRoleNames[i]), "role_label"), row, 0);
    grid->addLayout(status_row, row, 1);
    grid->addWidget(MakeLabel(Text("Health"), "field_label"), row, 2);
    grid->addWidget(device.health, row, 3);
    grid->addWidget(device.detail, row + 1, 1, 1, 3);
  }
  return MakeCard(Section::kDevices, "Devices", body);
}

QFrame* PreviewRunWindow::BuildProtocolCard() {
  auto* body = new QWidget;
  QGridLayout* grid = MakeGrid(body, 1);
  grid->setColumnMinimumWidth(0, kLabelColumnWidth);
  AddField(grid, 0, "Protocol", QString());
  AddField(grid, 1, "Layer", QString());
  return MakeCard(Section::kProtocolAndLayer, "Protocol and layer", body);
}

QFrame* PreviewRunWindow::BuildNetworkCard() {
  auto* body = new QWidget;
  QGridLayout* grid = MakeGrid(body, 1);
  grid->setColumnMinimumWidth(0, kLabelColumnWidth);
  constexpr std::array<const char*, 6> kFields = {"Long source address",
                                                  "Short source address",
                                                  "Long destination address",
                                                  "Short destination address",
                                                  "PAN ID",
                                                  "Channel number"};
  for (std::size_t i = 0; i < kFields.size(); ++i) {
    AddField(grid, static_cast<int>(i), kFields[i], Text(kDash));
  }
  return MakeCard(Section::kNetwork, "Network", body);
}

QFrame* PreviewRunWindow::BuildGenerationCard() {
  auto* body = new QWidget;
  QGridLayout* grid = MakeGrid(body, 1);
  grid->setColumnMinimumWidth(0, kLabelColumnWidth);
  AddField(grid, 0, "Method", Text("Manual (packets pasted)"));
  AddField(grid, 1, "Number of tests", QString::number(kMilestoneTests));
  return MakeCard(Section::kGeneration, "Generation", body);
}

QWidget* PreviewRunWindow::BuildFooter() {
  auto* footer = new QWidget;
  auto* row = new QHBoxLayout(footer);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(kRowGap);

  continue_button_ = new QPushButton(Text("Continue without starting"));
  start_hint_label_ =
      MakeLabel(Text("Connect the Injector and DUT to start."), "hint_label");
  start_button_ = new QPushButton(Text("Start run"));
  start_button_->setProperty("primary", true);

  row->addWidget(continue_button_);
  row->addStretch(1);
  row->addWidget(start_hint_label_);
  row->addWidget(start_button_);

  connect(continue_button_, &QPushButton::clicked, this,
          &PreviewRunWindow::ContinueWithoutStartingRequested);
  connect(start_button_, &QPushButton::clicked, this,
          &PreviewRunWindow::StartRequested);
  return footer;
}

void PreviewRunWindow::UpdateStartButton() {
  const bool ready = links_[static_cast<std::size_t>(DeviceRole::kInjector)] ==
                         LinkState::kConnected &&
                     links_[static_cast<std::size_t>(DeviceRole::kDut)] ==
                         LinkState::kConnected;
  start_button_->setEnabled(ready);
  start_hint_label_->setVisible(!ready);
}

}  // namespace preview_run_window
}  // namespace gui
}  // namespace stfuzz
