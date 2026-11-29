#pragma once

#include <mutex>
#include <string_view>
#include <vector>

#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

class Controller final : public IAdaptor {
 public:
  explicit Controller(device_manager::ISerialLink& link);

  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;
  [[nodiscard]] stfuzz::utils::ErrorCode Subscribe(
      IAdaptorSubscriber* subscriber) override;
  void Unsubscribe(IAdaptorSubscriber* subscriber) override;

  // Called by the device manager when a complete frame arrives.
  void OnFrameReceived(std::string_view frame);

 private:
  void Update(const AdaptorMessage& message);

  device_manager::ISerialLink& link_;

  std::mutex subscribers_mutex_;
  std::vector<IAdaptorSubscriber*> subscribers_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
