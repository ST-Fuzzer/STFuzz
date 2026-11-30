#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

class SerialLink final : public ISerialLink {
 public:
  SerialLink(DeviceManager& manager, DeviceRole role);
  ~SerialLink() override;

  [[nodiscard]] utils::ErrorCode Write(const std::string& frame) override;
  [[nodiscard]] utils::ErrorCode Subscribe(
      ISerialLinkSubscriber* subscriber) override;
  void Unsubscribe(ISerialLinkSubscriber* subscriber) override;

 private:
  void ReadLoop();

  DeviceManager& manager_;
  const DeviceRole role_;

  std::string buffer_;

  std::mutex subscribers_mutex_;
  std::vector<ISerialLinkSubscriber*> subscribers_;

  std::atomic<bool> running_{true};
  std::thread reader_;
};

}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
