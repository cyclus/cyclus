// Checks that sending queues a letter and that its recipient selects a
// handler using the body's concrete type when dispatch actually happens.

#include "event_test_helpers.h"

namespace cyclus {
namespace {

using event_tests::TestPort;
using MessageDispatchTests = event_tests::EventTargetFixture;

struct Greeting : MessageBody {
  std::string text;
  const char* TypeName() const override { return "Greeting"; }
  Json::Value ToJson() const override { return text; }
};

struct Receipt : MessageBody {
  const char* TypeName() const override { return "Receipt"; }
  Json::Value ToJson() const override { return Json::Value(Json::objectValue); }
};

CYCLUS_REGISTER_MESSAGE(Greeting);
CYCLUS_REGISTER_MESSAGE(Receipt);

class Inbox : public TestPort {
 public:
  Inbox(Agent* owner, EventScheduler& scheduler)
      : TestPort(owner, "in", scheduler) {
    OnMessage(&Inbox::ReadGreeting);
    OnMessage(&Inbox::ReadReceipt);
  }

  void ReadGreeting(const MessageHeader& header, const Greeting& greeting) {
    last_header = header;
    last_text = greeting.text;
  }

  void ReadReceipt(const MessageHeader&, const Receipt&) { ++receipts; }

  MessageHeader last_header;
  std::string last_text;
  int receipts = 0;
};

// Send stamps and queues a copy, and the body type selects one callback.
TEST_F(MessageDispatchTests, DeliversQueuedBodyWithOriginalHeader) {
  constexpr ConversationId kConversation = 4'000'000'000;
  TestPort sender(&owner, "out", scheduler);
  Inbox inbox(&owner, scheduler);
  Greeting greeting;
  greeting.text = "bread";
  sender.Send(inbox.address(), greeting, kConversation);
  greeting.text.clear();
  EXPECT_TRUE(inbox.last_text.empty());
  ASSERT_NE(nullptr, scheduler.letter.body);
  EXPECT_EQ("bread", scheduler.letter.body->ToJson().asString());
  EXPECT_EQ(DispatchResult::kHandled, inbox.DeliverMessage(scheduler.letter));
  EXPECT_EQ("bread", inbox.last_text);
  EXPECT_EQ(0, inbox.receipts);
  EXPECT_EQ((Address{owner.id(), "out"}), inbox.last_header.from);
  EXPECT_EQ((Address{owner.id(), "in"}), inbox.last_header.to);
  EXPECT_EQ(kConversation, inbox.last_header.conversation);
  EXPECT_EQ(scheduler.time(), inbox.last_header.sent_at);

  sender.Send(inbox.address(), Receipt{}, kConversation);
  EXPECT_EQ(DispatchResult::kHandled, inbox.DeliverMessage(scheduler.letter));
  EXPECT_EQ(1, inbox.receipts);
}

// A registered message type can reach a port with no handler for that type.
TEST_F(MessageDispatchTests, UnhandledMessageReturnsOutcome) {
  TestPort port(&owner, "", scheduler);
  port.Send(port.address(), Receipt{}, kNoConversation);
  EXPECT_EQ(DispatchResult::kUnhandled, port.DeliverMessage(scheduler.letter));
}

// A recorded type name identifies the same concrete type in the catalog.
TEST_F(MessageDispatchTests, RegisteredNameIdentifiesBodyType) {
  Greeting body;
  EXPECT_EQ(std::type_index(typeid(body)),
            MessageRegistry::Instance().TypeForName(body.TypeName()));
}

// A body with another type's name cannot put a misleading record in the log.
TEST_F(MessageDispatchTests, MismatchedTypeNameFailsBeforePost) {
  struct OtherGreeting : Greeting {};
  TestPort port(&owner, "", scheduler);
  EXPECT_THROW(port.Send(port.address(), OtherGreeting{}, kNoConversation),
               KeyError);
  EXPECT_EQ(nullptr, scheduler.letter.body);
}

// A name becomes available for a new module after its registration expires.
TEST_F(MessageDispatchTests, RegistrationFollowsModuleLifetime) {
  auto& registry = MessageRegistry::Instance();
  {
    MessageRegistration entry("Temporary", typeid(Receipt));
    EXPECT_EQ(std::type_index(typeid(Receipt)),
              registry.TypeForName("Temporary"));
  }
  EXPECT_THROW(registry.TypeForName("Temporary"), KeyError);
  MessageRegistration reloaded("Temporary", typeid(Greeting));
  EXPECT_EQ(std::type_index(typeid(Greeting)),
            registry.TypeForName("Temporary"));
}

}  // namespace
}  // namespace cyclus
