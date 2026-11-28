#include "gui/StartWindow.hpp"

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qwidget.h>

#include "gui/FramedDialog.hpp"

namespace stfuzz {
namespace gui {
namespace start_window {

namespace {

constexpr const char* kStyleSheet = R"(
QLabel#app_name { font-size: 22px; font-weight: bold; }
QLabel#app_subtitle { color: #425a78; font-size: 14px; }
QLabel#question { font-size: 17px; }
QLabel#caption { color: #425a78; font-size: 14px; }
QLabel#error_label { border: 1px solid #bdc5d0; border-left: 3px solid #e6007e;
                     padding: 10px 14px; font-size: 14px; }
QPushButton#new_run, QPushButton#open_run { font-size: 17px; }
)";

constexpr const char* kInvalidRunText =
    "This folder is not a valid run. Choose a folder that contains "
    "config.json and results.db.";

constexpr int kWindowWidth = 440;
constexpr int kButtonHeight = 44;
constexpr int kButtonGap = 16;
constexpr int kTitleToQuestionGap = 22;

QString Text(const char* text) { return QString::fromUtf8(text); }

QLabel* MakeLabel(const char* text, const char* object_name) {
  auto* label = new QLabel(Text(text));
  label->setObjectName(Text(object_name));
  return label;
}

}  // namespace

StartWindow::StartWindow(QWidget* parent)
    : FramedDialog(Text("ST.Fuzz"), Text(kStyleSheet), parent),
      new_run_button_(new QPushButton(Text("New run"))),
      open_run_button_(new QPushButton(Text("Open run"))),
      error_label_(MakeLabel(kInvalidRunText, "error_label")) {
  setFixedWidth(kWindowWidth);

  new_run_button_->setObjectName(Text("new_run"));
  new_run_button_->setProperty("primary", true);
  new_run_button_->setFixedHeight(kButtonHeight);
  open_run_button_->setObjectName(Text("open_run"));
  open_run_button_->setFixedHeight(kButtonHeight);

  error_label_->setWordWrap(true);
  error_label_->hide();

  auto* buttons = new QGridLayout;
  buttons->setHorizontalSpacing(kButtonGap);
  buttons->setVerticalSpacing(8);
  buttons->addWidget(new_run_button_, 0, 0);
  buttons->addWidget(open_run_button_, 0, 1);
  buttons->addWidget(MakeLabel("Set up a new test", "caption"), 1, 0);
  buttons->addWidget(MakeLabel("Open a saved run folder", "caption"), 1, 1);

  QVBoxLayout* layout = BodyLayout();
  layout->addWidget(MakeLabel("ST.Fuzz", "app_name"));
  layout->addWidget(MakeLabel("Wireless fuzzing control", "app_subtitle"));
  layout->addSpacing(kTitleToQuestionGap);
  layout->addWidget(MakeLabel("How do you want to begin?", "question"));
  layout->addSpacing(8);
  layout->addLayout(buttons);
  layout->addSpacing(kButtonGap);
  layout->addWidget(error_label_);

  connect(new_run_button_, &QPushButton::clicked, this,
          &StartWindow::NewRunRequested);
  connect(open_run_button_, &QPushButton::clicked, this,
          &StartWindow::OnOpenRunClicked);
  connect(this, &FramedDialog::CloseRequested, this,
          &StartWindow::OpenMainWindowRequested);
}

void StartWindow::ShowInvalidRun() {
  error_label_->show();
  adjustSize();
}

void StartWindow::ClearError() {
  error_label_->hide();
  adjustSize();
}

void StartWindow::OnOpenRunClicked() {
  ClearError();
  const QString folder = QFileDialog::getExistingDirectory(
      this, Text("Open run"), QString(), QFileDialog::ShowDirsOnly);
  if (folder.isEmpty()) {
    return;
  }
  emit OpenRunRequested(folder);
}

}  // namespace start_window
}  // namespace gui
}  // namespace stfuzz
