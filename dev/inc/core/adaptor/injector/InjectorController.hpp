#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

class InjectorController final : public IAdaptor,
                                 public device_manager::ISerialLinkSubscriber {
 public:
  InjectorController(const IAdaptorConfig& config,
                     device_manager::ISerialLink& link);
  ~InjectorController() override;

  InjectorController(const InjectorController&) = delete;
  InjectorController& operator=(const InjectorController&) = delete;

  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;
  [[nodiscard]] stfuzz::utils::ErrorCode Subscribe(
      IAdaptorSubscriber* subscriber) override;
  void Unsubscribe(IAdaptorSubscriber* subscriber) override;

  void Update(const std::string& frame) override;

 private:
  void Notify(const AdaptorMessage& message);

  const ConfigMap config_;
  device_manager::ISerialLink& link_;

  std::mutex subscribers_mutex_;
  std::vector<IAdaptorSubscriber*> subscribers_;
};

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
