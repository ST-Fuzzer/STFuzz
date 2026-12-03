#include "core/device_manager/DeviceManager.hpp"

// clang-format off
#include <windows.h>
// clang-format on

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {
namespace {
using ::stfuzz::utils::ErrorCode;

struct RecordedEvent {
  DeviceEvent event;
  DeviceState device;
};

// Subscriber that records received events for testing purposes
class FakeDeviceSubscriber : public IDeviceSubscriber {
 public:
  void Update(DeviceEvent event, const DeviceState& device) override {
    events.push_back({event, device});
  }

  std::vector<RecordedEvent> events;
};

class SelfUnsubscribingDeviceSubscriber : public IDeviceSubscriber {
 public:
  explicit SelfUnsubscribingDeviceSubscriber(DeviceManager* manager)
      : manager_(manager) {}

  void Update(DeviceEvent /*event*/, const DeviceState& /*device*/) override {
    ++call_count;
    manager_->Unsubscribe(this);
  }

  int call_count = 0;

 private:
  DeviceManager* manager_;
};

HANDLE CreateTempFileHandle() {
  std::array<char, MAX_PATH> temp_dir{};
  std::array<char, MAX_PATH> temp_file{};
  if (GetTempPathA(MAX_PATH, temp_dir.data()) == 0 ||
      GetTempFileNameA(temp_dir.data(), "dev", 0, temp_file.data()) == 0) {
    return INVALID_HANDLE_VALUE;
  }
  return CreateFileA(temp_file.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                     CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

}  // namespace

class DeviceManagerTest : public ::testing::Test {
 protected:
  void SeedDevice(const std::string& port_name,
                  const std::string& device_name = "STM32 Virtual COM",
                  bool supported = true,
                  ConnectionState conn_state = ConnectionState::kConnected,
                  DeviceRole role = DeviceRole::kNone,
                  DeviceHealth health = DeviceHealth::kUnknown,
                  std::uint32_t baud_rate = 115200) {
    DeviceState state;
    state.port_name = port_name;
    state.device_name = device_name;
    state.supported = supported;
    state.connection_state = conn_state;
    state.role = role;
    state.health = health;
    state.baud_rate = baud_rate;
    manager_.devices_[port_name] = std::move(state);
  }

  static void SeedOpenPortWithTempHandle(DeviceManager& target,
                                         const std::string& port_name,
                                         std::uint32_t applied_baud = 0) {
    HANDLE handle = CreateTempFileHandle();
    ASSERT_NE(handle, INVALID_HANDLE_VALUE);
    DeviceManager::PortEntry entry;
    entry.handle = handle;
    entry.link = std::make_unique<InjectorStm32WbSerialLink>(handle);
    entry.applied_baud = applied_baud;
    target.open_ports_.emplace(port_name, std::move(entry));
  }

  [[nodiscard]] bool IsPortOpen(const std::string& port_name) const {
    return manager_.open_ports_.find(port_name) != manager_.open_ports_.end();
  }

  ErrorCode CallAcquireLink(DeviceRole role, ISerialLink** link) {
    return manager_.AcquireLink(role, link);
  }

  void CallUpdateDevice(const DeviceState& found) {
    manager_.UpdateDevice(found);
  }

  static HANDLE GetPortHandle(const DeviceManager& target,
                              const std::string& port_name) {
    return target.open_ports_.at(port_name).handle;
  }

  DeviceManager manager_;
};

/*Happy path tests*/

TEST_F(DeviceManagerTest, InitialStateIsEmptyAndDisconnected) {
  EXPECT_TRUE(manager_.ShowDevices().empty());
  EXPECT_EQ(manager_.GetConnectionState(), ConnectionState::kDisconnected);
}

TEST_F(DeviceManagerTest, ShowDevicesAndGetDeviceReturnSeededDevices) {
  SeedDevice("COM1", "Board A", true, ConnectionState::kConnected,
             DeviceRole::kDut);
  SeedDevice("COM2", "Board B", true, ConnectionState::kDisconnected,
             DeviceRole::kSniffer);

  const std::vector<DeviceState> devices = manager_.ShowDevices();
  ASSERT_EQ(devices.size(), 2U);
  EXPECT_EQ(manager_.GetConnectionState(), ConnectionState::kConnected);

  DeviceState fetched;
  ASSERT_EQ(manager_.GetDevice(DeviceRole::kDut, &fetched), ErrorCode::kOk);
  EXPECT_EQ(fetched.port_name, "COM1");
  EXPECT_EQ(fetched.device_name, "Board A");
}

TEST_F(DeviceManagerTest, SetRoleAssignsRoleAndReassignsFromPreviousDevice) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1", "Board 1", true);
  SeedDevice("COM2", "Board 2", true);

  // Assign role to COM1
  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut), ErrorCode::kOk);
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.port_name, "COM1");
  EXPECT_EQ(sub.events[0].device.role, DeviceRole::kDut);

  // Reassign role to COM2, should clear role from COM1
  EXPECT_EQ(manager_.SetRole("COM2", DeviceRole::kDut), ErrorCode::kOk);
  ASSERT_EQ(sub.events.size(), 3U);
  EXPECT_EQ(sub.events[1].device.port_name, "COM1");
  EXPECT_EQ(sub.events[1].device.role, DeviceRole::kNone);
  EXPECT_EQ(sub.events[2].device.port_name, "COM2");
  EXPECT_EQ(sub.events[2].device.role, DeviceRole::kDut);
}

