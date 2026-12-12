// clang-format off
#include <QtCore/qcoreapplication.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtablewidget.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "gui/FramedDialog.hpp"
#include "gui/MainWindow.hpp"
#include "utils/ErrorCode.hpp"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public  // NOLINT
#include "core/device_manager/DeviceManager.hpp"
#include "core/main_controller/MainController.hpp"
#include "gui/DevicesWindow.hpp"
#undef private
#ifdef __clang__
#pragma clang diagnostic pop
#endif

#include "gui/WindowController.hpp"

// clang-format on

// clang-format off
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif
// clang-format on

#include <gtest/gtest.h>

namespace stfuzz {
namespace controller {
namespace {

namespace dev = gui::devices_window;
namespace dm = core::device_manager;
namespace cmp = core::campaign;
using core::adaptor::Device;
using core::adaptor::InjectorConfig;
using core::adaptor::Protocol;
using core::adaptor::injector::InjectorController;
using dm::ConnectionState;
using dm::DeviceHealth;
using dm::DeviceManager;
using dm::DeviceRole;
using dm::DeviceState;
using dm::ISerialLink;
using utils::ErrorCode;

constexpr std::size_t kTestPipeBufferSize = 100 * 1024;
constexpr int kTypeColumn = 1;
constexpr int kPortColumn = 2;
constexpr int kBaudColumn = 3;
constexpr int kLinkColumn = 5;

#ifdef _WIN32
void* BadHandle() { return INVALID_HANDLE_VALUE; }

void* OpenTempFile() {
  std::array<char, MAX_PATH> temp_dir{};
  std::array<char, MAX_PATH> temp_file{};
  if (GetTempPathA(MAX_PATH, temp_dir.data()) == 0 ||
      GetTempFileNameA(temp_dir.data(), "stf", 0, temp_file.data()) == 0) {
    return nullptr;
  }
  HANDLE handle = CreateFileA(
      temp_file.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  return handle == INVALID_HANDLE_VALUE ? nullptr : handle;
}

bool MakePipe(void** read_end, void** write_end) {
  HANDLE r = nullptr;
  HANDLE w = nullptr;
  if (CreatePipe(&r, &w, nullptr, static_cast<DWORD>(kTestPipeBufferSize)) ==
      0) {
    return false;
  }
  *read_end = r;
  *write_end = w;
  return true;
}

void CloseTestHandle(void*& handle) {
  if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
    CloseHandle(handle);
    handle = nullptr;
  }
}

bool HasPipeData(void* handle) {
  DWORD available = 0;
  return PeekNamedPipe(static_cast<HANDLE>(handle), nullptr, 0, nullptr,
                       &available, nullptr) != 0 &&
         available > 0;
}

std::string ReadSome(void* handle, std::size_t max_bytes) {
  std::string buffer(max_bytes, '\0');
  DWORD read = 0;
  if (ReadFile(handle, buffer.data(), static_cast<DWORD>(max_bytes), &read,
               nullptr) == 0) {
    return {};
  }
  buffer.resize(read);
  return buffer;
}

bool Rewind(void* handle) {
  return SetFilePointer(handle, 0, nullptr, FILE_BEGIN) !=
         INVALID_SET_FILE_POINTER;
}
#else
void* FdToHandle(int fd) {
  // NOLINTBEGIN(performance-no-int-to-ptr)
  return reinterpret_cast<void*>(static_cast<std::intptr_t>(fd) + 1);
  // NOLINTEND(performance-no-int-to-ptr)
}

int HandleToFd(void* handle) {
  return static_cast<int>(reinterpret_cast<std::intptr_t>(handle) - 1);
}

void* BadHandle() {
  const int fd = open("/dev/null", O_RDONLY);
  if (fd < 0) {
    return FdToHandle(9999);
  }
  close(fd);
  return FdToHandle(fd);
}

void* OpenTempFile() {
  std::string path = "/tmp/stfuzz_int_test_XXXXXX";
  const int fd = mkstemp(path.data());
  if (fd < 0) {
    return nullptr;
  }
  unlink(path.c_str());
  return FdToHandle(fd);
}

bool MakePipe(void** read_end, void** write_end) {
  std::array<int, 2> fds{};
  if (pipe(fds.data()) != 0) {
    return false;
  }
#ifdef F_SETPIPE_SZ
  static_cast<void>(
      fcntl(fds[1], F_SETPIPE_SZ, static_cast<int>(kTestPipeBufferSize)));
#endif
  *read_end = FdToHandle(fds[0]);
  *write_end = FdToHandle(fds[1]);
  return true;
}

void CloseTestHandle(void*& handle) {
  if (handle != nullptr) {
    close(HandleToFd(handle));
    handle = nullptr;
  }
}

bool HasPipeData(void* handle) {
  pollfd pfd{};
  pfd.fd = HandleToFd(handle);
  pfd.events = POLLIN;
  return poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN) != 0;
}

std::string ReadSome(void* handle, std::size_t max_bytes) {
  std::string buffer(max_bytes, '\0');
  const ssize_t count = read(HandleToFd(handle), buffer.data(), max_bytes);
  if (count <= 0) {
    return {};
  }
  buffer.resize(static_cast<std::size_t>(count));
  return buffer;
}

bool Rewind(void* handle) {
  return lseek(HandleToFd(handle), 0, SEEK_SET) == 0;
}
#endif

QApplication* EnsureQApp() {
  if (QCoreApplication::instance() != nullptr) {
    return qobject_cast<QApplication*>(QCoreApplication::instance());
  }
  static int argc = 1;
  static char app_name[] = "stfuzz_int_tests";
  static char* argv[] = {app_name, nullptr};
  static QApplication app(argc, argv);
  return &app;
}

QString MakeLargePacketBatch() {
  QString batch;
  batch.reserve(5000 * 32);
  for (int i = 0; i < 5000; ++i) {
    batch += QStringLiteral("PKT_0123456789ABCDEF0123456789\n");
  }
  return batch;
}

QAbstractButton* FindButtonByText(QWidget* root, const QString& label) {
  for (QAbstractButton* btn : root->findChildren<QAbstractButton*>()) {
    QString clean = btn->text();
    clean.remove(QChar('&'));
    if (clean.trimmed().compare(label, Qt::CaseInsensitive) == 0) {
      return btn;
    }
  }
  return nullptr;
}

bool WidgetTreeContainsText(QWidget* root, const QString& needle) {
  for (QLabel* lbl : root->findChildren<QLabel*>()) {
    if (lbl->text().contains(needle)) {
      return true;
    }
  }
  return false;
}

QString TableText(const dev::DevicesWindow& window, int row, int col) {
  QTableWidgetItem* item = window.devices_table_->item(row, col);
  return item != nullptr ? item->text() : QString();
}

bool IsPortEnabledInCombo(const dev::DevicesWindow& window,
                          const QString& port_name) {
  const int index = window.port_combo_->findData(port_name);
  if (index < 0) {
    return false;
  }
  auto* model = qobject_cast<QStandardItemModel*>(window.port_combo_->model());
  if (model == nullptr || model->item(index) == nullptr) {
    return false;
  }
  return model->item(index)->isEnabled();
}

QString PortLabelInCombo(const dev::DevicesWindow& window,
                         const QString& port_name) {
  const int index = window.port_combo_->findData(port_name);
  return index >= 0 ? window.port_combo_->itemText(index) : QString();
}

class MainControllerIntTest : public ::testing::Test {
 protected:
  MainControllerIntTest()
      : app_(EnsureQApp()), config_(Device::kStm32wb55, Protocol::kIeee802154) {
    EXPECT_EQ(config_.SetParameter("vendor_id", "0x0483"), ErrorCode::kOk);

    ISerialLink* link = nullptr;
    EXPECT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    EXPECT_NE(link, nullptr);

    adaptor_ = std::make_unique<InjectorController>(config_, *link);
    campaign_ = std::make_unique<cmp::CampaignManager>(*adaptor_);
    main_window_ = std::make_unique<gui::main_window::MainWindow>();
    window_controller_ =
        std::make_unique<gui::window_controller::WindowController>(
            main_window_.get());
    controller_ = std::make_unique<MainController>(
        main_window_.get(), window_controller_.get(), devices_, *campaign_,
        config_);
  }

