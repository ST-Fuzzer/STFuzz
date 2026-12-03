#include "core/device_manager/InjectorStm32WbSerialLink.hpp"

// clang-format off
#include <windows.h>
// clang-format on

#include <gtest/gtest.h>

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
    ASSERT_NE(CreatePipe(&read_pipe_, &write_pipe_, nullptr, 0), 0);
  }

  void TearDown() override {
    if (read_pipe_ != INVALID_HANDLE_VALUE) {
      CloseHandle(read_pipe_);
    }
    if (write_pipe_ != INVALID_HANDLE_VALUE) {
      CloseHandle(write_pipe_);
    }
  }

  // Create a temporary file handle to simulate a serial port for testing
  static HANDLE CreateEmptyTempFileHandle() {
    std::array<char, MAX_PATH> temp_dir{};
    std::array<char, MAX_PATH> temp_file{};
    if (GetTempPathA(MAX_PATH, temp_dir.data()) == 0 ||
        GetTempFileNameA(temp_dir.data(), "stf", 0, temp_file.data()) == 0) {
      return INVALID_HANDLE_VALUE;
    }
    return CreateFileA(
        temp_file.data(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  }

  HANDLE read_pipe_ = INVALID_HANDLE_VALUE;
  HANDLE write_pipe_ = INVALID_HANDLE_VALUE;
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
  InjectorStm32WbSerialLink link(write_pipe_);
  FakeSerialLinkSubscriber sub;
  link.Subscribe(&sub);

  const std::string payload = "802154_TEST_PACKET";
  EXPECT_EQ(link.Send(DeviceRole::kDut, payload), ErrorCode::kOk);

  // ensure the data was written into the pipe
  constexpr std::size_t kBufferSize = 64;
  std::array<char, kBufferSize> buffer{};

  DWORD bytes_read = 0;
  ASSERT_NE(ReadFile(read_pipe_, buffer.data(),
                     static_cast<DWORD>(buffer.size()), &bytes_read, nullptr),
            0);
  EXPECT_EQ(std::string(buffer.data(), bytes_read), payload);

  // ensure NotifyFrame was called correctly
  ASSERT_EQ(sub.events.size(), 1U);
  EXPECT_EQ(sub.events[0].direction, FrameDirection::kSent);
  EXPECT_EQ(sub.events[0].role, DeviceRole::kDut);
  EXPECT_EQ(sub.events[0].frame, payload);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       ReceiveHappyPathReadsDataAndClearsOldFrame) {
  InjectorStm32WbSerialLink link(read_pipe_);
  FakeSerialLinkSubscriber sub;
  link.Subscribe(&sub);

  // Simulate incoming data by writing to the read pipe
  const std::string incoming = "ACK_FRAME";
  DWORD written = 0;
  ASSERT_NE(WriteFile(write_pipe_, incoming.data(),
                      static_cast<DWORD>(incoming.size()), &written, nullptr),
            0);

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

/*Error paths tests*/

// if (role == DeviceRole::kNone || frame.empty())
TEST_F(InjectorStm32WbSerialLinkTest,
       SendReturnsInvalidArgumentWhenRoleIsNone) {
  InjectorStm32WbSerialLink link(write_pipe_);

  EXPECT_EQ(link.Send(DeviceRole::kNone, "VALID_FRAME"),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Send(DeviceRole::kDut, ""), ErrorCode::kInvalidArgument);
}

// if (WriteFile(...) == 0 || written == 0)
TEST_F(InjectorStm32WbSerialLinkTest, SendReturnsWriteFailedOnInvalidHandle) {
  InjectorStm32WbSerialLink link(INVALID_HANDLE_VALUE);

  EXPECT_EQ(link.Send(DeviceRole::kDut, "DATA"), ErrorCode::kWriteFailed);
}

// if (role == DeviceRole::kNone || frame == nullptr)
TEST_F(InjectorStm32WbSerialLinkTest,
       ReceiveReturnsInvalidArgumentWhenRoleIsNone) {
  InjectorStm32WbSerialLink link(read_pipe_);
  std::string frame;

  EXPECT_EQ(link.Receive(DeviceRole::kNone, &frame),
            ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, nullptr),
            ErrorCode::kInvalidArgument);
}

// if (ReadFile(...) == 0)
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveReturnsReadFailedOnInvalidHandle) {
  InjectorStm32WbSerialLink link(INVALID_HANDLE_VALUE);
  std::string frame;

  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kReadFailed);
}

// if (read == 0) break; -> if (frame->empty())
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveReturnsTimeoutWhenZeroBytesRead) {
  HANDLE empty_file = CreateEmptyTempFileHandle();
  ASSERT_NE(empty_file, INVALID_HANDLE_VALUE);

  InjectorStm32WbSerialLink link(empty_file);
  std::string frame = "SHOULD_BE_CLEARED";

  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame), ErrorCode::kTimeout);
  EXPECT_TRUE(frame.empty());

  CloseHandle(empty_file);
}

/*Subscription tests*/
TEST_F(InjectorStm32WbSerialLinkTest, SubscribeIgnoresNullptrAndDuplicates) {
  InjectorStm32WbSerialLink link(write_pipe_);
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
  InjectorStm32WbSerialLink link(write_pipe_);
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

/*Edge paths tests*/
TEST_F(InjectorStm32WbSerialLinkTest, ReceiveHandlesExactChunkSizeMultiple) {
  // Use a temporary file instead of a pipe so EOF returns read = 0 like a
  // serial port.
  std::array<char, MAX_PATH> temp_dir{};
  std::array<char, MAX_PATH> temp_file{};
  ASSERT_NE(GetTempPathA(MAX_PATH, temp_dir.data()), 0);
  ASSERT_NE(GetTempFileNameA(temp_dir.data(), "stf", 0, temp_file.data()), 0);

  HANDLE file_handle = CreateFileA(
      temp_file.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  ASSERT_NE(file_handle, INVALID_HANDLE_VALUE);

  const std::string large_frame(2048, 'A');
  DWORD written = 0;
  ASSERT_NE(
      WriteFile(file_handle, large_frame.data(),
                static_cast<DWORD>(large_frame.size()), &written, nullptr),
      0);
  ASSERT_NE(SetFilePointer(file_handle, 0, nullptr, FILE_BEGIN),
            INVALID_SET_FILE_POINTER);

  InjectorStm32WbSerialLink link(file_handle);
  std::string received_frame;
  EXPECT_EQ(link.Receive(DeviceRole::kDut, &received_frame), ErrorCode::kOk);
  EXPECT_EQ(received_frame.size(), 2048U);
  EXPECT_EQ(received_frame, large_frame);

  CloseHandle(file_handle);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       SendAndReceiveFailGracefullyOnNullHandle) {
  InjectorStm32WbSerialLink link(nullptr);
  std::string frame;

  EXPECT_EQ(link.Send(DeviceRole::kDut, "DATA"), ErrorCode::kInvalidArgument);
  EXPECT_EQ(link.Receive(DeviceRole::kDut, &frame),
            ErrorCode::kInvalidArgument);
}

TEST_F(InjectorStm32WbSerialLinkTest,
       SubscriberCanSafelyUnsubscribeDuringUpdate) {
  InjectorStm32WbSerialLink link(write_pipe_);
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
