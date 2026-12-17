/**
 * File: DeviceManagerUnit.cpp
 * Test Suite: `DeviceManagerTest`
 * Target: `stfuzz::core::device_manager::DeviceManager`
 * Description: Unit tests verifying `DeviceManager` device discovery and
 *   port scanning, role, baud rate, and health configuration, port lifecycle
 *   and serial link management, observer subscription, ignoring duplicate
 *   events, and closing open handles on destruction.
 */

// clang-format off
// The tests inspect private DeviceManager state. Everything DeviceManager.hpp
// depends on is included first, so only DeviceManager's own members are opened.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public  // NOLINT
#include "core/device_manager/DeviceManager.hpp"
#undef private
#ifdef __clang__
#pragma clang diagnostic pop
#endif
// clang-format on

// clang-format off
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#endif
// clang-format on

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <utility>

namespace stfuzz {
namespace core {
namespace device_manager {
namespace {
using ::stfuzz::utils::ErrorCode;

#ifdef _WIN32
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

bool IsHandleClosed(void* handle) {
  DWORD flags = 0;
  return GetHandleInformation(handle, &flags) == 0;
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

void* OpenTempFile() {
  std::string path = "/tmp/stfuzz_test_XXXXXX";
  const int fd = mkstemp(path.data());
  if (fd < 0) {
    return nullptr;
  }
  unlink(path.c_str());
  return FdToHandle(fd);
}

bool IsHandleClosed(void* handle) {
  return fcntl(HandleToFd(handle), F_GETFD) == -1 && errno == EBADF;
}
#endif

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
    void* handle = OpenTempFile();
    ASSERT_NE(handle, nullptr);
    DeviceManager::PortEntry entry;
    entry.handle = handle;
    entry.applied_baud = applied_baud;
    target.open_ports_.emplace(port_name, std::move(entry));
  }

  [[nodiscard]] bool IsPortOpen(const std::string& port_name) const {
    return manager_.open_ports_.find(port_name) != manager_.open_ports_.end();
  }

  static void* GetPortHandle(const DeviceManager& target,
                             const std::string& port_name) {
    return target.open_ports_.at(port_name).handle;
  }

