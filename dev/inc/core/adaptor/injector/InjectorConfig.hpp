#pragma once

#include <cstdint>
#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

enum class Device : std::uint8_t {
  kStm32wb55,
  kStm32wba55,
};

enum class Protocol : std::uint8_t {
  kIeee802154,
  kBle,
};

class InjectorConfig final : public IAdaptorConfig {
 public:
  explicit InjectorConfig(Device device, Protocol protocol);
  ~InjectorConfig() override = default;

  [[nodiscard]] stfuzz::utils::ErrorCode SetParameter(
      const std::string& key, const std::string& value) override;
  [[nodiscard]] bool HasKey(const std::string& key) const override;
  [[nodiscard]] stfuzz::utils::ErrorCode GetValue(
      std::string& value, const std::string& key) const override;
  [[nodiscard]] const ConfigMap& Entries() const override;

 private:
  ConfigMap entries_;
};

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
