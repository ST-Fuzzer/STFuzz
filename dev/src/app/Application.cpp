#include "app/Application.hpp"

#include <memory>

#include "core/adaptor/injector/InjectorController.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace app {

// TODO(ST-181): Remove NOLINT once the methods below use members.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
stfuzz::utils::ErrorCode Application::Initialize() {
  // TODO(ST-181): Create DeviceManager and the injector controller.
  return stfuzz::utils::ErrorCode::kOk;
}

stfuzz::utils::ErrorCode Application::Run() {
  // TODO(ST-183): Create the Qt application and start the GUI event loop.
  return stfuzz::utils::ErrorCode::kOk;
}

void Application::Shutdown() {
  // TODO(ST-183): Destroy the injector controller, then DeviceManager.
}
// NOLINTEND(readability-convert-member-functions-to-static)

}  // namespace app
}  // namespace stfuzz
