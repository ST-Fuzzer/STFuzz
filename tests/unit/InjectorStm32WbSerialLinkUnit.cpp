#include "core/device_manager/InjectorStm32WbSerialLink.hpp"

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
#include <string>
#include <vector>

#include "core/device_manager/DeviceTypes.hpp"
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

// Non-null handle whose descriptor is closed, so read/write fail.
void* BadHandle() {
  const int fd = open("/dev/null", O_RDONLY);
  if (fd < 0) {
    return FdToHandle(9999);
  }
  close(fd);
  return FdToHandle(fd);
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

bool Rewind(void* handle) {
  return lseek(HandleToFd(handle), 0, SEEK_SET) == 0;
}
#endif

struct ReceivedEvent {
  FrameDirection direction;
  DeviceRole role;
  std::string frame;
};

// Subscriber that records received events for testing purposes
class FakeSerialLinkSubscriber : public ISerialLinkSubscriber {
 public:
  void Update(FrameDirection direction, DeviceRole role,
              const std::string& frame) override {
    events.push_back({direction, role, frame});
  }

  std::vector<ReceivedEvent> events;
};

class InjectorStm32WbSerialLinkTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // Simulate a serial port using a pipe for testing
    ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_));
  }

  void TearDown() override {
    CloseTestHandle(read_pipe_);
    CloseTestHandle(write_pipe_);
  }

  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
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

/*Happy path tests*/

TEST_F(InjectorStm32WbSerialLinkTest, SendAndWritesDataAndNotifiesSubscribers) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);
  FakeSerialLinkSubscriber sub;
  link.Subscribe(&sub);

  const std::string payload = "802154_TEST_PACKET";
  EXPECT_EQ(link.Send(DeviceRole::kDut, payload), ErrorCode::kOk);

  // ensure the data was written into the pipe
  constexpr std::size_t kBufferSize = 64;
  EXPECT_EQ(ReadSome(read_pipe_, kBufferSize), "\n" + payload + "\r");

  // ensure NotifyFrame was called correctly
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kSent);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kDut);
  EXPECT_EQ(sub.events[0].frame, payload);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       ReceiveHappyPathReadsDataAndClearsOldFrame) {
  InjectorStm32WbSerialLink link;
  link.Attach(read_pipe_);
  FakeSerialLinkSubscriber sub;
  link.Subscribe(&sub);

  // Simulate incoming data by writing to the write end of the pipe
  const std::string incoming = "ACK_FRAME";
  ASSERT_TRUE(WriteAll(write_pipe_, incoming));

  // Ensure that Receive reads the data and clears any old frame content
  std::string received_frame = "OLD_GARBAGE_DATA";
  EXPECT_EQ(link.Receive(DeviceRole::kSniffer, &received_frame),
            ErrorCode::kOk);
  EXPECT_EQ(received_frame, incoming);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kReceived);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kSniffer);
  EXPECT_EQ(sub.events[0].frame, incoming);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       DetachStopsSendAndReceiveUntilReattached) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);
  ASSERT_EQ(link.Send(DeviceRole::kInjector, "BEFORE_DETACH"), ErrorCode::kOk);
  EXPECT_EQ(ReadSome(read_pipe_, 64), "\nBEFORE_DETACH\r");

  link.Detach(write_pipe_);
  std::string frame;
  EXPECT_EQ(link.Send(DeviceRole::kInjector, "WHILE_DETACHED"),
            ErrorCode::kPortNotOpen);
  EXPECT_EQ(link.Receive(DeviceRole::kInjector, &frame),
            ErrorCode::kPortNotOpen);

  // Re-attach read end and verify communication works again
  link.Attach(read_pipe_);
  ASSERT_TRUE(WriteAll(write_pipe_, "AFTER_REATTACH"));
  EXPECT_EQ(link.Receive(DeviceRole::kInjector, &frame), ErrorCode::kOk);
  EXPECT_EQ(frame, "AFTER_REATTACH");
}

/*Error paths tests*/

// if (role == DeviceRole::kNone || frame.empty())
TEST_F(InjectorStm32WbSerialLinkTest,
       SendReturnsInvalidArgumentWhenRoleIsNone) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);

  EXPECT_EQ(link.Send(DeviceRole::kNone, "VALID_FRAME"),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Send(DeviceRole::kDut, ""), ErrorCode::kInvalidArgument);
}

// if (write fails || written == 0)
TEST_F(InjectorStm32WbSerialLinkTest, SendReturnsWriteFailedOnInvalidHandle) {
  InjectorStm32WbSerialLink link;
  link.Attach(BadHandle());

  EXPECT_EQ(link.Send(DeviceRole::kDut, "DATA"), ErrorCode::kWriteFailed);
}

// if (role == DeviceRole::kNone || frame == nullptr)
TEST_F(InjectorStm32WbSerialLinkTest,
       ReceiveReturnsInvalidArgumentWhenRoleIsNone) {
  InjectorStm32WbSerialLink link;
  link.Attach(read_pipe_);
  std::string frame;

  EXPECT_EQ(link.Receive(DeviceRole::kNone, &frame),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);
}

// if (read fails)
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveReturnsReadFailedOnInvalidHandle) {
  InjectorStm32WbSerialLink link;
  link.Attach(BadHandle());
  std::string frame;

  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kReadFailed);
}

