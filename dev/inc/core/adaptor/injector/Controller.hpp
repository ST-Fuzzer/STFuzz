#pragma once

#include <mutex>
#include <string_view>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/adaptor/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

class Controller final : public IAdaptor {
 public:
  Controller(const IAdaptorConfig& config, ISerialLink& link,
             stfuzz::utils::SerDes& serdes);

  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;
  [[nodiscard]] stfuzz::utils::ErrorCode Subscribe(
      IAdaptorSubscriber* subscriber) override;
  void Unsubscribe(IAdaptorSubscriber* subscriber) override;

  // Called by the device manager when a complete frame arrives.
  [[nodiscard]] stfuzz::utils::ErrorCode OnFrameReceived(
      std::string_view frame);

 private:
  void Update(const AdaptorMessage& message);

  const ConfigMap config_;
  ISerialLink& link_;
  stfuzz::utils::SerDes& serdes_;

  std::mutex subscribers_mutex_;
  std::vector<IAdaptorSubscriber*> subscribers_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
