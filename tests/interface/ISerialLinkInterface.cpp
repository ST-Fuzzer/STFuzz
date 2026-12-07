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
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {
namespace {

using ::stfuzz::utils::ErrorCode;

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

void* OpenTempFile() {
  std::string path = "/tmp/stfuzz_contract_XXXXXX";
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

struct ReceivedEvent {
  FrameDirection direction;
  DeviceRole role;
  std::string frame;
};

class FakeSerialLinkSubscriber : public ISerialLinkSubscriber {
 public:
  void Update(FrameDirection direction, DeviceRole role,
              const std::string& frame) override {
    events.push_back({direction, role, frame});
  }

  std::vector<ReceivedEvent> events;
};

class SelfUnsubscribingSubscriber : public ISerialLinkSubscriber {
 public:
  explicit SelfUnsubscribingSubscriber(ISerialLink* link) : link_(link) {}

  void Update(FrameDirection /*direction*/, DeviceRole /*role*/,
              const std::string& /*frame*/) override {
    ++call_count;
    link_->Unsubscribe(this);
  }

  int call_count = 0;

 private:
  ISerialLink* link_;
};

// Default factory for ISerialLink implementations.
// Specialize this trait if a future link needs extra constructor arguments.
template <typename LinkType>
struct SerialLinkTraits {
  static std::unique_ptr<ISerialLink> Create(void* handle) {
    return std::make_unique<LinkType>(handle);
  }
};

template <typename LinkType>
class SerialLinkContractTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_)); }

  void TearDown() override {
    CloseTestHandle(read_pipe_);
    CloseTestHandle(write_pipe_);
  }

  std::unique_ptr<ISerialLink> CreateLink(void* handle) {
    return SerialLinkTraits<LinkType>::Create(handle);
  }

  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
};

// Add future implementations here
// to automatically verify they satisfy the ISerialLink contract.
using SerialLinkImplementations = ::testing::Types<InjectorStm32WbSerialLink>;

TYPED_TEST_SUITE(SerialLinkContractTest, SerialLinkImplementations);

/* 1. Core TX & RX Contract */

TYPED_TEST(SerialLinkContractTest, SendAndNotify) {
  auto link = this->CreateLink(this->write_pipe_);
  FakeSerialLinkSubscriber sub;
  link->Subscribe(&sub);

  const std::string payload = "CONTRACT_TX_FRAME";
  ASSERT_EQ(link->Send(DeviceRole::kInjector, payload), ErrorCode::kOk);

  constexpr std::size_t kBufferSize = 64;
  ASSERT_EQ(ReadSome(this->read_pipe_, kBufferSize), payload);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kSent);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kInjector);
  EXPECT_EQ(sub.events[0].frame, payload);
}

TYPED_TEST(SerialLinkContractTest, ReceiveAndNotify) {
  auto link = this->CreateLink(this->read_pipe_);
  FakeSerialLinkSubscriber sub;
  link->Subscribe(&sub);

  const std::string incoming = "CONTRACT_RX_FRAME";
  ASSERT_TRUE(WriteAll(this->write_pipe_, incoming));

  std::string frame = "STALE_DATA";
  ASSERT_EQ(link->Receive(DeviceRole::kInjector, &frame), ErrorCode::kOk);
  EXPECT_EQ(frame, incoming);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kReceived);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kInjector);
  EXPECT_EQ(sub.events[0].frame, incoming);
}

/* 2. Input Validation & Error Contract */

TYPED_TEST(SerialLinkContractTest, RejectsInvalidArguments) {
  auto link = this->CreateLink(this->write_pipe_);
  std::string frame;

  EXPECT_EQ(link->Send(DeviceRole::kNone, "DATA"), ErrorCode::kInvalidArgument);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, ""), ErrorCode::kInvalidArgument);
  EXPECT_EQ(link->Receive(DeviceRole::kNone, &frame),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link->Receive(DeviceRole::kInjector, nullptr),
            ErrorCode::kInvalidArgument);
}

TYPED_TEST(SerialLinkContractTest, FailsGracefullyOnNullHandle) {
  auto link = this->CreateLink(nullptr);
  std::string frame;

  EXPECT_EQ(link->Send(DeviceRole::kInjector, "DATA"),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link->Receive(DeviceRole::kInjector, &frame),
            ErrorCode::kInvalidArgument);
}

TYPED_TEST(SerialLinkContractTest, PropagatesOsReadWriteFailures) {
  auto bad_link = this->CreateLink(BadHandle());
  std::string frame;

  EXPECT_EQ(bad_link->Send(DeviceRole::kInjector, "DATA"),
            ErrorCode::kWriteFailed);
  EXPECT_EQ(bad_link->Receive(DeviceRole::kInjector, &frame),
            ErrorCode::kReadFailed);
}

TYPED_TEST(SerialLinkContractTest, ReceiveEmptyTimeout) {
  void* empty_file = OpenTempFile();
  ASSERT_NE(empty_file, nullptr);

  auto link = this->CreateLink(empty_file);
  std::string frame = "SHOULD_BE_CLEARED";

  EXPECT_EQ(link->Receive(DeviceRole::kInjector, &frame), ErrorCode::kTimeout);
  EXPECT_TRUE(frame.empty());

  CloseTestHandle(empty_file);
}

/* 3. Observer / Subscription Contract */

TYPED_TEST(SerialLinkContractTest, ManageSubscribers) {
  auto link = this->CreateLink(this->write_pipe_);
  FakeSerialLinkSubscriber sub1;
  FakeSerialLinkSubscriber sub2;

  link->Subscribe(nullptr);
  link->Subscribe(&sub1);
  link->Subscribe(&sub1);  // duplicate ignored
  link->Subscribe(&sub2);

  link->Unsubscribe(&sub1);
  link->Unsubscribe(nullptr);

  ASSERT_EQ(link->Send(DeviceRole::kInjector, "PING"), ErrorCode::kOk);

  EXPECT_TRUE(sub1.events.empty());
  ASSERT_EQ(sub2.events.size(), 1U);
  EXPECT_EQ(sub2.events[0].frame, "PING");
}

TYPED_TEST(SerialLinkContractTest, UnsubscribeInUpdate) {
  auto link = this->CreateLink(this->write_pipe_);
  SelfUnsubscribingSubscriber sub(link.get());
  link->Subscribe(&sub);

  ASSERT_EQ(link->Send(DeviceRole::kInjector, "FIRST"), ErrorCode::kOk);
  EXPECT_EQ(link->Send(DeviceRole::kInjector, "SECOND"), ErrorCode::kOk);
  EXPECT_EQ(sub.call_count, 1);
}

/* 4. Base Interface Default Behavior */

class MinimalSerialLink : public ISerialLink {
 public:
  ErrorCode Send(DeviceRole /*role*/, const std::string& /*frame*/) override {
    return ErrorCode::kOk;
  }
};

TEST(SerialLinkInterfaceBaseTest, DefaultReceiveNotSupported) {
  MinimalSerialLink link;
  std::string frame = "UNCHANGED";

  EXPECT_EQ(link.Receive(DeviceRole::kInjector, &frame),
            ErrorCode::kNotSupportedFunctionality);
  EXPECT_EQ(frame, "UNCHANGED");
}

}  // namespace
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
