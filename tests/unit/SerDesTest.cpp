#include <gtest/gtest.h>

#include <array>
#include <string>
#include <string_view>

#include "utils/SerDes.hpp"

using stfuzz::utils::ErrorCode;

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
// -----------------------------Happy Path Tests-----------------------------
// -------------Serializer-------------

// Test case for Serialize with valid input
TEST_F(SerDesTest, Serialize_ValidInput_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex",
                                                 "192.168.1.1");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "User Alex logged in from 192.168.1.1!");
}

TEST_F(SerDesTest, Serialize_trailing_ReturnsOk) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "trailing", "12345");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "ID=12345");
}
TEST_F(SerDesTest, Serialize_withSpecialCharacters_ReturnsOk) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "comp1", "15", "19");

  std::string out1;
  auto status1 =
      stfuzz::utils::SerDes::Serialize(out1, table_, "comp2", "20", "12");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "15 is < 19");
  EXPECT_EQ(status1, ErrorCode::kOk);
  EXPECT_EQ(out1, "20 is > 12");
}

TEST_F(SerDesTest, Serialize_EscapedBrackets_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "esc_only");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "<tag>");
}

TEST_F(SerDesTest, Serialize_EscapedBracketsAroundPlaceholder_ReturnsOk) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_around_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "<Alex>");
}

// -------------Deserializer-------------
TEST_F(SerDesTest, Deserialize_validInput_ReturnsOk) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name, ip);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");
}

TEST_F(SerDesTest, Deserialize_trailing_ReturnsOk) {
  std::string id;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "trailing", "ID=12345", id);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(id, "12345");
}

TEST_F(SerDesTest, Deserialize_withSpecialCharacters_ReturnsOk) {
  std::string num1, num2;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "comp1",
                                                   "15 is < 19", num1, num2);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(num1, "15");
  EXPECT_EQ(num2, "19");

  std::string num3, num4;
  auto status1 = stfuzz::utils::SerDes::Deserialize(table_, "comp2",
                                                    "20 is > 12", num3, num4);
  EXPECT_EQ(status1, ErrorCode::kOk);
  EXPECT_EQ(num3, "20");
  EXPECT_EQ(num4, "12");
}

TEST_F(SerDesTest, Deserialize_EscapedBrackets_ReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_only", "<tag>");

  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, Deserialize_EscapedBracketsAroundPlaceholder_ReturnsOk) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_around_ph",
                                                   "<Alex>", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

// -----------------------------Error Path Tests-----------------------------
// -------------Serializer-------------
TEST_F(SerDesTest, Serialize_KeyNotFound_Returns) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "unknown_key", "Alex");

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

TEST_F(SerDesTest, Serialize_InvalidFormat_Returns) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "unclosed", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Serialize_MissingArgument_Returns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex");

  EXPECT_EQ(status, ErrorCode::kMissingArgument);
}

TEST_F(SerDesTest, Serialize_UnusedArgument_Returns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex",
                                                 "192.168.1.1", "extra");

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, Serialize_EscapedOpenThenBareClose_InvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_open_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Serialize_EscapedOpenThenUnclosed_InvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_unclosed", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Serialize_Error_LeavesOutUnchanged) {
  std::string out = "KEEP";
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_open_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
  EXPECT_EQ(out, "KEEP");
}

// -------------Deserializer-------------
TEST_F(SerDesTest, Deserialize_KeyNotFound_Returns) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "unknown_key", "User Alex logged in from 192.168.1.1!", name, ip);

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

TEST_F(SerDesTest, Deserialize_Mismatch_First_Returns) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "Use Alex logged in from 192.168.1.1!", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, Deserialize_Missing_Delimeter_Returns) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, Deserialize_MisMatch_Last_Returns) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1! extra", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, Deserialize_InvalidFormat_Returns) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "unclosed",
                                                   "User Alex logged in", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}
