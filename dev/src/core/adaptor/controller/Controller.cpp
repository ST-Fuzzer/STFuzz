#include "core/adaptor/controller/Controller.hpp"

#include <algorithm>
#include <utility>
#include <variant>

namespace stfuzz {
namespace core {
namespace adaptor {

Controller::Controller(const IAdaptorConfig& config)
    : config_(config.Entries()) {}

Controller::ErrorCode Controller::SetHandlers(Handlers handlers) {
  // All callbacks are required for a fully initialized Controller.
  if (!handlers.serialize || !handlers.transmit || !handlers.deserialize) {
    return ErrorCode::kCallbackNotSet;
  }

  try {
    std::scoped_lock<std::mutex> lock(handlers_mutex_);
    handlers_ = std::move(handlers);

    return ErrorCode::kOk;
  } catch (...) {
    return ErrorCode::kUnknown;
  }
}

Controller::ErrorCode Controller::Send(const AdaptorMessage& message) {
  // Do not transmit messages that already contain an error.
  if (message.code != ErrorCode::kOk) {
    return message.code;
  }

  try {
    // Prevent concurrent outgoing pipelines.
    std::scoped_lock<std::mutex> transmit_lock(transmit_mutex_);

    // Get a safe local copy of the registered callbacks.
    Handlers handlers;

    {
      std::scoped_lock<std::mutex> handlers_lock(handlers_mutex_);
      handlers = handlers_;
    }

    // Case 1: The message is already a string.
    // Send it directly without serialization.
    if (const auto* text = std::get_if<std::string>(&message.data)) {
      if (!handlers.transmit) {
        return ErrorCode::kCallbackNotSet;
      }

      return handlers.transmit(*text);
    }

    // Case 2: The message contains a ConfigMap.
    // Serialize it before transmitting.
    if (const auto* payload = std::get_if<ConfigMap>(&message.data)) {
      if (!handlers.serialize || !handlers.transmit) {
        return ErrorCode::kCallbackNotSet;
      }

      std::string frame;

      const ErrorCode serialize_result =
          handlers.serialize(config_, *payload, frame);

      if (serialize_result != ErrorCode::kOk) {
        return serialize_result;
      }

      // Successful serialization must produce a frame.
      if (frame.empty()) {
        return ErrorCode::kInvalidFrame;
      }

      return handlers.transmit(frame);
    }

    return ErrorCode::kInvalidArgument;

  } catch (...) {
    return ErrorCode::kUnknown;
  }
}

Controller::ErrorCode Controller::Subscribe(IAdaptorSubscriber* subscriber) {
  if (subscriber == nullptr) {
    return ErrorCode::kInvalidArgument;
  }

  try {
    std::scoped_lock<std::recursive_mutex> lock(subscribers_mutex_);

    // Prevent duplicate subscriptions.
    if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
        subscribers_.end()) {
      return ErrorCode::kInvalidArgument;
    }

    subscribers_.push_back(subscriber);

    return ErrorCode::kOk;

  } catch (...) {
    return ErrorCode::kUnknown;
  }
}

void Controller::Unsubscribe(IAdaptorSubscriber* subscriber) {
  if (subscriber == nullptr) {
    return;
  }

  std::scoped_lock<std::recursive_mutex> lock(subscribers_mutex_);

  const auto new_end =
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber);

  subscribers_.erase(new_end, subscribers_.end());
}

Controller::ErrorCode Controller::OnFrameReceived(std::string_view frame) {
  AdaptorMessage message;
  ErrorCode decode_result = ErrorCode::kOk;

  try {
    // Prevent concurrent incoming decode operations.
    std::scoped_lock<std::mutex> receive_lock(receive_mutex_);

    // Get a safe local copy of the registered callbacks.
    Handlers handlers;

    {
      std::scoped_lock<std::mutex> handlers_lock(handlers_mutex_);
      handlers = handlers_;
    }

    if (!handlers.deserialize) {
      decode_result = ErrorCode::kCallbackNotSet;
    } else if (frame.empty()) {
      decode_result = ErrorCode::kInvalidFrame;
    } else {
      decode_result = handlers.deserialize(config_, frame, message.data);
    }

  } catch (...) {
    decode_result = ErrorCode::kUnknown;
  }

  // Store the decoding result in the message.
  message.code = decode_result;

  // Do not expose partially decoded data after a failure.
  if (decode_result != ErrorCode::kOk) {
    message.data = std::string{};
  }

  // Notify subscribers about the received message,
  // including decoding failures.
  const ErrorCode notification_result = NotifySubscribers(message);

  if (decode_result != ErrorCode::kOk) {
    return decode_result;
  }

  return notification_result;
}

Controller::ErrorCode Controller::NotifySubscribers(
    const AdaptorMessage& message) {
  try {
    // Hold the lock during notifications so that another thread
    // cannot unsubscribe and destroy a subscriber during its callback.
    std::scoped_lock<std::recursive_mutex> lock(subscribers_mutex_);

    // Work with a snapshot so changes to the subscriber list
    // during notification do not invalidate iteration.
    const std::vector<IAdaptorSubscriber*> subscribers_snapshot = subscribers_;

    ErrorCode notification_result = ErrorCode::kOk;

    for (IAdaptorSubscriber* subscriber : subscribers_snapshot) {
      // Skip subscribers that were removed during notification.
      const auto current =
          std::find(subscribers_.begin(), subscribers_.end(), subscriber);

      if (current == subscribers_.end()) {
        continue;
      }

      try {
        subscriber->UpdateMessageReceived(message);
      } catch (...) {
        // Continue notifying the remaining subscribers.
        notification_result = ErrorCode::kUnknown;
      }
    }

    return notification_result;

  } catch (...) {
    return ErrorCode::kUnknown;
  }
}

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
