/**
 * File: SerDesUnit.cpp
 * Test Suite: `SerDesTest`
 * Target: `stfuzz::utils::SerDes`
 * Description: Unit tests verifying `SerDes::Serialize()` and
 *   `SerDes::Deserialize()` placeholder substitution and extraction,
 *   escaped angle-bracket handling, error reporting for malformed
 *   templates or mismatched arguments, and round-trip integrity.
 */

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <string_view>

#include "utils/SerDes.hpp"

using stfuzz::utils::ErrorCode;
using stfuzz::utils::SerDes;

class SerDesTest : public ::testing::Test {
 protected:
  struct Entry {
    std::string_view key;
    std::string_view value;
  };

  const std::array<Entry, 23> table_{{
      {"login", "User <name> logged in from <ip>!"},
      {"ping", "PING"},
      {"unclosed", "User <name logged in"},
      {"Unopened", "User name> logged in"},
      {"single", "<name>"},
      {"login2", "<name> logged in from <ip>"},
      {"comp1", R"(<num1> is \< <num2>)"},
      {"comp2", R"(<num1> is \> <num2>)"},
      {"empty", ""},
      {"adjacent", "User <name><ip>"},
      {"trailing", "ID=<id>"},
      {"esc_only", R"(\<tag\>)"},
      {"esc_open_ph", R"(\<name>)"},
      {"esc_unclosed", R"(\<<name)"},
      {"esc_around_ph", R"(\<<name>\>)"},
      {"trail_bs", R"(abc\)"},
      {"bs_normal", R"(a\b)"},
      {"path", R"(C:\<dir>)"},
      {"ph_esc_close", R"(<name\>)"},
      {"colon", "<a>:<b>"},
      {"after_gt", "<a>:>"},
      {"dup", "first"},
      {"dup", "second"},
  }};
};

/**
 * ID: TC-SER-DES-001
 * Objective: Verify `SerDes::Serialize()` substitutes placeholders across
 *   middle, trailing, boundary (start/end), and single-placeholder templates.
 *
 * Steps:
 *   1. Call `Serialize()` on `"login"`, `"trailing"`, `"login2"`, and
 *      `"single"` with valid arguments.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and produce the formatted strings with
 *     all placeholders substituted.
 */
TEST_F(SerDesTest, SerializePlaceholdersAtVariousPositionsReturnsOk) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "login", "Alex", "192.168.1.1"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "User Alex logged in from 192.168.1.1!");

  EXPECT_EQ(SerDes::Serialize(out, table_, "trailing", "12345"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "ID=12345");

  EXPECT_EQ(SerDes::Serialize(out, table_, "login2", "Alex", "192.168.1.2"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "Alex logged in from 192.168.1.2");

  EXPECT_EQ(SerDes::Serialize(out, table_, "single", "Alex"), ErrorCode::kOk);
  EXPECT_EQ(out, "Alex");
}

/**
 * ID: TC-SER-DES-002
 * Objective: Verify `SerDes::Serialize()` unescapes `\<` and `\>` sequences
 *   alone, alongside placeholders, and immediately wrapping a placeholder.
 *
 * Steps:
 *   1. Call `Serialize()` on `"comp1"`, `"comp2"`, `"esc_only"`, and
 *      `"esc_around_ph"`.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and output literal `<` and `>`
 *     characters (`"15 is < 19"`, `"20 is > 12"`, `"<tag>"`, `"<Alex>"`).
 */
TEST_F(SerDesTest, SerializeEscapedAngleBracketsReturnsOk) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "comp1", "15", "19"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "15 is < 19");

  EXPECT_EQ(SerDes::Serialize(out, table_, "comp2", "20", "12"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "20 is > 12");

  EXPECT_EQ(SerDes::Serialize(out, table_, "esc_only"), ErrorCode::kOk);
  EXPECT_EQ(out, "<tag>");

  EXPECT_EQ(SerDes::Serialize(out, table_, "esc_around_ph", "Alex"),
            ErrorCode::kOk);
  EXPECT_EQ(out, "<Alex>");
}

/**
 * ID: TC-SER-DES-003
 * Objective: Verify `SerDes::Serialize()` handles literal-only templates, empty
 *   templates, and backslashes not preceding `<` or `>`.
 *
 * Steps:
 *   1. Call `Serialize()` on `"ping"`, `"empty"`, `"bs_normal"` (`R"(a\b)"`),
 *      and `"trail_bs"` (`R"(abc\)"`).
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and preserve literals and backslashes
 *     verbatim.
 */
