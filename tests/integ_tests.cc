#include "platform.h"
#if CYCLUS_IS_PARALLEL
#include <omp.h>
#endif // CYCLUS_IS_PARALLEL
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>

#include <gtest/gtest.h>
#include <boost/process/system.hpp>
#include <boost/shared_ptr.hpp>

#include "cyclus.h"
#include "pyhooks.h"
#include "sim_init.h"
#include "sqlite_db.h"
#include "xml_file_loader.h"
#include "xml_flat_loader.h"

using pyne::nucname::id;
namespace fs = boost::filesystem;

namespace cyclus {

bool IsFlatSchema(std::string infile) {
  std::stringstream input;
  LoadStringstreamFromFile(input, infile);
  boost::shared_ptr<XMLParser> parser =
      boost::shared_ptr<XMLParser>(new XMLParser());
  parser->Init(input);
  InfileTree tree(*parser);
  return OptionalQuery<std::string>(&tree, "/simulation/schematype", "") == "flat";
}

std::string FullPath(std::string infile) {
  std::string p = Env::GetInstallPath() + "/share/cyclus/input/" + infile;
  if (fs::exists(p)) {
    return p;
  }

  p = Env::GetBuildPath() + "/share/cyclus/input/" + infile;
  if (fs::exists(p)) {
    return p;
  }

  throw IOError(infile + " not found in "
                + Env::GetInstallPath() + "/share/cyclus/input/ or "
                + Env::GetBuildPath() + "/share/cyclus/input/");
}

// RunSim runs the cyclus input file at path infile
// storing the results in back.
void RunSim(std::string infile, SqliteBack* back) {
  PyStart();
  Recorder r;
  r.RegisterBackend(back);

  infile = FullPath(infile);
  if (IsFlatSchema(infile)) {
    XMLFlatLoader l(&r, back, Env::rng_schema(true), infile);
    l.LoadSim();
    l.RunSim();
  } else {
    XMLFileLoader l(&r, back, Env::rng_schema(false), infile);
    l.LoadSim();
    l.RunSim();
  }
  r.Flush();
  PyStop();
}

// Generated methods carry the XML input and default through the last snapshot.
TEST(Int64StateTests, XmlToSnapshot) {
  constexpr int64_t kEpochSeconds = 4'000'000'000;
  const int64_t kFinalSimTime = Time::FromDate(2000, 1, 1).epoch_seconds() +
                                kDefaultTimeStepDur;
  SqliteBack back(":memory:");
  RunSim("int64_state.xml", &back);

  AgentSpec spec("tests:TestInt64Facility:TestInt64Facility");
  std::vector<Cond> at_end = {Cond("SimTime", "==", kFinalSimTime)};
  QueryResult qr = back.Query("AgentState" + spec.Sanitize() + "Info", &at_end);
  ASSERT_EQ(1, qr.rows.size());
  EXPECT_EQ(kEpochSeconds, qr.GetVal<int64_t>("epoch_seconds"));
  EXPECT_EQ(std::numeric_limits<int64_t>::min(),
            qr.GetVal<int64_t>("default_epoch_seconds"));
}

// Run fresh XML through the installed CLI and inspect its output database.
// If main() replaces the timer after loading, the facility's first alarm
// disappears with the old queue and the expected firing record is missing.
class EventStartupTests : public ::testing::Test {
 protected:
  const fs::path output_dir = fs::temp_directory_path() / fs::unique_path();
  const fs::path output = output_dir / "run.sqlite";

  void SetUp() override { ASSERT_TRUE(fs::create_directory(output_dir)); }

  int RunCli(const std::string& input) {
    return RunCli(input, output);
  }

  int RunCli(const std::string& input, const fs::path& database) {
    return boost::process::system(Env::GetInstallPath() + "/bin/cyclus",
                                  "-o", database.string(), FullPath(input));
  }

