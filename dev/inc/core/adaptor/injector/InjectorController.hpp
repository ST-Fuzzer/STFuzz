/**
 * @file InjectorController.hpp
 * @brief Adaptor that injects frames through a serial link.
 */

#pragma once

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

/**
 * @brief Sends adaptor messages as frames over an ISerialLink and reports
 *        frames received from it.
 *
 * Subscribes to the link on construction and unsubscribes on destruction.
 * Not copyable.
 *
 * @par Message formats
 * Send() accepts two payload types:
 * - `std::string`: sent to the link unchanged.
 * - `ConfigMap`: builds a frame from a command template. `command` is the
 *   template key looked up in the configuration, and `arg0`..`arg2` are the
 *   optional placeholder values, in order.
 *
 * @note The link must outlive the controller. The configuration is copied
 *       at construction, so later changes to it have no effect.
 */
class InjectorController final : public IAdaptor,
                                 public device_manager::ISerialLinkSubscriber {
 public:
  /**
   * @brief Creates a controller on @p link and subscribes to it.
   *
   * @param[in]     config Configuration, copied.
   * @param[in,out] link   Serial link used for I/O. Not owned.
   */
  InjectorController(const IAdaptorConfig& config,
                     device_manager::ISerialLink& link);

  /** @brief Unsubscribes from the link. */
  ~InjectorController() override;

  InjectorController(const InjectorController&) = delete;
  InjectorController& operator=(const InjectorController&) = delete;

  /**
   * @brief Sends @p message to the device as a frame.
   *
   * Arguments are read in order and stop at the first missing one, so
   * `arg2` without `arg1` is ignored.
   *
   * @param[in] message Message to send.
   * @retval ErrorCode::kOk              Frame handed to the link.
   * @retval ErrorCode::kInvalidArgument Payload is neither text nor a
   *                                     ConfigMap, or `command` is missing.
   * @retval ErrorCode::kKeyNotFound     `command` is not in the configuration.
   * @retval ErrorCode::kMissingArgument Template needs more arguments than
   *                                     given.
   * @retval ErrorCode::kUnusedArgument  More arguments given than the
   *                                     template uses.
   * @retval ErrorCode::kInvalidFormat   The template is malformed.
   * @return Any other error is returned by ISerialLink::Send().
   */
  [[nodiscard]] stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) override;

  [[nodiscard]] stfuzz::utils::ErrorCode Receive(
      AdaptorMessage& message) override;

  /**
   * @brief Handles a frame observed on the link.
   *
   * Frames received from the injector device are forwarded to the message
   * handler as a text message with ErrorCode::kOk. All other frames are
   * ignored. The handler runs on the calling (link) thread.
   *
   * @param[in] direction Direction of the frame.
   * @param[in] role      Device the frame belongs to.
   * @param[in] frame     Frame text.
   */
  void Update(device_manager::FrameDirection direction,
              device_manager::DeviceRole role,
              const std::string& frame) override;

 private:
  /** @brief Configuration snapshot taken at construction. */
  const ConfigMap config_;

  /** @brief Serial link used for I/O. Not owned. */
  device_manager::ISerialLink& link_;
};

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
