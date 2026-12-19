/**
 * @file AdaptorInterface.hpp
 * @brief Transport-independent adaptor contract and message types.
 */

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

/// Message body: empty, text, key/value pairs, or raw bytes.
using AdaptorPayload =
    std::variant<std::monostate, std::string,
                 std::unordered_map<std::string, std::string>,
                 std::vector<std::uint8_t>>;

/// Message exchanged between an adaptor and its users.
struct AdaptorMessage {
  utils::ErrorCode code = utils::ErrorCode::kOk;  ///< Status of the message.
  AdaptorPayload data;                            ///< Message body.
};

/// Callback invoked for each message an adaptor emits.
using MessageHandler = std::function<void(const AdaptorMessage&)>;

/**
 * @brief Base class for adaptors that send messages and report incoming ones.
 *
 * Implementations send through Send() and report incoming messages by calling
 * Notify(). Not copyable, because it owns a mutex.
 *
 * @par Thread safety
 * SetMessageHandler() and Notify() are thread-safe. The handler runs on the
 * thread that calls Notify(), without the internal lock held.
 */
class IAdaptor {
 public:
  virtual ~IAdaptor() = default;

  /**
   * @brief Sends @p message through the adaptor.
   *
   * @param[in] message Message to send.
   * @return ErrorCode::kOk, or the reason it failed.
   */
  [[nodiscard]] virtual stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) = 0;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Receive(
      AdaptorMessage& message) = 0;

  /**
   * @brief Registers the handler that receives incoming messages.
   *
   * Replaces any previous handler.
   *
   * @param[in] handler Callback to register.
   * @retval ErrorCode::kOk             Handler registered.
   * @retval ErrorCode::kCallbackNotSet @p handler is empty. The previous
   *                                    handler is kept.
   */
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

  /**
   * @brief Delivers @p message to the registered handler.
   *
   * Does nothing if no handler is set. A handler replaced during delivery
   * takes effect from the next call.
   *
   * @param[in] message Message to deliver.
   */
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
  std::mutex handler_mutex_;  ///< Guards @c handler_.
  MessageHandler handler_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
