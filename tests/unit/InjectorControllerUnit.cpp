#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/adaptor/AdaptorSubscriber.hpp"
#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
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
  ErrorCode Write(const std::string& frame) override {
    written_frames.push_back(frame);
    return write_result;
  }

  [[nodiscard]] ErrorCode Subscribe(
      device_manager::ISerialLinkSubscriber* subscriber) override {
    if (subscriber == nullptr) {
      return ErrorCode::kInvalidArgument;
    }
    subscribers.push_back(subscriber);
    return ErrorCode::kOk;
  }

  void Unsubscribe(device_manager::ISerialLinkSubscriber* subscriber) override {
    subscribers.erase(
        std::remove(subscribers.begin(), subscribers.end(), subscriber),
        subscribers.end());
  }

  ErrorCode write_result = ErrorCode::kOk;
  std::vector<std::string> written_frames;
  std::vector<device_manager::ISerialLinkSubscriber*> subscribers;
};

class FakeAdaptorSubscriber final : public IAdaptorSubscriber {
 public:
  void Update(const AdaptorMessage& message) override {
    received_messages.push_back(message);
  }

  std::vector<AdaptorMessage> received_messages;
};

/* Happy Paths */

TEST(InjectorControllerTest, SubscribesAndUnsubscribesFromSerialLinkLifecycle) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;

  {
    InjectorController controller(config, link);
    ASSERT_EQ(link.subscribers.size(), 1U);
    EXPECT_EQ(link.subscribers.front(), &controller);
  }

  EXPECT_TRUE(link.subscribers.empty());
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
  }

  // 1 arg (arg1 == end)
  {
    AdaptorMessage message;
    message.data = ConfigMap{{"command", "test_cmd_1"}, {"arg0", "val0"}};
    EXPECT_EQ(controller.Send(message), ErrorCode::kOk);
    ASSERT_EQ(link.written_frames.size(), 2U);
    EXPECT_EQ(link.written_frames.back(), "CMD1:val0");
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
  }
}

TEST(InjectorControllerTest,
     NotifiesSubscribedObserversAndStopsAfterUnsubscribe) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  FakeAdaptorSubscriber sub1;
  FakeAdaptorSubscriber sub2;

  EXPECT_EQ(controller.Subscribe(&sub1), ErrorCode::kOk);
  EXPECT_EQ(controller.Subscribe(&sub2), ErrorCode::kOk);

  controller.Update("INCOMING_FRAME_1");

  ASSERT_EQ(sub1.received_messages.size(), 1U);
  EXPECT_EQ(sub1.received_messages.front().code, ErrorCode::kOk);
  ASSERT_TRUE(
      std::holds_alternative<std::string>(sub1.received_messages.front().data));
  EXPECT_EQ(std::get<std::string>(sub1.received_messages.front().data),
            "INCOMING_FRAME_1");

  ASSERT_EQ(sub2.received_messages.size(), 1U);

  controller.Unsubscribe(&sub1);
  controller.Update("INCOMING_FRAME_2");

  EXPECT_EQ(sub1.received_messages.size(), 1U);
  ASSERT_EQ(sub2.received_messages.size(), 2U);
  EXPECT_EQ(std::get<std::string>(sub2.received_messages.back().data),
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

TEST(InjectorControllerTest, SubscribeRejectsNullAndDuplicateSubscribers) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  EXPECT_EQ(controller.Subscribe(nullptr), ErrorCode::kInvalidArgument);

  FakeAdaptorSubscriber sub;
  EXPECT_EQ(controller.Subscribe(&sub), ErrorCode::kOk);
  EXPECT_EQ(controller.Subscribe(&sub), ErrorCode::kInvalidArgument);

  controller.Update("FRAME");
  EXPECT_EQ(sub.received_messages.size(), 1U);
  EXPECT_EQ(std::get<std::string>(sub.received_messages.front().data), "FRAME");
}

// Unsubscribe edge path: nullptr or unknown subscriber
TEST(InjectorControllerTest, UnsubscribeIgnoresNullAndUnknownSubscriber) {
  const InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);
  FakeSerialLink link;
  InjectorController controller(config, link);

  FakeAdaptorSubscriber subscribed;
  FakeAdaptorSubscriber unsubscribed;
  ASSERT_EQ(controller.Subscribe(&subscribed), ErrorCode::kOk);

  controller.Unsubscribe(nullptr);
  controller.Unsubscribe(&unsubscribed);

  controller.Update("FRAME");
  EXPECT_EQ(subscribed.received_messages.size(), 1U);
}

}  // namespace
}  // namespace injector
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
