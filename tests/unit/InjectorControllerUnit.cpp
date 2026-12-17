/**
 * File: InjectorControllerUnit.cpp
 * Test Suite: `InjectorControllerTest`
 * Target: `stfuzz::core::adaptor::injector::InjectorController`
 * Description: Unit tests verifying `InjectorController` RAII serial link
 *   subscription lifecycle, raw string and `ConfigMap` command serialization,
 *   incoming frame forwarding and filtering, handler registration, and error
 *   propagation.
 */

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

/**
 * ID: TC-INJ-CTRL-001
 * Objective: Verify RAII observer lifecycle: controller receives injector
 *   frames while alive and unsubscribes on destruction.
 *
 * Steps:
 *   1. Register a message handler and emit a received `kInjector` frame while
 *      controller is in scope.
 *   2. Destroy controller (exit scope) and emit a second `kInjector` frame.
 *
 * Expected Value:
 *   - Handler runs once while alive and is not invoked after destruction.
 */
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

/**
 * ID: TC-INJ-CTRL-002
 * Objective: Verify `Send()` forwards a raw string payload directly to
 *   `ISerialLink` targeting `DeviceRole::kInjector`.
 *
 * Steps:
 *   1. Call `Send()` with an `AdaptorMessage` containing `"RAW_TEST_FRAME"`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kOk` and writes `"RAW_TEST_FRAME"` to the link as
 *     `kInjector`.
 */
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

/**
 * ID: TC-INJ-CTRL-003
 * Objective: Verify `Send()` formats `ConfigMap` commands with 0 to 3
 *   positional arguments (`<a0>`..`<a2>`) into serial frames.
 *
 * Steps:
 *   1. Register 4 command templates (0 to 3 args) in `InjectorConfig`.
 *   2. Call `Send()` sequentially with `ConfigMap` payloads supplying 0, 1,
 *      2, and 3 arguments.
 *
 * Expected Value:
 *   - All calls return `ErrorCode::kOk` and emit `"CMD0"`, `"CMD1:val0"`,
 *     `"CMD2:val0:val1"`, and `"CMD3:val0:val1:val2"`.
 */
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

/**
 * ID: TC-INJ-CTRL-004
 * Objective: Verify incoming hardware frames from `SerialLink` are wrapped into
 *   `AdaptorMessage` and forwarded to the active upper-layer handler, and that
 *   a new handler replaces the old one.
 *
 * Steps:
 *   1. Register `handler1` via `SetMessageHandler()` and simulate an incoming
 *      `kInjector` frame (`"INCOMING_FRAME_1"`) via `Update()`.
 *   2. Replace it with `handler2` via `SetMessageHandler()` and simulate a
 *      second incoming frame (`"INCOMING_FRAME_2"`).
 *
 * Expected Value:
 *   - Both registrations return `ErrorCode::kOk`.
 *   - `handler1` receives only `"INCOMING_FRAME_1"` (`code == kOk`);
 *     `handler2` receives only `"INCOMING_FRAME_2"`.
 */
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

/**
 * ID: TC-INJ-CTRL-005
 * Objective: Verify `Send()` rejects an uninitialized `AdaptorMessage` without
 *   writing to the serial link.
 *
 * Steps:
 *   1. Call `Send()` with a default-constructed (empty) `AdaptorMessage`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kInvalidArgument` and writes no frames.
 */
TEST(InjectorControllerTest, SendRejectsEmptyVariantPayload) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  const AdaptorMessage empty_message;
  EXPECT_EQ(controller.Send(empty_message), ErrorCode::kInvalidArgument);
  EXPECT_TRUE(link.written_frames.empty());
}

/**
 * ID: TC-INJ-CTRL-006
 * Objective: Verify `Send()` rejects a `ConfigMap` payload missing the
 *   mandatory `"command"` key.
 *
 * Steps:
 *   1. Call `Send()` with a `ConfigMap` containing only `{"arg0", "val0"}`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kInvalidArgument` and writes no frames.
 */
TEST(InjectorControllerTest, SendRejectsConfigMapWithoutCommandKey) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  AdaptorMessage message;
  message.data = ConfigMap{{"arg0", "val0"}};

  EXPECT_EQ(controller.Send(message), ErrorCode::kInvalidArgument);
  EXPECT_TRUE(link.written_frames.empty());
}

