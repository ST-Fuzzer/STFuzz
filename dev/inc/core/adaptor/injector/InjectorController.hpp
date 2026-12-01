#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

class InjectorController final : public IAdaptor,
                                 public device_manager::IDeviceSubscriber {
 public:
  InjectorController(const IAdaptorConfig& config,
                     device_manager::DeviceManager& device_manager);
  ~InjectorController() override;

  InjectorController(const InjectorController&) = delete;
  InjectorController& operator=(const InjectorController&) = delete;

  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;
  [[nodiscard]] stfuzz::utils::ErrorCode Subscribe(
      IAdaptorSubscriber* subscriber) override;
  void Unsubscribe(IAdaptorSubscriber* subscriber) override;

  using device_manager::IDeviceSubscriber::Update;

  void Update(device_manager::DeviceEvent event,
              const device_manager::DeviceState& device) override;
  void Update(device_manager::FrameDirection direction,
              const device_manager::DeviceState& device,
              const std::string& frame) override;

 private:
  void Notify(const AdaptorMessage& message);

  const ConfigMap config_;
  device_manager::DeviceManager& device_manager_;

  std::mutex subscribers_mutex_;
  std::vector<IAdaptorSubscriber*> subscribers_;
};

}
}
}
}