// if (read == 0) break; -> if (frame->empty())
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveReturnsTimeoutWhenZeroBytesRead) {
  void* empty_file = OpenTempFile();
  ASSERT_NE(empty_file, nullptr);

  InjectorStm32WbSerialLink link;
  link.Attach(empty_file);
  std::string frame = "SHOULD_BE_CLEARED";

  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kTimeout);
  EXPECT_TRUE(frame.empty());

  CloseTestHandle(empty_file);
}

/*Subscription tests*/
TEST_F(InjectorStm32WbSerialLinkTest, SubscribeIgnoresNullptrAndDuplicates) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);
  FakeSerialLinkSubscriber sub;

  link.Subscribe(nullptr);

  link.Subscribe(&sub);
  link.Subscribe(&sub);

  ASSERT_EQ(link.Send(DeviceRole::kDut, "PING"), ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kSent);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kDut);
  EXPECT_EQ(sub.events[0].frame, "PING");
}

TEST_F(InjectorStm32WbSerialLinkTest, UnsubscribeStopsNotifications) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);
  FakeSerialLinkSubscriber sub1;
  FakeSerialLinkSubscriber sub2;

  link.Subscribe(&sub1);
  link.Subscribe(&sub2);
  link.Unsubscribe(&sub1);
  link.Unsubscribe(nullptr);

  ASSERT_EQ(link.Send(DeviceRole::kInjector, "FRAME_1"), ErrorCode::kOk);

  EXPECT_TRUE(sub1.events.empty());
  ASSERT_EQ(sub2.events.size(), 1U);
  EXPECT_EQ(sub2.events[0].frame, "FRAME_1");
}

TEST_F(InjectorStm32WbSerialLinkTest,
       SubscribersPersistAcrossDetachAndReattach) {
  void* read_pipe_2 = nullptr;
  void* write_pipe_2 = nullptr;
  ASSERT_TRUE(MakePipe(&read_pipe_2, &write_pipe_2));

  InjectorStm32WbSerialLink link;
  FakeSerialLinkSubscriber sub;
  link.Subscribe(&sub);

  link.Attach(write_pipe_);
  ASSERT_EQ(link.Send(DeviceRole::kInjector, "FIRST_SESSION"), ErrorCode::kOk);
  link.Detach(write_pipe_);

  link.Attach(write_pipe_2);
  ASSERT_EQ(link.Send(DeviceRole::kInjector, "SECOND_SESSION"), ErrorCode::kOk);

  ASSERT_EQ(sub.events.size(), 2U);
  EXPECT_EQ(sub.events[0].frame, "FIRST_SESSION");
  EXPECT_EQ(sub.events[1].frame, "SECOND_SESSION");
  EXPECT_EQ(ReadSome(read_pipe_2, 64), "\nSECOND_SESSION\r");

  CloseTestHandle(read_pipe_2);
  CloseTestHandle(write_pipe_2);
}

/*Edge paths tests*/
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveHandlesExactChunkSizeMultiple) {
  // Use a temporary file instead of a pipe so EOF returns read = 0 like a
  // serial port.
  void* file_handle = OpenTempFile();
  ASSERT_NE(file_handle, nullptr);

  InjectorStm32WbSerialLink link;
  link.Attach(file_handle);
  ASSERT_TRUE(Rewind(file_handle));

  const std::string large_frame(2048, 'A');
  ASSERT_TRUE(WriteAll(file_handle, large_frame));
  ASSERT_TRUE(Rewind(file_handle));

  std::string received_frame;
  EXPECT_EQ(link.Receive(DeviceRole::kDut, &received_frame), ErrorCode::kOk);
  EXPECT_EQ(received_frame.size(), 2048U);
  EXPECT_EQ(received_frame, large_frame);

  CloseTestHandle(file_handle);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       SendAndReceiveReturnPortNotOpenWhenDetachedOrNull) {
  InjectorStm32WbSerialLink link;
  std::string frame;

  EXPECT_EQ(link.Send(DeviceRole::kDut, "DATA"), ErrorCode::kPortNotOpen);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kPortNotOpen);

  link.Attach(nullptr);
  EXPECT_EQ(link.Send(DeviceRole::kDut, "DATA"), ErrorCode::kPortNotOpen);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kPortNotOpen);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       ArgumentValidationTakesPrecedenceOverDetachedState) {
  InjectorStm32WbSerialLink link;
  std::string frame;

  EXPECT_EQ(link.Send(DeviceRole::kNone, "DATA"), ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Send(DeviceRole::kDut, ""), ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Receive(DeviceRole::kNone, &frame),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);
}

TEST_F(InjectorStm32WbSerialLinkTest, DetachIgnoresMismatchedOrNullHandle) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);

  link.Detach(nullptr);
  link.Detach(read_pipe_);

  EXPECT_EQ(link.Send(DeviceRole::kInjector, "STILL_CONNECTED"),
            ErrorCode::kOk);
  EXPECT_EQ(ReadSome(read_pipe_, 64), "\nSTILL_CONNECTED\r");
}

TEST_F(InjectorStm32WbSerialLinkTest,
       SubscriberCanSafelyUnsubscribeDuringUpdate) {
  InjectorStm32WbSerialLink link;
  link.Attach(write_pipe_);
  SelfUnsubscribingSubscriber sub(&link);
  link.Subscribe(&sub);

  // Ensure that the subscriber is called and unsubscribed during the update
  EXPECT_EQ(link.Send(DeviceRole::kDut, "FIRST"), ErrorCode::kOk);
  EXPECT_EQ(link.Send(DeviceRole::kDut, "SECOND"), ErrorCode::kOk);
  EXPECT_EQ(sub.call_count, 1);
}

}  // namespace
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
