// Exercises the demo timer through live agent addresses, observers, and
// database output. The test ports never dispatch their own messages.
#include "event_test_helpers.h"
#include "event_log_observer.h"
#include "sim_init.h"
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
  auto stats = db.Query("KernelStats", nullptr);
  ASSERT_EQ(1, stats.rows.size());
  EXPECT_EQ(1, stats.GetVal<int64_t>("EventsDispatched"));
}

// Two checkpoints at one instant preserve distinct views of the live queue.
TEST_F(EventKernelTests, CheckpointsKeepLiveEventsAndCounters) {
  const Time start = ctx.time();
  const Time end = ctx.end_time();
  const ConversationId conversation = ctx.NextConversationId();
  in.Send(out.address(), KernelGreeting{}, conversation);
  const AlarmId withdrawn = in.SetAlarm(Duration(), &KernelPort::Greet);
  in.CancelAlarm(withdrawn);
  const AlarmId stop = in.SetAlarm(Duration(), &KernelPort::Stop);
  ctx.SchedBuild(&owner, "pending", end);
  ctx.SchedDecom(&owner, end);
  SimInit::Snapshot(&ctx);
  timer.RunSim();
  rec.Flush();

  auto snapshots = db.Query("Snapshots", nullptr);
  ASSERT_EQ(2, snapshots.rows.size());
  const auto initial = snapshots.GetVal<int64_t>("SnapshotId", 0);
  const auto final = snapshots.GetVal<int64_t>("SnapshotId", 1);
  EXPECT_NE(initial, final);
  EXPECT_EQ(start.epoch_seconds(), snapshots.GetVal<int64_t>("Time", 0));
  EXPECT_EQ(start.epoch_seconds(), snapshots.GetVal<int64_t>("Time", 1));

  std::vector<Cond> at_initial{Cond("SnapshotId", "==", initial)};
  auto before = db.Query("EventQueueSnapshot", &at_initial);
  constexpr int kInitialEventCount = 5;
  ASSERT_EQ(kInitialEventCount, before.rows.size());
  EXPECT_EQ(stop, before.GetVal<int64_t>("Seq"));
  EXPECT_EQ("alarm", before.GetVal<std::string>("Kind"));
  EXPECT_EQ("KernelPort::Stop", before.GetVal<std::string>("Name"));
  EXPECT_EQ("[]", before.GetVal<std::string>("Payload"));

  std::vector<Cond> at_final{Cond("SnapshotId", "==", final)};
  auto pending = db.Query("EventQueueSnapshot", &at_final);
  const std::vector<std::string> classes{"message", "build", "decom", "sim_end"};
  ASSERT_EQ(classes.size(), pending.rows.size());
  for (int row = 0; row < classes.size(); ++row) {
    EXPECT_EQ(classes[row], pending.GetVal<std::string>("Class", row));
    EXPECT_EQ(row == 0 ? start.epoch_seconds() : end.epoch_seconds(),
              pending.GetVal<int64_t>("Time", row));
  }
  EXPECT_EQ("message", pending.GetVal<std::string>("Kind"));
  EXPECT_EQ("KernelGreeting", pending.GetVal<std::string>("Name"));
  EXPECT_EQ(owner.id(), pending.GetVal<int>("TargetAgent"));
  EXPECT_EQ("out", pending.GetVal<std::string>("TargetPort"));
  EXPECT_EQ(owner.id(), pending.GetVal<int>("FromAgent"));
  EXPECT_EQ("in", pending.GetVal<std::string>("FromPort"));
  EXPECT_EQ(conversation, pending.GetVal<int64_t>("Conversation"));
  EXPECT_EQ("{}", pending.GetVal<std::string>("Payload"));
  constexpr int kBuildRow = 1;
  constexpr int kDecomRow = 2;
  EXPECT_EQ("kernel", pending.GetVal<std::string>("Kind", kBuildRow));
  EXPECT_EQ("{\"parent\":" + std::to_string(owner.id()) +
                ",\"prototype\":\"pending\"}",
            pending.GetVal<std::string>("Payload", kBuildRow));
  EXPECT_EQ("{\"agent\":" + std::to_string(owner.id()) + "}",
            pending.GetVal<std::string>("Payload", kDecomRow));
  EXPECT_EQ(0, out.received);

  at_final.emplace_back("Object", "==", std::string("Conversation"));
  auto conversations = db.Query("NextIds", &at_final);
  ASSERT_EQ(1, conversations.rows.size());
  EXPECT_EQ(conversation + 1, conversations.GetVal<int64_t>("NextId"));
  at_final.back() = Cond("Object", "==", std::string("EventSeq"));
  auto sequences = db.Query("NextIds", &at_final);
  ASSERT_EQ(1, sequences.rows.size());
  EXPECT_EQ(timer.next_seq(), sequences.GetVal<int64_t>("NextId"));
}

