#include "gui/FramedDialog.hpp"

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qscreen.h>
#include <QtGui/qwindow.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>

#include "gui/GuiStyle.hpp"

namespace stfuzz {
namespace gui {
namespace framed_dialog {

namespace {

constexpr const char* kDimStyleSheet = "background: rgba(3, 35, 75, 110);";

constexpr int kTitleBarHeight = 30;
constexpr int kBodyMargin = 28;
constexpr int kBodyTopMargin = 20;

using style::Text;

}  // namespace

FramedDialog::FramedDialog(const QString& title, const QString& style_sheet,
                           QWidget* parent)
    : QDialog(parent, Qt::Window | Qt::FramelessWindowHint |
                          Qt::WindowMinimizeButtonHint),
      title_bar_(new QFrame),
      close_button_(new QPushButton(Text("\u00d7"))) {
  setStyleSheet(Text(style::FramedDialogSheet()) + style_sheet);
  setWindowTitle(title);

  title_bar_->setObjectName(Text("title_bar"));
  title_bar_->setFixedHeight(kTitleBarHeight);

  auto* title_text = new QLabel(title);
  title_text->setObjectName(Text("title_text"));
  title_text->setAlignment(Qt::AlignCenter);

  close_button_->setObjectName(Text("title_close"));
  close_button_->setFixedSize(kTitleBarHeight, kTitleBarHeight);
  close_button_->setCursor(Qt::PointingHandCursor);

  auto* min_button = new QPushButton(Text("\u2013"));
  min_button->setObjectName(Text("title_min"));
  min_button->setFixedSize(kTitleBarHeight, kTitleBarHeight);
  min_button->setCursor(Qt::PointingHandCursor);

  auto* spacer = new QWidget;
  spacer->setFixedWidth(2 * kTitleBarHeight);

  auto* title_layout = new QHBoxLayout(title_bar_);
  title_layout->setContentsMargins(0, 0, 0, 0);
  title_layout->setSpacing(0);
  title_layout->addWidget(spacer);
  title_layout->addWidget(title_text, 1);
  title_layout->addWidget(min_button);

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
  connect(min_button, &QPushButton::clicked, this, [this] { showMinimized(); });
}

void FramedDialog::SetViewOnly(bool view_only) {
  body_->setEnabled(!view_only);
}

void FramedDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  ShowDim();
  if (!event->spontaneous()) {
    QTimer::singleShot(0, this, [this] { CenterOnAnchor(); });
  }
}

void FramedDialog::CenterOnAnchor() {
  const QWidget* anchor = anchor_ != nullptr ? anchor_ : parentWidget();
  const bool use_anchor =
      anchor != nullptr && anchor->isVisible() && !anchor->isMinimized();
  const QScreen* target = use_anchor ? anchor->screen() : screen();
  if (target == nullptr) {
    return;
  }
  const QRect bounds = target->availableGeometry();
  const QRect area = use_anchor ? anchor->frameGeometry() : bounds;
  const QSize size = frameGeometry().size();
  const int x = area.center().x() - (size.width() / 2);
  const int y = area.center().y() - (size.height() / 2);
  move(
      std::max(bounds.left(), std::min(x, bounds.right() - size.width() + 1)),
      std::max(bounds.top(), std::min(y, bounds.bottom() - size.height() + 1)));
}

void FramedDialog::hideEvent(QHideEvent* event) {
  HideDim();
  QDialog::hideEvent(event);
}

void FramedDialog::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && windowHandle() != nullptr &&
      title_bar_->geometry().contains(event->position().toPoint())) {
    windowHandle()->startSystemMove();
    event->accept();
    return;
  }
  QDialog::mousePressEvent(event);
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
