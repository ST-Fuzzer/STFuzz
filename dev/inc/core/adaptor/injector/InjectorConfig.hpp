/**
 * @file InjectorConfig.hpp
 * @brief Configuration for the injector adaptor.
 */

#pragma once

#include <cstdint>
#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

/** @brief Supported target devices. */
enum class Device : uint8_t {
  kStm32wb55 /**< ST P-NUCLEO-WB55. */
};

/** @brief Supported radio protocols. */
enum class Protocol : uint8_t {
  kIeee802154 /**< IEEE 802.15.4. */
};

/**
 * @brief Injector configuration preloaded with the defaults of a device and
 *        protocol.
 *
 * Starts with the device-level entries from `data/<device>/Common.hpp`, then
 * adds the protocol entries (for example `Ieee802154.hpp`). Entries set later
 * with SetParameter() override these defaults.
 */
class InjectorConfig final : public IAdaptorConfig {
 public:
  /**
   * @brief Loads the defaults for @p device and @p protocol.
   *
   * @param[in] device   Target device.
   * @param[in] protocol Radio protocol.
   */
  explicit InjectorConfig(Device device, Protocol protocol);

  /**
   * @copydoc IAdaptorConfig::SetParameter
   *
   * @retval ErrorCode::kOk              Parameter set. Creates @p key if it
   *                                     does not exist.
   * @retval ErrorCode::kInvalidArgument @p key is empty.
   */
  [[nodiscard]] stfuzz::utils::ErrorCode SetParameter(
      const std::string& key, const std::string& value) override;

  /** @copydoc IAdaptorConfig::HasKey */
  [[nodiscard]] bool HasKey(const std::string& key) const override;

  /**
   * @copydoc IAdaptorConfig::GetValue
   *
   * @retval ErrorCode::kOk                Value read.
   * @retval ErrorCode::kConfigKeyNotFound @p key does not exist.
   */
  [[nodiscard]] stfuzz::utils::ErrorCode GetValue(
      std::string& value, const std::string& key) const override;

  /** @copydoc IAdaptorConfig::Entries */
  [[nodiscard]] const ConfigMap& Entries() const override { return config_; }

 private:
  /** @brief Current parameters: defaults plus any SetParameter() changes. */
  ConfigMap config_;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
