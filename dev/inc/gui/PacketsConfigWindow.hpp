#pragma once

#include <QtCore/qstring.h>

#include "gui/FramedDialog.hpp"

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QWidget;

namespace stfuzz {
namespace gui {
namespace packets_config_window {

class PacketsConfigWindow : public framed_dialog::FramedDialog {
  Q_OBJECT

 public:
  explicit PacketsConfigWindow(QWidget* parent = nullptr);

  void SetPacketsText(const QString& text);

 signals:
  void CancelRequested();
  void DoneRequested(const QString& packets_text);
  void OpenMainWindowRequested();

 private:
  void OnTextChanged();
  void OnDoneClicked();

  QPlainTextEdit* packets_edit_;
  QLabel* count_label_;
  QLabel* error_label_;
  QPushButton* cancel_button_;
  QPushButton* done_button_;
};

}  // namespace packets_config_window
}  // namespace gui
}  // namespace stfuzz