TEST_F(SerDesTest, SerializeLiteralsAndNonEscapeBackslashesReturnsOk) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "ping"), ErrorCode::kOk);
  EXPECT_EQ(out, "PING");

  EXPECT_EQ(SerDes::Serialize(out, table_, "empty"), ErrorCode::kOk);
  EXPECT_EQ(out, "");

  EXPECT_EQ(SerDes::Serialize(out, table_, "bs_normal"), ErrorCode::kOk);
  EXPECT_EQ(out, R"(a\b)");

  EXPECT_EQ(SerDes::Serialize(out, table_, "trail_bs"), ErrorCode::kOk);
  EXPECT_EQ(out, R"(abc\)");
}

/**
 * ID: TC-SER-DES-004
 * Objective: Verify `SerDes::Serialize()` inserts special-character and empty
 *   arguments verbatim, and resolves duplicate keys using the first entry.
 *
 * Steps:
 *   1. Call `Serialize()` on `"single"` with `R"(a<b>\c)"`, then with `""`
 *      after pre-populating `out = "KEEP"`.
 *   2. Call `Serialize()` on duplicated key `"dup"`.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk`, outputting `R"(a<b>\c)"`, `""`, and
 *     `"first"` respectively.
 */
TEST_F(SerDesTest, SerializeArgumentEdgeCasesAndDuplicateKeys) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "single", R"(a<b>\c)"),
            ErrorCode::kOk);
  EXPECT_EQ(out, R"(a<b>\c)");

  out = "KEEP";
  EXPECT_EQ(SerDes::Serialize(out, table_, "single", ""), ErrorCode::kOk);
  EXPECT_EQ(out, "");

  EXPECT_EQ(SerDes::Serialize(out, table_, "dup"), ErrorCode::kOk);
  EXPECT_EQ(out, "first");
}

/**
 * ID: TC-SER-DES-005
 * Objective: Verify `SerDes::Deserialize()` extracts placeholders across
 *   middle, trailing, boundary (start/end), and single-placeholder templates.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"login"`, `"trailing"`, `"login2"`, and
 *      `"single"` with matching input strings.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and populate the output variables with
 *     the expected substrings.
 */
TEST_F(SerDesTest, DeserializePlaceholdersAtVariousPositionsReturnsOk) {
  std::string name;
  std::string ip;
  std::string id;

  EXPECT_EQ(
      SerDes::Deserialize(table_, "login",
                          "User Alex logged in from 192.168.1.1!", name, ip),
      ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");

  EXPECT_EQ(SerDes::Deserialize(table_, "trailing", "ID=12345", id),
            ErrorCode::kOk);
  EXPECT_EQ(id, "12345");

  EXPECT_EQ(SerDes::Deserialize(table_, "login2",
                                "Alex logged in from 192.168.1.2", name, ip),
            ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.2");

  EXPECT_EQ(SerDes::Deserialize(table_, "single", "Alex", name),
            ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

/**
 * ID: TC-SER-DES-006
 * Objective: Verify `SerDes::Deserialize()` matches escaped `\<` and `\>`
 *   literals alone, alongside placeholders, and wrapping a placeholder.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"comp1"`, `"comp2"`, `"esc_only"`, and
 *      `"esc_around_ph"` with matching inputs.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and extract the enclosed placeholder
 *     values accurately.
 */
TEST_F(SerDesTest, DeserializeEscapedAngleBracketsReturnsOk) {
  std::string num1;
  std::string num2;
  std::string name;

  EXPECT_EQ(SerDes::Deserialize(table_, "comp1", "15 is < 19", num1, num2),
            ErrorCode::kOk);
  EXPECT_EQ(num1, "15");
  EXPECT_EQ(num2, "19");

  EXPECT_EQ(SerDes::Deserialize(table_, "comp2", "20 is > 12", num1, num2),
            ErrorCode::kOk);
  EXPECT_EQ(num1, "20");
  EXPECT_EQ(num2, "12");

  EXPECT_EQ(SerDes::Deserialize(table_, "esc_only", "<tag>"), ErrorCode::kOk);

  EXPECT_EQ(SerDes::Deserialize(table_, "esc_around_ph", "<Alex>", name),
            ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

/**
 * ID: TC-SER-DES-007
 * Objective: Verify `SerDes::Deserialize()` handles literal-only templates,
 *   empty inputs, and splits on the first delimiter occurrence.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"ping"`, `"empty"`, and `"single"` with `""`
 *      (after pre-populating `name = "KEEP"`).
 *   2. Call `Deserialize()` on `"colon"` (`"<a>:<b>"`) with `"x:y:z"`.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk`, clearing `name` to `""` on empty
 *     input and extracting `a == "x"`, `b == "y:z"`.
 */
TEST_F(SerDesTest, DeserializeLiteralsEmptyValuesAndDelimiterMatching) {
  EXPECT_EQ(SerDes::Deserialize(table_, "ping", "PING"), ErrorCode::kOk);
  EXPECT_EQ(SerDes::Deserialize(table_, "empty", ""), ErrorCode::kOk);

  std::string name = "KEEP";
  EXPECT_EQ(SerDes::Deserialize(table_, "single", "", name), ErrorCode::kOk);
  EXPECT_EQ(name, "");

  std::string a;
  std::string b;
  EXPECT_EQ(SerDes::Deserialize(table_, "colon", "x:y:z", a, b),
            ErrorCode::kOk);
  EXPECT_EQ(a, "x");
  EXPECT_EQ(b, "y:z");
}

/**
 * ID: TC-SER-DES-008
 * Objective: Verify `SerDes::Serialize()` performs case-sensitive key lookups
 *   and returns `kKeyNotFound` for unknown keys.
 *
 * Steps:
 *   1. Call `Serialize()` with `"unknown_key"` and with wrong-case `"Single"`.
 *
 * Expected Value:
 *   - Both calls return `ErrorCode::kKeyNotFound`.
 */
TEST_F(SerDesTest, SerializeUnknownOrCaseMismatchedKeyReturnsKeyNotFound) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "unknown_key", "Alex"),
            ErrorCode::kKeyNotFound);
  EXPECT_EQ(SerDes::Serialize(out, table_, "Single", "Alex"),
            ErrorCode::kKeyNotFound);
}

/**
 * ID: TC-SER-DES-009
 * Objective: Verify `SerDes::Serialize()` rejects malformed placeholder
 *   delimiters (unclosed `<`, unopened `>`, and escaped `\<` with bare `>`).
 *
 * Steps:
 *   1. Call `Serialize()` on `"unclosed"`, `"Unopened"`, `"esc_open_ph"`, and
 *      `"esc_unclosed"`.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kInvalidFormat`.
 */
TEST_F(SerDesTest, SerializeMalformedBracketsReturnInvalidFormat) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "unclosed", "Alex"),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Serialize(out, table_, "Unopened", "Alex"),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Serialize(out, table_, "esc_open_ph", "Alex"),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Serialize(out, table_, "esc_unclosed", "Alex"),
            ErrorCode::kInvalidFormat);
}

