/**
 * @file SerialLinkInterface.hpp
 * @brief Interface for exchanging frames with a device over a serial port.
 */

#pragma once

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

/**
 * @brief Sends and receives frames on a port and reports them to
 *        subscribers.
 *
 * A link is attached to a port handle by DeviceManager when the port is
 * opened. Implementations report each frame they send or receive through
 * NotifyFrame(). Subscribing and unsubscribing are thread-safe.
 */
class ISerialLink {
 public:
  virtual ~ISerialLink() = default;

  /**
   * @brief Binds the link to an open port.
   *
   * @param[in] handle Native port handle. Not owned.
   */
  virtual void Attach(void* handle) = 0;

  /**
   * @brief Unbinds the link if it is bound to @p handle.
   *
   * @param[in] handle Native port handle.
   */
  virtual void Detach(void* handle) = 0;

  /**
   * @brief Sends @p frame to the device.
   *
   * @param[in] role  Device role the frame is for.
   * @param[in] frame Frame to send.
   * @return ErrorCode::kOk on success, otherwise the implementation's error.
   */
  [[nodiscard]] virtual utils::ErrorCode Send(DeviceRole role,
                                              const std::string& frame) = 0;

  /**
   * @brief Receives a frame from the device.
   *
   * The default implementation does nothing and reports the operation as
   * unsupported.
   *
   * @param[in]  role  Device role to receive from.
   * @param[out] frame Receives the frame.
   * @retval ErrorCode::kNotSupportedFunctionality Default implementation.
   */
  [[nodiscard]] virtual utils::ErrorCode Receive(DeviceRole role,
                                                 std::string* frame) {
    static_cast<void>(role);
    static_cast<void>(frame);
    return utils::ErrorCode::kNotSupportedFunctionality;
  }

  /**
   * @brief Registers @p subscriber for frame notifications.
   *
   * Null and duplicate subscribers are ignored.
   *
   * @param[in] subscriber Subscriber. Not owned, must stay valid until it
   *                       unsubscribes.
   */
  void Subscribe(ISerialLinkSubscriber* subscriber) {
    if (subscriber == nullptr) {
      return;
    }
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) ==
        subscribers_.end()) {
      subscribers_.push_back(subscriber);
    }
  }

  /**
   * @brief Removes @p subscriber. Unknown subscribers are ignored.
   *
   * @param[in] subscriber Subscriber to remove.
   */
  void Unsubscribe(ISerialLinkSubscriber* subscriber) {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    subscribers_.erase(
        std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
        subscribers_.end());
  }

 protected:
  /**
   * @brief Reports a frame to all subscribers on the calling thread.
   *
   * Subscribers are called outside the lock, so a callback may subscribe or
   * unsubscribe.
   *
   * @param[in] direction Direction of the frame.
   * @param[in] role      Device the frame belongs to.
   * @param[in] frame     Frame content.
   */
  void NotifyFrame(FrameDirection direction, DeviceRole role,
                   const std::string& frame) {
    std::vector<ISerialLinkSubscriber*> snapshot;
    {
      std::lock_guard<std::mutex> lock(subscribers_mutex_);
      snapshot = subscribers_;
    }
    for (ISerialLinkSubscriber* subscriber : snapshot) {
      subscriber->Update(direction, role, frame);
    }
  }

 private:
  /** @brief Guards @c subscribers_. */
  std::mutex subscribers_mutex_;

  /** @brief Registered subscribers. Not owned. */
  std::vector<ISerialLinkSubscriber*> subscribers_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
