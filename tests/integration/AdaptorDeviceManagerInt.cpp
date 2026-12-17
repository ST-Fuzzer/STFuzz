/**
 * File: AdaptorDeviceManagerInt.cpp
 * Test Suite: `AdaptorDeviceManagerIntTest`
 * Target: `stfuzz::core::adaptor::injector::InjectorController`,
 *   `stfuzz::core::device_manager::DeviceManager` (`ISerialLink`)
 * Description: Integration tests verifying end-to-end frame serialization,
 *   deserialization, OS pipe I/O, handler forwarding, and read/write error
 *   propagation between `InjectorController` and `DeviceManager`.
 */

// clang-format off
// Matches DeviceManagerUnit.cpp convention to seed private DeviceManager state
// and call GetLink without altering production headers.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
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

#include <array>
#include <cstddef>
#include <utility>
#include <variant>

#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace {

using adaptor::AdaptorMessage;
using adaptor::Device;
using adaptor::InjectorConfig;
using adaptor::Protocol;
using adaptor::injector::InjectorController;
using device_manager::ConnectionState;
using device_manager::DeviceHealth;
using device_manager::DeviceManager;
using device_manager::DeviceRole;
using device_manager::DeviceState;
using device_manager::ISerialLink;
using utils::ErrorCode;
using utils::SerDes;

#ifdef _WIN32
void* BadHandle() { return INVALID_HANDLE_VALUE; }

bool MakePipe(void** read_end, void** write_end) {
  HANDLE read_handle = nullptr;
  HANDLE write_handle = nullptr;
  if (CreatePipe(&read_handle, &write_handle, nullptr, 0) == 0) {
    return false;
  }
  *read_end = read_handle;
  *write_end = write_handle;
  return true;
}

void CloseTestHandle(void* handle) {
  if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
    CloseHandle(handle);
  }
}

bool WriteAll(void* handle, const std::string& data) {
  std::size_t total = 0;
  while (total < data.size()) {
    DWORD written = 0;
    if (WriteFile(handle, data.data() + total,
                  static_cast<DWORD>(data.size() - total), &written,
                  nullptr) == 0 ||
        written == 0) {
      return false;
    }
    total += written;
  }
  return true;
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

bool MakePipe(void** read_end, void** write_end) {
  std::array<int, 2> fds{};
  if (pipe(fds.data()) != 0) {
    return false;
  }
  *read_end = FdToHandle(fds[0]);
  *write_end = FdToHandle(fds[1]);
  return true;
}

void CloseTestHandle(void* handle) {
  if (handle != nullptr) {
    close(HandleToFd(handle));
  }
}

bool WriteAll(void* handle, const std::string& data) {
  const int fd = HandleToFd(handle);
  std::size_t total = 0;
  while (total < data.size()) {
    const ssize_t written = write(fd, data.data() + total, data.size() - total);
    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written <= 0) {
      return false;
    }
    total += static_cast<std::size_t>(written);
  }
  return true;
}

std::string ReadSome(void* handle, std::size_t max_bytes) {
  std::string buffer(max_bytes, '\0');
  const ssize_t count = read(HandleToFd(handle), buffer.data(), max_bytes);
  if (count < 0) {
    return {};
  }
  buffer.resize(static_cast<std::size_t>(count));
  return buffer;
}
#endif

class AdaptorDeviceManagerIntTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_)); }

  void TearDown() override {
    CloseTestHandle(read_pipe_);
    CloseTestHandle(write_pipe_);
  }

  ISerialLink* SeedInjectorPortAndGetLink(const std::string& port_name,
                                          void*& handle_slot) {
    DeviceState state;
    state.port_name = port_name;
    state.device_name = "STM32WB55 Injector";
    state.supported = true;
    state.connection_state = ConnectionState::kConnected;
    state.role = DeviceRole::kInjector;
    state.health = DeviceHealth::kHealthy;
    state.baud_rate = 115200;
    manager_.devices_[port_name] = std::move(state);

    DeviceManager::PortEntry entry;
    entry.handle = handle_slot;
    entry.applied_baud = 115200;
    manager_.open_ports_.emplace(port_name, std::move(entry));

    // Ownership transferred to ~DeviceManager(); prevent TearDown double-close.
    void* raw_handle = handle_slot;
    handle_slot = nullptr;

    ISerialLink* link = nullptr;
    EXPECT_EQ(manager_.GetLink(DeviceRole::kInjector, link), ErrorCode::kOk);
    if (link != nullptr) {
      link->Attach(raw_handle);
    }
    return link;
  }

  DeviceManager manager_;
  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
};

