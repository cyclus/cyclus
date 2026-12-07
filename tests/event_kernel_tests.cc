// Exercises the demo timer through live agent addresses, observers, and
// database output. The test ports never dispatch their own messages.
#include "event_test_helpers.h"
#include "sqlite_back.h"
#include "test_agents/test_facility.h"

namespace cyclus {
namespace {

struct KernelGreeting : MessageBody {
  const char* TypeName() const override { return "KernelGreeting"; }
  Json::Value ToJson() const override { return Json::Value(Json::objectValue); }
};
CYCLUS_REGISTER_MESSAGE(KernelGreeting);

class KernelPort : public event_tests::TestPort {
 public:
  KernelPort(Agent* agent, std::string name, Timer& timer)
      : TestPort(agent, name, timer) {
    OnMessage(&KernelPort::Receive);
  }

  void Receive(const MessageHeader&, const KernelGreeting&) { ++received; }
  void Greet() { Send(address(), KernelGreeting{}, kNoConversation); }
  void Stop() { event_context()->KillSim(); }
  void Repeat() { SetAlarm(Duration(), &KernelPort::Repeat); }
  int received = 0;
};
CYCLUS_REGISTER_ALARM(KernelPort, Greet);
CYCLUS_REGISTER_ALARM(KernelPort, Stop);
CYCLUS_REGISTER_ALARM(KernelPort, Repeat);

class DispatchTrace : public EventObserver {
 public:
  void OnDispatch(const Event& e, Time now,
                  const std::string& outcome) override {
    classes.push_back(e.key.cls);
    outcomes.push_back(outcome);
  }
  void OnRunEnd(Time now) override { ends.push_back(now); }

  std::vector<EventClass> classes;
  std::vector<std::string> outcomes;
  std::vector<Time> ends;
};

class EventKernelTests : public ::testing::Test {
 protected:
  void SetUp() override {
    rec.RegisterBackend(&db);
    ctx.InitSim(SimInfo(1));
    owner.Build(nullptr);
    timer.AddObserver(&trace);
    owner.RegisterPort("in", &in);
    owner.RegisterPort("out", &out);
  }