  DeviceManager manager_;
};

/**
 * ID: TC-DEV-MGR-001
 * Objective: Verify a newly constructed `DeviceManager` has no tracked devices
 *   and reports a disconnected state.
 *
 * Steps:
 *   1. Query `ShowDevices()` and `GetConnectionState()` on a default
 *      `DeviceManager`.
 *
 * Expected Value:
 *   - `ShowDevices()` is empty and `GetConnectionState()` returns
 *     `ConnectionState::kDisconnected`.
 */
TEST_F(DeviceManagerTest, InitialStateIsEmptyAndDisconnected) {
  EXPECT_TRUE(manager_.ShowDevices().empty());
  EXPECT_EQ(manager_.GetConnectionState(), ConnectionState::kDisconnected);
}

/**
 * ID: TC-DEV-MGR-002
 * Objective: Verify a newly constructed `DeviceManager` initializes a detached
 *   serial link for `DeviceRole::kInjector`.
 *
 * Steps:
 *   1. Check that `links_` contains a non-null entry for
 *      `DeviceRole::kInjector`.
 *   2. Call `Send(DeviceRole::kInjector, "PING")` on the injector link.
 *
 * Expected Value:
 *   - The injector link exists and is non-null, and `Send()` returns
 *     `ErrorCode::kPortNotOpen`.
 */
TEST_F(DeviceManagerTest, InitializesDetachedInjectorLinkInConstructor) {
  ASSERT_NE(manager_.links_.count(DeviceRole::kInjector), 0U);
  ISerialLink* injector_link = manager_.links_.at(DeviceRole::kInjector).get();
  ASSERT_NE(injector_link, nullptr);
  EXPECT_EQ(injector_link->Send(DeviceRole::kInjector, "PING"),
            ErrorCode::kPortNotOpen);
}

/**
 * ID: TC-DEV-MGR-003
 * Objective: Verify `ShowDevices()` lists all seeded devices and `GetDevice()`
 *   retrieves a device matching the requested role.
 *
 * Steps:
 *   1. Seed two devices (`"COM1"` as `kDut`/`kConnected`, `"COM2"` as
 *      `kSniffer`/`kDisconnected`).
 *   2. Call `ShowDevices()`, `GetConnectionState()`, and
 *      `GetDevice(DeviceRole::kDut)`.
 *
 * Expected Value:
 *   - Returns 2 devices, overall state is `kConnected`, and `GetDevice()`
 *     returns `ErrorCode::kOk` with `"COM1"` details.
 */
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

/**
 * ID: TC-DEV-MGR-004
 * Objective: Verify `SetRole()` assigns a role to a port, clears it from any
 *   previous holder, and emits `DeviceEvent::kUpdated` notifications.
 *
 * Steps:
 *   1. Subscribe a listener, seed `"COM1"` and `"COM2"`, and assign
 *      `DeviceRole::kDut` to `"COM1"`.
 *   2. Reassign `DeviceRole::kDut` to `"COM2"`.
 *
 * Expected Value:
 *   - Both calls return `ErrorCode::kOk`; 3 `kUpdated` events are emitted
 *     (`COM1->kDut`, `COM1->kNone`, `COM2->kDut`).
 */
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

/**
 * ID: TC-DEV-MGR-005
 * Objective: Verify `SetBaudRate()` updates the device's configured baud rate
 *   and notifies subscribers.
 *
 * Steps:
 *   1. Subscribe a listener, seed `"COM1"`, and call
 *      `SetBaudRate("COM1", {{"baud_rate", "921600"}})`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kOk` and emits one `kUpdated` event with
 *     `baud_rate == 921600`.
 */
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

/**
 * ID: TC-DEV-MGR-006
 * Objective: Verify `SetHealth()` updates a device's health status and notifies
 *   subscribers.
 *
 * Steps:
 *   1. Subscribe a listener, seed `"COM1"`, and call
 *      `SetHealth("COM1", DeviceHealth::kCrashed)`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kOk` and emits one `kUpdated` event with
 *     `health == DeviceHealth::kCrashed`.
 */
TEST_F(DeviceManagerTest, SetHealthUpdatesHealthAndNotifiesSubscribers) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1");

  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[0].device.health, DeviceHealth::kCrashed);
}

/**
 * ID: TC-DEV-MGR-007
 * Objective: Verify `OpenPort()` returns `ErrorCode::kOk` when called on an
 *   already-open port and `ClosePort()` releases the open port entry.
 *
 * Steps:
 *   1. Seed `"COM1"` with an open handle, then call `OpenPort("COM1")`
 *      followed by `ClosePort("COM1")`.
 *
 * Expected Value:
 *   - Both calls return `ErrorCode::kOk` and `"COM1"` is removed from open
 *     ports.
 */
TEST_F(DeviceManagerTest,
       OpenPortWhenAlreadyOpenReturnsOkAndClosePortReleases) {
  SeedDevice("COM1");
  SeedOpenPortWithTempHandle(manager_, "COM1");
  ASSERT_TRUE(IsPortOpen("COM1"));

  EXPECT_EQ(manager_.OpenPort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_FALSE(IsPortOpen("COM1"));
}

/**
 * ID: TC-DEV-MGR-008
 * Objective: Verify `ClosePort()` detaches the closed port handle from the
 *   associated role's serial link.
 *
 * Steps:
 *   1. Seed `"COM1"` as `kInjector` with an open handle, retrieve its link
 *      via `GetLink()`, attach the handle, and confirm `Send()` succeeds.
 *   2. Call `ClosePort("COM1")` and invoke `Send()` again.
 *
 * Expected Value:
 *   - `ClosePort()` returns `ErrorCode::kOk` and subsequent `Send()` returns
 *     `ErrorCode::kPortNotOpen`.
 */
TEST_F(DeviceManagerTest, ClosePortDetachesHandleFromSerialLink) {
  SeedDevice("COM1", "Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);

  ISerialLink* link = nullptr;
  ASSERT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  ASSERT_NE(link, nullptr);
  link->Attach(GetPortHandle(manager_, "COM1"));
  ASSERT_EQ(link->Send(DeviceRole::kInjector, "PING"), ErrorCode::kOk);

  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "PING"), ErrorCode::kPortNotOpen);
}

/**
 * ID: TC-DEV-MGR-009
 * Objective: Verify `GetLink()` returns the registered `ISerialLink` instance
 *   for a valid role.
 *
 * Steps:
 *   1. Call `GetLink(DeviceRole::kInjector, link)`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kOk` and outputs the pointer stored in
 *     `links_.at(DeviceRole::kInjector)`.
 */
TEST_F(DeviceManagerTest, GetLinkReturnsRegisteredSerialLink) {
  ISerialLink* link = nullptr;
  EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  EXPECT_EQ(link, manager_.links_.at(DeviceRole::kInjector).get());
}

/**
 * ID: TC-DEV-MGR-010
 * Objective: Verify `UpdateDevice()` registers a new device with `kAdded` and
 *   updates an existing device's changed metadata with `kUpdated`.
 *
 * Steps:
 *   1. Subscribe a listener and call `UpdateDevice()` with a new `"COM1"`
 *      `DeviceState`.
 *   2. Modify `device_name` and call `UpdateDevice()` again.
 *
 * Expected Value:
 *   - Emits `DeviceEvent::kAdded` on first call and `DeviceEvent::kUpdated`
 *     with the new name on second call.
 */
TEST_F(DeviceManagerTest, UpdateDeviceAddsNewAndUpdatesChangedDevice) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  DeviceState board;
  board.port_name = "COM1";
  board.device_name = "STM32 Nucleo";
  board.supported = true;
  board.connection_state = ConnectionState::kConnected;

