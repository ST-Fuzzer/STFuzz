#include "gui/FramedDialog.hpp"

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtGui/qevent.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qwidget.h>

namespace stfuzz {
namespace gui {
namespace framed_dialog {

namespace {

constexpr const char* kStyleSheet = R"(
QDialog { background: white; border: 1px solid #8191a5; }
QFrame#title_bar { background: #03234b; border: none;
                   border-bottom: 2px solid #3cb4e6; }
QLabel#title_text { color: white; font-size: 13px; font-weight: bold; }
QPushButton#title_close { background: transparent; color: white; border: none;
                          font-size: 22px; font-weight: bold; padding: 0; }
QPushButton#title_close:hover { background: #0b3a73; }
QWidget#dialog_body { background: white; }
QLabel { background: transparent; color: #03234b; }
QPushButton { background: white; color: #03234b; border: 1px solid #8191a5;
              padding: 5px 14px; font-size: 14px; }
QPushButton:hover { background: #eef6fb; }
QPushButton[primary="true"] { background: #3cb4e6;
                              border: 1px solid #03234b; }
QPushButton[primary="true"]:hover { background: #55c0ec; }
QPushButton:disabled { color: #a0acbb; background: #f3f5f8;
                       border: 1px solid #d7dde6; }
)";

constexpr const char* kDimStyleSheet = "background: rgba(3, 35, 75, 110);";

constexpr int kTitleBarHeight = 30;
constexpr int kBodyMargin = 28;
constexpr int kBodyTopMargin = 20;

QString Text(const char* text) { return QString::fromUtf8(text); }

}  // namespace

FramedDialog::FramedDialog(const QString& title, const QString& style_sheet,
                           QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint),
      title_bar_(new QFrame),
      close_button_(new QPushButton(Text("\u00d7"))) {
  setStyleSheet(Text(kStyleSheet) + style_sheet);

  title_bar_->setObjectName(Text("title_bar"));
  title_bar_->setFixedHeight(kTitleBarHeight);

  auto* title_text = new QLabel(title);
  title_text->setObjectName(Text("title_text"));
  title_text->setAlignment(Qt::AlignCenter);

  close_button_->setObjectName(Text("title_close"));
  close_button_->setFixedSize(kTitleBarHeight, kTitleBarHeight);
  close_button_->setCursor(Qt::PointingHandCursor);

  auto* spacer = new QWidget;
  spacer->setFixedWidth(kTitleBarHeight);

  auto* title_layout = new QHBoxLayout(title_bar_);
  title_layout->setContentsMargins(0, 0, 0, 0);
  title_layout->setSpacing(0);
  title_layout->addWidget(spacer);
  title_layout->addWidget(title_text, 1);
  title_layout->addWidget(close_button_);

  body_ = new QWidget;
  body_->setObjectName(Text("dialog_body"));
  body_layout_ = new QVBoxLayout(body_);
  body_layout_->setContentsMargins(kBodyMargin, kBodyTopMargin, kBodyMargin,
                                   kBodyMargin);

  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(1, 1, 1, 1);
  root->setSpacing(0);
  root->addWidget(title_bar_);
  root->addWidget(body_, 1);

  connect(close_button_, &QPushButton::clicked, this,
          &FramedDialog::CloseRequested);
}

void FramedDialog::SetViewOnly(bool view_only) {
  body_->setEnabled(!view_only);
}

void FramedDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  ShowDim();
}

void FramedDialog::hideEvent(QHideEvent* event) {
  HideDim();
  QDialog::hideEvent(event);
}

void FramedDialog::ShowDim() {
  QWidget* owner = parentWidget();
  if (owner == nullptr || dim_overlay_ != nullptr) {
    return;
  }
  auto* overlay = new QWidget(owner);
  overlay->setAttribute(Qt::WA_StyledBackground, true);
  overlay->setStyleSheet(Text(kDimStyleSheet));
  overlay->setGeometry(owner->rect());
  overlay->show();
  overlay->raise();
  dim_overlay_ = overlay;
}

void FramedDialog::HideDim() {
  if (dim_overlay_ == nullptr) {
    return;
  }
  dim_overlay_->hide();
  dim_overlay_->deleteLater();
  dim_overlay_ = nullptr;
}

}  // namespace framed_dialog
}  // namespace gui
}  // namespace stfuzz
