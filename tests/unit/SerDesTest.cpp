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
TEST_F(SerDesTest, SerializeValidInputReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex",
                                                 "192.168.1.1");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "User Alex logged in from 192.168.1.1!");
}

TEST_F(SerDesTest, SerializeTrailingReturnsOk) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "trailing", "12345");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "ID=12345");
}

TEST_F(SerDesTest, SerializeWithSpecialCharactersReturnsOk) {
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

TEST_F(SerDesTest, SerializeEscapedBracketsReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "esc_only");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "<tag>");
}

TEST_F(SerDesTest, SerializeEscapedBracketsAroundPlaceholderReturnsOk) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_around_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "<Alex>");
}

// -------------Deserializer-------------
TEST_F(SerDesTest, DeserializeValidInputReturnsOk) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name, ip);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");
}

TEST_F(SerDesTest, DeserializeTrailingReturnsOk) {
  std::string id;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "trailing", "ID=12345", id);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(id, "12345");
}

TEST_F(SerDesTest, DeserializeWithSpecialCharactersReturnsOk) {
  std::string num1;
  std::string num2;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "comp1",
                                                   "15 is < 19", num1, num2);
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(num1, "15");
  EXPECT_EQ(num2, "19");

  std::string num3;
  std::string num4;
  auto status1 = stfuzz::utils::SerDes::Deserialize(table_, "comp2",
                                                    "20 is > 12", num3, num4);
  EXPECT_EQ(status1, ErrorCode::kOk);
  EXPECT_EQ(num3, "20");
  EXPECT_EQ(num4, "12");
}

TEST_F(SerDesTest, DeserializeEscapedBracketsReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_only", "<tag>");

  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, DeserializeEscapedBracketsAroundPlaceholderReturnsOk) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_around_ph",
                                                   "<Alex>", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

// -----------------------------Error Path Tests-----------------------------
// -------------Serializer-------------
TEST_F(SerDesTest, SerializeKeyNotFoundReturns) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "unknown_key", "Alex");

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

TEST_F(SerDesTest, SerializeInvalidFormatReturns) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "unclosed", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, SerializeMissingArgumentReturns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex");

  EXPECT_EQ(status, ErrorCode::kMissingArgument);
}

TEST_F(SerDesTest, SerializeUnusedArgumentReturns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login", "Alex",
                                                 "192.168.1.1", "extra");

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, SerializeEscapedOpenThenBareCloseInvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_open_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, SerializeEscapedOpenThenUnclosedInvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_unclosed", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, SerializeErrorLeavesOutUnchanged) {
  std::string out = "KEEP";
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "esc_open_ph", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
  EXPECT_EQ(out, "KEEP");
}

// -------------Deserializer-------------
TEST_F(SerDesTest, DeserializeKeyNotFoundReturns) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "unknown_key", "User Alex logged in from 192.168.1.1!", name, ip);

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

TEST_F(SerDesTest, DeserializeMismatchFirstReturns) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "Use Alex logged in from 192.168.1.1!", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, DeserializeMissingDelimiterReturns) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, DeserializeMismatchLastReturns) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1! extra", name, ip);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, DeserializeInvalidFormatReturns) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "unclosed",
                                                   "User Alex logged in", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, DeserializeMissingArgumentReturns) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name);

  EXPECT_EQ(status, ErrorCode::kMissingArgument);
}

TEST_F(SerDesTest, DeserializeInvalidFormatAdjacentReturns) {
  std::string name;
  std::string ip;
  std::string extra;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "adjacent", "User Alex192.168.1.1", name, ip);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, DeserializeUnusedArgumentReturns) {
  std::string name;
  std::string ip;
  std::string extra;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login", "User Alex logged in from 192.168.1.1!", name, ip,
      extra);

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, DeserializeEscapedOpenThenBareCloseInvalidFormat) {
  std::string name;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "esc_open_ph", "<name>", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, DeserializeBareCloseInFollowingLiteralInvalidFormat) {
  std::string a;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "after_gt", "x:>", a);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, DeserializeEscapedBracketsMissingInTextMismatch) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "esc_only", "tag");

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

TEST_F(SerDesTest, DeserializeWrongEscapedBracketInTextMismatch) {
  std::string num1;
  std::string num2;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "comp2",
                                                   "20 is < 12", num1, num2);

  EXPECT_EQ(status, ErrorCode::kMismatch);
}

