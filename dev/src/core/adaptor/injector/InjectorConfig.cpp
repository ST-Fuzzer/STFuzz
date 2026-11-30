#include "core/adaptor/injector/InjectorConfig.hpp"

#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/injector/data/stm32wb55/Common.hpp"
#include "core/adaptor/injector/data/stm32wb55/Ieee802154.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {

InjectorConfig::InjectorConfig(Device device, Protocol protocol) {
  if (device == Device::kStm32wb55) {
    for (const auto& entry : data::stm32wb55::common::kEntries) {
      entries_.emplace(entry.key, entry.value);
    }
    if (protocol == Protocol::kIeee802154) {
      for (const auto& entry : data::stm32wb55::ieee802154::kEntries) {
        entries_.emplace(entry.key, entry.value);
      }
    }
  }
}

stfuzz::utils::ErrorCode InjectorConfig::SetParameter(
    const std::string& key, const std::string& value) {
  if (key.empty()) {
    return stfuzz::utils::ErrorCode::kInvalidArgument;
  }
  entries_[key] = value;
  return stfuzz::utils::ErrorCode::kOk;
}

bool InjectorConfig::HasKey(const std::string& key) const {
  return entries_.find(key) != entries_.end();
}

stfuzz::utils::ErrorCode InjectorConfig::GetValue(
    std::string& value, const std::string& key) const {
  const auto it = entries_.find(key);
  if (it == entries_.end()) {
    return stfuzz::utils::ErrorCode::kKeyNotFound;
  }
  value = it->second;
  return stfuzz::utils::ErrorCode::kOk;
}

const ConfigMap& InjectorConfig::Entries() const { return entries_; }

}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