/**
 * ID: TC-INJ-CTRL-007
 * Objective: Verify `Send()` aborts and propagates lookup errors when a
 *   command key is unknown or a required argument is missing.
 *
 * Steps:
 *   1. Call `Send()` with an unregistered command key
 *      (`"non_existent_command"`).
 *   2. Call `Send()` with a 1-arg command (`"test_cmd_needs_arg"`) while
 *      omitting `"arg0"`.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kKeyNotFound` and `ErrorCode::kMissingArgument`
 *     respectively, with zero frames written.
 */
TEST(InjectorControllerTest, SendPropagatesSerializationFailureWithoutWriting) {
  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  ASSERT_EQ(config.SetParameter("test_cmd_needs_arg", "CMD:<a0>"),
            ErrorCode::kOk);

  FakeSerialLink link;
  InjectorController controller(config, link);

  AdaptorMessage unknown_cmd_msg;
  unknown_cmd_msg.data = ConfigMap{{"command", "non_existent_command"}};
  EXPECT_EQ(controller.Send(unknown_cmd_msg), ErrorCode::kKeyNotFound);

  AdaptorMessage missing_arg_msg;
  missing_arg_msg.data = ConfigMap{{"command", "test_cmd_needs_arg"}};
  EXPECT_EQ(controller.Send(missing_arg_msg), ErrorCode::kMissingArgument);

  EXPECT_TRUE(link.written_frames.empty());
}

/**
 * ID: TC-INJ-CTRL-008
 * Objective: Verify `Send()` propagates transport write failures returned by
 *   `ISerialLink::Send()`.
 *
 * Steps:
 *   1. Set `FakeSerialLink::write_result = ErrorCode::kWriteFailed` and call
 *      `Send()` with a valid frame.
 *
 * Expected Value:
 *   - Returns `ErrorCode::kWriteFailed`.
 */
TEST(InjectorControllerTest, SendPropagatesSerialLinkWriteError) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  link.write_result = ErrorCode::kWriteFailed;
  InjectorController controller(config, link);

  AdaptorMessage message;
  message.data = std::string("FRAME");

  EXPECT_EQ(controller.Send(message), ErrorCode::kWriteFailed);
}

/**
 * ID: TC-INJ-CTRL-009
 * Objective: Verify `SetMessageHandler()` rejects `nullptr` and empty
 *   `MessageHandler{}` callbacks.
 *
 * Steps:
 *   1. Call `SetMessageHandler(nullptr)` and
 *      `SetMessageHandler(MessageHandler{})`.
 *
 * Expected Value:
 *   - Both calls return `ErrorCode::kCallbackNotSet`.
 */
TEST(InjectorControllerTest, SetMessageHandlerRejectsEmptyCallback) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  EXPECT_EQ(controller.SetMessageHandler(nullptr), ErrorCode::kCallbackNotSet);
  EXPECT_EQ(controller.SetMessageHandler(MessageHandler{}),
            ErrorCode::kCallbackNotSet);
}

/**
 * ID: TC-INJ-CTRL-010
 * Objective: Verify incoming frames received before any handler is registered
 *   are safely ignored.
 *
 * Steps:
 *   1. Without calling `SetMessageHandler()`, invoke `Update()` with a
 *      received `kInjector` frame.
 *
 * Expected Value:
 *   - Completes safely with no crash or exception.
 */
TEST(InjectorControllerTest, UpdateWithoutMessageHandlerDoesNotCrash) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kInjector, "UNHANDLED_FRAME");
}

/**
 * ID: TC-INJ-CTRL-011
 * Objective: Verify `Update()` filters out outgoing echo frames (`kSent`) and
 *   frames from non-injector roles (e.g., `kDut`).
 *
 * Steps:
 *   1. Register a message handler.
 *   2. Call `Update()` with (`kSent`, `kInjector`) and then with
 *      (`kReceived`, `kDut`).
 *
 * Expected Value:
 *   - Handler is not invoked for either frame.
 */
TEST(InjectorControllerTest, UpdateIgnoresSentFramesAndOtherRoles) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  std::vector<AdaptorMessage> received_messages;
  ASSERT_EQ(controller.SetMessageHandler([&](const AdaptorMessage& msg) {
    received_messages.push_back(msg);
  }),
            ErrorCode::kOk);

  controller.Update(device_manager::FrameDirection::kSent,
                    device_manager::DeviceRole::kInjector, "ECHO_FRAME");

  controller.Update(device_manager::FrameDirection::kReceived,
                    device_manager::DeviceRole::kDut, "DUT_FRAME");

  EXPECT_TRUE(received_messages.empty());
}

}  // namespace
}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
