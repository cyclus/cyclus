// Exercises the alarm clock exposed to demo agents and policies, from
// registration and argument binding through firing on the addressed port.

#include "event_test_helpers.h"

#include <vector>

namespace cyclus {
namespace {

using event_tests::TestPort;
using AlarmTests = event_tests::EventTargetFixture;

constexpr int64_t kLargeId = 4'000'000'000;

class AlarmPort : public TestPort {
 public:
  using TestPort::TestPort;
  void Wake() { ++calls; }
  void Process(double value) { quantity = value; }
  void Receive(int64_t id, std::string text) {
    received_id = id;
    received_text = text;
  }
  void Forgotten() {}
  int calls = 0;
  double quantity = 0;
  int64_t received_id = 0;
  std::string received_text;
};

CYCLUS_REGISTER_ALARM(AlarmPort, Wake);
CYCLUS_REGISTER_ALARM(AlarmPort, Process);
CYCLUS_REGISTER_ALARM(AlarmPort, Receive);

static_assert(!kAlarmValue<int*> && !kAlarmValue<const std::string&> &&
              !kAlarmValue<std::vector<int>>);
static_assert(kAlarmValue<bool> && kAlarmValue<int>);
static_assert(!std::is_copy_constructible_v<AlarmPort> &&
              !std::is_copy_assignable_v<AlarmPort>);

// A zero-delay, zero-argument alarm waits until the scheduler fires it.
TEST_F(AlarmTests, QueuesZeroArgumentAlarmOnItsOwnPort) {
  AlarmPort port(&owner, "out", scheduler);
  AlarmId id = port.SetAlarm(Duration(), &AlarmPort::Wake);
  EXPECT_EQ(port.address(), scheduler.alarm_owner);
  EXPECT_EQ(Duration(), scheduler.alarm_delay);
  ASSERT_NE(nullptr, scheduler.pending);
  EXPECT_EQ(Json::Value(Json::arrayValue), scheduler.pending->ArgsAsJson());
  EXPECT_EQ("AlarmPort::Wake", scheduler.pending->HandlerName());
  EXPECT_EQ(0, port.calls);
  scheduler.pending->Fire(port);
  EXPECT_EQ(1, port.calls);

  port.CancelAlarm(id);
  EXPECT_EQ(port.address(), scheduler.cancel_owner);
  EXPECT_EQ(id, scheduler.cancel_id);
}

// The caller's int initializes the double specified by the handler.
TEST_F(AlarmTests, ConvertsIntArgumentToDouble) {
  AlarmPort port(&owner, "", scheduler);
  const Duration delay = Duration::Minutes(1);
  port.SetAlarm(delay, &AlarmPort::Process, 1);
  EXPECT_EQ(delay, scheduler.alarm_delay);
  ASSERT_NE(nullptr, scheduler.pending);
  EXPECT_EQ(Json::realValue, scheduler.pending->ArgsAsJson()[0].type());
  scheduler.pending->Fire(port);
  EXPECT_DOUBLE_EQ(1.0, port.quantity);
}

// Both arguments survive after the scheduling expression's values change.
TEST_F(AlarmTests, OwnsTwoArgumentsAndRecordsThemInOrder) {
  AlarmPort port(&owner, "in", scheduler);
  std::string text = "bread";
  port.SetAlarm(Duration(), &AlarmPort::Receive, kLargeId, text);
  text.clear();
  ASSERT_NE(nullptr, scheduler.pending);
  Json::Value args = scheduler.pending->ArgsAsJson();
  EXPECT_EQ(kLargeId, args[0].asInt64());
  EXPECT_EQ("bread", args[1].asString());
  scheduler.pending->Fire(port);
  EXPECT_EQ(kLargeId, port.received_id);
  EXPECT_EQ("bread", port.received_text);
}

// A second method with a registered signature still needs its own name.
TEST_F(AlarmTests, MissingRegistrationFailsBeforeEnqueue) {
  AlarmPort port(&owner, "", scheduler);
  EXPECT_THROW(port.SetAlarm(Duration(), &AlarmPort::Forgotten), KeyError);
  EXPECT_EQ(nullptr, scheduler.pending);
}

// A negative delay is rejected before this target can schedule in the past.
TEST_F(AlarmTests, RejectsNegativeDelay) {
  AlarmPort port(&owner, "", scheduler);
  EXPECT_THROW(port.SetAlarm(Duration::Seconds(-1), &AlarmPort::Wake),
               ValueError);
  EXPECT_EQ(nullptr, scheduler.pending);
}

// The stable name leads back to the same typed pointer across both lookups.
TEST_F(AlarmTests, RegisteredNameRoundTrips) {
  auto& registry = AlarmRegistry::Instance();
  auto method = &AlarmPort::Receive;
  auto name = registry.NameOf(method);
  EXPECT_EQ("AlarmPort::Receive", name);
  EXPECT_EQ(method, registry.Handler<decltype(method)>(name));
  EXPECT_THROW(registry.Rebuild(name, Json::Value(Json::arrayValue)),
               StateError);
}

// An unloading module releases its method pointer and can register it again.
TEST_F(AlarmTests, RegistrationFollowsModuleLifetime) {
  auto method = &AlarmPort::Forgotten;
  auto& registry = AlarmRegistry::Instance();
  {
    AlarmRegistration entry("Temporary::Method", method);
    EXPECT_EQ("Temporary::Method", registry.NameOf(method));
  }
  EXPECT_THROW(registry.NameOf(method), KeyError);
  AlarmRegistration reloaded("Temporary::Method", method);
  EXPECT_EQ(method, registry.Handler<decltype(method)>("Temporary::Method"));
}

}  // namespace
}  // namespace cyclus
