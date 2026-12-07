#include <gtest/gtest.h>

#include <string>
#include <type_traits>
#include <unordered_map>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace {

using stfuzz::utils::ErrorCode;

static_assert(std::is_base_of_v<IAdaptorConfig, InjectorConfig>);
static_assert(std::is_convertible_v<InjectorConfig*, IAdaptorConfig*>);

static_assert(std::is_abstract_v<IAdaptorConfig>);
static_assert(!std::is_abstract_v<InjectorConfig>);

static_assert(std::has_virtual_destructor_v<IAdaptorConfig>);

using SetParameterSignature = ErrorCode (IAdaptorConfig::*)(const std::string&,
                                                            const std::string&);

using HasKeySignature = bool (IAdaptorConfig::*)(const std::string&) const;

using GetValueSignature =
    ErrorCode (IAdaptorConfig::*)(std::string&, const std::string&) const;

using EntriesSignature = const ConfigMap& (IAdaptorConfig::*)() const;

static_assert(std::is_same_v<decltype(&IAdaptorConfig::SetParameter),
                             SetParameterSignature>);

static_assert(
    std::is_same_v<decltype(&IAdaptorConfig::HasKey), HasKeySignature>);

static_assert(
    std::is_same_v<decltype(&IAdaptorConfig::GetValue), GetValueSignature>);

static_assert(
    std::is_same_v<decltype(&IAdaptorConfig::Entries), EntriesSignature>);

static_assert(
    std::is_same_v<ConfigMap, std::unordered_map<std::string, std::string>>);

class InjectorConfigInterfaceTest : public ::testing::Test {
 protected:
  InjectorConfig config_{Device::kStm32wb55, Protocol::kIeee802154};

  IAdaptorConfig& adaptor_config_ = config_;

  const IAdaptorConfig& read_only_config_ = config_;
};

TEST_F(InjectorConfigInterfaceTest,
       ConfigurationMethodsMaintainConsistentState) {
  const std::string key = "interface_test_key";
  std::string value;

  ASSERT_FALSE(read_only_config_.HasKey(key));

  ASSERT_EQ(adaptor_config_.SetParameter(key, "value_1"), ErrorCode::kOk);

  EXPECT_TRUE(read_only_config_.HasKey(key));

  ASSERT_EQ(read_only_config_.GetValue(value, key), ErrorCode::kOk);

  EXPECT_EQ(value, "value_1");

  ASSERT_EQ(read_only_config_.Entries().count(key), 1U);
  EXPECT_EQ(read_only_config_.Entries().at(key), "value_1");

  ASSERT_EQ(adaptor_config_.SetParameter(key, "value_2"), ErrorCode::kOk);

  EXPECT_TRUE(read_only_config_.HasKey(key));

  ASSERT_EQ(read_only_config_.GetValue(value, key), ErrorCode::kOk);

  EXPECT_EQ(value, "value_2");

  ASSERT_EQ(read_only_config_.Entries().count(key), 1U);
  EXPECT_EQ(read_only_config_.Entries().at(key), "value_2");
}

TEST_F(InjectorConfigInterfaceTest, RejectedParameterPreservesConfiguration) {
  ASSERT_EQ(adaptor_config_.SetParameter("interface_test_key", "valid_value"),
            ErrorCode::kOk);

  const ConfigMap before = read_only_config_.Entries();

  EXPECT_EQ(adaptor_config_.SetParameter("", "invalid_value"),
            ErrorCode::kInvalidArgument);

  EXPECT_EQ(read_only_config_.Entries(), before);
}

TEST(AdaptorConfigStateInterfaceTest,
     ConfigurationIsIndependentBetweenInstances) {
  InjectorConfig config_a(Device::kStm32wb55, Protocol::kIeee802154);

  InjectorConfig config_b(Device::kStm32wb55, Protocol::kIeee802154);

  IAdaptorConfig& adaptor_a = config_a;
  IAdaptorConfig& adaptor_b = config_b;

  const std::string key = "interface_test_key";

  ASSERT_FALSE(adaptor_a.HasKey(key));
  ASSERT_FALSE(adaptor_b.HasKey(key));

  ASSERT_EQ(adaptor_a.SetParameter(key, "value_a"), ErrorCode::kOk);

  EXPECT_FALSE(adaptor_b.HasKey(key));

  ASSERT_EQ(adaptor_b.SetParameter(key, "value_b"), ErrorCode::kOk);

  std::string value_a;
  std::string value_b;

  ASSERT_EQ(adaptor_a.GetValue(value_a, key), ErrorCode::kOk);
  ASSERT_EQ(adaptor_b.GetValue(value_b, key), ErrorCode::kOk);

  EXPECT_EQ(value_a, "value_a");
  EXPECT_EQ(value_b, "value_b");

  ASSERT_EQ(adaptor_a.SetParameter(key, "updated_a"), ErrorCode::kOk);

  ASSERT_EQ(adaptor_a.GetValue(value_a, key), ErrorCode::kOk);
  ASSERT_EQ(adaptor_b.GetValue(value_b, key), ErrorCode::kOk);

  EXPECT_EQ(value_a, "updated_a");
  EXPECT_EQ(value_b, "value_b");
}

}  // namespace
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