  void TearDown() override { fs::remove_all(output_dir); }
};

// An unused prototype satisfies the schema while only two agents deploy.
TEST_F(EventStartupTests, IdleReachesHorizon) {
  ASSERT_EQ(0, RunCli("des_idle.xml"));
  SqliteBack back(output.string());
  EXPECT_EQ(0, back.Tables().count("EventLog"));
  auto stats = back.Query("KernelStats", nullptr);
  ASSERT_EQ(1, stats.rows.size());
  EXPECT_EQ(1, stats.GetVal<int64_t>("EventsDispatched"));
  EXPECT_EQ(0, back.Tables().count("KernelStatsByAgent"));
  const Time start = Time::FromDate(2040, 1, 1);
  const Time end = start + Duration::Minutes(2);

  EXPECT_EQ(INT64, back.ColumnTypes("AgentEntry").at("EnterTime"));
  auto entries = back.Query("AgentEntry", nullptr);
  ASSERT_EQ(2, entries.rows.size());
  for (int row = 0; row < entries.rows.size(); ++row) {
    EXPECT_EQ(start.epoch_seconds(), entries.GetVal<int64_t>("EnterTime", row));
  }
  auto finish = back.Query("Finish", nullptr);
  ASSERT_EQ(1, finish.rows.size());
  EXPECT_FALSE(finish.GetVal<bool>("EarlyTerm"));
  EXPECT_EQ(end.epoch_seconds(), finish.GetVal<int64_t>("EndTime"));
  auto snapshots = back.Query("Snapshots", nullptr);
  ASSERT_EQ(2, snapshots.rows.size());
  EXPECT_EQ(start.epoch_seconds(), snapshots.GetVal<int64_t>("Time", 0));
  EXPECT_EQ(end.epoch_seconds(), snapshots.GetVal<int64_t>("Time", 1));

  // Even an idle queue consumed a sequence for the final SimEnd operation.
  std::vector<Cond> at_end{Cond("Time", "==", end.epoch_seconds()),
                           Cond("Object", "==", std::string("EventSeq"))};
  auto ids = back.Query("NextIds", &at_end);
  ASSERT_EQ(1, ids.rows.size());
  EXPECT_EQ(1, ids.GetVal<int64_t>("NextId"));

  // The initial checkpoint contains SimEnd. The empty final one has no rows.
  auto pending = back.Query("EventQueueSnapshot", nullptr);
  ASSERT_EQ(1, pending.rows.size());
  EXPECT_EQ(snapshots.GetVal<int64_t>("SnapshotId", 0),
            pending.GetVal<int64_t>("SnapshotId"));
  EXPECT_EQ("sim_end", pending.GetVal<std::string>("Class"));
  EXPECT_EQ(end.epoch_seconds(), pending.GetVal<int64_t>("Time"));
}

// The live timer preserves the first alarm and logs its dispatch and exit.
TEST_F(EventStartupTests, BuildAlarmFiresOnceAndDecommissions) {
  ASSERT_EQ(0, RunCli("des_first_alarm.xml"));
  SqliteBack back(output.string());
  const Time due = Time::FromDate(2040, 1, 1) + Duration::Seconds(1);
  auto fired = back.Query("FirstAlarm", nullptr);
  ASSERT_EQ(1, fired.rows.size());
  EXPECT_EQ(due.epoch_seconds(), fired.GetVal<int64_t>("Time"));
  auto exits = back.Query("AgentExit", nullptr);
  ASSERT_EQ(1, exits.rows.size());
  EXPECT_EQ(fired.GetVal<int>("AgentId"), exits.GetVal<int>("AgentId"));
  EXPECT_EQ(due.epoch_seconds(), exits.GetVal<int64_t>("ExitTime"));

  auto log = back.Query("EventLog", nullptr);
  ASSERT_EQ(3, log.rows.size());
  EXPECT_EQ(INT64, back.ColumnTypes("EventLog").at("Time"));
  EXPECT_EQ(INT64, back.ColumnTypes("EventLog").at("Seq"));
  EXPECT_EQ(INT64, back.ColumnTypes("EventLog").at("Conversation"));
  EXPECT_EQ("alarm", log.GetVal<std::string>("Class", 0));
  EXPECT_EQ("decom", log.GetVal<std::string>("Class", 1));
  EXPECT_EQ("sim_end", log.GetVal<std::string>("Class", 2));
  EXPECT_EQ("TestAlarmFacility::Finish", log.GetVal<std::string>("Name", 0));
  EXPECT_EQ("[]", log.GetVal<std::string>("Payload", 0));
  const AgentId agent = fired.GetVal<int>("AgentId");
  EXPECT_EQ(agent, log.GetVal<int>("TargetAgent", 0));
  EXPECT_EQ(kNoAgent, log.GetVal<int>("TargetAgent", 1));
  EXPECT_EQ(kNoAgent, log.GetVal<int>("FromAgent", 0));
  EXPECT_EQ(kNoConversation, log.GetVal<int64_t>("Conversation", 0));
  EXPECT_EQ("{\"agent\":" + std::to_string(agent) + "}",
            log.GetVal<std::string>("Payload", 1));
  EXPECT_EQ(due.epoch_seconds(), log.GetVal<int64_t>("Time", 0));
  EXPECT_EQ(due.epoch_seconds(), log.GetVal<int64_t>("Time", 1));
  EXPECT_EQ(0, log.GetVal<int64_t>("Seq", 2));
  for (int row = 0; row < log.rows.size(); ++row) {
    EXPECT_EQ("ok", log.GetVal<std::string>("Outcome", row));
  }

  auto stats = back.Query("KernelStats", nullptr);
  ASSERT_EQ(1, stats.rows.size());
  EXPECT_EQ(3, stats.GetVal<int64_t>("EventsDispatched"));
  EXPECT_EQ(1, stats.GetVal<int64_t>("Alarms"));
  EXPECT_EQ(1, stats.GetVal<int64_t>("Decoms"));
  EXPECT_EQ(2, stats.GetVal<int64_t>("MaxEventsInOneInstant"));
  auto targets = back.Query("KernelStatsByAgent", nullptr);
  ASSERT_EQ(1, targets.rows.size());
  EXPECT_EQ(agent, targets.GetVal<int>("AgentId"));
  EXPECT_EQ(1, targets.GetVal<int64_t>("EventsTargeted"));
}

using ToastDemoTests = EventStartupTests;

// Checks the first bread-to-toast cycle against the hand-worked timeline.
TEST_F(ToastDemoTests, FirstCycleMatchesDesign) {
  ASSERT_EQ(0, RunCli("des_demo_toast.xml"));
  const std::string start =
      std::to_string(Time::FromDate(2026, 1, 1).epoch_seconds());
  SqliteDb db(output.string(), true);

  const std::vector<StrList> transactions{
      {"BreadBag", "Toaster", "bread", "60"},
      {"Toaster", "Plate", "toast", "2700"},
  };
  EXPECT_EQ(transactions,
            db.Query("SELECT seller.Prototype, buyer.Prototype, Commodity, "
                     "t.Time - " + start + " FROM Transactions t "
                     "JOIN AgentEntry seller ON seller.AgentId = t.SenderId "
                     "JOIN AgentEntry buyer ON buyer.AgentId = t.ReceiverId "
                     "ORDER BY TransactionId LIMIT 2"));

  const std::vector<StrList> shipments{
      {"Truck", "BreadBag", "Toaster", "bread", "60", "1860", "1"},
      {"Courier", "Toaster", "Plate", "toast", "2700", "3600", "1"},
  };
  EXPECT_EQ(shipments,
            db.Query("SELECT carrier.Prototype, seller.Prototype, "
                     "buyer.Prototype, Commodity, DepartTime - " + start +
                     ", ArriveTime - " + start + ", Delivered FROM Shipments s "
                     "JOIN AgentEntry carrier ON carrier.AgentId = s.CarrierId "
                     "JOIN AgentEntry seller ON seller.AgentId = s.SellerId "
                     "JOIN AgentEntry buyer ON buyer.AgentId = s.ReceiverId "
                     "ORDER BY ArriveTime, CarrierId, ShipmentId LIMIT 2"));

  const std::vector<StrList> processing{{"2160", "ok"}};
  EXPECT_EQ(processing,
            db.Query("SELECT Time - " + start + ", Outcome FROM EventLog "
                     "WHERE Class = 'alarm' AND "
                     "Name = 'Storage::FinishProcessing' ORDER BY rowid "
                     "LIMIT 1"));

  const std::vector<StrList> delivery{{"Courier", "in", "3600", "ok"}};
  EXPECT_EQ(delivery,
            db.Query("SELECT carrier.Prototype, TargetPort, e.Time - " + start +
                     ", Outcome FROM EventLog e "
                     "JOIN AgentEntry carrier ON carrier.AgentId = e.FromAgent "
                     "JOIN AgentEntry buyer ON buyer.AgentId = e.TargetAgent "
                     "WHERE Class = 'message' AND Name = 'Delivery' "
                     "AND buyer.Prototype = 'Plate' ORDER BY e.rowid LIMIT 1"));
}

// Separate CLI processes dispatch and record the same rows in the same order.
TEST_F(ToastDemoTests, RepeatedRunsMatch) {
  const fs::path second = output_dir / "repeat.sqlite";
  ASSERT_EQ(0, RunCli("des_demo_toast.xml"));
  ASSERT_EQ(0, RunCli("des_demo_toast.xml", second));

  SqliteDb db(output.string(), true);
  auto attach = db.Prepare("ATTACH DATABASE ? AS repeat");
  attach->BindText(1, second.string().c_str());
  attach->Exec();

  // Select all result fields except the run UUID, which is independently
  // generated by each recorder. Include rowid to compare dispatch order.
  const std::map<std::string, std::string> columns{
      {"EventLog", "Time, Seq, Class, TargetAgent, TargetPort, Name, FromAgent, "
                   "FromPort, Conversation, Payload, Outcome"},
      {"EventQueueSnapshot", "SnapshotId, Time, Seq, Class, Kind, TargetAgent, "
                             "TargetPort, Name, FromAgent, FromPort, "
                             "Conversation, Payload"},
      {"Transactions", "TransactionId, SenderId, ReceiverId, ResourceId, "
                       "Commodity, Time, UnitCost, UnitCostMod, ArcCost"},
  };
  const std::vector<StrList> no_differences;
  for (const auto& entry : columns) {
    const std::string& table = entry.first;
    const std::string select = "SELECT rowid, " + entry.second + " FROM ";
    const std::string first = select + "main." + table;
    const std::string again = select + "repeat." + table;
    SCOPED_TRACE(table);
    EXPECT_EQ(no_differences, db.Query(first + " EXCEPT " + again + " LIMIT 1"));
    EXPECT_EQ(no_differences, db.Query(again + " EXCEPT " + first + " LIMIT 1"));
  }
}

// Normal completion preserves future work that the horizon did not dispatch.
TEST_F(ToastDemoTests, FinalCheckpointPreservesFutureWork) {
  ASSERT_EQ(0, RunCli("des_demo_toast.xml"));
  SqliteDb db(output.string(), true);
  EXPECT_EQ((std::vector<StrList>{{"3600", "alarm", "BreadBag", "[]"}}),
            db.Query("SELECT q.Time - s.Time, q.Kind, a.Prototype, q.Payload "
                     "FROM EventQueueSnapshot q JOIN Snapshots s "
                     "USING (SimId, SnapshotId) "
                     "JOIN AgentEntry a ON a.AgentId = q.TargetAgent "
                     "WHERE s.Time = (SELECT EndTime FROM Finish) "
                     "AND q.Name = 'Source::Produce'"));
  EXPECT_TRUE(db.Query("SELECT q.Seq FROM EventQueueSnapshot q "
                       "JOIN Snapshots s USING (SimId, SnapshotId) "
                       "WHERE s.Time = (SELECT EndTime FROM Finish) "
                       "AND (q.Time <= s.Time OR q.Seq IN "
                       "(SELECT Seq FROM EventLog))").empty());
}

// DES-DEMO DISCONNECTED: These XML scenarios load legacy facility modules.
// Full implementation: run the scenarios with event-driven archetypes.
#if 0
class IntegTestsFixture : public ::testing::TestWithParam<int> {
  protected:
    #if CYCLUS_IS_PARALLEL
    virtual void SetUp() {
      int nthreads = GetParam();
      omp_set_num_threads(nthreads);
    }