  void SetUp() override { ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_)); }

  void TearDown() override {
    if (controller_) {
      controller_->window_ = nullptr;
    }
    std::vector<std::string> open_names;
    for (const auto& entry : devices_.open_ports_) {
      open_names.push_back(entry.first);
    }
    for (const auto& name : open_names) {
      static_cast<void>(devices_.ClosePort(name));
    }
    campaign_.reset();
    controller_.reset();
    CloseTestHandle(write_pipe_);
    CloseTestHandle(read_pipe_);
  }

  void SeedDeviceOnly(
      const std::string& port_name, const std::string& device_name,
      bool supported,
      ConnectionState conn_state = ConnectionState::kConnected) {
    DeviceState state;
    state.port_name = port_name;
    state.device_name = device_name;
    state.supported = supported;
    state.connection_state = conn_state;
    state.role = DeviceRole::kNone;
    state.health = DeviceHealth::kHealthy;
    state.baud_rate = 115200;
    devices_.devices_[port_name] = std::move(state);
  }

  void AttachFreshTempHandle(const std::string& port_name) {
    void* handle = OpenTempFile();
    ASSERT_NE(handle, nullptr);
    DeviceManager::PortEntry entry;
    entry.handle = handle;
    entry.applied_baud = 115200;
    devices_.open_ports_[port_name] = std::move(entry);
  }