TEST_F(DeviceManagerTest, SetBaudRateUpdatesRateAndNotifiesSubscribers) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1");

  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "921600"}}),
            ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.baud_rate, 921600U);
}

TEST_F(DeviceManagerTest, SetHealthUpdatesHealthAndNotifiesSubscribers) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1");

  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.health, DeviceHealth::kCrashed);
}

TEST_F(DeviceManagerTest,
       OpenPortWhenAlreadyOpenReturnsOkAndClosePortReleases) {
  SeedDevice("COM1");
  SeedOpenPortWithTempHandle(manager_, "COM1");
  ASSERT_TRUE(IsPortOpen("COM1"));

  EXPECT_EQ(manager_.OpenPort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_FALSE(IsPortOpen("COM1"));
}

TEST_F(DeviceManagerTest, AcquireLinkOutputsSerialLinkWhenReady) {
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);

  ISerialLink* link = nullptr;
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, &link), ErrorCode::kOk);
  EXPECT_NE(link, nullptr);
}

TEST_F(DeviceManagerTest, UpdateDeviceAddsNewAndUpdatesChangedDevice) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  DeviceState board;
  board.port_name = "COM1";
  board.device_name = "STM32 Nucleo";
  board.supported = true;
  board.connection_state = ConnectionState::kConnected;

  CallUpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kAdded);

  board.device_name = "STM32 STLink";
  CallUpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 2U);
  EXPECT_EQ(sub.events[1].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[1].device.device_name, "STM32 STLink");
}

TEST_F(DeviceManagerTest,
       ScanPortsAcceptsValidHexFormatsAndDisconnectsMissing) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM999", "Ghost Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kHealthy);
  SeedOpenPortWithTempHandle(manager_, "COM999");

  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x0483"}}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0X0483"}}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0483"}}), ErrorCode::kOk);

  const auto it = std::find_if(sub.events.begin(), sub.events.end(),
                               [](const RecordedEvent& e) {
                                 return e.device.port_name == "COM999" &&
                                        e.event == DeviceEvent::kDisconnected;
                               });
  ASSERT_NE(it, sub.events.end());
  EXPECT_EQ(it->device.connection_state, ConnectionState::kDisconnected);
  EXPECT_EQ(it->device.health, DeviceHealth::kUnknown);
  EXPECT_FALSE(IsPortOpen("COM999"));
}

/*Error paths tests*/

// if (target == devices_.end())
TEST_F(DeviceManagerTest, OperationsOnUnknownPortReturnPortNotFound) {
  EXPECT_EQ(manager_.SetRole("COM404", DeviceRole::kDut),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetBaudRate("COM404", {{"baud_rate", "115200"}}),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetHealth("COM404", DeviceHealth::kHealthy),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.OpenPort("COM404"), ErrorCode::kPortNotFound);
}

// if (role != DeviceRole::kNone && !target->second.supported)
TEST_F(DeviceManagerTest, SetRoleRejectsUnsupportedDevice) {
  SeedDevice("COM1", "Unsupported USB", false);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut),
            ErrorCode::kDeviceNotSupported);
}

// if (device == nullptr) -> if (match == devices_.end())
TEST_F(DeviceManagerTest, GetDeviceReturnsErrorsForNullOrUnassignedRole) {
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);

  DeviceState device;
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, &device),
            ErrorCode::kRoleNotAssigned);
}

// if (!utils::IsOk(status)) -> if (view.empty() || raw_value == 0 || raw_value
// > 0xFFFFU)
TEST_F(DeviceManagerTest, ScanPortsRejectsMissingOrInvalidVendorId) {
  EXPECT_NE(manager_.ScanPorts({}), ErrorCode::kOk);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", ""}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x10000"}}),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "ZZZZ"}}),
            ErrorCode::kInvalidArgument);
}

// if (!utils::IsOk(status)) -> if (res.ec != std::errc() || res.ptr != last ||
// parsed == 0)
TEST_F(DeviceManagerTest, SetBaudRateRejectsMissingOrInvalidRates) {
  SeedDevice("COM1");

  EXPECT_NE(manager_.SetBaudRate("COM1", {}), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "0"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "-9600"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "abc"}}),
            ErrorCode::kInvalidBaudRate);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "115200abc"}}),
            ErrorCode::kInvalidBaudRate);
}

// if (handle == INVALID_HANDLE_VALUE) -> if (port == open_ports_.end())
TEST_F(DeviceManagerTest, OpenAndClosePortErrorPaths) {
  SeedDevice("COM999");
  EXPECT_EQ(manager_.OpenPort("COM999"), ErrorCode::kPortOpenFailed);
  EXPECT_EQ(manager_.ClosePort("COM999"), ErrorCode::kPortNotOpen);
}

