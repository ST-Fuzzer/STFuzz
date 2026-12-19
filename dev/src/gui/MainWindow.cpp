#include "gui/MainWindow.hpp"

#include <QtCore/qbytearray.h>
#include <QtCore/qcontainerfwd.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qglobal.h>
#include <QtCore/qlist.h>
#include <QtCore/qlocale.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qbrush.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qrgb.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

#include "gui/GuiStyle.hpp"

namespace stfuzz {
namespace gui {
namespace main_window {

namespace {

using style::Dash;
using style::kBlue;
using style::kErrorLineColor;
using style::kGreen;
using style::kGrey;
using style::kPink;
using style::MakeLabel;
using style::Text;
using style::Texts;

constexpr int kLeftColumnWidth = 340;
constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr int kMargin = 8;
constexpr int kDevicesTreeHeight = 120;
constexpr int kStepHeight = 40;
constexpr int kStepPadding = 10;
constexpr int kStepSpacing = 8;
constexpr int kStepDotSize = 10;
constexpr int kPercentMax = 100;
constexpr int kHexBase = 16;
constexpr int kHexDigits = 2;
constexpr qsizetype kSummaryBytes = 8;
constexpr int kStepStatusRole = Qt::UserRole + 1;
constexpr int kHasProblemRole = Qt::UserRole + 2;

enum class SaveChoice : std::uint8_t { kSave, kDontSave, kCancel };

SaveChoice AskSaveRun(QWidget* parent, bool running) {
  QString message = Text(
      "Save this run? If you don\u2019t save, the run and "
      "its results will be deleted.");
  if (running) {
    message += Text("\n\nThe run is running. It will be stopped.");
  }
  QMessageBox box(QMessageBox::Question, Text("Exit run"), message,
                  QMessageBox::NoButton, parent);
  QPushButton* save = box.addButton(Text("Save"), QMessageBox::AcceptRole);
  QPushButton* dont_save =
      box.addButton(Text("Don\u2019t save"), QMessageBox::DestructiveRole);
  box.addButton(Text("Cancel"), QMessageBox::RejectRole);
  box.setDefaultButton(save);
  box.exec();
  if (box.clickedButton() == save) {
    return SaveChoice::kSave;
  }
  if (box.clickedButton() == dont_save) {
    return SaveChoice::kDontSave;
  }
  return SaveChoice::kCancel;
}

void SetButtonEnabled(QWidget* owner, const char* name, bool enabled) {
  auto* button = owner->findChild<QPushButton*>(Text(name));
  if (button != nullptr) {
    button->setEnabled(enabled);
  }
}

void SetLabelText(QWidget* owner, const char* name, const QString& text) {
  auto* label = owner->findChild<QLabel*>(Text(name));
  if (label != nullptr) {
    label->setText(text);
  }
}

QString FormatCount(std::uint64_t value) {
  return QLocale(QLocale::English).toString(static_cast<qulonglong>(value));
}

QString ValueOrDash(const QString& value) {
  return value.isEmpty() ? Dash() : value;
}

QString BreakablePath(QString path) {
  path.replace(QChar(u'\\'), Text("\\\u200b"));
  path.replace(QChar(u'/'), Text("/\u200b"));
  return path;
}

QString EntriesText(int count) { return Text("%1 entries").arg(count); }

QString NowText() { return QTime::currentTime().toString(Text("HH:mm:ss")); }

QString HexText(const QByteArray& bytes, qsizetype count) {
  QStringList parts;
  for (qsizetype i = 0; i < count; ++i) {
    const auto value =
        static_cast<unsigned int>(static_cast<unsigned char>(bytes.at(i)));
    parts.append(Text("0x") + QString::number(value, kHexBase)
                                  .toUpper()
                                  .rightJustified(kHexDigits, QChar(u'0')));
  }
  return parts.join(QChar(u' '));
}

constexpr qsizetype kLengthBytes = 1;
constexpr qsizetype kFrameControlBytes = 2;
constexpr qsizetype kSequenceBytes = 1;
constexpr qsizetype kPanIdBytes = 2;
constexpr qsizetype kShortAddressBytes = 2;
constexpr qsizetype kExtendedAddressBytes = 8;
constexpr qsizetype kBitsPerByte = 8;
constexpr unsigned int kByteBits = 8U;
constexpr unsigned int kFrameTypeMask = 0x7U;
constexpr unsigned int kSecurityBit = 0x0008U;
constexpr unsigned int kPanCompressionBit = 0x0040U;
constexpr unsigned int kDestinationShift = 10U;
constexpr unsigned int kVersionShift = 12U;
constexpr unsigned int kSourceShift = 14U;
constexpr unsigned int kTwoBitMask = 0x3U;
constexpr unsigned int kNoAddress = 0U;
constexpr unsigned int kReservedAddress = 1U;
constexpr unsigned int kShortAddress = 2U;
constexpr unsigned int kLastParsedVersion = 1U;

struct MacReader {
  QByteArray rest;
  PacketLayer layer;
  bool cut = false;
};

unsigned int ByteAt(const QByteArray& bytes, qsizetype index) {
  return static_cast<unsigned int>(static_cast<unsigned char>(bytes.at(index)));
}

QString JoinedHex(const QByteArray& bytes) {
  return Text("0x") + QString::fromLatin1(bytes.toHex()).toUpper();
}

QString BitsText(qsizetype bytes) {
  return Text("%1 bits").arg(bytes * kBitsPerByte);
}

bool TakeField(MacReader* reader, const char* name, qsizetype size) {
  if (reader->cut || reader->rest.size() < size) {
    reader->cut = true;
    return false;
  }
  QByteArray value = reader->rest.left(size);
  std::reverse(value.begin(), value.end());
  reader->layer.fields.append({Text(name), JoinedHex(value), BitsText(size)});
  reader->rest.remove(0, size);
  return true;
}

void TakeAddress(MacReader* reader, const char* name, unsigned int mode) {
  const qsizetype size =
      mode == kShortAddress ? kShortAddressBytes : kExtendedAddressBytes;
  if (TakeField(reader, name, size) &&
      reader->layer.fields.back().value == Text("0xFFFF")) {
    reader->layer.fields.back().size += Text(", broadcast");
  }
}

QString FrameTypeText(unsigned int type) {
  return Texts({"Beacon", "Data", "Acknowledgment", "MAC command"})
      .value(static_cast<qsizetype>(type), Text("Reserved type"));
}

QString AddressModeText(unsigned int mode) {
  return Texts({"no", "reserved", "short", "extended"})
      .at(static_cast<qsizetype>(mode));
}

const char* TakeHeader(MacReader* reader, unsigned int control) {
  const unsigned int destination = (control >> kDestinationShift) & kTwoBitMask;
  const unsigned int source = (control >> kSourceShift) & kTwoBitMask;
  const unsigned int version = (control >> kVersionShift) & kTwoBitMask;
  reader->layer.fields.back().size +=
      Text(", %1, %2 destination, %3 source")
          .arg(FrameTypeText(control & kFrameTypeMask),
               AddressModeText(destination), AddressModeText(source));
  if (version > kLastParsedVersion || destination == kReservedAddress ||
      source == kReservedAddress) {
    return "Unparsed";
  }
  TakeField(reader, "Sequence number", kSequenceBytes);
  if (destination != kNoAddress) {
    TakeField(reader, "Destination PAN ID", kPanIdBytes);
    TakeAddress(reader, "Destination address", destination);
  }
  if (source != kNoAddress) {
    if (destination == kNoAddress || (control & kPanCompressionBit) == 0U) {
      TakeField(reader, "Source PAN ID", kPanIdBytes);
    }
    TakeAddress(reader, "Source address", source);
  }
  return (control & kSecurityBit) != 0U ? "Security header and payload"
                                        : "Payload";
}

QList<PacketLayer> MacLayers(const QByteArray& packet) {
  if (packet.size() <= kLengthBytes) {
    return {};
  }
  const QByteArray mac = packet.mid(kLengthBytes);
  MacReader reader;
  reader.layer.name = Text("MAC");
  reader.rest = mac;
  const char* rest_name = "Unparsed";
  if (TakeField(&reader, "Frame control", kFrameControlBytes)) {
    rest_name =
        TakeHeader(&reader, ByteAt(mac, 0) | (ByteAt(mac, 1) << kByteBits));
  }
  if (!reader.rest.isEmpty()) {
    reader.layer.fields.append({Text(reader.cut ? "Unparsed" : rest_name),
                                JoinedHex(reader.rest),
                                BitsText(reader.rest.size())});
  }
  return {reader.layer};
}

QString PacketSummary(const QByteArray& bytes,
                      const QString& decimal = QString()) {
  if (bytes.isEmpty()) {
    return Dash();
  }
  const qsizetype shown = std::min(kSummaryBytes, bytes.size());
  QString text = HexText(bytes, shown);
  if (shown < bytes.size()) {
    text += Text(" ...");
  }
  if (!decimal.isEmpty()) {
    text += Text(" = ") + decimal;
  }
  return text + Text(" (%1 bytes)").arg(bytes.size());
}

QTreeWidgetItem* AddRow(QTreeWidgetItem* parent, const QString& text) {
  auto* row = new QTreeWidgetItem(parent, QStringList{text});
  row->setFirstColumnSpanned(true);
  return row;
}

void AddPacket(QTreeWidgetItem* parent, const QString& title,
               const PacketView& packet) {
  QTreeWidgetItem* row = AddRow(
      parent, title + Text(": ") + PacketSummary(packet.bytes, packet.decimal));
  if (packet.bytes.isEmpty()) {
    return;
  }
  QString bytes_text =
      Text("Bytes: ") + HexText(packet.bytes, packet.bytes.size());
  if (!packet.decimal.isEmpty()) {
    bytes_text += Text(" (") + packet.decimal + Text(")");
  }
  AddRow(row, bytes_text);
  const QList<PacketLayer> layers =
      packet.layers.isEmpty() ? MacLayers(packet.bytes) : packet.layers;
  for (const PacketLayer& layer : layers) {
    QTreeWidgetItem* layer_row = AddRow(row, layer.name);
    for (const PacketField& field : layer.fields) {
      AddRow(layer_row, field.name + Text(": ") + field.value + Text(" (") +
                            field.size + Text(")"));
    }
    layer_row->setExpanded(true);
  }
}

void AddStep(QTreeWidgetItem* test_item, const TestStep& step,
             qsizetype number) {
  QTreeWidgetItem* step_row = AddRow(test_item, Text("Step %1").arg(number));
  step_row->setData(0, kStepStatusRole, step.status);
  step_row->setData(0, kStepStatusRole, step.status);
  AddPacket(step_row, Text("Packet sent"), step.sent);
  if (step.show_response && step.has_response) {
    AddPacket(step_row, Text("Response received"), step.response);
  } else if (step.show_response && step.response_lines.isEmpty()) {
    AddRow(step_row, Text("Response received: No response"));
  }
  if (step.show_response && !step.response_lines.isEmpty()) {
    QTreeWidgetItem* details =
        AddRow(step_row, step.has_response ? Text("Feedback")
                                           : Text("Response received"));
    for (const QString& line : step.response_lines) {
      AddRow(details, line);
    }
    details->setExpanded(true);
  }
  step_row->setExpanded(true);
}

void AddSteps(QTreeWidgetItem* test_item, const TestRecord& test) {
  qsizetype number = 1;
  for (const TestStep& step : test.steps) {
    AddStep(test_item, step, number);
    ++number;
  }
}

QPushButton* MakeButton(const char* text, bool enabled,
                        const char* object_name = "") {
  auto* button = new QPushButton(Text(text));
  button->setObjectName(Text(object_name));
  button->setEnabled(enabled);
  return button;
}

QFrame* MakeSeparator() {
  auto* line = new QFrame;
  line->setObjectName(Text("separator"));
  line->setFrameShape(QFrame::VLine);
  line->setFrameShadow(QFrame::Plain);
  return line;
}

QComboBox* MakeVerbosity(const char* object_name,
                         std::initializer_list<const char*> items) {
  auto* combo = new QComboBox;
  combo->setObjectName(Text(object_name));
  combo->addItems(Texts(items));
  return combo;
}

bool IsProblemStatus(const QString& status) {
  return status == Text("Send failed") || status == Text("Error") ||
         status == Text("Timeout") || status == Text("Crashed");
}

bool IsProblemLevel(const QString& level) {
  return level == Text("ERROR") || level == Text("WARN");
}

void ApplyFilter(QTreeWidget* tree, const QComboBox* verbosity, int column,
                 bool (*is_problem)(const QString&), QLabel* count) {
  const bool problems_only =
      verbosity != nullptr && verbosity->currentIndex() == 1;
  int visible = 0;
  for (int i = 0; i < tree->topLevelItemCount(); ++i) {
    QTreeWidgetItem* item = tree->topLevelItem(i);
    const bool show = !problems_only || is_problem(item->text(column));
    item->setHidden(!show);
    if (show) {
      ++visible;
    }
  }
  if (count != nullptr) {
    count->setText(EntriesText(visible));
  }
}

bool TestHasProblem(const TestRecord& test) {
  if (test.steps.isEmpty()) {
    return IsProblemStatus(test.status);
  }
  return std::any_of(
      test.steps.begin(), test.steps.end(),
      [](const TestStep& step) { return IsProblemStatus(step.status); });
}

void ApplyRunFilter(QTreeWidget* tree, const QComboBox* verbosity,
                    QLabel* count) {
  const bool problems_only =
      verbosity != nullptr && verbosity->currentIndex() == 1;
  int visible = 0;
  for (int i = 0; i < tree->topLevelItemCount(); ++i) {
    QTreeWidgetItem* test = tree->topLevelItem(i);
    const bool show = !problems_only || test->data(0, kHasProblemRole).toBool();
    test->setHidden(!show);
    if (show) {
      ++visible;
    }
    for (int k = 0; k < test->childCount(); ++k) {
      QTreeWidgetItem* step = test->child(k);
      step->setHidden(
          problems_only &&
          !IsProblemStatus(step->data(0, kStepStatusRole).toString()));
    }
  }
  if (count != nullptr) {
    count->setText(EntriesText(visible));
  }
}

void RefreshRunFilter(const QWidget* window, QTreeWidget* tree) {
  ApplyRunFilter(tree, window->findChild<QComboBox*>(Text("run_verbosity")),
                 window->findChild<QLabel*>(Text("run_log_count")));
}

void RefreshEventFilter(const QWidget* window, QTreeWidget* tree) {
  ApplyFilter(tree, window->findChild<QComboBox*>(Text("event_verbosity")), 1,
              IsProblemLevel,
              window->findChild<QLabel*>(Text("event_log_count")));
}

QTreeWidget* MakeTree(const char* object_name, const QStringList& headers,
                      const QList<QStringList>& rows) {
  auto* tree = new QTreeWidget;
  tree->setObjectName(Text(object_name));
  tree->setHeaderLabels(headers);
  tree->setRootIsDecorated(false);
  for (const QStringList& row : rows) {
    tree->addTopLevelItem(new QTreeWidgetItem(row));
  }
  return tree;
}

QFrame* MakePanel(const char* title, QWidget* body,
                  const QList<QWidget*>& left_widgets = {},
                  const QList<QWidget*>& right_widgets = {}) {
  auto* panel = new QFrame;
  panel->setObjectName(Text("panel"));
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  auto* header = new QFrame;
  header->setObjectName(Text("panel_header"));
  auto* header_layout = new QHBoxLayout(header);
  header_layout->setContentsMargins(kMargin, 4, kMargin, 4);
  header_layout->addWidget(MakeLabel(title, "panel_title"));
  for (QWidget* widget : left_widgets) {
    header_layout->addWidget(widget);
  }
  header_layout->addStretch();
  for (QWidget* widget : right_widgets) {
    header_layout->addWidget(widget);
  }

  layout->addWidget(header);
  layout->addWidget(body, 1);
  return panel;
}

QWidget* MakeKeyValueBody(const QStringList& keys,
                          const QStringList& value_names,
                          Qt::AlignmentFlag value_alignment) {
  auto* body = new QWidget;
  auto* grid = new QGridLayout(body);
  grid->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
  grid->setColumnStretch(1, 1);
  int row = 0;
  for (qsizetype i = 0; i < keys.size(); ++i) {
    auto* key_label = new QLabel(keys.at(i));
    key_label->setObjectName(Text("muted"));
    grid->addWidget(key_label, row, 0);
    auto* value_label = new QLabel(Dash());
    value_label->setObjectName(value_names.at(i));
    if (value_alignment == Qt::AlignLeft) {
      value_label->setWordWrap(true);
      grid->addWidget(value_label, row, 1);
    } else {
      grid->addWidget(value_label, row, 1, value_alignment);
    }
    ++row;
  }
  grid->setRowStretch(row, 1);
  return body;
}

QWidget* MakeToolbar() {
  auto* toolbar = new QWidget;
  auto* layout = new QHBoxLayout(toolbar);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(MakeButton("New run", true, "new_run"));
  layout->addWidget(MakeButton("Open run", true, "open_run"));
  layout->addWidget(MakeSeparator());
  layout->addWidget(MakeButton("Start", false, "start"));
  layout->addWidget(MakeButton("Pause", false, "pause"));
  layout->addWidget(MakeButton("Resume", false, "resume"));
  layout->addWidget(MakeButton("Stop", false, "stop"));
  layout->addWidget(MakeSeparator());
  layout->addWidget(MakeButton("Save run", false, "save_run"));
  layout->addWidget(MakeButton("Exit run", false, "exit_run"));
  layout->addStretch();
  layout->addWidget(
      MakeLabel("Create or open a run to continue.", "status_message"));
  layout->addWidget(MakeLabel("No run", "state_badge"));
  return toolbar;
}

QString StepStateText(StepState state) {
  switch (state) {
    case StepState::kDone:
      return Text("Done");
    case StepState::kLocked:
      return Text("Locked");
    case StepState::kNotDone:
      break;
  }
  return Text("Not done");
}

const char* StepStateColor(StepState state) {
  switch (state) {
    case StepState::kDone:
      return kGreen;
    case StepState::kLocked:
      return kGrey;
    case StepState::kNotDone:
      break;
  }
  return kBlue;
}

void ApplyStepState(QPushButton* button, StepState state) {
  auto* dot = button->findChild<QLabel*>(Text("step_dot"));
  auto* status = button->findChild<QLabel*>(Text("step_status"));
  if (dot == nullptr || status == nullptr) {
    return;
  }
  dot->setStyleSheet(Text("background: %1; border-radius: %2px;")
                         .arg(Text(StepStateColor(state)))
                         .arg(kStepDotSize / 2));
  status->setText(StepStateText(state));
}

QPushButton* MakeStepButton(qsizetype number, const QString& title) {
  auto* button = new QPushButton;
  button->setObjectName(Text("step"));
  button->setMinimumHeight(kStepHeight);

  auto* title_label = new QLabel(QString::number(number) + Text("  ") + title);
  auto* dot = new QLabel;
  dot->setObjectName(Text("step_dot"));
  dot->setFixedSize(kStepDotSize, kStepDotSize);
  auto* status = new QLabel;
  status->setObjectName(Text("step_status"));
  for (QLabel* label : {title_label, dot, status}) {
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
  }

  auto* layout = new QHBoxLayout(button);
  layout->setContentsMargins(kStepPadding, 0, kStepPadding, 0);
  layout->setSpacing(kStepSpacing);
  layout->addWidget(title_label);
  layout->addWidget(dot);
  layout->addWidget(status);
  layout->addStretch(1);
  return button;
}

QWidget* MakeSteps() {
  const QStringList titles = Texts({
      "Run name and path",
      "Devices configuration",
      "Protocol and layer",
      "Network settings",
      "Packets configuration",
  });
  auto* steps = new QWidget;
  auto* layout = new QHBoxLayout(steps);
  layout->setContentsMargins(0, 0, 0, 0);
  for (qsizetype i = 0; i < titles.size(); ++i) {
    QPushButton* button = MakeStepButton(i + 1, titles[i]);
    ApplyStepState(button, i == 0 ? StepState::kNotDone : StepState::kLocked);
    button->setEnabled(i == 0);
    layout->addWidget(button, 1);
  }
  return steps;
}

QWidget* MakeLeftColumn() {
  auto* column = new QWidget;
  column->setFixedWidth(kLeftColumnWidth);
  auto* layout = new QVBoxLayout(column);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(kMargin);

  QList<QStringList> devices;
  devices.append(Texts({"Injector", "\u2014", "Not selected", "\u2014"}));
  devices.append(Texts({"DUT", "\u2014", "Not selected", "\u2014"}));
  devices.append(Texts({"Sniffer", "\u2014", "Not used", "\u2014"}));
  QTreeWidget* devices_tree = MakeTree(
      "devices_tree", Texts({"Role", "Port", "Link", "Health"}), devices);
  devices_tree->header()->setSectionResizeMode(QHeaderView::Stretch);
  devices_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  devices_tree->setFixedHeight(kDevicesTreeHeight);
  layout->addWidget(MakePanel("Devices and health", devices_tree));

  const QStringList result_keys =
      Texts({"Tests done", "Responses", "Errors", "Timeouts", "Crashes"});
  const QStringList result_names =
      Texts({"res_done", "res_responses", "res_errors", "res_timeouts",
             "res_crashes"});
  layout->addWidget(MakePanel(
      "Results", MakeKeyValueBody(result_keys, result_names, Qt::AlignRight)));

  const QStringList run_keys = Texts({"Name", "Folder", "Protocol and layer",
                                      "Packets configuration", "Elapsed"});
  const QStringList run_names = Texts(
      {"run_name", "run_folder", "run_protocol", "run_packets", "run_elapsed"});
  layout->addWidget(
      MakePanel("Run", MakeKeyValueBody(run_keys, run_names, Qt::AlignLeft)),
      1);
  return column;
}

QWidget* MakeProgressPanel() {
  auto* body = new QWidget;
  auto* layout = new QHBoxLayout(body);
  layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
  auto* bar = new QProgressBar;
  bar->setObjectName(Text("progress_bar"));
  bar->setRange(0, kPercentMax);
  bar->setValue(0);
  bar->setTextVisible(false);
  layout->addWidget(bar, 1);
  layout->addWidget(MakeLabel("No run", "progress_label"));
  return MakePanel("Progress", body);
}

QWidget* MakeRunLogPanel() {
  auto* body = new QWidget;
  auto* grid = new QGridLayout(body);
  grid->setContentsMargins(0, 0, 0, 0);
  QTreeWidget* run_tree =
      MakeTree("run_tree", Texts({"Time", "Test number", "Status"}), {});
  run_tree->setRootIsDecorated(true);
  run_tree->setExpandsOnDoubleClick(false);
  grid->addWidget(run_tree, 0, 0);
  auto* empty = MakeLabel("No tests yet.", "run_log_empty");
  empty->setAttribute(Qt::WA_TransparentForMouseEvents);
  grid->addWidget(empty, 0, 0, Qt::AlignCenter);

  QComboBox* verbosity =
      MakeVerbosity("run_verbosity", {"All tests", "Problems only"});
  auto* count = MakeLabel("0 entries", "run_log_count");
  QObject::connect(verbosity, &QComboBox::currentIndexChanged, run_tree,
                   [run_tree, verbosity, count] {
                     ApplyRunFilter(run_tree, verbosity, count);
                   });

  return MakePanel("Run log", body, {MakeLabel("Click a test to open it", "")},
                   {MakeLabel("Verbosity", ""), verbosity, count});
}

QWidget* MakeEventLogPanel() {
  const QList<QStringList> events;
  QTreeWidget* event_tree = MakeTree(
      "event_tree", Texts({"Time", "Level", "Source", "Message"}), events);
  QComboBox* verbosity =
      MakeVerbosity("event_verbosity", {"All events", "Problems only"});
  auto* count = MakeLabel("0 entries", "event_log_count");
  QObject::connect(verbosity, &QComboBox::currentIndexChanged, event_tree,
                   [event_tree, verbosity, count] {
                     ApplyFilter(event_tree, verbosity, 1, IsProblemLevel,
                                 count);
                   });

  return MakePanel("Event log", event_tree, {},
                   {MakeLabel("Verbosity", ""), verbosity, count});
}

QWidget* MakeRightColumn() {
  auto* column = new QWidget;
  auto* layout = new QVBoxLayout(column);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(kMargin);
  layout->addWidget(MakeProgressPanel());
  layout->addWidget(MakeRunLogPanel(), 3);
  layout->addWidget(MakeEventLogPanel(), 2);
  return column;
}

void FillStatusBar(QStatusBar* bar) {
  bar->setSizeGripEnabled(false);
  bar->addWidget(MakeLabel("State: No run", "status_state"));
  bar->addWidget(MakeLabel("Elapsed: \u2014", "status_elapsed"));
  bar->addWidget(MakeLabel("Rate: \u2014", "status_rate"));
  bar->addPermanentWidget(MakeLabel("Run: \u2014", "status_run"));
}

}  // namespace

namespace {

constexpr int kAppIconSize = 512;
constexpr QRgb kAppIconBackground = 0xFF03234BU;
constexpr QRgb kAppIconLetters = 0xFFFFFFFFU;
constexpr std::array<QPoint, 10> kAppIconF{{{100, 156},
                                            {230, 156},
                                            {230, 200},
                                            {148, 200},
                                            {148, 236},
                                            {218, 236},
                                            {218, 280},
                                            {148, 280},
                                            {148, 356},
                                            {100, 356}}};
constexpr std::array<QPoint, 10> kAppIconZ{{{262, 156},
                                            {412, 156},
                                            {412, 200},
                                            {324, 312},
                                            {412, 312},
                                            {412, 356},
                                            {262, 356},
                                            {262, 312},
                                            {350, 200},
                                            {262, 200}}};

QIcon AppIcon() {
  QPixmap pixmap(kAppIconSize, kAppIconSize);
  pixmap.fill(QColor::fromRgb(kAppIconBackground));
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor::fromRgb(kAppIconLetters));
  painter.drawPolygon(kAppIconF.data(), static_cast<int>(kAppIconF.size()));
  painter.drawPolygon(kAppIconZ.data(), static_cast<int>(kAppIconZ.size()));
  painter.end();
  return {pixmap};
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowIcon(AppIcon());
  setWindowTitle(Text("STFuzz"));
  setStyleSheet(Text(style::MainWindowSheet()));