  void SeedReadyPort(const std::string& port_name, void*& handle_slot,
                     bool attach_to_injector = true,
                     const std::string& device_name = "STM32WB55 Board",
                     bool supported = true) {
    SeedDeviceOnly(port_name, device_name, supported,
                   ConnectionState::kConnected);

    void* raw_handle = handle_slot;
    handle_slot = nullptr;

    DeviceManager::PortEntry entry;
    entry.handle = raw_handle;
    entry.applied_baud = 115200;
    devices_.open_ports_.emplace(port_name, std::move(entry));

    if (attach_to_injector) {
      ISerialLink* link = nullptr;
      ASSERT_EQ(devices_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
      ASSERT_NE(link, nullptr);
      link->Attach(raw_handle);
    }
  }

  void SeedOpenTempPort(const std::string& port_name,
                        bool attach_to_injector = false,
                        const std::string& device_name = "STM32WB55 Board") {
    void* handle = OpenTempFile();
    ASSERT_NE(handle, nullptr);
    SeedReadyPort(port_name, handle, attach_to_injector, device_name, true);
  }

  // Mirrors MainController::RefreshPorts() conversion from DeviceManager to UI
  // without overwriting seeded test devices via an OS hardware scan.
  void PushConnectedDevicesToWindow(dev::DevicesWindow& window) {
    QList<dev::PortInfo> ports;
    for (const DeviceState& device : devices_.ShowDevices()) {
      if (device.connection_state != ConnectionState::kConnected) {
        continue;
      }
      dev::PortInfo port;
      port.name = QString::fromStdString(device.port_name);
      port.description = QString::fromStdString(device.device_name);
      port.supported = device.supported;
      ports.append(port);
    }
    window.SetPorts(ports);
  }

  bool WaitForCampaignState(cmp::CampaignState expected) {
    for (int i = 0; i < 200; ++i) {
      if (campaign_->State() == expected) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return campaign_->State() == expected;
  }

  void WaitForFirstPacketSent() {
    for (int i = 0; i < 200 && campaign_->Stats().sent == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }

  void StopWithPipeDrain(const std::function<void()>& stop_action) {
    std::atomic<bool> done{false};
    std::thread drainer([this, &done] {
      while (!done.load()) {
        if (HasPipeData(read_pipe_)) {
          static_cast<void>(ReadSome(read_pipe_, 4096));
        } else {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }
    });
    stop_action();
    done.store(true);
    drainer.join();
  }

  QApplication* app_;
  InjectorConfig config_;
  DeviceManager devices_;
  std::unique_ptr<InjectorController> adaptor_;
  std::unique_ptr<cmp::CampaignManager> campaign_;
  std::unique_ptr<gui::main_window::MainWindow> main_window_;
  std::unique_ptr<gui::window_controller::WindowController> window_controller_;
  std::unique_ptr<MainController> controller_;
  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
};

/*happy paths*/

TEST_F(MainControllerIntTest, ConstructorLoadsVendorIdAndInitializesRoles) {
  EXPECT_EQ(controller_->vendor_id_, "0x0483");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            dev::LinkState::kNotUsed);
}

TEST_F(MainControllerIntTest,
       UnsupportedDevicesAreGrayedOutWhileSupportedDevicesConnectThroughUi) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);
  EXPECT_EQ(controller_->window_, &devices_window);

  // Mix of supported ST boards, unsupported devices, and a disconnected device.
  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM11", false, "STM32WB55 DUT");
  SeedDeviceOnly("COM12", "Generic USB-UART", /*supported=*/false);
  SeedDeviceOnly("COM13", "Bluetooth Serial", /*supported=*/false);
  SeedDeviceOnly("COM14", "Unplugged STM32", /*supported=*/true,
                 ConnectionState::kDisconnected);
  PushConnectedDevicesToWindow(devices_window);

  // Disconnected port must not appear in the combo at all.
  EXPECT_EQ(devices_window.port_combo_->findData("COM14"), -1);

  // Supported ST boards are selectable; unsupported boards are grayed out.
  EXPECT_TRUE(IsPortEnabledInCombo(devices_window, "COM10"));
  EXPECT_TRUE(IsPortEnabledInCombo(devices_window, "COM11"));
  EXPECT_FALSE(IsPortEnabledInCombo(devices_window, "COM12"));
  EXPECT_FALSE(IsPortEnabledInCombo(devices_window, "COM13"));
  EXPECT_TRUE(PortLabelInCombo(devices_window, "COM12")
                  .contains(QStringLiteral("(not supported)")));
  EXPECT_TRUE(PortLabelInCombo(devices_window, "COM13")
                  .contains(QStringLiteral("(not supported)")));

  // Connect button stays disabled until both Type and Port are selected.
  EXPECT_FALSE(devices_window.connect_button_->isEnabled());
  devices_window.type_combo_->setCurrentText(QStringLiteral("BLE"));
  EXPECT_FALSE(devices_window.connect_button_->isEnabled());

  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM10"));
  devices_window.baud_combo_->setCurrentText(QStringLiteral("460800"));
  ASSERT_TRUE(devices_window.connect_button_->isEnabled());

  // Drive the real UI click -> MainController::Connect -> DeviceManager -> UI.
  devices_window.connect_button_->click();

  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kConnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].port, "COM10");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].baud_rate, 460800);
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].device_type, "BLE");

  DeviceState dm_state;
  ASSERT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kOk);
  EXPECT_EQ(dm_state.port_name, "COM10");
  EXPECT_EQ(dm_state.baud_rate, 460800U);

  EXPECT_EQ(TableText(devices_window, 0, kTypeColumn), "BLE");
  EXPECT_EQ(TableText(devices_window, 0, kPortColumn), "COM10");
  EXPECT_EQ(TableText(devices_window, 0, kBaudColumn), "460800");
  EXPECT_EQ(TableText(devices_window, 0, kLinkColumn), "Connected");
  EXPECT_TRUE(devices_window.connection_log_->toPlainText().contains(
      QStringLiteral("Connected on COM10")));
  EXPECT_FALSE(devices_window.connect_button_->isEnabled());
  EXPECT_TRUE(devices_window.remove_button_->isEnabled());
  EXPECT_TRUE(devices_window.check_health_button_->isEnabled());
}

