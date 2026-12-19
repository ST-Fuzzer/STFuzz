#include "gui/GuiStyle.hpp"

#include <QLabel>
#include <QStyle>
#include <QWidget>

namespace stfuzz {
namespace gui {
namespace style {

QString Text(const char* text) { return QString::fromUtf8(text); }

QStringList Texts(std::initializer_list<const char*> texts) {
  QStringList list;
  for (const char* text : texts) {
    list.append(Text(text));
  }
  return list;
}

QString Dash() { return Text("\u2014"); }

QLabel* MakeLabel(const char* text, const char* object_name) {
  auto* label = new QLabel(Text(text));
  label->setObjectName(Text(object_name));
  return label;
}

QLabel* MakeLabel(const QString& text, const char* object_name) {
  auto* label = new QLabel(text);
  label->setObjectName(Text(object_name));
  return label;
}

void Repolish(QWidget* widget) {
  widget->style()->unpolish(widget);
  widget->style()->polish(widget);
}

void SetInvalid(QWidget* widget, bool invalid) {
  widget->setProperty("invalid", invalid);
  Repolish(widget);
}

void SetState(QWidget* widget, const char* state) {
  widget->setProperty("state", Text(state));
  Repolish(widget);
}

void SetMuted(QWidget* widget, bool muted) {
  widget->setProperty("muted", muted);
  Repolish(widget);
}

const char* DevicesWindowSheet() {
  return R"(
QLabel#field_label { color: #425a78; font-size: 13px; }
QLabel#status_label { font-size: 14px; font-weight: bold; }
QLabel#required_label { font-size: 14px; }
QLabel#hint_label { color: #425a78; font-size: 13px; }
QLabel#section_title { font-size: 14px; font-weight: bold; }
QFrame#settings_box { border: 1px solid #bdc5d0; background: white; }
QTableWidget { background: white; color: #03234b; border: 1px solid #8191a5;
               gridline-color: transparent; font-size: 14px; }
QTableWidget::item { padding: 0 10px; }
QTableWidget::item:selected { background: #3cb4e6; color: #03234b; }
QHeaderView::section { background: #03234b; color: white; border: none;
                       padding: 4px 10px; font-weight: bold; }
QComboBox { background: white; color: #03234b; border: 1px solid #8191a5;
            padding: 4px 8px; font-size: 14px; }
QComboBox:disabled { background: #eef0f4; color: #7b8a9e;
                     border: 1px solid #d7dde6; }
QComboBox::drop-down { width: 24px; border: none; background: transparent; }
QPlainTextEdit { background: white; color: #03234b;
                 border: 1px solid #8191a5; font-size: 13px; }
)";
}

const char* MainWindowSheet() {
  return R"(
QMainWindow, QStatusBar { background: #eef2f7; color: #1b2a41; }
QLabel { background: transparent; color: #1b2a41; }
QMessageBox { background: white; }
QFrame#panel { background: white; border: 1px solid #c9d3e0; }
QFrame#panel_header { background: #0b2a5b; border: none; }
QFrame#panel_header QLabel { color: white; }
QLabel#panel_title { font-weight: bold; }
QFrame#separator { color: #c9d3e0; }
QLabel#muted { color: #8a97a8; }
QLabel#status_message { color: #8a97a8; }
QLabel#state_badge { background: white; color: #1b2a41; border: 1px solid #c9d3e0; padding: 4px 14px; }
QPushButton { background: white; color: #1b2a41; border: 1px solid #c9d3e0; padding: 5px 12px; }
QPushButton:disabled { color: #a9b4c3; background: #f6f8fb; }
QPushButton#step { text-align: left; padding: 6px 10px; }
QPushButton#step:disabled QLabel { color: #a9b4c3; }
QComboBox { background: white; color: #1b2a41; border: 1px solid #c9d3e0; padding: 1px 6px; }
QComboBox QAbstractItemView { background: white; color: #1b2a41;
                              border: 1px solid #c9d3e0; outline: 0;
                              selection-background-color: #3cb4e6;
                              selection-color: #03234b; }
QComboBox QAbstractItemView::item { min-height: 22px; padding-left: 6px; }
QTreeWidget { border: none; background: white; color: #1b2a41; }
QHeaderView::section { background: #f3f6fa; border: none; padding: 3px 6px; color: #5b6b82; }
QProgressBar { border: 1px solid #c9d3e0; background: #eef2f7; max-height: 10px; }
QProgressBar::chunk { background: #3aa6e0; }
QStatusBar { background: #0b2a5b; }
QStatusBar QLabel { color: white; }
)";
}

const char* PacketsConfigWindowSheet() {
  return R"(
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
}

const char* PreviewRunWindowSheet() {
  return R"(
QFrame#card { background: white; border: 1px solid #bdc5d0; }
QFrame#card_header { background: #03234b; border: none; }
QLabel#card_title { color: white; font-size: 14px; font-weight: bold; }
QLabel#field_label { color: #425a78; font-size: 13px; }
QLabel#field_value { color: #03234b; font-size: 13px; }
QLabel#role_label { color: #03234b; font-size: 14px; font-weight: bold; }
QLabel#detail_label { color: #425a78; font-size: 12px; }
QLabel#hint_label { color: #e6007e; font-size: 13px; }
QLabel#dot { color: #7b8a9e; font-size: 14px; }
QLabel#dot[state="good"] { color: #2ea36b; }
QLabel#dot[state="bad"] { color: #e6007e; }
QLabel#health_value { color: #425a78; font-size: 13px; }
QLabel#health_value[state="good"] { color: #2ea36b; }
QLabel#health_value[state="bad"] { color: #e6007e; }
QLabel#field_label[muted="true"] { color: #a9b4c3; }
QLabel#field_value[muted="true"] { color: #a9b4c3; }
QProgressBar { border: 1px solid #8191a5; background: white; max-height: 12px; }
QProgressBar::chunk { background: #3cb4e6; }
QPushButton#edit_button { min-width: 48px; padding: 3px 10px; font-size: 13px; }
)";
}

const char* RunNameAndPathWindowSheet() {
  return R"(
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
}

const char* FramedDialogSheet() {
  return R"(
QDialog { background: white; border: 1px solid #8191a5; }
QFrame#title_bar { background: #03234b; border: none;
                   border-bottom: 2px solid #3cb4e6; }
QLabel#title_text { color: white; font-size: 13px; font-weight: bold; }
QPushButton#title_min, QPushButton#title_max, QPushButton#title_close {
  background: transparent; color: white; border: none;
  font-size: 22px; font-weight: bold; padding: 0; }
QPushButton#title_min, QPushButton#title_max { font-size: 16px; }
QPushButton#title_min:hover, QPushButton#title_max:hover,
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
QComboBox QAbstractItemView { background: white; color: #03234b;
                              border: 1px solid #8191a5; outline: 0;
                              selection-background-color: #3cb4e6;
                              selection-color: #03234b; }
QComboBox QAbstractItemView::item { min-height: 26px; padding-left: 6px; }
)";
}

const char* StartWindowSheet() {
  return R"(
QLabel#app_name { font-size: 22px; font-weight: bold; }
QLabel#app_subtitle { color: #425a78; font-size: 14px; }
QLabel#question { font-size: 17px; }
QLabel#caption { color: #425a78; font-size: 14px; }
QLabel#error_label { border: 1px solid #bdc5d0; border-left: 3px solid #e6007e;
                     padding: 10px 14px; font-size: 14px; }
QPushButton#new_run, QPushButton#open_run { font-size: 17px; }
)";
}

}  // namespace style
}  // namespace gui
}  // namespace stfuzz
