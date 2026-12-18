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
#include "gui/GuiStyle.hpp"

namespace stfuzz {
namespace gui {
namespace packets_config_window {

namespace {

using style::kGutterColor;
using style::kNumberColor;
using style::MakeLabel;
using style::Text;

constexpr const char* kInstructionText =
    "Packets: hexadecimal bytes in packet order, each byte with 0x, "
    "one packet per line";
constexpr const char* kExampleText =
    "TX_start <length>,<header bytes>,[<data bytes>]* [<nb_frame>] "
    "[<delay_in_ms>] [<stopOnTxFailed>] [<RSSIThreshold>]\n"
    "\n"
    "Example:\n"
    "TX_start 0x0C,0x01,0x08,0x01,0x22,0x11,0xFF,0xFF,0xB5,0xB6,0xB8";

constexpr int kWindowWidth = 860;
constexpr int kEditorHeight = 230;
constexpr int kSectionGap = 12;
constexpr int kRowGap = 12;
constexpr int kRadioGap = 48;
constexpr int kAreaPadding = 10;
constexpr int kMinDigits = 2;
constexpr int kDecimalBase = 10;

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
    return {editor_->LineNumberAreaWidth(), 0};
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

int CountPackets(const QString& text) {
  int packets = 0;
  const QStringList lines = text.split(QChar(u'\n'));
  for (const QString& line : lines) {
    if (!line.trimmed().isEmpty()) {
      ++packets;
    }
  }
  return packets;
}

}  // namespace

PacketsConfigWindow::PacketsConfigWindow(QWidget* parent)
    : FramedDialog(Text("Advanced settings"),
                   Text(style::PacketsConfigWindowSheet()), parent),
      packets_edit_(new NumberedEdit),
      count_label_(MakeLabel("0 packets", "field_label")),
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
  const int packets = CountPackets(packets_edit_->toPlainText());
  count_label_->setText(QString::number(packets) +
                        Text(packets == 1 ? " packet" : " packets"));
  done_button_->setEnabled(packets > 0);
  adjustSize();
}

void PacketsConfigWindow::OnDoneClicked() {
  emit DoneRequested(packets_edit_->toPlainText());
}

}  // namespace packets_config_window
}  // namespace gui
}  // namespace stfuzz
