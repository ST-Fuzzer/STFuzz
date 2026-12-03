#pragma once

#include <QtCore/qstring.h>

#include "gui/FramedDialog.hpp"

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

namespace stfuzz {
namespace gui {
namespace run_name_and_path_window {

class RunNameAndPathWindow : public framed_dialog::FramedDialog {
  Q_OBJECT

 public:
  explicit RunNameAndPathWindow(QWidget* parent = nullptr);

  void SetRun(const QString& run_name, const QString& folder);

 signals:
  void ContinueRequested(const QString& run_name, const QString& folder);
  void OpenMainWindowRequested();

 private:
  void OnRunNameChanged();
  void OnContinueClicked();
  void UpdatePathPreview();
  void UpdateError();
  [[nodiscard]] QString RunNameError() const;

  QLineEdit* run_name_edit_;
  QLineEdit* folder_edit_;
  QPushButton* browse_button_;
  QLabel* path_preview_label_;
  QLabel* error_label_;
  QPushButton* continue_button_;
};

}  // namespace run_name_and_path_window
}  // namespace gui
}  // namespace stfuzz