  manager_.UpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].event, DeviceEvent::kAdded);

  board.device_name = "STM32 STLink";
  manager_.UpdateDevice(board);
  ASSERT_EQ(sub.events.size(), 2U);
  EXPECT_EQ(sub.events[1].event, DeviceEvent::kUpdated);
  EXPECT_EQ(sub.events[1].device.device_name, "STM32 STLink");
}

/**
 * ID: TC-DEV-MGR-011
 * Objective: Verify `ScanPorts()` parses valid hex `vendor_id` formats (`"0x"`,
 *   `"0X"`, plain hex) and marks missing connected devices as disconnected.
 *
 * Steps:
 *   1. Subscribe a listener, seed a connected open device on `"COM999"`, and
 *      call `ScanPorts()` with `"0x0483"`, `"0X0483"`, and `"0483"`.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk`; `"COM999"` emits `kDisconnected`,
 *     resets health to `kUnknown`, and closes its port.
 */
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

/**
 * ID: TC-DEV-MGR-012
 * Objective: Verify port-targeted operations fail with `kPortNotFound` when
 *   given an unregistered port name.
 *
 * Steps:
 *   1. Call `SetRole()`, `SetBaudRate()`, `SetHealth()`, and `OpenPort()` for
 *      non-existent port `"COM404"`.
 *
 * Expected Value:
 *   - All four calls return `ErrorCode::kPortNotFound`.
 */
TEST_F(DeviceManagerTest, OperationsOnUnknownPortReturnPortNotFound) {
  EXPECT_EQ(manager_.SetRole("COM404", DeviceRole::kDut),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetBaudRate("COM404", {{"baud_rate", "115200"}}),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.SetHealth("COM404", DeviceHealth::kHealthy),
            ErrorCode::kPortNotFound);
  EXPECT_EQ(manager_.OpenPort("COM404"), ErrorCode::kPortNotFound);
}