/**
 * ID: TC-ADP-DM-INT-001
 * Objective: Verify `InjectorController::Send()` serializes a `ConfigMap`
 *   command using `InjectorConfig` templates and writes the formatted frame
 *   through `DeviceManager`'s `ISerialLink` pipe.
 *
 * Steps:
 *   1. Seed an injector port (`"COM1"`) backed by `write_pipe_` and obtain
 *      its `ISerialLink*`.
 *   2. Set `"tx_fmt"` to `"CH=<ch>;DATA=<payload>"` and read
 *      `"default_channel"` from `InjectorConfig`.
 *   3. Call `Send()` with a `ConfigMap` containing `"command"`, `"arg0"`
 *      (`channel`), and `"arg1"` (`"DEADBEEF"`).
 *   4. Read the transmitted bytes from `read_pipe_`.
 *
 * Expected Value:
 *   - `Send()` returns `ErrorCode::kOk` and `read_pipe_` receives
 *     `"CH=15;DATA=DEADBEEF"`.
 */
TEST_F(AdaptorDeviceManagerIntTest, SendSerializedFrame) {
  ISerialLink* link = SeedInjectorPortAndGetLink("COM1", write_pipe_);
  ASSERT_NE(link, nullptr);

  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  ASSERT_EQ(config.SetParameter("tx_fmt", "CH=<ch>;DATA=<payload>"),
            ErrorCode::kOk);

  std::string channel;

  ASSERT_EQ(config.GetValue(channel, "default_channel"), ErrorCode::kOk);

  InjectorController controller(config, *link);

  const adaptor::ConfigMap payload{
      {"command", "tx_fmt"},
      {"arg0", channel},
      {"arg1", "DEADBEEF"},
  };

  ASSERT_EQ(controller.Send({ErrorCode::kOk, payload}), ErrorCode::kOk);

  constexpr std::size_t kBufferSize = 256;

  EXPECT_EQ(ReadSome(read_pipe_, kBufferSize), "CH=15;DATA=DEADBEEF");
}

/**
 * ID: TC-ADP-DM-INT-002
 * Objective: Verify incoming frames written to the pipe are read via
 *   `ISerialLink::Receive()`, forwarded to `InjectorController`'s message
 *   handler, and deserialized correctly with `SerDes`.
 *
 * Steps:
 *   1. Seed an injector port (`"COM1"`) backed by `read_pipe_` and obtain
 *      its `ISerialLink*`.
 *   2. Set `"rx_fmt"` to `"ACK:<status>:<seq>"` and register a message
 *      handler on `InjectorController` to capture incoming messages.
 *   3. Write `"ACK:OK:42"` to `write_pipe_` and call
 *      `link->Receive(DeviceRole::kInjector, &raw_rx)`.
 *   4. Deserialize the captured payload using `SerDes::Deserialize()` with
 *      `"rx_fmt"`.
 *
 * Expected Value:
 *   - `Receive()` returns `ErrorCode::kOk` with `raw_rx == "ACK:OK:42"`.
 *   - Handler receives 1 message with `code == ErrorCode::kOk` and a string
 *     payload matching `raw_rx`.
 *   - `SerDes::Deserialize()` succeeds with `parsed_status == "OK"` and
 *     `parsed_seq == "42"`.
 */