TEST_F(MainControllerIntTest,
       PortInUseByOneRoleIsGrayedOutForOtherRolesUntilRemoved) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);

  SeedOpenTempPort("COM10", true, "STM32WB55 Board A");
  SeedOpenTempPort("COM11", false, "STM32WB55 Board B");
  PushConnectedDevicesToWindow(devices_window);

  // Connect Injector to COM10 through the UI.
  devices_window.role_combo_->setCurrentIndex(0);
  devices_window.type_combo_->setCurrentText(QStringLiteral("BLE"));
  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM10"));
  devices_window.connect_button_->click();
  ASSERT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kConnected);

  // Switch to DUT: COM10 must be grayed out as "(in use by the Injector)".
  devices_window.role_combo_->setCurrentIndex(1);
  EXPECT_FALSE(IsPortEnabledInCombo(devices_window, "COM10"));
  EXPECT_TRUE(PortLabelInCombo(devices_window, "COM10")
                  .contains(QStringLiteral("(in use by the Injector)")));
  EXPECT_TRUE(IsPortEnabledInCombo(devices_window, "COM11"));

  // Switch back to Injector and remove it via the UI button.
  devices_window.role_combo_->setCurrentIndex(0);
  ASSERT_TRUE(devices_window.remove_button_->isEnabled());
  devices_window.remove_button_->click();
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);

  // Switch to DUT again: COM10 must now be re-enabled and assignable to DUT.
  devices_window.role_combo_->setCurrentIndex(1);
  EXPECT_TRUE(IsPortEnabledInCombo(devices_window, "COM10"));
  EXPECT_FALSE(PortLabelInCombo(devices_window, "COM10")
                   .contains(QStringLiteral("(in use by")));

  AttachFreshTempHandle("COM10");
  devices_window.type_combo_->setCurrentText(QStringLiteral("ZigBee"));
  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM10"));
  devices_window.connect_button_->click();

  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            dev::LinkState::kConnected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].port, "COM10");
  EXPECT_EQ(TableText(devices_window, 1, kTypeColumn), "ZigBee");
  EXPECT_EQ(TableText(devices_window, 1, kPortColumn), "COM10");
  EXPECT_EQ(TableText(devices_window, 1, kLinkColumn), "Connected");
}

