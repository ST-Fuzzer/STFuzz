#pragma once

#include <memory>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace app {

class Application {
 public:
  [[nodiscard]] utils::ErrorCode Initialize();
  [[nodiscard]] utils::ErrorCode Run();
  void Shutdown();

 private:
  core::adaptor::InjectorConfig config_{core::adaptor::Device::kStm32wb55,
                                        core::adaptor::Protocol::kIeee802154};
  std::unique_ptr<core::device_manager::DeviceManager> device_manager_;
  std::unique_ptr<core::adaptor::injector::InjectorController> injector_;
  std::unique_ptr<core::campaign::CampaignManager> campaign_;
};

}  // namespace app
}  // namespace stfuzz
