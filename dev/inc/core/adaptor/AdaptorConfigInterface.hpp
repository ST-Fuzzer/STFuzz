/**
 * @file AdaptorConfigInterface.hpp
 * @brief Key/value configuration contract for adaptors.
 */

#pragma once

#include <string>
#include <unordered_map>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

/// Configuration storage: parameter name to string value.
using ConfigMap = std::unordered_map<std::string, std::string>;

/**
 * @brief Read/write access to an adaptor's configuration.
 *
 * Values are stored as strings. Consumers parse them as needed.
 */
class IAdaptorConfig {
 public:
  virtual ~IAdaptorConfig() = default;

  /**
   * @brief Sets the parameter @p key to @p value.
   *
   * @param[in] key   Parameter name.
   * @param[in] value New value.
   * @return ErrorCode::kOk, or the reason it failed.
   */
  [[nodiscard]] virtual stfuzz::utils::ErrorCode SetParameter(
      const std::string& key, const std::string& value) = 0;

  /**
   * @brief Checks whether @p key exists.
   *
   * @param[in] key Parameter name.
   * @return true if the parameter exists.
   */
  [[nodiscard]] virtual bool HasKey(const std::string& key) const = 0;

  /**
   * @brief Reads the value of parameter @p key.
   *
   * @param[out] value Result. Unchanged on failure.
   * @param[in]  key   Parameter name.
   * @return ErrorCode::kOk, or the reason it failed.
   */
  [[nodiscard]] virtual stfuzz::utils::ErrorCode GetValue(
      std::string& value, const std::string& key) const = 0;

  /**
   * @brief Returns all parameters.
   *
   * @return Reference valid until the next modification or destruction.
   */
  [[nodiscard]] virtual const ConfigMap& Entries() const = 0;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
