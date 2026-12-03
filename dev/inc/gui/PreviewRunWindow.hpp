#pragma once

#include <QtCore/qstring.h>

#include <array>
#include <cstddef>

#include "gui/FramedDialog.hpp"

class QFrame;
class QLabel;
class QPushButton;
class QWidget;

namespace stfuzz {
namespace gui {
namespace preview_run_window {

enum class Section { kRun, kDevices, kProtocolAndLayer, kNetwork, kGeneration };

enum class DeviceRole { kInjector, kDut, kSniffer };

enum class LinkState { kNotSelected, kConnected, kNotConnected, kNotUsed };

enum class HealthState { kUnknown, kAlive, kNoResponse };

struct DeviceStatus {
  LinkState link = LinkState::kNotSelected;
  HealthState health = HealthState::kUnknown;
  QString detail;
};

class PreviewRunWindow : public framed_dialog::FramedDialog {
  Q_OBJECT

 public:
  explicit PreviewRunWindow(QWidget* parent = nullptr);

  void SetRun(const QString& run_name, const QString& folder);
  void SetDevice(DeviceRole role, const DeviceStatus& status);
  void SetSectionEnabled(Section section, bool enabled);

 signals:
  void EditRequested(Section section);
  void ContinueWithoutStartingRequested();
  void StartRequested();
  void OpenMainWindowRequested();

 private:
  static constexpr std::size_t kSectionCount = 5;
  static constexpr std::size_t kDeviceCount = 3;

  struct DeviceRow {
    QLabel* dot = nullptr;
    QLabel* status = nullptr;
    QLabel* health = nullptr;
    QLabel* detail = nullptr;
  };

  QFrame* MakeCard(Section section, const char* title, QWidget* body);
  QFrame* BuildRunCard();
  QFrame* BuildDevicesCard();
  QFrame* BuildProtocolCard();
  QFrame* BuildNetworkCard();
  QFrame* BuildGenerationCard();
  QWidget* BuildFooter();
  void UpdateStartButton();

  QLabel* run_name_label_ = nullptr;
  QLabel* folder_label_ = nullptr;
  QLabel* start_hint_label_ = nullptr;
  QPushButton* continue_button_ = nullptr;
  QPushButton* start_button_ = nullptr;
  std::array<QPushButton*, kSectionCount> edit_buttons_{};
  std::array<QWidget*, kSectionCount> card_bodies_{};
  std::array<DeviceRow, kDeviceCount> device_rows_{};
  std::array<LinkState, kDeviceCount> links_{};
};

}  // namespace preview_run_window
}  // namespace gui
}  // namespace stfuzz
