#include <gtest/gtest.h>

#include <string>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/data/Entry.hpp"
#include "core/adaptor/injector/data/stm32wb55/Common.hpp"
#include "core/adaptor/injector/data/stm32wb55/Ieee802154.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {
namespace {

using stfuzz::utils::ErrorCode;

/* Happy Paths */

TEST(InjectorConfigTest, LoadsAllConfiguredEntries) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  EXPECT_EQ(config.Entries().size(),
            data::stm32wb55::common::kEntries.size() +
                data::stm32wb55::ieee802154::kEntries.size());

  std::string value;
  for (const auto& entry : data::stm32wb55::common::kEntries) {
    EXPECT_EQ(config.GetValue(value, std::string(entry.key)), ErrorCode::kOk);
    EXPECT_EQ(value, entry.value);
  }

  for (const auto& entry : data::stm32wb55::ieee802154::kEntries) {
    EXPECT_EQ(config.GetValue(value, std::string(entry.key)), ErrorCode::kOk);
    EXPECT_EQ(value, entry.value);
  }
}

TEST(InjectorConfigTest, SetParameterInsertsAndOverwritesValues) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  ASSERT_EQ(config.SetParameter("test_custom_key", "initial_val"),
            ErrorCode::kOk);
  ASSERT_TRUE(config.HasKey("test_custom_key"));

  std::string value;
  EXPECT_EQ(config.GetValue(value, "test_custom_key"), ErrorCode::kOk);
  EXPECT_EQ(value, "initial_val");

  const std::string default_key(data::stm32wb55::common::kEntries.front().key);
  ASSERT_EQ(config.SetParameter(default_key, "updated_val"), ErrorCode::kOk);
  EXPECT_EQ(config.GetValue(value, default_key), ErrorCode::kOk);
  EXPECT_EQ(value, "updated_val");
}

/* Error Paths */

TEST(InjectorConfigTest, SetParameterRejectsEmptyKey) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  const auto initial_size = config.Entries().size();

  EXPECT_EQ(config.SetParameter("", "some_value"), ErrorCode::kInvalidArgument);
  EXPECT_EQ(config.Entries().size(), initial_size);
}

TEST(InjectorConfigTest, GetValueReturnsNotFoundAndPreservesOutput) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  EXPECT_FALSE(config.HasKey("non_existent_key"));

  std::string value = "unchanged";
  EXPECT_EQ(config.GetValue(value, "non_existent_key"),
            ErrorCode::kConfigKeyNotFound);
  EXPECT_EQ(value, "unchanged");
}

}  // namespace
}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