TEST_F(MainControllerIntTest,
       MultiDeviceFullSetupBringsSystemOnlineAndEnablesContinue) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);

  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM11", false, "STM32WB55 DUT");
  SeedOpenTempPort("COM12", false, "STM32WB55 Sniffer");
  PushConnectedDevicesToWindow(devices_window);

  // Initial state: Offline, 0/2 required, Continue disabled.
  EXPECT_EQ(devices_window.status_label_->text(), "System status: Offline");
  EXPECT_EQ(devices_window.required_label_->text(),
            "Required devices connected: 0 / 2");
  EXPECT_EQ(devices_window.hint_label_->text(),
            "Connect the Injector and DUT to continue.");
  EXPECT_FALSE(devices_window.continue_button_->isEnabled());

  // 1) Connect optional Sniffer first: type field is hidden, system stays
  // Offline.
  devices_window.role_combo_->setCurrentIndex(2);
  EXPECT_TRUE(devices_window.type_combo_->isHidden());
  EXPECT_TRUE(devices_window.type_label_->isHidden());
  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM12"));
  ASSERT_TRUE(devices_window.connect_button_->isEnabled());
  devices_window.connect_button_->click();

  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            dev::LinkState::kConnected);
  EXPECT_EQ(TableText(devices_window, 2, kPortColumn), "COM12");
  EXPECT_EQ(TableText(devices_window, 2, kLinkColumn), "Connected");
  EXPECT_EQ(devices_window.status_label_->text(), "System status: Offline");
  EXPECT_EQ(devices_window.required_label_->text(),
            "Required devices connected: 0 / 2");
  EXPECT_FALSE(devices_window.continue_button_->isEnabled());

  // 2) Connect Injector: 1/2 required, hint asks for DUT, Continue still
  // disabled.
  devices_window.role_combo_->setCurrentIndex(0);
  EXPECT_FALSE(devices_window.type_combo_->isHidden());
  devices_window.type_combo_->setCurrentText(QStringLiteral("BLE"));
  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM10"));
  devices_window.connect_button_->click();

  EXPECT_EQ(devices_window.status_label_->text(), "System status: Offline");
  EXPECT_EQ(devices_window.required_label_->text(),
            "Required devices connected: 1 / 2");
  EXPECT_EQ(devices_window.hint_label_->text(), "Connect the DUT to continue.");
  EXPECT_FALSE(devices_window.continue_button_->isEnabled());

  // 3) Connect DUT: 2/2 required -> Online, hint cleared, Continue enabled!
  devices_window.role_combo_->setCurrentIndex(1);
  devices_window.type_combo_->setCurrentText(QStringLiteral("BLE"));
  devices_window.port_combo_->setCurrentIndex(
      devices_window.port_combo_->findData("COM11"));
  devices_window.connect_button_->click();

  EXPECT_EQ(devices_window.status_label_->text(), "System status: Online");
  EXPECT_EQ(devices_window.required_label_->text(),
            "Required devices connected: 2 / 2");
  EXPECT_TRUE(devices_window.hint_label_->text().isEmpty());
  EXPECT_TRUE(devices_window.continue_button_->isEnabled());

  // 4) Removing Sniffer resets it to "Not used" while system stays Online.
  devices_window.role_combo_->setCurrentIndex(2);
  devices_window.remove_button_->click();
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            dev::LinkState::kNotUsed);
  EXPECT_EQ(TableText(devices_window, 2, kLinkColumn), "Not used");
  EXPECT_EQ(devices_window.status_label_->text(), "System status: Online");
  EXPECT_TRUE(devices_window.continue_button_->isEnabled());

  // 5) Removing DUT drops system back to Offline and disables Continue.
  devices_window.role_combo_->setCurrentIndex(1);
  devices_window.remove_button_->click();
  EXPECT_EQ(devices_window.status_label_->text(), "System status: Offline");
  EXPECT_EQ(devices_window.required_label_->text(),
            "Required devices connected: 1 / 2");
  EXPECT_FALSE(devices_window.continue_button_->isEnabled());
}