TEST_F(SerDesTest, Deserialize_MissingArgument_Returns) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name);

  EXPECT_EQ(status, ErrorCode::kMissingArgument);
}
TEST_F(SerDesTest, Deserialize_InvalidFormat_Adjacent_Returns) {
  std::string name, ip, extra;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "adjacent", "User Alex192.168.1.1", name, ip);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Deserialize_UnusedArgument_Returns) {
  std::string name, ip, extra;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name, ip,
      extra);

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, Deserialize_EscapedOpenThenBareClose_InvalidFormat) {
  std::string name;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "esc_open_ph", "<name>", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Deserialize_BareCloseInFollowingLiteral_InvalidFormat) {
  std::string a;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "after_gt", "x:>", a);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Deserialize_EscapedBracketsMissingInText_Mismatch) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_only", "tag");

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, Deserialize_WrongEscapedBracketInText_Mismatch) {
  std::string num1, num2;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "comp2",
                                                   "20 is < 12", num1, num2);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

// -----------------------------Edge Case Tests-----------------------------
// -------------Serializer-------------
TEST_F(SerDesTest, Serialize_LiteralOnly_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "ping");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "PING");
}

TEST_F(SerDesTest, Serialize_ExtraArguments_Returns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "ping", "extra");

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, Serialize_Unopened_ReturnsInvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "Unopened", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Serialize_empty_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "empty");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "");
}

TEST_F(SerDesTest, Serialize_First_Last_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login2", "Alex",
                                                 "192.168.1.2");
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "Alex logged in from 192.168.1.2");
}

TEST_F(SerDesTest, Serialize_Single_ReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "single", "Alex");
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "Alex");
}

TEST_F(SerDesTest, Serialize_BackslashBeforeOtherChar_KeptAsLiteral) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "bs_normal");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(a\b)");
}

TEST_F(SerDesTest, Serialize_TrailingBackslash_KeptAsLiteral) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "trail_bs");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(abc\)");
}

TEST_F(SerDesTest, Serialize_ArgWithSpecialCharacters_InsertedAsIs) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "single", R"(a<b>\c)");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(a<b>\c)");
}

TEST_F(SerDesTest, Serialize_EmptyArg_ReturnsOk) {
  std::string out = "KEEP";
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "single", "");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "");
}

TEST_F(SerDesTest, Serialize_DuplicateKey_FirstEntryWins) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "dup");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "first");
}

TEST_F(SerDesTest, Serialize_KeyIsCaseSensitive_KeyNotFound) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "Single", "Alex");

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

// -------------Deserializer-------------
TEST_F(SerDesTest, Deserialize_LiteralOnly_ReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "ping", "PING");
  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, Deserialize_Empty_ReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "empty", "");
  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, Deserialize_ExtraArguments_Returns) {
  std::string extra;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "ping", "PING", extra);

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, Deserialize_Unopened_ReturnsInvalidFormat) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "Unopened",
                                                   "User Alex logged in", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, Deserialize_First_Last_ReturnsOk) {
  std::string name, ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login2", "Alex logged in from 192.168.1.2", name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.2");
}

TEST_F(SerDesTest, Deserialize_Single_ReturnsOk) {
  std::string name;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "single", "Alex", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

TEST_F(SerDesTest, Deserialize_EmptyValue_ReturnsOk) {
  std::string name = "KEEP";
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "single", "", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "");
}

TEST_F(SerDesTest, Deserialize_DelimiterInsideValue_FirstMatchWins) {
  std::string a, b;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "colon", "x:y:z", a, b);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(a, "x");
  EXPECT_EQ(b, "y:z");
}

// -----------------------------Round Trip Tests-----------------------------
TEST_F(SerDesTest, RoundTrip_ValidInput_ReturnsSameValues) {
  std::string text;
  ASSERT_EQ(stfuzz::utils::SerDes::Serialize(text, table_, "login", "Alex",
                                             "192.168.1.1"),
            ErrorCode::kOk);

  std::string name, ip;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "login", text, name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");
}

TEST_F(SerDesTest, RoundTrip_ValuesWithBrackets_ReturnsSameValues) {
  std::string text;
  ASSERT_EQ(
      stfuzz::utils::SerDes::Serialize(text, table_, "login", "a<b>", R"(c\d)"),
      ErrorCode::kOk);

  std::string name, ip;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "login", text, name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "a<b>");
  EXPECT_EQ(ip, R"(c\d)");
}