// -----------------------------Edge Case Tests-----------------------------
// -------------Serializer-------------
TEST_F(SerDesTest, SerializeLiteralOnlyReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "ping");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "PING");
}

TEST_F(SerDesTest, SerializeExtraArgumentsReturns) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "ping", "extra");

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, SerializeUnopenedReturnsInvalidFormat) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "Unopened", "Alex");

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, SerializeEmptyReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "empty");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "");
}

TEST_F(SerDesTest, SerializeFirstLastReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "login2", "Alex",
                                                 "192.168.1.2");
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "Alex logged in from 192.168.1.2");
}

TEST_F(SerDesTest, SerializeSingleReturnsOk) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "single", "Alex");
  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "Alex");
}

TEST_F(SerDesTest, SerializeBackslashBeforeOtherCharKeptAsLiteral) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "bs_normal");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(a\b)");
}

TEST_F(SerDesTest, SerializeTrailingBackslashKeptAsLiteral) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "trail_bs");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(abc\)");
}

TEST_F(SerDesTest, SerializeArgWithSpecialCharactersInsertedAsIs) {
  std::string out;
  auto status =
      stfuzz::utils::SerDes::Serialize(out, table_, "single", R"(a<b>\c)");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, R"(a<b>\c)");
}

TEST_F(SerDesTest, SerializeEmptyArgReturnsOk) {
  std::string out = "KEEP";
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "single", "");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "");
}

TEST_F(SerDesTest, SerializeDuplicateKeyFirstEntryWins) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "dup");

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(out, "first");
}

TEST_F(SerDesTest, SerializeKeyIsCaseSensitiveKeyNotFound) {
  std::string out;
  auto status = stfuzz::utils::SerDes::Serialize(out, table_, "Single", "Alex");

  EXPECT_EQ(status, ErrorCode::kKeyNotFound);
}

// -------------Deserializer-------------
TEST_F(SerDesTest, DeserializeLiteralOnlyReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "ping", "PING");
  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, DeserializeEmptyReturnsOk) {
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "empty", "");
  EXPECT_EQ(status, ErrorCode::kOk);
}

TEST_F(SerDesTest, DeserializeExtraArgumentsReturns) {
  std::string extra;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "ping", "PING", extra);

  EXPECT_EQ(status, ErrorCode::kUnusedArgument);
}

TEST_F(SerDesTest, DeserializeUnopenedReturnsInvalidFormat) {
  std::string name;
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "Unopened",
                                                   "User Alex logged in", name);

  EXPECT_EQ(status, ErrorCode::kInvalidFormat);
}

TEST_F(SerDesTest, DeserializeFirstLastReturnsOk) {
  std::string name;
  std::string ip;
  auto status = stfuzz::utils::SerDes::Deserialize(
      table_, "login2", "Alex logged in from 192.168.1.2", name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.2");
}

TEST_F(SerDesTest, DeserializeSingleReturnsOk) {
  std::string name;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "single", "Alex", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
}

TEST_F(SerDesTest, DeserializeEmptyValueReturnsOk) {
  std::string name = "KEEP";
  auto status = stfuzz::utils::SerDes::Deserialize(table_, "single", "", name);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "");
}

TEST_F(SerDesTest, DeserializeDelimiterInsideValueFirstMatchWins) {
  std::string a;
  std::string b;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "colon", "x:y:z", a, b);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(a, "x");
  EXPECT_EQ(b, "y:z");
}

// -----------------------------Round Trip Tests-----------------------------
TEST_F(SerDesTest, RoundTripValidInputReturnsSameValues) {
  std::string text;
  ASSERT_EQ(stfuzz::utils::SerDes::Serialize(text, table_, "login", "Alex",
                                             "192.168.1.1"),
            ErrorCode::kOk);

  std::string name;
  std::string ip;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "login", text, name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "Alex");
  EXPECT_EQ(ip, "192.168.1.1");
}

TEST_F(SerDesTest, RoundTripValuesWithBracketsReturnsSameValues) {
  std::string text;
  ASSERT_EQ(
      stfuzz::utils::SerDes::Serialize(text, table_, "login", "a<b>", R"(c\d)"),
      ErrorCode::kOk);

  std::string name;
  std::string ip;
  auto status =
      stfuzz::utils::SerDes::Deserialize(table_, "login", text, name, ip);

  EXPECT_EQ(status, ErrorCode::kOk);
  EXPECT_EQ(name, "a<b>");
  EXPECT_EQ(ip, R"(c\d)");
}