TEST_F(MainControllerIntTest,
       ReopeningDevicesWindowPreservesConnectedDevicesInTable) {
  SeedOpenTempPort("COM10", true, "STM32WB55 Injector");
  SeedOpenTempPort("COM11", false, "STM32WB55 DUT");
  controller_->Connect(DeviceRole::kInjector, "COM10", 115200, "BLE");
  controller_->Connect(DeviceRole::kDut, "COM11", 230400, "ZigBee");

  dev::DevicesWindow reopened_window;
  emit window_controller_->DevicesWindowOpened(&reopened_window);

  EXPECT_EQ(controller_->window_, &reopened_window);
  EXPECT_EQ(TableText(reopened_window, 0, kPortColumn), "COM10");
  EXPECT_EQ(TableText(reopened_window, 0, kLinkColumn), "Connected");
  EXPECT_EQ(TableText(reopened_window, 1, kPortColumn), "COM11");
  EXPECT_EQ(TableText(reopened_window, 1, kLinkColumn), "Connected");
  EXPECT_EQ(TableText(reopened_window, 2, kLinkColumn), "Not used");
  EXPECT_EQ(reopened_window.status_label_->text(), "System status: Online");
  EXPECT_TRUE(reopened_window.continue_button_->isEnabled());
}

/* ==================== 2. Campaign & MainWindow Lifecycle ====================
 */

TEST_F(MainControllerIntTest, SendFramesEndToEndThroughInjectorToTempFile) {
  void* temp_file = OpenTempFile();
  ASSERT_NE(temp_file, nullptr);
  void* file_view = temp_file;
  SeedReadyPort("COM1", temp_file);

  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");

  emit window_controller_->PacketsTextChanged("  CMD_PING  \n\n  CMD_FUZZ  \n");
  emit main_window_->StartRequested();

  ASSERT_TRUE(WaitForCampaignState(cmp::CampaignState::kFinished));
  EXPECT_EQ(campaign_->Stats().total, 2U);
  EXPECT_EQ(campaign_->Stats().sent, 2U);
  EXPECT_EQ(campaign_->Stats().failed, 0U);

  controller_->Poll();
  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Finished")));
  EXPECT_TRUE(WidgetTreeContainsText(main_window_.get(),
                                     QStringLiteral("Sent 2 / 2, failed 0")));
  if (QAbstractButton* start_btn =
          FindButtonByText(main_window_.get(), QStringLiteral("Start"))) {
    EXPECT_TRUE(start_btn->isEnabled());
  }
  if (QAbstractButton* stop_btn =
          FindButtonByText(main_window_.get(), QStringLiteral("Stop"))) {
    EXPECT_FALSE(stop_btn->isEnabled());
  }

  ASSERT_TRUE(Rewind(file_view));
  EXPECT_EQ(ReadSome(file_view, 256), "CMD_PINGCMD_FUZZ");
}

