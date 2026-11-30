#pragma once

#include <cstdint>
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

class IAdaptorSubscriber {
 public:
  virtual ~IAdaptorSubscriber() = default;

  virtual void Update(const AdaptorMessage& message) = 0;
};

}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