// if (role == kNone || link == nullptr) -> kRoleNotAssigned -> kPortNotOpen ->
// kPortConfigFailed -> kInvalidBaudRate
TEST_F(DeviceManagerTest, AcquireLinkValidationAndConfigErrors) {
  ISerialLink* link = nullptr;
  EXPECT_EQ(CallAcquireLink(DeviceRole::kNone, &link),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, &link),
            ErrorCode::kRoleNotAssigned);

  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kUnknown, 115200);
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, &link), ErrorCode::kPortNotOpen);

  SeedOpenPortWithTempHandle(manager_, "COM1", 0);
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, &link),
            ErrorCode::kPortConfigFailed);

  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kUnknown, 0);
  EXPECT_EQ(CallAcquireLink(DeviceRole::kDut, &link),
            ErrorCode::kInvalidBaudRate);
}

/*Subscription tests*/

// if (subscriber == nullptr) -> if (std::find(...) == subscribers_.end())
TEST_F(DeviceManagerTest, SubscribeRejectsNullptrAndIgnoresDuplicates) {
  EXPECT_EQ(manager_.Subscribe(nullptr), ErrorCode::kInvalidArgument);

  FakeDeviceSubscriber sub;
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(sub.events.size(), 1U);
}

TEST_F(DeviceManagerTest, UnsubscribeStopsNotificationsAndIgnoresNullptr) {
  FakeDeviceSubscriber sub1;
  FakeDeviceSubscriber sub2;
  ASSERT_EQ(manager_.Subscribe(&sub1), ErrorCode::kOk);
  ASSERT_EQ(manager_.Subscribe(&sub2), ErrorCode::kOk);

  manager_.Unsubscribe(&sub1);
  manager_.Unsubscribe(nullptr);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);

  EXPECT_TRUE(sub1.events.empty());
  EXPECT_EQ(sub2.events.size(), 1U);
}

// if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
// subscribers_.end())
TEST_F(DeviceManagerTest, SubscriberCanSafelyUnsubscribeDuringUpdate) {
  SelfUnsubscribingDeviceSubscriber sub(&manager_);
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);
  EXPECT_EQ(sub.call_count, 1);
}

/*Edge paths tests*/

// if (target->second.role == role) / if (baud_rate != rate) / if (health !=
// health)
TEST_F(DeviceManagerTest, SettingSameStateDoesNotEmitDuplicateNotifications) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kDut, DeviceHealth::kHealthy, 115200);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetBaudRate("COM1", {{"baud_rate", "115200"}}),
            ErrorCode::kOk);
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);

  EXPECT_TRUE(sub.events.empty());
}

// if (role != DeviceRole::kNone && !target->second.supported)
TEST_F(DeviceManagerTest, SettingNoneRoleOnUnsupportedDeviceSucceeds) {
  SeedDevice("COM1", "Unsupported USB", false, ConnectionState::kConnected,
             DeviceRole::kDut);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kNone), ErrorCode::kOk);
}

// if (device_name == found.device_name && supported == found.supported &&
// connection_state == kConnected)
TEST_F(DeviceManagerTest, UnchangedConnectedDeviceDoesNotEmitUpdate) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1", "STM32 Nucleo", true, ConnectionState::kConnected);

  DeviceState unchanged;
  unchanged.port_name = "COM1";
  unchanged.device_name = "STM32 Nucleo";
  unchanged.supported = true;
  unchanged.connection_state = ConnectionState::kConnected;

  CallUpdateDevice(unchanged);
  EXPECT_TRUE(sub.events.empty());
}

// if (!present && device.connection_state == ConnectionState::kConnected)
TEST_F(DeviceManagerTest,
       AlreadyDisconnectedDeviceDoesNotEmitSecondDisconnect) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM998", "Already Gone", true, ConnectionState::kDisconnected);

  EXPECT_EQ(manager_.ScanPorts({{"vendor_id", "0x0483"}}), ErrorCode::kOk);

  const auto it = std::find_if(sub.events.begin(), sub.events.end(),
                               [](const RecordedEvent& e) {
                                 return e.device.port_name == "COM998" &&
                                        e.event == DeviceEvent::kDisconnected;
                               });
  EXPECT_EQ(it, sub.events.end());
}

TEST_F(DeviceManagerTest, DestructorReleasesRemainingOpenPorts) {
  HANDLE raw_handle = INVALID_HANDLE_VALUE;
  {
    DeviceManager temp_manager;
    SeedOpenPortWithTempHandle(temp_manager, "COM1");
    raw_handle = GetPortHandle(temp_manager, "COM1");
  }  // ~DeviceManager() runs here and calls CloseHandle(raw_handle)

  DWORD flags = 0;
  EXPECT_EQ(GetHandleInformation(raw_handle, &flags), 0);
}

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
