/**
 * @file SerDes.hpp
 * @brief Table-driven string serialization and deserialization.
 */

#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace utils {

/**
 * @brief Builds and parses strings from templates stored in a table.
 *
 * Templates use `<>` as a placeholder. Escape literal brackets as `\<` and
 * `\>`. The table is a `std::unordered_map<std::string, std::string>` or any
 * range of entries with `key` and `value` members.
 */
class SerDes {
 public:
  /**
   * @brief Fills the placeholders of template @p key with @p args.
   *
   * @tparam Table Template table type.
   * @tparam Args  Argument types, each convertible to `std::string_view`.
   * @param[out] out   Result. Unchanged on failure.
   * @param[in]  table Template table.
   * @param[in]  key   Template to use.
   * @param[in]  args  Values for the placeholders, in order.
   * @return ErrorCode::kOk, or the reason it failed.
   */
  template <typename Table, typename... Args>
  [[nodiscard]] static stfuzz::utils::ErrorCode Serialize(std::string& out,
                                                          const Table& table,
                                                          std::string_view key,
                                                          const Args&... args) {
    std::string_view fmt;
    if (const auto status = Find(fmt, table, key);
        status != stfuzz::utils::ErrorCode::kOk) {
      return status;
    }

    const std::array<std::string_view, sizeof...(Args)> params{
        std::string_view(args)...};
    std::string text;
    std::size_t next = 0;

    while (true) {
      std::string literal;
      if (!TakeLiteral(fmt, literal)) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }
      text += literal;
      if (fmt.empty()) {
        break;
      }

      const std::size_t close = fmt.find('>');
      if (close == std::string_view::npos) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }
      if (next >= params.size()) {
        return stfuzz::utils::ErrorCode::kMissingArgument;
      }

      text += params[next++];
      fmt.remove_prefix(close + 1);
    }

    if (next != params.size()) {
      return stfuzz::utils::ErrorCode::kUnusedArgument;
    }

    out = std::move(text);
    return stfuzz::utils::ErrorCode::kOk;
  }

  /**
   * @brief Extracts the placeholder values of template @p key from @p text.
   *
   * @tparam Table Template table type.
   * @tparam Outs  Output types, each `std::string`.
   * @param[in]  table Template table.
   * @param[in]  key   Template to use.
   * @param[in]  text  String to parse.
   * @param[out] outs  Captured values, in order.
   * @return ErrorCode::kOk, or the reason it failed.
   */
  template <typename Table, typename... Outs>
  [[nodiscard]] static stfuzz::utils::ErrorCode Deserialize(
      const Table& table, std::string_view key, std::string_view text,
      Outs&... outs) {
    std::string_view fmt;
    if (const auto status = Find(fmt, table, key);
        status != stfuzz::utils::ErrorCode::kOk) {
      return status;
    }

    const std::array<std::string*, sizeof...(Outs)> slots{&outs...};
    std::size_t next = 0;

    while (true) {
      std::string literal;
      if (!TakeLiteral(fmt, literal)) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }

      if (text.substr(0, literal.size()) != literal) {
        return stfuzz::utils::ErrorCode::kMismatch;
      }
      text.remove_prefix(literal.size());
      if (fmt.empty()) {
        break;
      }

      const std::size_t close = fmt.find('>');
      if (close == std::string_view::npos) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }
      fmt.remove_prefix(close + 1);
      if (next >= slots.size()) {
        return stfuzz::utils::ErrorCode::kMissingArgument;
      }

      std::string_view peek = fmt;
      std::string following;
      if (!TakeLiteral(peek, following)) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }

      std::size_t end = text.size();
      if (!following.empty()) {
        end = text.find(following);
        if (end == std::string_view::npos) {
          return stfuzz::utils::ErrorCode::kMismatch;
        }
      } else if (!fmt.empty()) {
        return stfuzz::utils::ErrorCode::kInvalidFormat;
      }

      slots[next++]->assign(text.substr(0, end));
      text.remove_prefix(end);
    }

    if (!text.empty()) {
      return stfuzz::utils::ErrorCode::kMismatch;
    }
    if (next != slots.size()) {
      return stfuzz::utils::ErrorCode::kUnusedArgument;
    }
    return stfuzz::utils::ErrorCode::kOk;
  }

 private:
  /**
   * @brief Finds the template for @p key in @p table.
   *
   * @tparam Table Template table type.
   * @param[out] fmt   View of the template. Valid while @p table is alive.
   * @param[in]  table Template table.
   * @param[in]  key   Template to look up.
   * @return ErrorCode::kOk, or ErrorCode::kKeyNotFound.
   */
  template <typename Table>
  [[nodiscard]] static stfuzz::utils::ErrorCode Find(std::string_view& fmt,
                                                     const Table& table,
                                                     std::string_view key) {
    if constexpr (std::is_same_v<
                      std::decay_t<Table>,
                      std::unordered_map<std::string, std::string>>) {
      const auto it = table.find(std::string(key));
      if (it == table.end()) {
        return stfuzz::utils::ErrorCode::kKeyNotFound;
      }
      fmt = it->second;
      return stfuzz::utils::ErrorCode::kOk;
    } else {
      for (const auto& entry : table) {
        if (entry.key == key) {
          fmt = entry.value;
          return stfuzz::utils::ErrorCode::kOk;
        }
      }
      return stfuzz::utils::ErrorCode::kKeyNotFound;
    }
  }

  /**
   * @brief Consumes literal text up to the next unescaped `<`.
   *
   * @param[in,out] fmt Template; the consumed literal is removed.
   * @param[out]    out Receives the literal, with escapes resolved.
   * @return false on a stray `>`, otherwise true.
   */
  static bool TakeLiteral(std::string_view& fmt, std::string& out) {
    out.clear();
    while (!fmt.empty()) {
      char c = fmt.front();
      if (c == '<') break;
      if (c == '>') return false;
      if (c == '\\' && fmt.size() > 1 && (fmt[1] == '<' || fmt[1] == '>')) {
        fmt.remove_prefix(1);
        c = fmt.front();
      }
      out += c;
      fmt.remove_prefix(1);
    }
    return true;
  }
};

}  // namespace utils
}  // namespace stfuzz
