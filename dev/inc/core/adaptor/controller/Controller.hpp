#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

class Controller final : public IAdaptor {
 public:
  using ErrorCode = stfuzz::utils::ErrorCode;

  // Converts a ConfigMap payload into an encoded frame.
  using SerializeHandler =
      std::function<ErrorCode(const ConfigMap& configuration,
                              const ConfigMap& payload, std::string& frame)>;

  // Transmits an already-formed frame.
  using TransmitHandler = std::function<ErrorCode(const std::string& frame)>;

  // Converts a received frame into a decoded message.
  using DeserializeHandler = std::function<ErrorCode(
      const ConfigMap& configuration, std::string_view frame,
      AdaptorMessage::Data& message_data)>;

  struct Handlers {
    SerializeHandler serialize;
    TransmitHandler transmit;
    DeserializeHandler deserialize;
  };

  // Takes a snapshot of the adaptor configuration.
  explicit Controller(const IAdaptorConfig& config);

  // Registers the callbacks used by the Controller.
  [[nodiscard]] ErrorCode SetHandlers(Handlers handlers);

  // IAdaptor interface implementation.
  [[nodiscard]] ErrorCode Send(const AdaptorMessage& message) override;

  [[nodiscard]] ErrorCode Subscribe(IAdaptorSubscriber* subscriber) override;

  void Unsubscribe(IAdaptorSubscriber* subscriber) override;

  // Handles a complete incoming frame.
  [[nodiscard]] ErrorCode OnFrameReceived(std::string_view frame);

 private:
  [[nodiscard]] ErrorCode NotifySubscribers(const AdaptorMessage& message);

  // Immutable configuration snapshot.
  const ConfigMap config_;

  // Protects callback registration and access.
  std::mutex handlers_mutex_;
  Handlers handlers_;

  // Serializes outgoing and incoming operations independently.
  std::mutex transmit_mutex_;
  std::mutex receive_mutex_;

  // Protects subscriber registration and notifications.
  std::recursive_mutex subscribers_mutex_;
  std::vector<IAdaptorSubscriber*> subscribers_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
