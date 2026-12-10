#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <type_traits>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {
namespace {

using stfuzz::utils::ErrorCode;

static_assert(std::is_base_of_v<IAdaptor, InjectorController>);
static_assert(std::is_convertible_v<InjectorController*, IAdaptor*>);

static_assert(std::is_abstract_v<IAdaptor>);
static_assert(!std::is_abstract_v<InjectorController>);

static_assert(std::has_virtual_destructor_v<IAdaptor>);

using SendSignature = ErrorCode (IAdaptor::*)(const AdaptorMessage&);
using SetMessageHandlerSignature = ErrorCode (IAdaptor::*)(MessageHandler);

static_assert(std::is_same_v<decltype(&IAdaptor::Send), SendSignature>);

static_assert(std::is_same_v<decltype(&IAdaptor::SetMessageHandler),
                             SetMessageHandlerSignature>);

static_assert(std::is_same_v<decltype(AdaptorMessage::code), ErrorCode>);

static_assert(std::is_same_v<decltype(AdaptorMessage::data), AdaptorPayload>);

static_assert(
    std::is_same_v<MessageHandler, std::function<void(const AdaptorMessage&)>>);

static_assert(std::is_constructible_v<InjectorController, const IAdaptorConfig&,
                                      device_manager::ISerialLink&>);

class DummySerialLink final : public device_manager::ISerialLink {
 public:
  void Attach(void* /*handle*/) override {}
  void Detach(void* /*handle*/) override {}

  ErrorCode Send(device_manager::DeviceRole /*role*/,
                 const std::string& /*frame*/) override {
    return ErrorCode::kNotSupportedFunctionality;
  }
};

class InjectorControllerInterfaceTest : public ::testing::Test {
 protected:
  const InjectorConfig config_{Device::kStm32wb55, Protocol::kIeee802154};

  DummySerialLink link_;

  std::vector<AdaptorMessage> received_;

  InjectorController controller_{config_, link_};

  IAdaptor& adaptor_ = controller_;
};

TEST_F(InjectorControllerInterfaceTest,
       ImplementationDeliversMessageThroughInterface) {
  ASSERT_EQ(adaptor_.SetMessageHandler([this](const AdaptorMessage& message) {
    received_.push_back(message);
  }),
            ErrorCode::kOk);

  controller_.Update(device_manager::FrameDirection::kReceived,
                     device_manager::DeviceRole::kInjector,
                     "INTERFACE_TEST_FRAME");

  ASSERT_EQ(received_.size(), 1U);

  EXPECT_EQ(received_.front().code, ErrorCode::kOk);

  EXPECT_EQ(received_.front().data,
            AdaptorPayload{std::string("INTERFACE_TEST_FRAME")});
}

TEST_F(InjectorControllerInterfaceTest,
       RejectedHandlerPreservesExistingHandler) {
  ASSERT_EQ(adaptor_.SetMessageHandler([this](const AdaptorMessage& message) {
    received_.push_back(message);
  }),
            ErrorCode::kOk);

  EXPECT_EQ(adaptor_.SetMessageHandler(MessageHandler{}),
            ErrorCode::kCallbackNotSet);

  controller_.Update(device_manager::FrameDirection::kReceived,
                     device_manager::DeviceRole::kInjector,
                     "FRAME_AFTER_REJECTED_HANDLER");

  ASSERT_EQ(received_.size(), 1U);

  EXPECT_EQ(received_.front().code, ErrorCode::kOk);

  EXPECT_EQ(received_.front().data,
            AdaptorPayload{std::string("FRAME_AFTER_REJECTED_HANDLER")});
}

TEST(AdaptorHandlerInterfaceTest, HandlersAreIndependentBetweenInstances) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  DummySerialLink link;

  std::vector<AdaptorMessage> received_a;
  std::vector<AdaptorMessage> received_b;

  InjectorController controller_a(config, link);
  InjectorController controller_b(config, link);

  IAdaptor& adaptor_a = controller_a;
  IAdaptor& adaptor_b = controller_b;

  ASSERT_EQ(
      adaptor_a.SetMessageHandler([&received_a](const AdaptorMessage& message) {
        received_a.push_back(message);
      }),
      ErrorCode::kOk);

  ASSERT_EQ(
      adaptor_b.SetMessageHandler([&received_b](const AdaptorMessage& message) {
        received_b.push_back(message);
      }),
      ErrorCode::kOk);

  controller_a.Update(device_manager::FrameDirection::kReceived,
                      device_manager::DeviceRole::kInjector, "FRAME_A");

  ASSERT_EQ(received_a.size(), 1U);
  EXPECT_TRUE(received_b.empty());

  controller_b.Update(device_manager::FrameDirection::kReceived,
                      device_manager::DeviceRole::kInjector, "FRAME_B");

  ASSERT_EQ(received_a.size(), 1U);
  ASSERT_EQ(received_b.size(), 1U);

  EXPECT_EQ(received_a.front().code, ErrorCode::kOk);
  EXPECT_EQ(received_b.front().code, ErrorCode::kOk);

  EXPECT_EQ(received_a.front().data, AdaptorPayload{std::string("FRAME_A")});

  EXPECT_EQ(received_b.front().data, AdaptorPayload{std::string("FRAME_B")});
}

}  // namespace
}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