/**
 * ID: TC-DEV-MGR-013
 * Objective: Verify `SetRole()` rejects assigning an active role to an
 *   unsupported device.
 *
 * Steps:
 *   1. Seed `"COM1"` with `supported = false` and call
 *      `SetRole("COM1", DeviceRole::kDut)`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kDeviceNotSupported`.
 */
TEST_F(DeviceManagerTest, SetRoleRejectsUnsupportedDevice) {
  SeedDevice("COM1", "Unsupported USB", false);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kDut),
            ErrorCode::kDeviceNotSupported);
}

/**
 * ID: TC-DEV-MGR-014
 * Objective: Verify `GetDevice()` rejects a null output pointer and returns
 *   `kRoleNotAssigned` when no device holds the requested role.
 *
 * Steps:
 *   1. Call `GetDevice(DeviceRole::kDut, nullptr)`, then call
 *      `GetDevice(DeviceRole::kDut, &device)` with no assigned devices.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kInvalidArgument` and `ErrorCode::kRoleNotAssigned`
 *     respectively.
 */
TEST_F(DeviceManagerTest, GetDeviceReturnsErrorsForNullOrUnassignedRole) {
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);

  DeviceState device;
  EXPECT_EQ(manager_.GetDevice(DeviceRole::kDut, &device),
            ErrorCode::kRoleNotAssigned);
}

/**
 * ID: TC-DEV-MGR-015
 * Objective: Verify `ScanPorts()` rejects missing, empty, non-hex, zero, or
 *   out-of-range (`> 0xFFFF`) `vendor_id` parameters.
 *
 * Steps:
 *   1. Call `ScanPorts()` with empty config and with `vendor_id` values `""`,
 *      `"0x"`, `"0"`, `"0x10000"`, and `"ZZZZ"`.
 *
 * Expected Value:
 *   - Empty config fails (`!kOk`); all invalid `vendor_id` calls return
 *     `ErrorCode::kInvalidArgument`.
 */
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

/**
 * ID: TC-DEV-MGR-016
 * Objective: Verify `SetBaudRate()` rejects missing, zero, negative,
 *   non-numeric, or partially numeric `baud_rate` strings.
 *
 * Steps:
 *   1. Seed `"COM1"` and call `SetBaudRate()` with empty config and `baud_rate`
 *      values `"0"`, `"-9600"`, `"abc"`, and `"115200abc"`.
 *
 * Expected Value:
 *   - Empty config fails (`!kOk`); all invalid `baud_rate` values return
 *     `ErrorCode::kInvalidBaudRate`.
 */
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

/**
 * ID: TC-DEV-MGR-017
 * Objective: Verify `OpenPort()` reports OS open failure on an invalid port and
 *   `ClosePort()` rejects a port that is not open.
 *
 * Steps:
 *   1. Seed `"COM999"` (unopened) and call `OpenPort("COM999")` followed by
 *      `ClosePort("COM999")`.
 *
 * Expected Value:
 *   - `OpenPort()` returns `ErrorCode::kPortOpenFailed` and `ClosePort()`
 *     returns `ErrorCode::kPortNotOpen`.
 */
TEST_F(DeviceManagerTest, OpenAndClosePortErrorPaths) {
  SeedDevice("COM999");
  EXPECT_EQ(manager_.OpenPort("COM999"), ErrorCode::kPortOpenFailed);
  EXPECT_EQ(manager_.ClosePort("COM999"), ErrorCode::kPortNotOpen);
}

/**
 * ID: TC-DEV-MGR-018
 * Objective: Verify `GetLink()` rejects `DeviceRole::kNone` without modifying
 *   the output pointer.
 *
 * Steps:
 *   1. Initialize `ISerialLink* link = nullptr` and call
 *      `GetLink(DeviceRole::kNone, link)`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kInvalidArgument` and leaves `link` as `nullptr`.
 */
TEST_F(DeviceManagerTest, GetLinkRejectsNoneRole) {
  ISerialLink* link = nullptr;

  EXPECT_EQ(manager_.GetLink(DeviceRole::kNone, link),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link, nullptr);
}

