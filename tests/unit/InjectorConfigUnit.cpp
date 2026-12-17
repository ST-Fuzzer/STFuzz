/**
 * File: InjectorConfigUnit.cpp
 * Test Suite: `InjectorConfigTest`
 * Target: `stfuzz::core::adaptor::injector::InjectorConfig`
 * Description: Unit tests verifying `InjectorConfig` default table loading
 *   upon initialization, parameter insertion and overwriting, empty-key
 *   rejection, and missing-key lookup error handling.
 */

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

/**
 * ID: TC-INJ-CFG-001
 * Objective: Verify that `InjectorConfig` loads all default common and
 *   protocol-specific entries upon initialization.
 *
 * Steps:
 *   1. Initialize `InjectorConfig` with `Device::kStm32wb55` and
 *      `Protocol::kIeee802154`.
 *   2. Compare `Entries().size()` against the combined count of common and
 *      IEEE 802.15.4 static tables.
 *   3. Call `GetValue()` for every key in both static tables.
 *
 * Expected Value:
 *   - `Entries().size()` equals the sum of common and IEEE 802.15.4 entries.
 *   - `GetValue()` returns `ErrorCode::kOk` and the exact configured string
 *     for every key.
 */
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

/**
 * ID: TC-INJ-CFG-002
 * Objective: Verify that `SetParameter()` inserts a new key-value pair and
 *   overwrites an existing default key.
 *
 * Steps:
 *   1. Instantiate `InjectorConfig` with `Device::kStm32wb55` and
 *      `Protocol::kIeee802154`.
 *   2. Call `SetParameter()` with a new key (`"test_custom_key"`) and value
 *      (`"initial_val"`), then query it via `HasKey()` and `GetValue()`.
 *   3. Call `SetParameter()` on an existing default key with a new value
 *      (`"updated_val"`), then query it via `GetValue()`.
 *
 * Expected Value:
 *   - `SetParameter()` returns `ErrorCode::kOk` in both cases.
 *   - `HasKey()` returns `true` for the inserted key, and `GetValue()` returns
 *     `"initial_val"` then `"updated_val"` respectively.
 */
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

/**
 * ID: TC-INJ-CFG-003
 * Objective: Verify that `SetParameter()` rejects an empty key without
 *   modifying existing configuration entries.
 *
 * Steps:
 *   1. Instantiate `InjectorConfig` and record the initial `Entries().size()`.
 *   2. Call `SetParameter()` with an empty string (`""`) as the key and a
 *      non-empty value.
 *   3. Re-check `Entries().size()` after the failed call.
 *
 * Expected Value:
 *   - `SetParameter()` returns `ErrorCode::kInvalidArgument`.
 *   - `Entries().size()` remains unchanged.
 */
TEST(InjectorConfigTest, SetParameterRejectsEmptyKey) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  const auto initial_size = config.Entries().size();

  EXPECT_EQ(config.SetParameter("", "some_value"), ErrorCode::kInvalidArgument);
  EXPECT_EQ(config.Entries().size(), initial_size);
}

/**
 * ID: TC-INJ-CFG-004
 * Objective: Verify that `GetValue()` returns an error for a missing key
 *   without overwriting the caller's output string.
 *
 * Steps:
 *   1. Instantiate `InjectorConfig` and verify `HasKey("non_existent_key")` is
 *      `false`.
 *   2. Initialize an output string variable to `"unchanged"`.
 *   3. Call `GetValue()` with `"non_existent_key"`.
 *
 * Expected Value:
 *   - `GetValue()` returns `ErrorCode::kConfigKeyNotFound`.
 *   - The output string remains `"unchanged"`.
 */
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
