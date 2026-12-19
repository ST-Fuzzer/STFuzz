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

#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace {

using adaptor::Device;
using adaptor::InjectorConfig;
using adaptor::Protocol;
using adaptor::injector::InjectorController;
using device_manager::InjectorStm32WbSerialLink;
using feedback_manager::FeedbackMap;
using feedback_manager::InjectorFeedbackManager;
using utils::ErrorCode;
using utils::SerDes;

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
#endif

class FeedbackControllerIntTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(MakePipe(&read_pipe_, &write_pipe_)); }

  void TearDown() override {
    CloseTestHandle(read_pipe_);
    CloseTestHandle(write_pipe_);
  }

  void* read_pipe_ = nullptr;
  void* write_pipe_ = nullptr;
};

TEST_F(FeedbackControllerIntTest, CollectParsesCompleteReplyFromSerialLink) {
  InjectorStm32WbSerialLink link;
  link.Attach(read_pipe_);

  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  InjectorController controller(config, link);
  InjectorFeedbackManager feedback(controller, config);

  std::string last_tx_line;
  std::string tx_timeout_line;
  std::string tx_complete_line;
  std::string tx_failed_line;
  std::string result_line;

  ASSERT_EQ(SerDes::Serialize(last_tx_line, config.Entries(),
                              "fb_last_tx_result", "1"),
            ErrorCode::kOk);
  ASSERT_EQ(SerDes::Serialize(tx_timeout_line, config.Entries(),
                              "fb_tx_timeout", "2"),
            ErrorCode::kOk);
  ASSERT_EQ(SerDes::Serialize(tx_complete_line, config.Entries(),
                              "fb_tx_complete", "3"),
            ErrorCode::kOk);
  ASSERT_EQ(SerDes::Serialize(tx_failed_line, config.Entries(),
                              "fb_tx_complete_failed", "4"),
            ErrorCode::kOk);
  ASSERT_EQ(SerDes::Serialize(result_line, config.Entries(), "fb_result", "OK"),
            ErrorCode::kOk);

  const std::string reply = last_tx_line + "\r\n" + tx_timeout_line + "\r\n" +
                            tx_complete_line + "\r\n" + tx_failed_line +
                            "\r\n" + result_line + "\r\n";
  ASSERT_TRUE(WriteAll(write_pipe_, reply));

  FeedbackMap out;
  ASSERT_EQ(feedback.Collect(out), ErrorCode::kOk);
  ASSERT_EQ(out.size(), 5U);
  EXPECT_EQ(out.at("fb_last_tx_result"), "1");
  EXPECT_EQ(out.at("fb_tx_timeout"), "2");
  EXPECT_EQ(out.at("fb_tx_complete"), "3");
  EXPECT_EQ(out.at("fb_tx_complete_failed"), "4");
  EXPECT_EQ(out.at("fb_result"), "OK");
}

TEST_F(FeedbackControllerIntTest, CollectTimesOutWhenSerialLinkReturnsNoData) {
  void* empty_file = OpenTempFile();
  ASSERT_NE(empty_file, nullptr);

  InjectorStm32WbSerialLink link;
  link.Attach(empty_file);

  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(config.SetParameter("fb_timeout_ms", "50"), ErrorCode::kOk);

  InjectorController controller(config, link);
  InjectorFeedbackManager feedback(controller, config);

  FeedbackMap out;
  EXPECT_EQ(feedback.Collect(out), ErrorCode::kTimeout);
  EXPECT_TRUE(out.empty());

  CloseTestHandle(empty_file);
}

TEST_F(FeedbackControllerIntTest, CollectPropagatesReadErrorFromSerialLink) {
  InjectorStm32WbSerialLink link;
  link.Attach(BadHandle());

  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  InjectorController controller(config, link);
  InjectorFeedbackManager feedback(controller, config);

  FeedbackMap out{{"stale", "old"}};
  EXPECT_EQ(feedback.Collect(out), ErrorCode::kReadFailed);
  EXPECT_TRUE(out.empty());
}

}  // namespace
}  // namespace core
}  // namespace stfuzz