/**
 * ID: TC-DEV-MGR-019
 * Objective: Verify `Subscribe()` rejects null pointers and ignores duplicate
 *   subscriptions of the same observer.
 *
 * Steps:
 *   1. Call `Subscribe(nullptr)`, then call `Subscribe(&sub)` twice and
 *      trigger a state update on `"COM1"`.
 *
 * Expected Value:
 *   - `Subscribe(nullptr)` returns `ErrorCode::kInvalidArgument`; duplicate
 *     `Subscribe()` returns `kOk` and delivers the event only once.
 */
TEST_F(DeviceManagerTest, SubscribeRejectsNullptrAndIgnoresDuplicates) {
  EXPECT_EQ(manager_.Subscribe(nullptr), ErrorCode::kInvalidArgument);

  FakeDeviceSubscriber sub;
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  EXPECT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(sub.events.size(), 1U);
}

/**
 * ID: TC-DEV-MGR-020
 * Objective: Verify `Unsubscribe()` stops future notifications for the removed
 *   observer and safely ignores `nullptr`.
 *
 * Steps:
 *   1. Subscribe `sub1` and `sub2`, call `Unsubscribe(&sub1)` and
 *      `Unsubscribe(nullptr)`, then trigger a state update on `"COM1"`.
 *
 * Expected Value:
 *   - `sub1` receives 0 events; `sub2` receives 1 event without crash.
 */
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

/**
 * ID: TC-DEV-MGR-021
 * Objective: Verify a subscriber can safely call `Unsubscribe(this)` from
 *   inside its `Update()` callback without iterator invalidation.
 *
 * Steps:
 *   1. Subscribe a self-unsubscribing observer and trigger two consecutive
 *      `SetHealth()` updates on `"COM1"`.
 *
 * Expected Value:
 *   - Observer is invoked only on the first update (`call_count == 1`) and
 *     safely skipped on the second.
 */
TEST_F(DeviceManagerTest, SubscriberCanSafelyUnsubscribeDuringUpdate) {
  SelfUnsubscribingDeviceSubscriber sub(&manager_);
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);

  SeedDevice("COM1");
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kHealthy), ErrorCode::kOk);
  EXPECT_EQ(manager_.SetHealth("COM1", DeviceHealth::kCrashed), ErrorCode::kOk);
  EXPECT_EQ(sub.call_count, 1);
}

/**
 * ID: TC-DEV-MGR-022
 * Objective: Verify `SetRole()`, `SetBaudRate()`, and `SetHealth()` do nothing
 *   and emit no events when setting values identical to current state.
 *
 * Steps:
 *   1. Subscribe a listener, seed `"COM1"` (`kDut`, `115200`, `kHealthy`), and
 *      re-apply the exact same role, baud rate, and health.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and zero events are emitted.
 */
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

/**
 * ID: TC-DEV-MGR-023
 * Objective: Verify `SetRole()` allows clearing a role to `DeviceRole::kNone`
 *   even on an unsupported device.
 *
 * Steps:
 *   1. Seed an unsupported device on `"COM1"` and call
 *      `SetRole("COM1", DeviceRole::kNone)`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kOk`.
 */
TEST_F(DeviceManagerTest, SettingNoneRoleOnUnsupportedDeviceSucceeds) {
  SeedDevice("COM1", "Unsupported USB", false, ConnectionState::kConnected,
             DeviceRole::kDut);

  EXPECT_EQ(manager_.SetRole("COM1", DeviceRole::kNone), ErrorCode::kOk);
}

/**
 * ID: TC-DEV-MGR-024
 * Objective: Verify `UpdateDevice()` does not emit `kUpdated` when a
 *   connected device's reported fields are unchanged.
 *
 * Steps:
 *   1. Subscribe a listener, seed connected `"COM1"`, and call
 *      `UpdateDevice()` with identical `DeviceState` fields.
 *
 * Expected Value:
 *   - Zero events are emitted.
 */
