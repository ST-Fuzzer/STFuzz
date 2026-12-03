#pragma once

#include <QtCore/qstring.h>

#include "gui/FramedDialog.hpp"

class QLabel;
class QPushButton;
class QWidget;

namespace stfuzz {
namespace gui {
namespace start_window {

class StartWindow : public framed_dialog::FramedDialog {
  Q_OBJECT

 public:
  explicit StartWindow(QWidget* parent = nullptr);

  void ShowInvalidRun();
  void ClearError();

 signals:
  void NewRunRequested();
  void OpenRunRequested(const QString& folder);
  void OpenMainWindowRequested();

 private:
  void OnOpenRunClicked();

  QPushButton* new_run_button_;
  QPushButton* open_run_button_;
  QLabel* error_label_;
};

}  // namespace start_window
}  // namespace gui
}  // namespace stfuzz