    virtual void TearDown() {
      omp_set_num_threads(1);
    }
    #endif // CYCLUS_IS_PARALLEL
};

TEST_P(IntegTestsFixture, RunAllInfiles) {
  std::vector<std::string> infiles;
  infiles.push_back("custom_dt.xml");
  infiles.push_back("custom_seed.xml");
  infiles.push_back("inventory.xml");
  infiles.push_back("inventory_compact.xml");
  infiles.push_back("inventory_compact_false.xml");
  infiles.push_back("inventory_false.xml");
  infiles.push_back("lotka_volterra_determ.xml");
  infiles.push_back("predator.xml");
  infiles.push_back("prey.xml");
#if CYCLUS_HAS_COIN
  infiles.push_back("null_sink.xml");
  infiles.push_back("source_to_sink.xml");
  infiles.push_back("minimal_cycle.xml");
  infiles.push_back("trivial_cycle.xml");
#endif

  for (int i = 0; i < infiles.size(); i++) {
    {
      SqliteBack back(":memory:");
      RunSim(infiles[i], &back);
    }
  }
}

TEST_P(IntegTestsFixture, CustomTimestepDur) {
  {
    SqliteBack back(":memory:");
    RunSim("custom_dt.xml", &back);
    QueryResult qr = back.Query("TimeStepDur", NULL);
    EXPECT_EQ(86400, qr.GetVal<int>("DurationSecs"));
  }
}

TEST_P(IntegTestsFixture, CustomTimestepDurFlat) {
  {
    SqliteBack back(":memory:");
    RunSim("custom_dt_flat.xml", &back);
    QueryResult qr = back.Query("TimeStepDur", NULL);
    EXPECT_EQ(86400, qr.GetVal<int>("DurationSecs"));
  }
}

TEST_P(IntegTestsFixture, CustomSeed) {
  SqliteBack back(":memory:");
    RunSim("custom_seed.xml", &back);
    QueryResult qr = back.Query("Info", NULL);
    EXPECT_EQ(20240101, qr.GetVal<int>("Seed"));
    EXPECT_EQ(1234, qr.GetVal<int>("Stride"));
}

TEST_P(IntegTestsFixture, RecipeCheck) {
  {
    SqliteBack back(":memory:");
    // no_recipe.xml is identical to predator.xml minus the recipe block
    try {
      RunSim("no_recipe.xml", &back);
    } catch (std::exception& ex) {
      EXPECT_STREQ("Document failed schema validation", ex.what());
    }
  }
}

#if CYCLUS_IS_PARALLEL
INSTANTIATE_TEST_CASE_P(IntegTestsParallel, IntegTestsFixture, ::testing::Values(1, 2, 3, 4));
#else
INSTANTIATE_TEST_CASE_P(IntegTests, IntegTestsFixture, ::testing::Values(1));
#endif // CYCLUS_IS_PARALLEL

#endif  // Legacy facility scenarios

}  // namespace cyclus