TEST_F(DeviceManagerTest, UnchangedConnectedDeviceDoesNotEmitUpdate) {
  FakeDeviceSubscriber sub;
  ASSERT_EQ(manager_.Subscribe(&sub), ErrorCode::kOk);
  SeedDevice("COM1", "STM32 Nucleo", true, ConnectionState::kConnected);

  DeviceState unchanged;
  unchanged.port_name = "COM1";
  unchanged.device_name = "STM32 Nucleo";
  unchanged.supported = true;
  unchanged.connection_state = ConnectionState::kConnected;

  manager_.UpdateDevice(unchanged);
  EXPECT_TRUE(sub.events.empty());
}

/**
 * ID: TC-DEV-MGR-025
 * Objective: Verify `ScanPorts()` does not emit duplicate `kDisconnected`
 *   events for devices already in `kDisconnected` state.
 *
 * Steps:
 *   1. Subscribe a listener, seed `"COM998"` as `kDisconnected`, and run
 *      `ScanPorts({{"vendor_id", "0x0483"}})`.
 *
 * Expected Value:
 *   - `ScanPorts()` returns `ErrorCode::kOk` and emits no `kDisconnected`
 *     event for `"COM998"`.
 */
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

/**
 * ID: TC-DEV-MGR-026
 * Objective: Verify `ClosePort()` only detaches a serial link when the closed
 *   port's handle matches the handle attached to that link.
 *
 * Steps:
 *   1. Seed open ports `"COM1"` (`kInjector`) and `"COM2"` (`kNone`), and
 *      attach `"COM1"`'s handle to the injector link.
 *   2. Call `ClosePort("COM2")` and verify `Send()` still succeeds.
 *   3. Call `ClosePort("COM1")` and verify `Send()` fails with port-not-open.
 *
 * Expected Value:
 *   - Closing `"COM2"` leaves the injector link attached (`Send()` returns
 *     `ErrorCode::kOk`); closing `"COM1"` detaches it (`Send()` returns
 *     `ErrorCode::kPortNotOpen`).
 */
TEST_F(DeviceManagerTest, ClosePortOnlyDetachesMatchingPortHandle) {
  SeedDevice("COM1", "Injector Board", true, ConnectionState::kConnected,
             DeviceRole::kInjector, DeviceHealth::kHealthy, 115200);
  SeedDevice("COM2", "Other Board", true, ConnectionState::kConnected,
             DeviceRole::kNone, DeviceHealth::kHealthy, 115200);
  SeedOpenPortWithTempHandle(manager_, "COM1", 115200);
  SeedOpenPortWithTempHandle(manager_, "COM2", 115200);

  ISerialLink* link = nullptr;
  ASSERT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
  ASSERT_NE(link, nullptr);
  link->Attach(GetPortHandle(manager_, "COM1"));

  EXPECT_EQ(manager_.ClosePort("COM2"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "STILL_ATTACHED"),
            ErrorCode::kOk);

  EXPECT_EQ(manager_.ClosePort("COM1"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "DETACHED"),
            ErrorCode::kPortNotOpen);
}

/**
 * ID: TC-DEV-MGR-027
 * Objective: Verify `DeviceManager` closes all remaining open OS port handles
 *   when destroyed.
 *
 * Steps:
 *   1. Seed an open temp handle on `"COM1"` inside a scoped `DeviceManager`,
 *      capture the raw handle, and let the manager go out of scope.
 *
 * Expected Value:
 *   - The underlying OS handle is closed after destruction.
 */
TEST_F(DeviceManagerTest, DestructorReleasesRemainingOpenPorts) {
  void* raw_handle = nullptr;
  {
    DeviceManager temp_manager;
    SeedOpenPortWithTempHandle(temp_manager, "COM1");
    raw_handle = GetPortHandle(temp_manager, "COM1");
  }  // ~DeviceManager() runs here and closes raw_handle

  EXPECT_TRUE(IsHandleClosed(raw_handle));
}

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