/**
 * ID: TC-SER-DES-010
 * Objective: Verify `SerDes::Serialize()` detects when too few or too many
 *   arguments are passed relative to template placeholders.
 *
 * Steps:
 *   1. Call `Serialize()` on `"login"` with 1 arg, `"login"` with 3 args, and
 *      `"ping"` with 1 extra arg.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kMissingArgument` for missing args and
 *     `ErrorCode::kUnusedArgument` for extra args.
 */
TEST_F(SerDesTest, SerializeArgumentCountMismatchReturnsErrors) {
  std::string out;

  EXPECT_EQ(SerDes::Serialize(out, table_, "login", "Alex"),
            ErrorCode::kMissingArgument);
  EXPECT_EQ(
      SerDes::Serialize(out, table_, "login", "Alex", "192.168.1.1", "extra"),
      ErrorCode::kUnusedArgument);
  EXPECT_EQ(SerDes::Serialize(out, table_, "ping", "extra"),
            ErrorCode::kUnusedArgument);
}

/**
 * ID: TC-SER-DES-011
 * Objective: Verify `SerDes::Serialize()` leaves the output string untouched
 *   when serialization fails.
 *
 * Steps:
 *   1. Pre-populate `out` with `"KEEP"` and call `Serialize()` on malformed
 *      key `"esc_open_ph"`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kInvalidFormat` and preserves `out == "KEEP"`.
 */
