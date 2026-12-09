#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace injector {
namespace {

using stfuzz::utils::ErrorCode;

class FakeSerialLink final : public device_manager::ISerialLink {
 public:
  void Attach(void* /*handle*/) override {}
  void Detach(void* /*handle*/) override {}

  ErrorCode Send(device_manager::DeviceRole role,
                 const std::string& frame) override {
    sent_roles.push_back(role);
    written_frames.push_back(frame);
    return write_result;
  }

  ErrorCode Receive(device_manager::DeviceRole /*role*/,
                    std::string* /*frame*/) override {
    return ErrorCode::kOk;
  }

  void EmitFrame(device_manager::FrameDirection direction,
                 device_manager::DeviceRole role, const std::string& frame) {
    NotifyFrame(direction, role, frame);
  }

  ErrorCode write_result = ErrorCode::kOk;
  std::vector<device_manager::DeviceRole> sent_roles;
  std::vector<std::string> written_frames;
};

/* Happy Paths */

TEST(InjectorControllerTest, SubscribesAndUnsubscribesFromSerialLinkLifecycle) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  int received_count = 0;

  {
    InjectorController controller(config, link);
    ASSERT_EQ(controller.SetMessageHandler(
                  [&](const AdaptorMessage&) { ++received_count; }),
              ErrorCode::kOk);

    link.EmitFrame(device_manager::FrameDirection::kReceived,
                   device_manager::DeviceRole::kInjector, "PING");
    EXPECT_EQ(received_count, 1);
  }  // ~InjectorController() unsubscribes from link here

  link.EmitFrame(device_manager::FrameDirection::kReceived,
                 device_manager::DeviceRole::kInjector, "PING_AFTER_DESTROY");
  EXPECT_EQ(received_count, 1);
}

TEST(InjectorControllerTest, SendRawStringForwardsDirectlyToSerialLink) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  AdaptorMessage message;
  message.code = ErrorCode::kOk;
  message.data = std::string("RAW_TEST_FRAME");

  EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
  ASSERT_EQ(link.written_frames.size(), 1U);
  EXPECT_EQ(link.written_frames.front(), "RAW_TEST_FRAME");
  EXPECT_EQ(link.sent_roles.front(), device_manager::DeviceRole::kInjector);
}

TEST(InjectorControllerTest, SendConfigMapSerializesWithZeroToThreeArgs) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(config.SetParameter("test_cmd_0", "CMD0"), ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("test_cmd_1", "CMD1:<a0>"), ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("test_cmd_2", "CMD2:<a0>:<a1>"),
            ErrorCode::kOk);
  ASSERT_EQ(config.SetParameter("test_cmd_3", "CMD3:<a0>:<a1>:<a2>"),
            ErrorCode::kOk);

  FakeSerialLink link;
  InjectorController controller(config, link);

  // 0 args (arg0 == end)
  {
    AdaptorMessage message;
    message.data = ConfigMap{{"command", "test_cmd_0"}};
    EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
    ASSERT_EQ(link.written_frames.size(), 1U);
    EXPECT_EQ(link.written_frames.back(), "CMD0");
    EXPECT_EQ(link.sent_roles.back(), device_manager::DeviceRole::kInjector);
  }

  // 1 arg (arg1 == end)
  {
    AdaptorMessage message;
    message.data = ConfigMap{{"command", "test_cmd_1"}, {"arg0", "val0"}};
    EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
    ASSERT_EQ(link.written_frames.size(), 2U);
    EXPECT_EQ(link.written_frames.back(), "CMD1:val0");
    EXPECT_EQ(link.sent_roles.back(), device_manager::DeviceRole::kInjector);
  }

  // 2 args (arg2 == end)
  {
    AdaptorMessage message;
    message.data = ConfigMap{
        {"command", "test_cmd_2"},
        {"arg0", "val0"},
        {"arg1", "val1"},
    };
    EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
    ASSERT_EQ(link.written_frames.size(), 3U);
    EXPECT_EQ(link.written_frames.back(), "CMD2:val0:val1");
    EXPECT_EQ(link.sent_roles.back(), device_manager::DeviceRole::kInjector);
  }

  // 3 args (else branch)
  {
    AdaptorMessage message;
    message.data = ConfigMap{
        {"command", "test_cmd_3"},
        {"arg0", "val0"},
        {"arg1", "val1"},
        {"arg2", "val2"},
    };
    EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
    ASSERT_EQ(link.written_frames.size(), 4U);
    EXPECT_EQ(link.written_frames.back(), "CMD3:val0:val1:val2");
    EXPECT_EQ(link.sent_roles.back(), device_manager::DeviceRole::kInjector);
  }
}

