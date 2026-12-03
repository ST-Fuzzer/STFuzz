#pragma once

#include <QString>
#include <QStringList>
#include <initializer_list>

class QLabel;
class QWidget;

namespace stfuzz {
namespace gui {
namespace style {

inline constexpr const char* kGreen = "#3fa66a";
inline constexpr const char* kPink = "#e6007e";
inline constexpr const char* kGrey = "#8f9bad";
inline constexpr const char* kBlue = "#3aa6e0";
inline constexpr const char* kArrowColor = "#03234b";
inline constexpr const char* kArrowDisabledColor = "#a0acbb";
inline constexpr const char* kGutterColor = "#eef0f4";
inline constexpr const char* kNumberColor = "#7b8a9e";
inline constexpr const char* kErrorLineColor = "#fde0ee";

QString Text(const char* text);
QStringList Texts(std::initializer_list<const char*> texts);
QString Dash();

QLabel* MakeLabel(const char* text, const char* object_name = "");
QLabel* MakeLabel(const QString& text, const char* object_name);

void Repolish(QWidget* widget);
void SetInvalid(QWidget* widget, bool invalid);
void SetState(QWidget* widget, const char* state);
void SetMuted(QWidget* widget, bool muted);

const char* DevicesWindowSheet();
const char* FramedDialogSheet();
const char* MainWindowSheet();
const char* PacketsConfigWindowSheet();
const char* PreviewRunWindowSheet();
const char* RunNameAndPathWindowSheet();
const char* StartWindowSheet();

}  // namespace style
}  // namespace gui
}  // namespace stfuzz
