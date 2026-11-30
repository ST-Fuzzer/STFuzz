#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qdialog.h>

class QFrame;
class QHideEvent;
class QPushButton;
class QShowEvent;
class QVBoxLayout;
class QWidget;

namespace stfuzz {
namespace gui {
namespace framed_dialog {

class FramedDialog : public QDialog {
  Q_OBJECT

 public:
  FramedDialog(const QString& title, const QString& style_sheet,
               QWidget* parent = nullptr);

  void SetViewOnly(bool view_only);

 signals:
  void CloseRequested();

 protected:
  QVBoxLayout* BodyLayout() { return body_layout_; }

  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  void ShowDim();
  void HideDim();

  QFrame* title_bar_;
  QPushButton* close_button_;
  QWidget* body_ = nullptr;
  QVBoxLayout* body_layout_ = nullptr;
  QPointer<QWidget> dim_overlay_;
};

}  // namespace framed_dialog
}  // namespace gui
}  // namespace stfuzz
