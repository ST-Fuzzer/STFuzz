#pragma once

#include <string>
#include <unordered_map>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace feedback_manager {

using FeedbackMap = std::unordered_map<std::string, std::string>;

class IFeedbackManager {
 public:
  virtual ~IFeedbackManager() = default;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Collect(FeedbackMap& out) = 0;
};

}  // namespace feedback_manager
}  // namespace core
}  // namespace stfuzz