TEST_F(AdaptorDeviceManagerIntTest, ReceiveDeserializedFrame) {
  ISerialLink* link = SeedInjectorPortAndGetLink("COM1", read_pipe_);
  ASSERT_NE(link, nullptr);

  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(config.SetParameter("rx_fmt", "ACK:<status>:<seq>"),
            ErrorCode::kOk);

  std::vector<AdaptorMessage> received;
  InjectorController controller(config, *link);

  ASSERT_EQ(
      controller.SetMessageHandler(
          [&received](const AdaptorMessage& msg) { received.push_back(msg); }),
      ErrorCode::kOk);

  ASSERT_TRUE(WriteAll(write_pipe_, "ACK:OK:42"));

  std::string raw_rx;
  ASSERT_EQ(link->Receive(DeviceRole::kInjector, &raw_rx), ErrorCode::kOk);

  EXPECT_EQ(raw_rx, "ACK:OK:42");

  ASSERT_EQ(received.size(), 1U);

  EXPECT_EQ(received[0].code, ErrorCode::kOk);
  ASSERT_TRUE(std::holds_alternative<std::string>(received[0].data));
  EXPECT_EQ(std::get<std::string>(received[0].data), raw_rx);

  std::string parsed_status;
  std::string parsed_seq;
  ASSERT_EQ(SerDes::Deserialize(config.Entries(), "rx_fmt",
                                std::get<std::string>(received[0].data),
                                parsed_status, parsed_seq),
            ErrorCode::kOk);
  EXPECT_EQ(parsed_status, "OK");
  EXPECT_EQ(parsed_seq, "42");
}

/**
 * ID: TC-ADP-DM-INT-003
 * Objective: Verify `InjectorController::Send()` propagates OS write errors
 *   from `ISerialLink` when backed by an invalid handle.
 *
 * Steps:
 *   1. Create an invalid handle via `BadHandle()`, seed `"COM1"` with it,
 *      and obtain its `ISerialLink*`.
 *   2. Call `Send()` with a raw string payload (`"TEST_FRAME"`).
 *
 * Expected Value:
 *   - `Send()` returns `ErrorCode::kWriteFailed`.
 */
TEST_F(AdaptorDeviceManagerIntTest, SendPropagatesWriteError) {
  void* bad_handle = BadHandle();
  ISerialLink* link = SeedInjectorPortAndGetLink("COM1", bad_handle);
  ASSERT_NE(link, nullptr);

  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  InjectorController controller(config, *link);

  const AdaptorMessage msg{ErrorCode::kOk, std::string("TEST_FRAME")};
  EXPECT_EQ(controller.Send(msg), ErrorCode::kWriteFailed);
}

/**
 * ID: TC-ADP-DM-INT-004
 * Objective: Verify `ISerialLink::Receive()` propagates OS read errors for
 *   an invalid handle without invoking `InjectorController`'s handler.
 *
 * Steps:
 *   1. Create an invalid handle via `BadHandle()`, seed `"COM1"` with it,
 *      and obtain its `ISerialLink*`.
 *   2. Register a message handler on `InjectorController` that appends
 *      received messages to a vector.
 *   3. Call `link->Receive(DeviceRole::kInjector, &raw_rx)`.
 *
 * Expected Value:
 *   - `Receive()` returns `ErrorCode::kReadFailed`.
 *   - No messages are delivered to the registered handler.
 */
TEST_F(AdaptorDeviceManagerIntTest, ReceivePropagatesReadError) {
  void* bad_handle = BadHandle();

  ISerialLink* link = SeedInjectorPortAndGetLink("COM1", bad_handle);

  ASSERT_NE(link, nullptr);

  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  std::vector<AdaptorMessage> received;

  InjectorController controller(config, *link);

  ASSERT_EQ(
      controller.SetMessageHandler(
          [&received](const AdaptorMessage& msg) { received.push_back(msg); }),
      ErrorCode::kOk);

  std::string raw_rx;

  EXPECT_EQ(link->Receive(DeviceRole::kInjector, &raw_rx),
            ErrorCode::kReadFailed);

  EXPECT_TRUE(received.empty());
}

}  // namespace
}  // namespace core
}  // namespace stfuzz
