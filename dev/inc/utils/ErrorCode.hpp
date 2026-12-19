#pragma once

#include <cstdint>

namespace stfuzz {
namespace utils {

enum class ErrorCode : uint8_t {
  kOk = 0,

  // General / Common (1 - 99)
  kUnknown = 1,
  kInvalidArgument = 2,
  kNotInitialized = 3,
  kTimeout = 4,
  kNotSupportedFunctionality = 5,
  kInvalidState = 6,

  // Adaptors: Config (130 - 149)
  kConfigFileNotFound = 130,
  kConfigParseFailed = 131,
  kConfigKeyNotFound = 132,
  kInvalidConfig = 133,

  // Adaptors: Frame TX/RX & Parsing (150 - 179)
  kInvalidFrame = 150,
  kTxQueueFull = 151,
  kTxRejected = 152,
  kRxBufferOverflow = 153,
  kDecodeFailed = 154,
  kCallbackNotSet = 155,

  // Adaptors: Target / DUT & Control (180 - 199)
  kResetFailed = 180,
  kTargetHalted = 181,
  kTargetMemoryAccessFailed = 182,

  // Core: Device Manager (200 - 229)
  kPortScanFailed = 200,
  kDeviceNotSupported = 201,
  kRoleNotAssigned = 202,
  kInvalidBaudRate = 203,
  kPortNotFound = 204,
  kPortOpenFailed = 205,
  kPortConfigFailed = 206,
  kPortNotOpen = 207,
  kPortAlreadyOpen = 208,
  kNotConnected = 209,
  kAlreadyConnected = 210,
  kDisconnected = 211,
  kHandshakeFailed = 212,
  kWriteFailed = 213,
  kReadFailed = 214,

  // Utils: SerDes (230 - 249)
  kInvalidFormat = 230,
  kMissingArgument = 231,
  kUnusedArgument = 232,
  kMismatch = 233,
  kKeyNotFound = 234,
};

constexpr bool IsOk(ErrorCode code) noexcept { return code == ErrorCode::kOk; }

}  // namespace utils
}  // namespace stfuzz
