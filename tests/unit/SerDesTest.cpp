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

  const std::array<Entry, 11> table_{{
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
