#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

using AdaptorPayload =
    std::variant<std::monostate, std::string,
                 std::unordered_map<std::string, std::string>,
                 std::vector<std::uint8_t>>;

struct AdaptorMessage {
  utils::ErrorCode code = utils::ErrorCode::kOk;
  AdaptorPayload data;
};

using MessageHandler = std::function<void(const AdaptorMessage&)>;

class IAdaptor {
 public:
  virtual ~IAdaptor() = default;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) = 0;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Receive(
      AdaptorMessage& message) = 0;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode SetMessageHandler(
      MessageHandler handler) {
    if (!handler) {
      return stfuzz::utils::ErrorCode::kCallbackNotSet;
    }

    std::scoped_lock<std::mutex> lock(handler_mutex_);
    handler_ = std::move(handler);
    return stfuzz::utils::ErrorCode::kOk;
  }

 protected:
  IAdaptor() = default;

  void Notify(const AdaptorMessage& message) {
    MessageHandler handler;
    {
      std::scoped_lock<std::mutex> lock(handler_mutex_);
      handler = handler_;
    }
    if (handler) {
      handler(message);
    }
  }

 private:
  std::mutex handler_mutex_;
  MessageHandler handler_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
