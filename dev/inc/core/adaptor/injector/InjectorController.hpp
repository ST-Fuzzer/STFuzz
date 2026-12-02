#pragma once

#include <functional>
#include <mutex>
#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/device_manager/DeviceTypes.hpp"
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
  using MessageHandler = std::function<void(const AdaptorMessage&)>;

  InjectorController(const IAdaptorConfig& config,
                     device_manager::ISerialLink& link);
  ~InjectorController() override;

  InjectorController(const InjectorController&) = delete;
  InjectorController& operator=(const InjectorController&) = delete;

  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;

  void SetMessageHandler(MessageHandler handler);

  void Update(device_manager::FrameDirection direction,
              device_manager::DeviceRole role,
              const std::string& frame) override;

 private:
  void Notify(const AdaptorMessage& message);

  const ConfigMap config_;
  device_manager::ISerialLink& link_;

  std::mutex handler_mutex_;
  MessageHandler handler_;
};

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
