/**
 * @file InjectorStm32WbSerialLink.hpp
 * @brief Serial link to the STM32WB injector board.
 */

#pragma once

#include <string>

#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

/**
 * @brief ISerialLink for the STM32WB injector.
 *
 * Writes and reads frames on the attached port through DeviceManager and
 * reports them to the subscribers. Frames are passed through unchanged.
 *
 * @note Not synchronized: Attach() and Detach() must not run concurrently
 *       with Send() or Receive().
 */
class InjectorStm32WbSerialLink final : public ISerialLink {
 public:
  InjectorStm32WbSerialLink() = default;

  /**
   * @brief Binds the link to an open port.
   *
   * @param[in] handle Native port handle. Not owned.
   */
  void Attach(void* handle) override;

  /**
   * @brief Unbinds the link if it is bound to @p handle.
   *
   * @param[in] handle Native port handle.
   */
  void Detach(void* handle) override;

  /**
   * @brief Writes @p frame to the port and reports it as sent.
   *
   * @param[in] role  Device role. Must not be DeviceRole::kNone.
   * @param[in] frame Frame to write. Must be non-empty.
   * @retval ErrorCode::kOk              Frame written.
   * @retval ErrorCode::kInvalidArgument @p role is kNone or @p frame is
   *                                     empty.
   * @retval ErrorCode::kPortNotOpen     No port is attached.
   * @return Any other error is returned by DeviceManager::SendFrame().
   */
  utils::ErrorCode Send(DeviceRole role, const std::string& frame) override;

  /**
   * @brief Reads a frame from the port and reports it as received.
   *
   * @param[in]  role  Device role. Must not be DeviceRole::kNone.
   * @param[out] frame Receives the frame.
   * @retval ErrorCode::kOk              Frame received.
   * @retval ErrorCode::kInvalidArgument @p role is kNone or @p frame is
   *                                     null.
   * @retval ErrorCode::kPortNotOpen     No port is attached.
   * @return Any other error is returned by DeviceManager::ReceiveFrame().
   */
  utils::ErrorCode Receive(DeviceRole role, std::string* frame) override;

 private:
  /** @brief Attached port handle, or null. Not owned. */
  void* handle_ = nullptr;
};
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