  auto* central = new QWidget;
  auto* layout = new QVBoxLayout(central);
  layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
  layout->setSpacing(kMargin);
  layout->addWidget(MakeToolbar());
  layout->addWidget(MakeSteps());

  auto* body = new QHBoxLayout;
  body->setSpacing(kMargin);
  body->addWidget(MakeLeftColumn());
  body->addWidget(MakeRightColumn(), 1);
  layout->addLayout(body, 1);

  setCentralWidget(central);
  connect(findChild<QPushButton*>(Text("new_run")), &QPushButton::clicked, this,
          &MainWindow::NewRunRequested);
  connect(findChild<QPushButton*>(Text("open_run")), &QPushButton::clicked,
          this, &MainWindow::OnOpenRunClicked);
  const QList<QPushButton*> step_buttons =
      findChildren<QPushButton*>(Text("step"));
  if (!step_buttons.isEmpty()) {
    connect(step_buttons.first(), &QPushButton::clicked, this,
            &MainWindow::RunNameAndPathRequested);
  }
  if (step_buttons.size() > 1) {
    connect(step_buttons.at(1), &QPushButton::clicked, this,
            &MainWindow::DevicesRequested);
    const auto packets_index =
        static_cast<qsizetype>(Step::kPacketsConfiguration);
    if (step_buttons.size() > packets_index) {
      connect(step_buttons.at(packets_index), &QPushButton::clicked, this,
              &MainWindow::PacketsRequested);
    }
  }
  connect(findChild<QPushButton*>(Text("start")), &QPushButton::clicked, this,
          &MainWindow::StartRequested);
  connect(findChild<QPushButton*>(Text("pause")), &QPushButton::clicked, this,
          &MainWindow::PauseRequested);
  connect(findChild<QPushButton*>(Text("resume")), &QPushButton::clicked, this,
          &MainWindow::ResumeRequested);
  connect(findChild<QPushButton*>(Text("stop")), &QPushButton::clicked, this,
          &MainWindow::StopRequested);
  connect(findChild<QPushButton*>(Text("exit_run")), &QPushButton::clicked,
          this, &MainWindow::OnExitRunClicked);
  auto* run_tree = findChild<QTreeWidget*>(Text("run_tree"));
  if (run_tree != nullptr) {
    connect(run_tree, &QTreeWidget::itemExpanded, this,
            &MainWindow::OnRunItemExpanded);
    connect(
        run_tree, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem* item) {
          if (item->childCount() > 0 ||
              item->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator) {
            item->setExpanded(!item->isExpanded());
          }
        });
  }
  FillStatusBar(statusBar());
  resize(kWindowWidth, kWindowHeight);
}

void MainWindow::SetRunLoaded(bool loaded) {
  run_loaded_ = loaded;
  SetButtonEnabled(this, "new_run", !loaded);
  SetButtonEnabled(this, "open_run", !loaded);
  SetButtonEnabled(this, "exit_run", loaded);
  if (loaded) {
    return;
  }
  SetRunStatus(Text("No run"), Text("Create or open a run to continue."));
  SetCampaignControls(false, false, false, false);
  ResetPanels();
  SetStepState(Step::kRunNameAndPath, StepState::kNotDone);
  SetStepState(Step::kDevices, StepState::kLocked);
  SetStepState(Step::kProtocolAndLayer, StepState::kLocked);
  SetStepState(Step::kNetworkSettings, StepState::kLocked);
  SetStepState(Step::kPacketsConfiguration, StepState::kLocked);
}

void MainWindow::closeEvent(QCloseEvent* event) {
  if (run_loaded_) {
    if (AskSaveRun(this, running_) == SaveChoice::kCancel) {
      event->ignore();
      return;
    }
    emit ExitRunRequested();
  }
  QMainWindow::closeEvent(event);
  if (event->isAccepted()) {
    QApplication::quit();
  }
}

void MainWindow::OnExitRunClicked() {
  if (AskSaveRun(this, running_) != SaveChoice::kCancel) {
    emit ExitRunRequested();
  }
}

void MainWindow::SetRunStatus(const QString& state, const QString& message) {
  auto* badge = findChild<QLabel*>(Text("state_badge"));
  auto* hint = findChild<QLabel*>(Text("status_message"));
  auto* bar_state = findChild<QLabel*>(Text("status_state"));
  if (badge != nullptr) {
    badge->setText(state);
  }
  if (hint != nullptr) {
    hint->setText(message);
  }
  if (bar_state != nullptr) {
    bar_state->setText(Text("State: ") + state);
  }
}

void MainWindow::SetCampaignControls(bool can_start, bool can_pause,
                                     bool can_resume, bool can_stop) {
  const bool was_active = campaign_active_;
  SetButtonEnabled(this, "start", can_start);
  SetButtonEnabled(this, "pause", can_pause);
  SetButtonEnabled(this, "resume", can_resume);
  SetButtonEnabled(this, "stop", can_stop);
  running_ = can_pause;
  campaign_active_ = can_stop;
  ApplyStepEnabled(Step::kProtocolAndLayer);
  ApplyStepEnabled(Step::kPacketsConfiguration);
  if (!was_active && campaign_active_) {
    OnCampaignStarted();
  }
}

void MainWindow::SetProgress(std::uint64_t done, std::uint64_t total) {
  auto* bar = findChild<QProgressBar*>(Text("progress_bar"));
  if (bar == nullptr) {
    return;
  }
  if (total == 0) {
    bar->setValue(0);
    SetLabelText(this, "progress_label", Text("No run"));
    return;
  }
  const double percent =
      100.0 * static_cast<double>(done) / static_cast<double>(total);
  bar->setValue(static_cast<int>(std::min(percent, 100.0)));
  SetLabelText(this, "progress_label",
               Text("%1 / %2 tests (%3%)")
                   .arg(FormatCount(done))
                   .arg(FormatCount(total))
                   .arg(percent, 0, 'f', 1));
}

void MainWindow::SetResults(const Results& results) {
  SetLabelText(this, "res_done", FormatCount(results.done));
  SetLabelText(this, "res_responses", FormatCount(results.responses));
  SetLabelText(this, "res_errors", FormatCount(results.errors));
  SetLabelText(this, "res_timeouts", FormatCount(results.timeouts));
  SetLabelText(this, "res_crashes", FormatCount(results.crashes));
}

void MainWindow::SetRunInfo(const RunInfo& info) {
  SetLabelText(this, "run_name", ValueOrDash(info.name));
  SetLabelText(this, "run_folder", ValueOrDash(BreakablePath(info.folder)));
  SetLabelText(this, "run_protocol", ValueOrDash(info.protocol_and_layer));
  SetLabelText(this, "run_packets", ValueOrDash(info.packets_configuration));
  SetLabelText(this, "status_run", Text("Run: ") + ValueOrDash(info.name));
}

void MainWindow::SetTiming(const QString& elapsed, const QString& rate) {
  SetLabelText(this, "run_elapsed", ValueOrDash(elapsed));
  SetLabelText(this, "status_elapsed",
               Text("Elapsed: ") + ValueOrDash(elapsed));
  SetLabelText(this, "status_rate", Text("Rate: ") + ValueOrDash(rate));
}

void MainWindow::SetDevice(DeviceRole role, const QString& port,
                           const QString& link, const QString& health) {
  auto* tree = findChild<QTreeWidget*>(Text("devices_tree"));
  if (tree == nullptr) {
    return;
  }
  QTreeWidgetItem* item = tree->topLevelItem(static_cast<int>(role));
  if (item == nullptr) {
    return;
  }
  item->setText(1, ValueOrDash(port));
  item->setText(2, ValueOrDash(link));
  item->setText(3, ValueOrDash(health));
}

void MainWindow::AppendTest(const QString& test_number, const QString& status) {
  TestRecord test;
  test.number = test_number;
  test.status = status;
  AppendTest(test);
}

void MainWindow::AppendTest(const TestRecord& test) {
  auto* tree = findChild<QTreeWidget*>(Text("run_tree"));
  if (tree == nullptr) {
    return;
  }
  auto* item =
      new QTreeWidgetItem(QStringList{NowText(), test.number, test.status});
  item->setData(0, Qt::UserRole, static_cast<qulonglong>(tests_.size()));
  item->setData(0, kHasProblemRole, TestHasProblem(test));
  if (!test.steps.isEmpty()) {
    item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
  }
  tests_.push_back(test);
  if (test.status == Text("Crashed")) {
    for (int column = 0; column < tree->columnCount(); ++column) {
      item->setBackground(column, QColor(Text(kErrorLineColor)));
    }
  }
  tree->insertTopLevelItem(0, item);
  RefreshRunFilter(this, tree);
  auto* empty = findChild<QLabel*>(Text("run_log_empty"));
  if (empty != nullptr) {
    empty->hide();
  }
}

void MainWindow::AppendTestStep(const QString& test_number,
                                const TestStep& step, const QString& status) {
  auto* tree = findChild<QTreeWidget*>(Text("run_tree"));
  if (tree == nullptr) {
    return;
  }
  QTreeWidgetItem* item =
      tree->topLevelItemCount() > 0 ? tree->topLevelItem(0) : nullptr;
  if (item == nullptr || tests_.empty() || item->text(1) != test_number) {
    TestRecord record;
    record.number = test_number;
    record.status = status;
    record.steps.append(step);
    AppendTest(record);
    return;
  }
  tests_.back().steps.append(step);
  if (IsProblemStatus(step.status)) {
    item->setData(0, kHasProblemRole, true);
  }
  tests_.back().status = status;
  item->setText(2, status);
  RefreshRunFilter(this, tree);
  item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
  if (item->childCount() > 0) {
    AddStep(item, step, item->childCount() + 1);
    RefreshRunFilter(this, tree);
  }
}

void MainWindow::ClearRunLog() {
  tests_.clear();
  auto* tree = findChild<QTreeWidget*>(Text("run_tree"));
  if (tree != nullptr) {
    tree->clear();
  }
  SetLabelText(this, "run_log_count", EntriesText(0));
  auto* empty = findChild<QLabel*>(Text("run_log_empty"));
  if (empty != nullptr) {
    empty->show();
  }
}

void MainWindow::AppendEvent(const QString& level, const QString& source,
                             const QString& message) {
  auto* tree = findChild<QTreeWidget*>(Text("event_tree"));
  if (tree == nullptr) {
    return;
  }
  auto* item =
      new QTreeWidgetItem(QStringList{NowText(), level, source, message});
  if (level == Text("ERROR")) {
    item->setForeground(1, QColor(Text(kPink)));
  }
  tree->addTopLevelItem(item);
  tree->scrollToItem(item);
  RefreshEventFilter(this, tree);
}

void MainWindow::SetStepState(Step step, StepState state) {
  const QList<QPushButton*> buttons = findChildren<QPushButton*>(Text("step"));
  const auto index = static_cast<qsizetype>(step);
  if (index >= buttons.size()) {
    return;
  }
  step_states_[static_cast<std::size_t>(step)] = state;
  ApplyStepState(buttons.at(index), state);
  ApplyStepEnabled(step);
}

void MainWindow::ApplyStepEnabled(Step step) {
  const QList<QPushButton*> buttons = findChildren<QPushButton*>(Text("step"));
  const auto index = static_cast<qsizetype>(step);
  if (index >= buttons.size()) {
    return;
  }
  const bool locked =
      step_states_[static_cast<std::size_t>(step)] == StepState::kLocked;
  const bool blocked = running_ && (step == Step::kProtocolAndLayer ||
                                    step == Step::kPacketsConfiguration);
  buttons.at(index)->setEnabled(!locked && !blocked);
}

void MainWindow::ResetPanels() {
  packets_text_.clear();
  SetProgress(0, 0);
  for (const char* name : {"res_done", "res_responses", "res_errors",
                           "res_timeouts", "res_crashes"}) {
    SetLabelText(this, name, Dash());
  }
  SetRunInfo(RunInfo{});
  SetTiming(QString(), QString());
  ClearRunLog();
  SetDevice(DeviceRole::kInjector, QString(), Text("Not selected"), QString());
  SetDevice(DeviceRole::kDut, QString(), Text("Not selected"), QString());
  SetDevice(DeviceRole::kSniffer, QString(), Text("Not used"), QString());
}

void MainWindow::SetPacketsText(const QString& text) { packets_text_ = text; }

void MainWindow::OnCampaignStarted() { ClearRunLog(); }

void MainWindow::OnRunItemExpanded(QTreeWidgetItem* item) {
  if (item == nullptr || item->parent() != nullptr || item->childCount() > 0) {
    return;
  }
  const auto index =
      static_cast<std::size_t>(item->data(0, Qt::UserRole).toULongLong());
  if (index < tests_.size()) {
    AddSteps(item, tests_[index]);
    auto* tree = findChild<QTreeWidget*>(Text("run_tree"));
    if (tree != nullptr) {
      RefreshRunFilter(this, tree);
    }
  }
}

void MainWindow::OnOpenRunClicked() {
  const QString folder = QFileDialog::getExistingDirectory(
      this, Text("Open run"), QString(), QFileDialog::ShowDirsOnly);
  if (folder.isEmpty()) {
    return;
  }
  emit OpenRunRequested(folder);
}

}  // namespace main_window
}  // namespace gui
}  // namespace stfuzz
