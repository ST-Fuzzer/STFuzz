/**
 * @file Application.hpp
 * @brief Owns and initializes the application's core components.
 */

#pragma once

#include <memory>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace app {

/**
 * @brief Initializes, runs, and shuts down the application.
 *
 * Owns the device manager, injector controller, feedback manager, and
 * campaign manager.
 */
class Application {
 public:
  /**
   * @brief Initializes the application's core components.
   *
   * @return ErrorCode::kOk on success, or the error encountered.
   */
  [[nodiscard]] utils::ErrorCode Initialize();

  /**
   * @brief Starts the GUI application and its event loop.
   *
   * @return ErrorCode::kOk on success, or the error encountered.
   */
  [[nodiscard]] utils::ErrorCode Run();

  /** @brief Releases the application's core components. */
  void Shutdown();

 private:
  /** @brief Injector configuration. */
  core::adaptor::InjectorConfig config_{core::adaptor::Device::kStm32wb55,
                                        core::adaptor::Protocol::kIeee802154};

  /** @brief Manages connected devices and their serial links. */
  std::unique_ptr<core::device_manager::DeviceManager> device_manager_;

  /** @brief Handles communication with the injector device. */
  std::unique_ptr<core::adaptor::injector::InjectorController> injector_;

  /** @brief Collects the injector's reply to each frame. */
  std::unique_ptr<core::feedback_manager::InjectorFeedbackManager> feedback_;

  /** @brief Manages campaign execution. */
  std::unique_ptr<core::campaign::CampaignManager> campaign_;
};

}  // namespace app
}  // namespace stfuzz
