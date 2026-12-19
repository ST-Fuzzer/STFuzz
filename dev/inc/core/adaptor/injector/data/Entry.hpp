/**
 * @file Entry.hpp
 * @brief Key/value record used by the compile-time default tables.
 */

#pragma once

#include <string_view>

namespace stfuzz {
namespace core {
namespace adaptor {
namespace data {

/**
 * @brief One default configuration value.
 *
 * Both members point to string literals, so an Entry never owns its text.
 */
struct Entry {
  /** @brief Parameter name. */
  std::string_view key;

  /** @brief Default value, as text. */
  std::string_view value;
};

}  // namespace data
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