TEST(InjectorControllerTest,
     SetMessageHandlerReceivesIncomingFramesAndCanBeReplaced) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  std::vector<AdaptorMessage> handler1_messages;
  std::vector<AdaptorMessage> handler2_messages;

  EXPECT_EQ(controller.SetMessageHandler([&](const AdaptorMessage& msg) {
    handler1_messages.push_back(msg);
  }),
            ErrorCode::kOk);

  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kInjector, "INCOMING_FRAME_1");

  ASSERT_EQ(handler1_messages.size(), 1U);
  EXPECT_EQ(handler1_messages.front().code, ErrorCode::kOk);
  ASSERT_TRUE(
      std::holds_alternative<std::string>(handler1_messages.front().data));
  EXPECT_EQ(std::get<std::string>(handler1_messages.front().data),
            "INCOMING_FRAME_1");

  // Replacing handler routes subsequent frames to the new callback
  EXPECT_EQ(controller.SetMessageHandler([&](const AdaptorMessage& msg) {
    handler2_messages.push_back(msg);
  }),
            ErrorCode::kOk);

  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kInjector, "INCOMING_FRAME_2");

  EXPECT_EQ(handler1_messages.size(), 1U);
  ASSERT_EQ(handler2_messages.size(), 1U);
  EXPECT_EQ(std::get<std::string>(handler2_messages.front().data),
            "INCOMING_FRAME_2");
}

/* Error Paths */

TEST(InjectorControllerTest, SendRejectsEmptyVariantPayload) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  const AdaptorMessage empty_message;
  EXPECT_EQ(controller.Send(empty_message), ErrorCode::kInvalidArgument);
  EXPECT_TRUE(link.written_frames.empty());
}

TEST(InjectorControllerTest, SendRejectsConfigMapWithoutCommandKey) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  AdaptorMessage message;
  message.data = ConfigMap{{"arg0", "val0"}};

  EXPECT_EQ(controller.Send(message), ErrorCode::kInvalidArgument);
  EXPECT_TRUE(link.written_frames.empty());
}

TEST(InjectorControllerTest, SendPropagatesSerializationFailureWithoutWriting) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(config.SetParameter("test_cmd_needs_arg", "CMD:<a0>"),
            ErrorCode::kOk);

  FakeSerialLink link;
  InjectorController controller(config, link);

  // Unknown command -> kKeyNotFound
  AdaptorMessage unknown_cmd_msg;
  unknown_cmd_msg.data = ConfigMap{{"command", "non_existent_command"}};
  EXPECT_EQ(controller.Send(unknown_cmd_msg), ErrorCode::kKeyNotFound);

  // Missing argument -> kMissingArgument
  AdaptorMessage missing_arg_msg;
  missing_arg_msg.data = ConfigMap{{"command", "test_cmd_needs_arg"}};
  EXPECT_EQ(controller.Send(missing_arg_msg), ErrorCode::kMissingArgument);

  EXPECT_TRUE(link.written_frames.empty());
}

TEST(InjectorControllerTest, SendPropagatesSerialLinkWriteError) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  link.write_result = ErrorCode::kWriteFailed;
  InjectorController controller(config, link);

  AdaptorMessage message;
  message.data = std::string("FRAME");

  EXPECT_EQ(controller.Send(message), ErrorCode::kWriteFailed);
}

TEST(InjectorControllerTest, SetMessageHandlerRejectsEmptyCallback) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  EXPECT_EQ(controller.SetMessageHandler(nullptr), ErrorCode::kCallbackNotSet);
  EXPECT_EQ(controller.SetMessageHandler(MessageHandler{}),
            ErrorCode::kCallbackNotSet);
}

/* Edge Paths */

TEST(InjectorControllerTest, UpdateWithoutMessageHandlerDoesNotCrash) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kInjector, "UNHANDLED_FRAME");
}

TEST(InjectorControllerTest, UpdateIgnoresSentFramesAndOtherRoles) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  std::vector<AdaptorMessage> received_messages;
  ASSERT_EQ(controller.SetMessageHandler([&](const AdaptorMessage& msg) {
    received_messages.push_back(msg);
  }),
            ErrorCode::kOk);

  // Should ignore kSent direction even with kInjector role
  controller.Update(device_manager::FrameDirection::kSent,
                    device_manager::DeviceRole::kInjector, "ECHO_FRAME");

  // Should ignore kReceived direction if role is not kInjector
  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kDut, "DUT_FRAME");

  EXPECT_TRUE(received_messages.empty());
}

}  // namespace
}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