TEST_F(MainControllerIntTest, FullCampaignLifecycleStartPauseResumeStop) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());

  emit main_window_->StartRequested();
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kRunning);
  EXPECT_TRUE(controller_->Active());
  EXPECT_TRUE(controller_->timer_.isActive());
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Running")));

  WaitForFirstPacketSent();

  emit main_window_->PauseRequested();
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kPaused);
  EXPECT_TRUE(controller_->Active());
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Paused")));
  if (QAbstractButton* resume_btn =
          FindButtonByText(main_window_.get(), QStringLiteral("Resume"))) {
    EXPECT_TRUE(resume_btn->isEnabled());
  }
  if (QAbstractButton* pause_btn =
          FindButtonByText(main_window_.get(), QStringLiteral("Pause"))) {
    EXPECT_FALSE(pause_btn->isEnabled());
  }

  EXPECT_FALSE(ReadSome(read_pipe_, 4096).empty());
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kPaused);

  emit main_window_->ResumeRequested();
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kRunning);
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Running")));

  StopWithPipeDrain([this] { emit main_window_->StopRequested(); });
  EXPECT_EQ(campaign_->State(), cmp::CampaignState::kStopped);
  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Stopped")));

  controller_->Remove(DeviceRole::kInjector);
}

TEST_F(MainControllerIntTest, RemoveStopsActiveCampaignAndResetsDevice) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);
  SeedReadyPort("COM1", write_pipe_);
  PushConnectedDevicesToWindow(devices_window);

  emit devices_window.ConnectRequested(dev::DeviceRole::kInjector, "COM1",
                                       115200, "BLE");
  emit window_controller_->PacketsTextChanged(MakeLargePacketBatch());
  emit main_window_->StartRequested();
  ASSERT_TRUE(controller_->Active());

  StopWithPipeDrain([&devices_window] {
    devices_window.role_combo_->setCurrentIndex(0);
    devices_window.remove_button_->click();
  });

  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.isEmpty());
  EXPECT_EQ(TableText(devices_window, 0, kLinkColumn), "Not selected");

  DeviceState dm_state;
  EXPECT_EQ(devices_.GetDevice(DeviceRole::kInjector, &dm_state),
            ErrorCode::kRoleNotAssigned);
}

/* Error Paths */

TEST_F(MainControllerIntTest,
       ConnectFailureLogsErrorAndKeepsDeviceDisconnected) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);

  // Case 1: Port does not exist in DeviceManager -> SetRole fails.
  emit devices_window.ConnectRequested(dev::DeviceRole::kInjector, "COM404",
                                       115200, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.isEmpty());
  EXPECT_TRUE(devices_window.connection_log_->toPlainText().contains(
      QStringLiteral("Connect failed")));

  // Case 2: Port exists in DeviceManager, but OS OpenPort fails.
  devices_window.connection_log_->clear();
  SeedDeviceOnly("COM999", "Broken Board", /*supported=*/true);
  emit devices_window.ConnectRequested(dev::DeviceRole::kInjector, "COM999",
                                       115200, "BLE");
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_TRUE(controller_->infos_[DeviceRole::kInjector].port.isEmpty());
  EXPECT_TRUE(devices_window.connection_log_->toPlainText().contains(
      QStringLiteral("Connect failed")));
}