// Only a successful owner cancellation contributes to the alarm count.
TEST_F(EventKernelTests, OnlyOwningPortCanCancel) {
  // Replacing a pending kernel operation also cancels a queue entry.
  // Set it past the horizon so the owner remains live throughout the run.
  const Time after_end = ctx.end_time() + Duration::Seconds(1);
  ctx.SchedDecom(&owner, after_end);
  ctx.SchedDecom(&owner, after_end);
  AlarmId live = in.SetAlarm(Duration(), &KernelPort::Greet);
  out.CancelAlarm(live);
  AlarmId withdrawn = out.SetAlarm(Duration(), &KernelPort::Greet);
  out.CancelAlarm(withdrawn);
  out.CancelAlarm(withdrawn);
  timer.RunSim();
  in.CancelAlarm(live);
  EXPECT_EQ(1, in.received);
  EXPECT_EQ(0, out.received);
  rec.Flush();
  auto stats = db.Query("KernelStats", nullptr);
  ASSERT_EQ(1, stats.rows.size());
  EXPECT_EQ(3, stats.GetVal<int64_t>("EventsDispatched"));
  EXPECT_EQ(1, stats.GetVal<int64_t>("Alarms"));
  EXPECT_EQ(1, stats.GetVal<int64_t>("Messages"));
  EXPECT_EQ(0, stats.GetVal<int64_t>("Builds"));
  EXPECT_EQ(0, stats.GetVal<int64_t>("Decoms"));
  EXPECT_EQ(1, stats.GetVal<int64_t>("AlarmsCancelled"));
  EXPECT_EQ(5, stats.GetVal<int64_t>("PeakQueueSize"));
  EXPECT_DOUBLE_EQ(0.5, stats.GetVal<double>("PeakCancelledFraction"));
  EXPECT_EQ(2, stats.GetVal<int64_t>("MaxEventsInOneInstant"));
  EXPECT_EQ(0, stats.GetVal<int64_t>("Compactions"));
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
  rec.Flush();
  auto stats = db.Query("KernelStats", nullptr);
  EXPECT_EQ(2, stats.GetVal<int64_t>("AlarmsCancelled"));
}

// The observer logs the message envelope even when delivery fails.
TEST_F(EventKernelTests, DeliveryOutcomes) {
  EventLogObserver log(ctx);
  timer.AddObserver(&log);
  constexpr ConversationId kLargeConversation = 4'000'000'000;
  in.Send({kNoAgent, ""}, KernelGreeting{}, kNoConversation);
  in.Send({owner.id(), "missing"}, KernelGreeting{}, kLargeConversation);
  in.Send(owner.address(), KernelGreeting{}, kNoConversation);
  timer.RunSim();
  EXPECT_EQ((std::vector<std::string>{"undeliverable", "no_such_port",
                                      "unhandled", "ok"}), trace.outcomes);
  rec.Flush();
  auto rows = db.Query("EventLog", nullptr);
  ASSERT_EQ(trace.outcomes.size(), rows.rows.size());
  for (int row = 0; row < rows.rows.size(); ++row) {
    EXPECT_EQ(trace.outcomes[row], rows.GetVal<std::string>("Outcome", row));
  }
  EXPECT_EQ("message", rows.GetVal<std::string>("Class", 1));
  EXPECT_EQ(owner.id(), rows.GetVal<int>("FromAgent", 1));
  EXPECT_EQ("in", rows.GetVal<std::string>("FromPort", 1));
  EXPECT_EQ(owner.id(), rows.GetVal<int>("TargetAgent", 1));
  EXPECT_EQ("missing", rows.GetVal<std::string>("TargetPort", 1));
  EXPECT_EQ(kLargeConversation, rows.GetVal<int64_t>("Conversation", 1));
  EXPECT_EQ("KernelGreeting", rows.GetVal<std::string>("Name", 1));
  EXPECT_EQ("{}", rows.GetVal<std::string>("Payload", 1));
  auto targets = db.Query("KernelStatsByAgent", nullptr);
  ASSERT_EQ(1, targets.rows.size());
  EXPECT_EQ(owner.id(), targets.GetVal<int>("AgentId"));
  EXPECT_EQ(2, targets.GetVal<int64_t>("EventsTargeted"));
}

// Scheduled lifecycle work logs kernel events and honors lifetime in dt units.
TEST_F(EventKernelTests, ScheduledBuildAndLifetime) {
  EventLogObserver log(ctx);
  timer.AddObserver(&log);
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
  auto rows = db.Query("EventLog", nullptr);
  ASSERT_EQ(4, rows.rows.size());
  EXPECT_EQ("build", rows.GetVal<std::string>("Class", 0));
  EXPECT_EQ("{\"parent\":" + std::to_string(owner.id()) +
                ",\"prototype\":\"finite\"}",
            rows.GetVal<std::string>("Payload", 0));
  EXPECT_EQ("snapshot", rows.GetVal<std::string>("Class", 1));
  auto stats = db.Query("KernelStats", nullptr);
  EXPECT_EQ(1, stats.GetVal<int64_t>("Builds"));
  EXPECT_EQ(0, db.Tables().count("KernelStatsByAgent"));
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
