#include "gui/RunNameAndPathWindow.hpp"

#include <QtCore/qchar.h>
#include <QtCore/qdir.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qstring.h>
#include <QtCore/qtmetamacros.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qwidget.h>

#include "gui/FramedDialog.hpp"

namespace stfuzz {
namespace gui {
namespace run_name_and_path_window {

namespace {

constexpr const char* kStyleSheet = R"(
QLabel#field_label { color: #425a78; font-size: 13px; }
QLabel#path_preview { font-size: 14px; }
QLabel#error_label { border: 1px solid #bdc5d0; border-left: 3px solid #e6007e;
                     padding: 10px 14px; font-size: 14px; }
QLineEdit { background: white; color: #03234b; border: 1px solid #8191a5;
            padding: 5px 8px; font-size: 14px; }
QLineEdit:focus { border: 1px solid #3cb4e6; }
QLineEdit[invalid="true"] { border: 1px solid #e6007e; }
QLineEdit:disabled { background: #eef0f4; color: #7b8a9e;
                     border: 1px solid #d7dde6; }
)";

constexpr int kWindowWidth = 480;
constexpr int kSectionGap = 14;
constexpr int kRowGap = 8;
constexpr int kMaxRunNameLength = 40;
constexpr char16_t kFirstPrintable = 32;
constexpr int kReservedDeviceNameLength = 4;

QString Text(const char* text) { return QString::fromUtf8(text); }

QLabel* MakeLabel(const char* text, const char* object_name) {
  auto* label = new QLabel(Text(text));
  label->setObjectName(Text(object_name));
  return label;
}

QString DefaultFolder() {
  const QString base =
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  return QDir::toNativeSeparators(base + Text("/ST.Fuzz/Runs"));
}

void SetInvalid(QWidget* widget, bool invalid) {
  widget->setProperty("invalid", invalid);
  widget->style()->unpolish(widget);
  widget->style()->polish(widget);
}

bool IsReservedName(const QString& name) {
  const QString stem = name.section(QChar(u'.'), 0, 0).trimmed().toUpper();
  if (stem == Text("CON") || stem == Text("PRN") || stem == Text("AUX") ||
      stem == Text("NUL")) {
    return true;
  }
  if (stem.size() != kReservedDeviceNameLength) {
    return false;
  }
  if (!stem.startsWith(Text("COM")) && !stem.startsWith(Text("LPT"))) {
    return false;
  }
  const QChar number = stem.at(3);
  return (number >= QChar(u'1') && number <= QChar(u'9')) ||
         number == QChar(u'\u00b9') || number == QChar(u'\u00b2') ||
         number == QChar(u'\u00b3');
}

QString ValidateRunName(const QString& name) {
  if (name.isEmpty()) {
    return Text("Run name is required");
  }
  if (name.size() > kMaxRunNameLength) {
    return Text("Run name must be 40 characters or fewer");
  }
  const QString forbidden = Text("\\/:*?\"<>|");
  for (const QChar character : name) {
    if (character.unicode() < kFirstPrintable) {
      return Text("Run name cannot contain control characters");
    }
    if (forbidden.contains(character)) {
      return Text("Run name cannot contain any of these: \\ / : * ? \" < > |");
    }
  }
  if (name.endsWith(QChar(u'.'))) {
    return Text("Run name cannot end with a period");
  }
  if (IsReservedName(name)) {
    return Text(
        "This name is reserved by Windows (CON, PRN, AUX, NUL, COM1-9, "
        "LPT1-9)");
  }
  return {};
}

}  // namespace

RunNameAndPathWindow::RunNameAndPathWindow(QWidget* parent)
    : FramedDialog(Text("Run name and path"), Text(kStyleSheet), parent),
      run_name_edit_(new QLineEdit(Text("Run 1"))),
      folder_edit_(new QLineEdit(DefaultFolder())),
      browse_button_(new QPushButton(Text("Browse"))),
      path_preview_label_(MakeLabel("", "path_preview")),
      error_label_(MakeLabel("Run name is required", "error_label")),
      continue_button_(new QPushButton(Text("Continue"))) {
  setFixedWidth(kWindowWidth);

  // TODO(ahmed): Enable the folder field and Browse when the database exists.
  folder_edit_->setEnabled(false);
  browse_button_->setEnabled(false);

  continue_button_->setProperty("primary", true);
  continue_button_->setDefault(true);
  path_preview_label_->setWordWrap(true);
  error_label_->setWordWrap(true);
  error_label_->hide();

  auto* folder_row = new QHBoxLayout;
  folder_row->setSpacing(kRowGap);
  folder_row->addWidget(folder_edit_, 1);
  folder_row->addWidget(browse_button_);

  auto* continue_row = new QHBoxLayout;
  continue_row->addStretch(1);
  continue_row->addWidget(continue_button_);

  QVBoxLayout* layout = BodyLayout();
  layout->addWidget(MakeLabel("Run name", "field_label"));
  layout->addWidget(run_name_edit_);
  layout->addSpacing(kSectionGap);
  layout->addWidget(MakeLabel("Folder", "field_label"));
  layout->addLayout(folder_row);
  layout->addSpacing(kSectionGap);
  layout->addWidget(MakeLabel("The run will be saved in", "field_label"));
  layout->addWidget(path_preview_label_);
  layout->addSpacing(kSectionGap);
  layout->addWidget(error_label_);
  layout->addLayout(continue_row);

  UpdatePathPreview();

  connect(run_name_edit_, &QLineEdit::textChanged, this,
          &RunNameAndPathWindow::OnRunNameChanged);
  connect(continue_button_, &QPushButton::clicked, this,
          &RunNameAndPathWindow::OnContinueClicked);
  connect(this, &FramedDialog::CloseRequested, this,
          &RunNameAndPathWindow::OpenMainWindowRequested);
}

void RunNameAndPathWindow::SetRun(const QString& run_name,
                                  const QString& folder) {
  folder_edit_->setText(folder);
  run_name_edit_->setText(run_name);
  UpdatePathPreview();
}

QString RunNameAndPathWindow::RunNameError() const {
  return ValidateRunName(run_name_edit_->text().trimmed());
}

void RunNameAndPathWindow::UpdatePathPreview() {
  path_preview_label_->setText(folder_edit_->text() + QDir::separator() +
                               run_name_edit_->text().trimmed());
}

void RunNameAndPathWindow::UpdateError() {
  const QString error = RunNameError();
  const bool invalid = !error.isEmpty();
  error_label_->setText(error);
  error_label_->setVisible(invalid);
  SetInvalid(run_name_edit_, invalid);
  adjustSize();
}

void RunNameAndPathWindow::OnRunNameChanged() {
  UpdatePathPreview();
  UpdateError();
}

void RunNameAndPathWindow::OnContinueClicked() {
  UpdateError();
  if (!RunNameError().isEmpty()) {
    return;
  }
  emit ContinueRequested(run_name_edit_->text().trimmed(),
                         folder_edit_->text());
}

}  // namespace run_name_and_path_window
}  // namespace gui
}  // namespace stfuzz