TEST_F(MainControllerIntTest,
       StartCampaignRejectsMissingInjectorOrEmptyFrames) {
  controller_->SetPacketsText("FRAME_1\nFRAME_2");
  controller_->StartCampaign();
  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_TRUE(WidgetTreeContainsText(main_window_.get(),
                                     QStringLiteral("Not started")));
  EXPECT_TRUE(WidgetTreeContainsText(
      main_window_.get(),
      QStringLiteral("Connect the Injector and configure the packets.")));

  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
  controller_->SetPacketsText("   \n  \n ");
  controller_->StartCampaign();
  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
}

TEST_F(MainControllerIntTest,
       WriteFailureTransitionsCampaignToFailedAndStopsTimer) {
  void* bad = BadHandle();
  SeedReadyPort("COM1", bad);
  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
  controller_->SetPacketsText("FRAME_1\nFRAME_2");

  controller_->StartCampaign();
  ASSERT_TRUE(WaitForCampaignState(cmp::CampaignState::kFailed));
  EXPECT_EQ(campaign_->Stats().failed, 1U);

  controller_->Poll();
  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_TRUE(
      WidgetTreeContainsText(main_window_.get(), QStringLiteral("Failed")));
  EXPECT_TRUE(WidgetTreeContainsText(main_window_.get(),
                                     QStringLiteral("Sent 0 / 2, failed 1")));
}

TEST_F(MainControllerIntTest, RefreshPortsHandlesInvalidVendorIdGracefully) {
  controller_->vendor_id_ = "INVALID_HEX";
  dev::DevicesWindow devices_window;
  controller_->window_ = &devices_window;

  EXPECT_NO_FATAL_FAILURE(controller_->RefreshPorts());
}

/* Edge Cases */

TEST_F(MainControllerIntTest, OperationsBeforeBindingDevicesWindowDoNotCrash) {
  ASSERT_EQ(controller_->window_, nullptr);
  SeedReadyPort("COM1", write_pipe_);

  EXPECT_NO_FATAL_FAILURE({
    controller_->RefreshPorts();
    controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
    controller_->Poll();
    controller_->Remove(DeviceRole::kInjector);
  });
}

TEST_F(MainControllerIntTest, StartCampaignWhileAlreadyActiveIsIgnored) {
  SeedReadyPort("COM1", write_pipe_);
  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());
  controller_->StartCampaign();
  ASSERT_TRUE(controller_->Active());

  controller_->SetPacketsText("SINGLE_FRAME");
  controller_->StartCampaign();
  EXPECT_EQ(campaign_->Stats().total, 5000U);

  StopWithPipeDrain([this] { controller_->Remove(DeviceRole::kInjector); });
}

TEST_F(MainControllerIntTest, ExitRunCleansUpAllDevicesAndClearsPackets) {
  dev::DevicesWindow devices_window;
  emit window_controller_->DevicesWindowOpened(&devices_window);
  SeedReadyPort("COM1", write_pipe_);
  SeedOpenTempPort("COM2", false, "STM32WB55 DUT");

  controller_->Connect(DeviceRole::kInjector, "COM1", 115200, "BLE");
  controller_->Connect(DeviceRole::kDut, "COM2", 115200, "BLE");
  controller_->SetPacketsText(MakeLargePacketBatch());
  controller_->StartCampaign();
  ASSERT_TRUE(controller_->Active());

  StopWithPipeDrain([this] { emit main_window_->ExitRunRequested(); });

  EXPECT_FALSE(controller_->Active());
  EXPECT_FALSE(controller_->timer_.isActive());
  EXPECT_TRUE(controller_->packets_text_.isEmpty());
  EXPECT_EQ(controller_->infos_[DeviceRole::kInjector].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kDut].link,
            dev::LinkState::kNotSelected);
  EXPECT_EQ(controller_->infos_[DeviceRole::kSniffer].link,
            dev::LinkState::kNotUsed);
  EXPECT_EQ(devices_window.status_label_->text(), "System status: Offline");
  EXPECT_FALSE(devices_window.continue_button_->isEnabled());
  if (QAbstractButton* start_btn =
          FindButtonByText(main_window_.get(), QStringLiteral("Start"))) {
    EXPECT_FALSE(start_btn->isEnabled());
  }
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
