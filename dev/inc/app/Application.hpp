#pragma once

#include <memory>

#include "core/adaptor/injector/InjectorController.hpp"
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
  std::unique_ptr<core::adaptor::injector::InjectorController> injector_;
  std::unique_ptr<core::device_manager::DeviceManager> device_manager_;
};

}  // namespace app
}  // namespace stfuzz