TEST_F(SerDesTest, SerializeErrorLeavesOutUnchanged) {
  std::string out = "KEEP";
  EXPECT_EQ(SerDes::Serialize(out, table_, "esc_open_ph", "Alex"),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(out, "KEEP");
}

/**
 * ID: TC-SER-DES-012
 * Objective: Verify `SerDes::Deserialize()` returns `kKeyNotFound` when the
 *   requested template key does not exist in the table.
 *
 * Steps:
 *   1. Call `Deserialize()` with key `"unknown_key"`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kKeyNotFound`.
 */
TEST_F(SerDesTest, DeserializeKeyNotFoundReturnsKeyNotFound) {
  std::string name;
  std::string ip;
  EXPECT_EQ(
      SerDes::Deserialize(table_, "unknown_key",
                          "User Alex logged in from 192.168.1.1!", name, ip),
      ErrorCode::kKeyNotFound);
}

/**
 * ID: TC-SER-DES-013
 * Objective: Verify `SerDes::Deserialize()` returns `kMismatch` when input
 *   text fails to match leading literals, delimiters, trailing text, or
 *   escaped angle brackets.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"login"` with altered prefix, missing `"!"`,
 *      and trailing `" extra"`.
 *   2. Call `Deserialize()` on `"esc_only"` with `"tag"` and on `"comp2"`
 *      with `"20 is < 12"`.
 *
 * Expected Value:
 *   - All five calls return `ErrorCode::kMismatch`.
 */
TEST_F(SerDesTest, DeserializeTextMismatchReturnsMismatch) {
  std::string name;
  std::string ip;
  EXPECT_EQ(
      SerDes::Deserialize(table_, "login",
                          "Use Alex logged in from 192.168.1.1!", name, ip),
      ErrorCode::kMismatch);
  EXPECT_EQ(
      SerDes::Deserialize(table_, "login",
                          "User Alex logged in from 192.168.1.1", name, ip),
      ErrorCode::kMismatch);
  EXPECT_EQ(SerDes::Deserialize(table_, "login",
                                "User Alex logged in from 192.168.1.1! extra",
                                name, ip),
            ErrorCode::kMismatch);

  EXPECT_EQ(SerDes::Deserialize(table_, "esc_only", "tag"),
            ErrorCode::kMismatch);

  std::string num1;
  std::string num2;
  EXPECT_EQ(SerDes::Deserialize(table_, "comp2", "20 is < 12", num1, num2),
            ErrorCode::kMismatch);
}

/**
 * ID: TC-SER-DES-014
 * Objective: Verify `SerDes::Deserialize()` rejects malformed templates
 *   containing unclosed `<`, bare `>`, or adjacent unseparated placeholders.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"unclosed"`, `"Unopened"`, `"esc_open_ph"`,
 *      `"after_gt"`, and `"adjacent"`.
 *
 * Expected Value:
 *   - All five calls return `ErrorCode::kInvalidFormat`.
 */
TEST_F(SerDesTest, DeserializeMalformedTemplateReturnsInvalidFormat) {
  std::string a;
  std::string b;

  EXPECT_EQ(SerDes::Deserialize(table_, "unclosed", "User Alex logged in", a),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Deserialize(table_, "Unopened", "User Alex logged in", a),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Deserialize(table_, "esc_open_ph", "<name>", a),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(SerDes::Deserialize(table_, "after_gt", "x:>", a),
            ErrorCode::kInvalidFormat);
  EXPECT_EQ(
      SerDes::Deserialize(table_, "adjacent", "User Alex192.168.1.1", a, b),
      ErrorCode::kInvalidFormat);
}

/**
 * ID: TC-SER-DES-015
 * Objective: Verify `SerDes::Deserialize()` detects when too few or too many
 *   output arguments are passed relative to template placeholders.
 *
 * Steps:
 *   1. Call `Deserialize()` on `"login"` with 1 output var, `"login"` with 3
 *      output vars, and `"ping"` with 1 extra output var.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kMissingArgument` for missing outputs and
 *     `ErrorCode::kUnusedArgument` for extra outputs.
 */
TEST_F(SerDesTest, DeserializeArgumentCountMismatchReturnsErrors) {
  std::string name;
  std::string ip;
  std::string extra;

  EXPECT_EQ(SerDes::Deserialize(table_, "login",
                                "User Alex logged in from 192.168.1.1!", name),
            ErrorCode::kMissingArgument);
  EXPECT_EQ(SerDes::Deserialize(table_, "login",
                                "User Alex logged in from 192.168.1.1!", name,
                                ip, extra),
            ErrorCode::kUnusedArgument);
  EXPECT_EQ(SerDes::Deserialize(table_, "ping", "PING", extra),
            ErrorCode::kUnusedArgument);
}

/**
 * ID: TC-SER-DES-016
 * Objective: Verify `SerDes::Serialize()` followed by `SerDes::Deserialize()`
 *   recovers both plain values and values containing `<`, `>`, and `\` intact.
 *
 * Steps:
 *   1. Serialize and deserialize `"login"` with `("Alex", "192.168.1.1")`.
 *   2. Serialize and deserialize `"login"` with `("a<b>", R"(c\d)")`.
 *
 * Expected Value:
 *   - Both round trips return `ErrorCode::kOk` and recover the exact original
 *     argument strings.
 */
TEST_F(SerDesTest, RoundTripPreservesPlainAndSpecialCharacterValues) {
  std::string text;
  std::string name;
  std::string ip;

  ASSERT_EQ(SerDes::Serialize(text, table_, "login", "Alex", "192.168.1.1"),
            ErrorCode::kOk);
  EXPECT_EQ(SerDes::Deserialize(table_, "login", text, name, ip),
            ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");

  ASSERT_EQ(SerDes::Serialize(text, table_, "login", "a<b>", R"(c\d)"),
            ErrorCode::kOk);
  EXPECT_EQ(SerDes::Deserialize(table_, "login", text, name, ip),
            ErrorCode::kOk);
  EXPECT_EQ(name, "a<b>");
  EXPECT_EQ(ip, R"(c\d)");
}
