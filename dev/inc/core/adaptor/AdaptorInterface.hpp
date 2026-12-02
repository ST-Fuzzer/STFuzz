#pragma once

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {

using AdaptorPayload =
    std::variant<std::monostate, std::string,
                 std::unordered_map<std::string, std::string>,
                 std::vector<std::uint8_t>>;

struct AdaptorMessage {
  utils::ErrorCode code = utils::ErrorCode::kOk;
  AdaptorPayload data;
};

class IAdaptor {
 public:
  virtual ~IAdaptor() = default;

  [[nodiscard]] virtual stfuzz::utils::ErrorCode Send(
      const AdaptorMessage& message) = 0;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