  SqliteBack db{":memory:"};
  Recorder rec;
  Timer timer;
  Context ctx{&timer, &rec};
  TestAgent owner{&ctx};
  KernelPort in{&owner, "in", timer};
  KernelPort out{&owner, "out", timer};
  DispatchTrace trace;
};

// The horizon alarm's new message is delivered before normal completion.
TEST_F(EventKernelTests, DeliveryAtHorizon) {
  in.SetAlarm(ctx.end_time() - ctx.time(), &KernelPort::Greet);
  timer.RunSim();
  EXPECT_EQ(1, in.received);
  EXPECT_EQ((std::vector<EventClass>{EventClass::kAlarm, EventClass::kMessage,
                                     EventClass::kSimEnd}), trace.classes);
  EXPECT_EQ((std::vector<Time>{ctx.end_time()}), trace.ends);
}

// A stop finishes at its dispatch instant and leaves later events pending.
TEST_F(EventKernelTests, EarlyStopRecordsCurrentInstant) {
  const Duration delay = Duration::Seconds(1);
  const Time due = ctx.time() + delay;
  in.SetAlarm(delay, &KernelPort::Stop);
  in.SetAlarm(delay, &KernelPort::Greet);
  timer.RunSim();
  rec.Flush();
  auto finish = db.Query("Finish", nullptr);
  ASSERT_EQ(1, finish.rows.size());
  EXPECT_TRUE(finish.GetVal<bool>("EarlyTerm"));
  EXPECT_EQ(due.epoch_seconds(), finish.GetVal<int64_t>("EndTime"));
  auto snaps = db.Query("Snapshots", nullptr);
  ASSERT_EQ(1, snaps.rows.size());
  EXPECT_EQ(due.epoch_seconds(), snaps.GetVal<int64_t>("Time"));
  EXPECT_EQ((std::vector<EventClass>{EventClass::kAlarm}), trace.classes);
  EXPECT_EQ((std::vector<Time>{due}), trace.ends);
}

// A sibling port cannot cancel an alarm, even with its exact sequence id.
TEST_F(EventKernelTests, OnlyOwningPortCanCancel) {
  AlarmId live = in.SetAlarm(Duration(), &KernelPort::Greet);
  out.CancelAlarm(live);
  AlarmId withdrawn = out.SetAlarm(Duration(), &KernelPort::Greet);
  out.CancelAlarm(withdrawn);
  out.CancelAlarm(withdrawn);
  timer.RunSim();
  in.CancelAlarm(live);
  EXPECT_EQ(1, in.received);
  EXPECT_EQ(0, out.received);
}

// Directory lookup is ordered and duplicate wiring is safe on repeated entry.
TEST_F(EventKernelTests, PortAndDirectoryRegistration) {
  KernelPort competing(&owner, "in", timer);
  owner.EnterNotify();
  EXPECT_EQ(1, ctx.n_specs(TestAgent::spec()));
  EXPECT_NO_THROW(owner.RegisterPort("in", &in));
  EXPECT_THROW(owner.RegisterPort("in", &competing), KeyError);
  ctx.RegisterSupplier("bread", out.address());
  ctx.RegisterSupplier("bread", in.address());
  ctx.RegisterSupplier("bread", in.address());
  EXPECT_EQ((std::vector<Address>{in.address(), out.address()}),
            ctx.SuppliersOf("bread"));
}

// Clones of one prototype can advertise the same commodity and port name.
TEST_F(EventKernelTests, ClonesReceiveAtTheirOwnOutPort) {
  constexpr int kSourceCount = 5;
  ctx.AddPrototype("source", new TestAgent(&ctx));
  std::vector<std::unique_ptr<KernelPort>> outlets;
  std::vector<Address> expected;
  for (int i = 0; i < kSourceCount; ++i) {
    auto* source = ctx.CreateAgent<TestAgent>("source");
    source->Build(nullptr);
    auto port = std::make_unique<KernelPort>(source, "out", timer);
    source->RegisterPort("out", port.get());
    ctx.RegisterSupplier("bread", port->address());
    expected.push_back(port->address());
    outlets.push_back(std::move(port));
  }

  const auto suppliers = ctx.SuppliersOf("bread");
  ASSERT_EQ(expected, suppliers);
  in.Send(suppliers.back(), KernelGreeting{}, kNoConversation);
  timer.RunSim();
  for (const auto& port : outlets) {
    EXPECT_EQ(port->address() == suppliers.back() ? 1 : 0, port->received);
  }
}

// Decommission cancels alarms for every port and removes all advertisements.
TEST_F(EventKernelTests, LeavingRemovesEveryPort) {
  auto* child = new TestAgent(&ctx);
  child->Build(&owner);
  const AgentId id = child->id();
  KernelPort left(child, "left", timer);
  KernelPort right(child, "right", timer);
  for (KernelPort* port : {&left, &right}) {
    child->RegisterPort(port->event_port(), port);
    ctx.RegisterSupplier("bread", port->address());
    port->SetAlarm(Duration::Seconds(1), &KernelPort::Greet);
  }
  ctx.SchedDecom(child);
  timer.RunSim();
  EXPECT_EQ(nullptr, ctx.GetAgent(id));
  EXPECT_TRUE(ctx.SuppliersOf("bread").empty());
  EXPECT_EQ((std::vector<EventClass>{EventClass::kDecom, EventClass::kSimEnd}),
            trace.classes);
}

// The kernel reports three distinct reasons that messages can go unhandled.
TEST_F(EventKernelTests, DeliveryOutcomes) {
  in.Send({kNoAgent, ""}, KernelGreeting{}, kNoConversation);
  in.Send({owner.id(), "missing"}, KernelGreeting{}, kNoConversation);
  in.Send(owner.address(), KernelGreeting{}, kNoConversation);
  timer.RunSim();
  EXPECT_EQ((std::vector<std::string>{"undeliverable", "no_such_port",
                                      "unhandled", "ok"}), trace.outcomes);
}

// A scheduled build at now deploys the prototype; lifetime counts dt units.
TEST_F(EventKernelTests, ScheduledBuildAndLifetime) {
  class FiniteFacility : public TestFacility {
   public:
    using TestFacility::TestFacility;
    Agent* Clone() override {
      auto* clone = new FiniteFacility(context());
      clone->InitFrom(this);
      return clone;
    }
  };
  auto* proto = new FiniteFacility(&ctx);
  proto->lifetime(1);
  ctx.AddPrototype("finite", proto);
  EXPECT_THROW(ctx.SchedBuild(&owner, "finite", ctx.time() -
                              Duration::Seconds(1)), ValueError);
  ctx.SchedBuild(&owner, "finite", ctx.time());
  ctx.Snapshot();
  timer.RunSim();
  rec.Flush();
  auto exit = db.Query("AgentExit", nullptr);
  EXPECT_EQ(ctx.end_time().epoch_seconds(), exit.GetVal<int64_t>("ExitTime"));
  EXPECT_EQ((std::vector<EventClass>{EventClass::kBuild, EventClass::kSnapshot,
                                     EventClass::kDecom, EventClass::kSimEnd}),
            trace.classes);
}

// An agent entering at epoch second -1 is live and has a real entry time.
TEST(EventCalendarTests, BeforeEpoch) {
  Timer timer;
  Recorder rec;
  Context ctx(&timer, &rec);
  SimInfo info(1, 1969, 12);
  info.dt = Duration::Days(31).seconds();
  ctx.InitSim(info);
  auto* proto = new TestAgent(&ctx);
  ctx.AddPrototype("early", proto);
  const Time due = Time::FromEpochSeconds(-1);
  ctx.SchedBuild(nullptr, "early", due);
  timer.RunSim();
  EXPECT_FALSE(proto->enter_time().is_set());
  EXPECT_EQ(1, ctx.n_prototypes(TestAgent::proto_name()));
  for (Agent* agent : ctx.GetAgentList()) {
    if (agent != proto) {
      EXPECT_EQ(due, agent->enter_time());
      EXPECT_EQ(agent, ctx.GetAgent(agent->id()));
    }
  }
}

// A zero-length input interval still dispatches SimEnd at the start instant.
TEST(EventCalendarTests, ZeroLengthHorizon) {
  Timer timer;
  Recorder rec;
  Context ctx(&timer, &rec);
  SimInfo info(1);
  info.dt = 0;
  ctx.InitSim(info);
  DispatchTrace trace;
  timer.AddObserver(&trace);
  timer.RunSim();
  EXPECT_EQ(ctx.start_time(), ctx.end_time());
  EXPECT_EQ((std::vector<Time>{ctx.start_time()}), trace.ends);
  EXPECT_EQ((std::vector<EventClass>{EventClass::kSimEnd}), trace.classes);
}

// A self-rearming zero-delay alarm fails with its time and address.
TEST_F(EventKernelTests, DetectsZeroDelayLoop) {
  // Skip observation of a million identical events in this test.
  Timer loop_timer;
  Context loop_ctx(&loop_timer, &rec);
  loop_ctx.InitSim(SimInfo(1));
  TestAgent agent(&loop_ctx);
  agent.Build(nullptr);
  KernelPort loop(&agent, "loop", loop_timer);
  agent.RegisterPort("loop", &loop);
  loop.SetAlarm(Duration(), &KernelPort::Repeat);
  try {
    loop_timer.RunSim();
    FAIL() << "Expected the per-instant event guard to stop the loop";
  } catch (const StateError& err) {
    std::string diagnostic = err.what();
    EXPECT_NE(std::string::npos, diagnostic.find(loop.address().ToString()));
    EXPECT_NE(std::string::npos,
              diagnostic.find(loop_ctx.time().ToIsoString()));
  }
}

}  // namespace
}  // namespace cyclus
