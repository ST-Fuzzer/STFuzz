#include "gui/PacketsConfigWindow.hpp"

#include <QtCore/qchar.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtmetamacros.h>
#include <QtCore/qtypes.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qtextcursor.h>
#include <QtGui/qtextformat.h>
#include <QtGui/qtextobject.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qtextedit.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>

#include "gui/FramedDialog.hpp"

namespace stfuzz {
namespace gui {
namespace packets_config_window {

namespace {

constexpr const char* kStyleSheet = R"(
QLabel#field_label { color: #425a78; font-size: 14px; }
QLabel#error_label { border: 1px solid #bdc5d0; border-left: 3px solid #e6007e;
                     padding: 10px 14px; font-size: 14px; }
QRadioButton { color: #03234b; font-size: 15px; spacing: 8px; }
QRadioButton:disabled { color: #a9b4c3; }
QPlainTextEdit { background: white; color: #03234b;
                 border: 1px solid #8191a5; font-size: 14px;
                 placeholder-text-color: #9aa6b6; }
QPlainTextEdit:focus { border: 1px solid #3cb4e6; }
QPlainTextEdit[invalid="true"] { border: 1px solid #e6007e; }
)";

constexpr const char* kInstructionText =
    "Packets: hexadecimal bytes in packet order, each byte with 0x, "
    "one packet per line";
constexpr const char* kExampleText =
    "Parts of each test (one per line):\n"
    "TxStart <channel> <power> <CCA> <len> <frame type> <payload> <FCS> "
    "#<count>\n"
    "\n"
    "Example of a real test:\n"
    "TxStart 0x0F 0x00 0x00 0x0F 0x41 0x88 0x01 0x34 0x12 0x00 0x00 0x01 "
    "0x00 0x11 0x22 0x33 0x44 0x0C 0xC8 #100";
constexpr const char* kGutterColor = "#eef0f4";
constexpr const char* kNumberColor = "#7b8a9e";
constexpr const char* kErrorLineColor = "#fde0ee";

constexpr int kWindowWidth = 860;
constexpr int kEditorHeight = 230;
constexpr int kSectionGap = 12;
constexpr int kRowGap = 12;
constexpr int kRadioGap = 48;
constexpr int kAreaPadding = 10;
constexpr int kMinDigits = 2;
constexpr int kDecimalBase = 10;

QString Text(const char* text) { return QString::fromUtf8(text); }

QLabel* MakeLabel(const char* text, const char* object_name) {
  auto* label = new QLabel(Text(text));
  label->setObjectName(Text(object_name));
  return label;
}

void SetInvalid(QWidget* widget, bool invalid) {
  widget->setProperty("invalid", invalid);
  widget->style()->unpolish(widget);
  widget->style()->polish(widget);
}

class LineNumberArea;

class NumberedEdit : public QPlainTextEdit {
 public:
  NumberedEdit();

  [[nodiscard]] int LineNumberAreaWidth() const;
  void PaintLineNumbers(QPaintEvent* event);

 protected:
  void resizeEvent(QResizeEvent* event) override;

 private:
  void UpdateMargin();
  void OnUpdateRequest(const QRect& rect, int dy);

  LineNumberArea* area_;
};

class LineNumberArea : public QWidget {
 public:
  explicit LineNumberArea(NumberedEdit* editor)
      : QWidget(editor), editor_(editor) {}

  [[nodiscard]] QSize sizeHint() const override {
    return QSize(editor_->LineNumberAreaWidth(), 0);
  }

 protected:
  void paintEvent(QPaintEvent* event) override {
    editor_->PaintLineNumbers(event);
  }

 private:
  NumberedEdit* editor_;
};

NumberedEdit::NumberedEdit() : area_(new LineNumberArea(this)) {
  connect(this, &QPlainTextEdit::blockCountChanged, this,
          &NumberedEdit::UpdateMargin);
  connect(this, &QPlainTextEdit::updateRequest, this,
          &NumberedEdit::OnUpdateRequest);
  UpdateMargin();
}

int NumberedEdit::LineNumberAreaWidth() const {
  int digits = 1;
  int blocks = std::max(1, blockCount());
  while (blocks >= kDecimalBase) {
    blocks /= kDecimalBase;
    ++digits;
  }
  digits = std::max(digits, kMinDigits);
  return kAreaPadding + kAreaPadding +
         (fontMetrics().horizontalAdvance(QChar(u'9')) * digits);
}

void NumberedEdit::UpdateMargin() {
  setViewportMargins(LineNumberAreaWidth(), 0, 0, 0);
}

void NumberedEdit::OnUpdateRequest(const QRect& rect, int dy) {
  if (dy != 0) {
    area_->scroll(0, dy);
  } else {
    area_->update(0, rect.y(), area_->width(), rect.height());
  }
  if (rect.contains(viewport()->rect())) {
    UpdateMargin();
  }
}

void NumberedEdit::resizeEvent(QResizeEvent* event) {
  QPlainTextEdit::resizeEvent(event);
  const QRect area = contentsRect();
  area_->setGeometry(
      QRect(area.left(), area.top(), LineNumberAreaWidth(), area.height()));
}

void NumberedEdit::PaintLineNumbers(QPaintEvent* event) {
  QPainter painter(area_);
  painter.fillRect(event->rect(), QColor(Text(kGutterColor)));
  painter.setPen(QColor(Text(kNumberColor)));

  QTextBlock block = firstVisibleBlock();
  int number = block.blockNumber();
  int top =
      qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
  int bottom = top + qRound(blockBoundingRect(block).height());
  while (block.isValid() && top <= event->rect().bottom()) {
    if (block.isVisible() && bottom >= event->rect().top()) {
      painter.drawText(0, top, area_->width() - kAreaPadding,
                       fontMetrics().height(), Qt::AlignRight,
                       QString::number(number + 1));
    }
    block = block.next();
    top = bottom;
    bottom = top + qRound(blockBoundingRect(block).height());
    ++number;
  }
}

struct PacketCheck {
  int packets = 0;
  int error_line = -1;
  QString error;
};

constexpr const char* kTxStartWord = "TxStart";
constexpr const char* kTxHexDigits = "0123456789abcdefABCDEF";
constexpr int kTxPrefixLength = 2;
constexpr int kTxDigitsPerByte = 2;
constexpr int kTxHexBase = 16;
constexpr qsizetype kTxLenIndex = 4;
constexpr qsizetype kTxFirstFrameIndex = 5;

QString ByteProblem(const QString& token) {
  if (!token.startsWith(Text("0x"), Qt::CaseInsensitive)) {
    return Text("has a byte without the 0x prefix: ") + token;
  }
  const QString digits = token.mid(kTxPrefixLength);
  const QString hex_digits = Text(kTxHexDigits);
  for (const QChar character : digits) {
    if (!hex_digits.contains(character)) {
      return Text("has a byte that is not hexadecimal: ") + token;
    }
  }
  if (digits.size() != kTxDigitsPerByte) {
    return Text("has a byte that is not two hexadecimal digits: ") + token;
  }
  return {};
}

QString CountProblem(const QStringList& tail) {
  if (tail.size() != 1) {
    return Text("needs one whole number after #.");
  }
  bool ok = false;
  const unsigned int count = tail.at(0).toUInt(&ok, kDecimalBase);
  if (!ok) {
    return Text("needs a whole number after #.");
  }
  if (count == 0U) {
    return Text("needs a count of at least 1 after #.");
  }
  return {};
}

QString TestLineProblem(const QString& line) {
  const qsizetype hash = line.indexOf(QChar(u'#'));
  if (hash < 0) {
    return Text("needs #<count> at the end.");
  }
  if (line.indexOf(QChar(u'#'), hash + 1) >= 0) {
    return Text("has more than one #.");
  }
  const QStringList head =
      line.left(hash).simplified().split(QChar(u' '), Qt::SkipEmptyParts);
  if (head.isEmpty() ||
      head.at(0).compare(Text(kTxStartWord), Qt::CaseInsensitive) != 0) {
    return Text("must start with TxStart.");
  }
  if (head.size() <= kTxFirstFrameIndex) {
    return Text("needs channel, power, CCA, len and the frame after TxStart.");
  }
  for (qsizetype i = 1; i < head.size(); ++i) {
    const QString error = ByteProblem(head.at(i));
    if (!error.isEmpty()) {
      return error;
    }
  }
  const qsizetype declared =
      head.at(kTxLenIndex).mid(kTxPrefixLength).toInt(nullptr, kTxHexBase);
  const qsizetype actual = head.size() - kTxFirstFrameIndex;
  if (declared != actual) {
    return Text("has len ") + head.at(kTxLenIndex) + Text(" but ") +
           QString::number(actual) + Text(" bytes follow it.");
  }
  return CountProblem(
      line.mid(hash + 1).simplified().split(QChar(u' '), Qt::SkipEmptyParts));
}

PacketCheck CheckPackets(const QString& text) {
  PacketCheck result;
  const QStringList lines = text.split(QChar(u'\n'));
  for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
    const QString line = lines.at(i).trimmed();
    if (line.isEmpty()) {
      continue;
    }
    ++result.packets;
    if (result.error_line >= 0) {
      continue;
    }
    const QString error = TestLineProblem(line);
    if (!error.isEmpty()) {
      result.error_line = i;
      result.error =
          Text("Packet ") + QString::number(i + 1) + Text(" ") + error;
    }
  }
  return result;
}

void HighlightLine(QPlainTextEdit* edit, int line_index) {
  QList<QTextEdit::ExtraSelection> selections;
  if (line_index >= 0) {
    QTextEdit::ExtraSelection selection;
    selection.format.setBackground(QColor(Text(kErrorLineColor)));
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    selection.cursor =
        QTextCursor(edit->document()->findBlockByNumber(line_index));
    selections.append(selection);
  }
  edit->setExtraSelections(selections);
}

}  // namespace

PacketsConfigWindow::PacketsConfigWindow(QWidget* parent)
    : FramedDialog(Text("Advanced settings"), Text(kStyleSheet), parent),
      packets_edit_(new NumberedEdit),
      count_label_(MakeLabel("0 packets", "field_label")),
      error_label_(MakeLabel("", "error_label")),
      cancel_button_(new QPushButton(Text("Cancel"))),
      done_button_(new QPushButton(Text("Done"))) {
  setFixedWidth(kWindowWidth);

  auto* technique = new QRadioButton(Text("Choose a technique for each field"));
  auto* manual =
      new QRadioButton(Text("Enter packets manually, copy and paste"));
  technique->setEnabled(false);
  manual->setChecked(true);

  packets_edit_->setPlaceholderText(Text(kExampleText));
  packets_edit_->setMinimumHeight(kEditorHeight);
  error_label_->setWordWrap(true);
  error_label_->hide();
  done_button_->setProperty("primary", true);
  done_button_->setEnabled(false);

  auto* radios = new QHBoxLayout;
  radios->setSpacing(kRadioGap);
  radios->addWidget(technique);
  radios->addWidget(manual);
  radios->addStretch(1);

  auto* buttons = new QHBoxLayout;
  buttons->setSpacing(kRowGap);
  buttons->addStretch(1);
  buttons->addWidget(cancel_button_);
  buttons->addWidget(done_button_);

  QVBoxLayout* layout = BodyLayout();
  layout->addLayout(radios);
  layout->addSpacing(kSectionGap);
  layout->addWidget(MakeLabel(kInstructionText, "field_label"));
  layout->addWidget(packets_edit_);
  layout->addWidget(count_label_);
  layout->addSpacing(kSectionGap);
  layout->addWidget(error_label_);
  layout->addLayout(buttons);

  connect(packets_edit_, &QPlainTextEdit::textChanged, this,
          &PacketsConfigWindow::OnTextChanged);
  connect(cancel_button_, &QPushButton::clicked, this,
          &PacketsConfigWindow::CancelRequested);
  connect(done_button_, &QPushButton::clicked, this,
          &PacketsConfigWindow::OnDoneClicked);
  connect(this, &FramedDialog::CloseRequested, this,
          &PacketsConfigWindow::OpenMainWindowRequested);
}

void PacketsConfigWindow::SetPacketsText(const QString& text) {
  packets_edit_->setPlainText(text);
}

void PacketsConfigWindow::OnTextChanged() {
  const PacketCheck check = CheckPackets(packets_edit_->toPlainText());
  const bool invalid = check.error_line >= 0;
  count_label_->setText(QString::number(check.packets) +
                        Text(check.packets == 1 ? " packet" : " packets"));
  error_label_->setText(check.error);
  error_label_->setVisible(invalid);
  SetInvalid(packets_edit_, invalid);
  HighlightLine(packets_edit_, check.error_line);
  done_button_->setEnabled(!invalid && check.packets > 0);
  adjustSize();
}

void PacketsConfigWindow::OnDoneClicked() {
  emit DoneRequested(packets_edit_->toPlainText());
}

}  // namespace packets_config_window
}  // namespace gui
}  // namespace stfuzz
