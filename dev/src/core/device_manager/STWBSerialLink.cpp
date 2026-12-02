#include "core/device_manager/STWBSerialLink.hpp"

// clang-format off
#include <windows.h>
// clang-format on

#include <array>
#include <cstddef>
#include <string>

#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

namespace {

constexpr std::size_t kReadChunkSize = 1024;
}

utils::ErrorCode STWBSerialLink::Send(DeviceRole role,
                                      const std::string& frame) {
  if (role == DeviceRole::kNone || frame.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }

  auto* const handle = static_cast<HANDLE>(handle_);
  std::size_t total_written = 0;
  while (total_written < frame.size()) {
    DWORD written = 0;
    const auto remaining = static_cast<DWORD>(frame.size() - total_written);
    if (WriteFile(handle, frame.data() + total_written, remaining, &written,
                  nullptr) == 0 ||
        written == 0) {
      return utils::ErrorCode::kWriteFailed;
    }
    total_written += written;
  }
  NotifyFrame(FrameDirection::kSent, role, frame);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode STWBSerialLink::Receive(DeviceRole role, std::string* frame) {
  if (role == DeviceRole::kNone || frame == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }

  auto* const handle = static_cast<HANDLE>(handle_);
  frame->clear();
  std::array<char, kReadChunkSize> buffer{};
  for (;;) {
    DWORD read = 0;
    if (ReadFile(handle, buffer.data(), static_cast<DWORD>(buffer.size()),
                 &read, nullptr) == 0) {
      return utils::ErrorCode::kReadFailed;
    }
    if (read == 0) {
      break;
    }
    frame->append(buffer.data(), read);
    if (read < buffer.size()) {
      break;
    }
  }
  if (frame->empty()) {
    return utils::ErrorCode::kTimeout;
  }
  NotifyFrame(FrameDirection::kReceived, role, *frame);
  return utils::ErrorCode::kOk;
}
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
