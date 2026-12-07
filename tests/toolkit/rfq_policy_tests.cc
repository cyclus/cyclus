// Exercises RFQ ports through the live DES kernel. The tests observe material,
// queued messages and transaction rows just as a modeler or agent owner can.

#include <gtest/gtest.h>

#include "sqlite_back.h"
#include "test_agents/test_agent.h"
#include "timer.h"
#include "toolkit/rfq_buy_policy.h"
#include "toolkit/rfq_sell_policy.h"

namespace cyclus {
namespace toolkit {
namespace {

constexpr Duration kQuoteWindow = Duration::Seconds(2);
constexpr Duration kRetryDelay = Duration::Seconds(3);
constexpr Duration kLongTtl = Duration::Minutes(1);
constexpr Duration kTransitTime = Duration::Seconds(10);
constexpr double kLowPricePerKg = 2;
constexpr double kHighPricePerKg = 3;
constexpr int kPost2038Year = 2040;
constexpr char kCarrierName[] = "Truck";

class Buyer : public TestAgent {
 public:
  using TestAgent::TestAgent;

  void EnterNotify() override {
    TestAgent::EnterNotify();
    buy.Init(this, &stock, "in", "bread", 1, kQuoteWindow, kRetryDelay);
    buy.Start();
  }

  void Build(Agent* parent) override {
    TestAgent::Build(parent);
    buy.Kickoff();
  }

  ResBuf<Material> stock;
  RfqBuyPolicy buy;
};

class Seller : public TestAgent {
 public:
  Seller(Context* ctx, double price, Duration ttl = kLongTtl)
      : TestAgent(ctx), price_(price), ttl_(ttl) {}

  void EnterNotify() override {
    TestAgent::EnterNotify();
    sell.Init(this, &stock, "out", "bread", price_, ttl_, carrier);
    sell.Start();
  }

  void Build(Agent* parent) override {
    TestAgent::Build(parent);
    stock.Push(NewBlankMaterial(1));
  }

  ResBuf<Material> stock;
  RfqSellPolicy sell;
  std::string carrier;

 private:
  double price_;
  Duration ttl_;
};

class RfqPolicyTests : public ::testing::Test {
 protected:
  void Start(Duration horizon) {
    rec.RegisterBackend(&db);
    SimInfo info(1, kPost2038Year);
    info.dt = horizon.seconds();
    info.event_log = true;
    ctx.InitSim(info);
  }

  void Run() {
    timer.RunSim();
    rec.Flush();
  }

  QueryResult Events(const std::string& field, const std::string& value) {
    std::vector<Cond> conditions{Cond(field, "==", value)};
    return db.Query("EventLog", &conditions);
  }

  SqliteBack db{":memory:"};
  Recorder rec;
  Timer timer;
  Context ctx{&timer, &rec};
  Buyer buyer{&ctx};
};

// The buyer built first still trades, receives its callback, and fills up.
TEST_F(RfqPolicyTests, DirectDeliveryAndTransaction) {
  Start(kLongTtl);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.Build(nullptr);
  auto offered = seller.stock.Peek();
  int deliveries = 0;
  buyer.buy.SetReceiveCallback([&](Material::Ptr received) {
    ++deliveries;
    EXPECT_EQ(received, buyer.stock.Peek());
  });

  // Rewiring either port on repeated entry must preserve the first alarm.
  buyer.EnterNotify();
  seller.EnterNotify();
  Run();
  EXPECT_EQ(1, deliveries);
  ASSERT_EQ(1, buyer.stock.count());
  EXPECT_EQ(offered, buyer.stock.Peek());
  EXPECT_TRUE(seller.stock.empty());
  EXPECT_DOUBLE_EQ(kLowPricePerKg, offered->unit_value());

  auto mail = Events("Class", "message");
  const std::vector<std::string> sequence{"Rfq", "Offer", "Order", "Delivery"};
  ASSERT_EQ(sequence.size(), mail.rows.size());
  auto conversation = mail.GetVal<int64_t>("Conversation");
  EXPECT_NE(kNoConversation, conversation);
  for (int row = 0; row < sequence.size(); ++row) {
    EXPECT_EQ(sequence[row], mail.GetVal<std::string>("Name", row));
    EXPECT_EQ(conversation, mail.GetVal<int64_t>("Conversation", row));
    EXPECT_EQ("ok", mail.GetVal<std::string>("Outcome", row));
  }
  auto delivery = Events("Name", "Delivery");
  Json::Value payload;
  ASSERT_TRUE(Json::Reader().parse(delivery.GetVal<std::string>("Payload"),
                                   payload));
  EXPECT_EQ(offered->state_id(), payload["material"].asInt());
  EXPECT_EQ(seller.id(), payload["seller"].asInt());

  auto trades = db.Query("Transactions", nullptr);
  ASSERT_EQ(1, trades.rows.size());
  EXPECT_EQ(0, trades.GetVal<int>("TransactionId"));
  EXPECT_EQ(seller.id(), trades.GetVal<int>("SenderId"));
  EXPECT_EQ(buyer.id(), trades.GetVal<int>("ReceiverId"));
  EXPECT_EQ(offered->state_id(), trades.GetVal<int>("ResourceId"));
  EXPECT_EQ("bread", trades.GetVal<std::string>("Commodity"));
  EXPECT_EQ((ctx.start_time() + kQuoteWindow).epoch_seconds(),
            trades.GetVal<int64_t>("Time"));
  EXPECT_DOUBLE_EQ(kLowPricePerKg, trades.GetVal<double>("UnitCost"));
  EXPECT_DOUBLE_EQ(0, trades.GetVal<double>("UnitCostMod"));
  EXPECT_DOUBLE_EQ(kLowPricePerKg, trades.GetVal<double>("ArcCost"));
}

// The later, cheaper bid wins. The rejected seller can fill the next round.
TEST_F(RfqPolicyTests, LosingReservationReleasedBeforeExpiry) {
  Start(kQuoteWindow + kQuoteWindow);
  constexpr double kTwoRoundsKg = 2;
  buyer.stock.capacity(kTwoRoundsKg);
  buyer.Build(nullptr);
  Seller expensive(&ctx, kHighPricePerKg);
  Seller cheap(&ctx, kLowPricePerKg);
  expensive.Build(nullptr);
  cheap.Build(nullptr);
  Run();

  auto trades = db.Query("Transactions", nullptr);
  ASSERT_EQ(2, trades.rows.size());
  EXPECT_EQ(cheap.id(), trades.GetVal<int>("SenderId", 0));
  EXPECT_EQ(expensive.id(), trades.GetVal<int>("SenderId", 1));
  auto declines = Events("Name", "Reject");
  ASSERT_EQ(1, declines.rows.size());
  EXPECT_EQ(expensive.id(), declines.GetVal<int>("TargetAgent"));
  EXPECT_DOUBLE_EQ(kTwoRoundsKg, buyer.stock.quantity());
}

// Equal prices go to the offer received first, even with reverse build order.
TEST_F(RfqPolicyTests, EarliestOfferBreaksPriceTie) {
  Start(kQuoteWindow);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller first(&ctx, kLowPricePerKg);
  Seller second(&ctx, kLowPricePerKg);
  second.Build(nullptr);
  first.Build(nullptr);
  Run();

  auto offers = Events("Name", "Offer");
  ASSERT_EQ(2, offers.rows.size());
  EXPECT_EQ(first.id(), offers.GetVal<int>("FromAgent"));
  auto trades = db.Query("Transactions", nullptr);
  ASSERT_EQ(1, trades.rows.size());
  EXPECT_EQ(first.id(), trades.GetVal<int>("SenderId"));
}

// At a shared deadline the expiry alarm beats Order. Both sides can try again.
TEST_F(RfqPolicyTests, ExpiredOrderFreesStockAndBuyerSpace) {
  Start(kQuoteWindow);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg, kQuoteWindow);
  seller.Build(nullptr);
  Run();

  auto orders = Events("Name", "Order");
  auto rejects = Events("Name", "Reject");
  ASSERT_EQ(1, orders.rows.size());
  ASSERT_EQ(1, rejects.rows.size());
  EXPECT_EQ(orders.GetVal<int64_t>("Conversation"),
            rejects.GetVal<int64_t>("Conversation"));
  EXPECT_EQ(buyer.id(), rejects.GetVal<int>("TargetAgent"));

  auto offers = Events("Name", "Offer");
  ASSERT_EQ(2, offers.rows.size());
  EXPECT_NE(offers.GetVal<int64_t>("Conversation", 0),
            offers.GetVal<int64_t>("Conversation", 1));
  Json::Value payload;
  ASSERT_TRUE(Json::Reader().parse(offers.GetVal<std::string>("Payload", 1),
                                   payload));
  EXPECT_DOUBLE_EQ(1, payload["quantity"].asDouble());
  EXPECT_EQ(0, db.Tables().count("Transactions"));
  EXPECT_TRUE(buyer.stock.empty());
  EXPECT_DOUBLE_EQ(1, seller.stock.quantity());
}

// A late offer is explicitly declined, freeing the stock for a later round.
TEST_F(RfqPolicyTests, DeclinesOfferFromOldConversation) {
  Start(kQuoteWindow + kRetryDelay + kQuoteWindow);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.Build(nullptr);

  // Seed a queued RFQ from a previous round. It reaches the seller just
  // before the current RFQ, so the single kg is initially reserved for it.
  auto old = ctx.NextConversationId();
  MessageHeader hdr{buyer.buy.address(), seller.sell.address(), old,
                    ctx.time()};
  timer.Post({hdr, std::make_shared<Rfq>("bread", 1)});
  Run();

  auto declines = Events("Name", "Reject");
  ASSERT_EQ(1, declines.rows.size());
  EXPECT_EQ(old, declines.GetVal<int64_t>("Conversation"));
  EXPECT_EQ(seller.id(), declines.GetVal<int>("TargetAgent"));
  EXPECT_DOUBLE_EQ(1, buyer.stock.quantity());
  auto trades = db.Query("Transactions", nullptr);
  ASSERT_EQ(1, trades.rows.size());
  EXPECT_EQ(ctx.end_time().epoch_seconds(), trades.GetVal<int64_t>("Time"));
}

// With no suppliers the buyer sleeps for exactly the retry interval.
TEST_F(RfqPolicyTests, EmptyDirectoryRetries) {
  Start(kRetryDelay);
  buyer.Build(nullptr);
  Run();

  auto wakes = Events("Name", "RfqBuyPolicy::RequestRound");
  ASSERT_EQ(2, wakes.rows.size());
  EXPECT_EQ(ctx.start_time().epoch_seconds(), wakes.GetVal<int64_t>("Time"));
  EXPECT_EQ((ctx.start_time() + kRetryDelay).epoch_seconds(),
            wakes.GetVal<int64_t>("Time", 1));
  EXPECT_TRUE(Events("Class", "message").rows.empty());
}

// Any port on the buyer's own agent is skipped, while other sellers can trade.
TEST_F(RfqPolicyTests, SkipsOwnAgent) {
  Start(kQuoteWindow);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  ResBuf<Material> own_stock;
  own_stock.Push(NewBlankMaterial(1));
  RfqSellPolicy own_sell;
  own_sell.Init(&buyer, &own_stock, "out", "bread", kLowPricePerKg, kLongTtl);
  own_sell.Start();
  Seller seller(&ctx, kLowPricePerKg);
  seller.Build(nullptr);
  Run();

  auto requests = Events("Name", "Rfq");
  ASSERT_EQ(1, requests.rows.size());
  EXPECT_EQ(seller.id(), requests.GetVal<int>("TargetAgent"));
  EXPECT_DOUBLE_EQ(1, buyer.stock.quantity());
}

// The owner asks again on both sides of the deadline, before Delivery runs.
class ImpatientBuyer : public Buyer {
 public:
  using Buyer::Buyer;

  void Build(Agent* parent) override {
    Buyer::Build(parent);
    // This alarm enters the queue before the first round posts CloseQuotes.
    SetAlarm(kQuoteWindow, &ImpatientBuyer::WhileCollecting);
  }

  void WhileCollecting() {
    buy.RequestNow();
    // With zero delay, FIFO puts this after CloseQuotes, and alarm
    // priority puts it before the Order message. Transport tests delay
    // this second check until the shipment is in transit.
    SetAlarm(attempt_delay, &ImpatientBuyer::WhileAwaitingDelivery);
  }

  void WhileAwaitingDelivery() { buy.RequestNow(); }

  Duration attempt_delay;
};
CYCLUS_REGISTER_ALARM(ImpatientBuyer, WhileCollecting);
CYCLUS_REGISTER_ALARM(ImpatientBuyer, WhileAwaitingDelivery);

// An open round and then a fully committed buffer each suppress another RFQ.
TEST_F(RfqPolicyTests, RequestNowAccountsForOutstandingWork) {
  Start(kQuoteWindow);
  ImpatientBuyer impatient(&ctx);
  impatient.stock.capacity(1);
  impatient.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.Build(nullptr);
  Run();

  EXPECT_EQ(1, Events("Name", "Rfq").rows.size());
  EXPECT_DOUBLE_EQ(1, impatient.stock.quantity());
}

class TransportTests : public RfqPolicyTests {
 protected:
  // Configure and clone the installed archetype the same way XML startup
  // does, including reading its initial state from the backend.
  void LoadPrototype(Duration transit_time) {
    Agent* carrier = DynamicModule::Make(&ctx, spec);
    std::stringstream xml;
    xml << "<facility><name>" << kCarrierName << "</name><config><Transport>"
        << "<transit_time>" << transit_time.seconds() << "</transit_time>"
        << "</Transport></config></facility>";
    XMLParser parser;
    parser.Init(xml);
    InfileTree config(parser);
    carrier->Agent::InfileToDb(&config, DbInit(carrier, true));
    carrier->InfileToDb(&config, DbInit(carrier));
    rec.Flush();

    CondInjector by_id(&db, {Cond("AgentId", "==", carrier->id())});
    PrefixInjector base(&by_id, "AgentState");
    carrier->Agent::InitFrom(&base);
    PrefixInjector state(&by_id, StatePrefix());
    carrier->InitFrom(&state);
    ctx.AddPrototype(kCarrierName, carrier);
  }

  std::string StatePrefix() { return "AgentState" + spec.Sanitize(); }

  AgentSpec spec{":agents:Transport"};
};

// The lowest-id carrier delivers exactly one transit interval after sale.
TEST_F(TransportTests, DeliversAfterTransit) {
  Start(kQuoteWindow + kTransitTime);
  LoadPrototype(kTransitTime);
  Agent* first = ctx.CreateAgent<Agent>(kCarrierName);
  Agent* second = ctx.CreateAgent<Agent>(kCarrierName);
  second->Build(nullptr);
  first->Build(nullptr);
  first->EnterNotify();

  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.carrier = kCarrierName;
  seller.Build(nullptr);
  auto goods = seller.stock.Peek();

  Time received;
  buyer.buy.SetReceiveCallback([&](Material::Ptr material) {
    EXPECT_EQ(goods, material);
    received = ctx.time();
  });
  Run();

  const Time depart = ctx.start_time() + kQuoteWindow;
  const Time arrive = depart + kTransitTime;
  EXPECT_EQ(arrive, received);
  EXPECT_DOUBLE_EQ(1, buyer.stock.quantity());

  auto orders = Events("Name", "Order");
  auto consignments = Events("Name", "ConsignRequest");
  auto deliveries = Events("Name", "Delivery");
  ASSERT_EQ(1, orders.rows.size());
  ASSERT_EQ(1, consignments.rows.size());
  ASSERT_EQ(1, deliveries.rows.size());
  EXPECT_EQ(first->id(), consignments.GetVal<int>("TargetAgent"));
  EXPECT_EQ(first->id(), deliveries.GetVal<int>("FromAgent"));
  EXPECT_EQ("in", deliveries.GetVal<std::string>("TargetPort"));
  EXPECT_EQ("ok", deliveries.GetVal<std::string>("Outcome"));
  const auto conversation = orders.GetVal<int64_t>("Conversation");
  EXPECT_EQ(conversation, consignments.GetVal<int64_t>("Conversation"));
  EXPECT_EQ(conversation, deliveries.GetVal<int64_t>("Conversation"));
  EXPECT_EQ(depart.epoch_seconds(), orders.GetVal<int64_t>("Time"));

  auto trades = db.Query("Transactions", nullptr);
  auto shipments = db.Query("Shipments", nullptr);
  ASSERT_EQ(1, trades.rows.size());
  ASSERT_EQ(1, shipments.rows.size());
  EXPECT_EQ(depart.epoch_seconds(), trades.GetVal<int64_t>("Time"));
  EXPECT_EQ(seller.id(), trades.GetVal<int>("SenderId"));
  EXPECT_EQ(buyer.id(), trades.GetVal<int>("ReceiverId"));
  EXPECT_EQ(0, shipments.GetVal<int>("ShipmentId"));
  EXPECT_EQ(first->id(), shipments.GetVal<int>("CarrierId"));
  EXPECT_EQ(seller.id(), shipments.GetVal<int>("SellerId"));
  EXPECT_EQ(buyer.id(), shipments.GetVal<int>("ReceiverId"));
  EXPECT_EQ(goods->state_id(), shipments.GetVal<int>("ResourceId"));
  EXPECT_EQ("bread", shipments.GetVal<std::string>("Commodity"));
  EXPECT_EQ(depart.epoch_seconds(), shipments.GetVal<int64_t>("DepartTime"));
  EXPECT_EQ(arrive.epoch_seconds(), shipments.GetVal<int64_t>("ArriveTime"));
  EXPECT_TRUE(shipments.GetVal<bool>("Delivered"));
  EXPECT_EQ(0, db.Tables().count("AgentStateInventories"));
}

// A buyer with no spare capacity cannot order again while goods are in transit.
TEST_F(TransportTests, OutstandingOrderReservesSpaceInTransit) {
  Start(kQuoteWindow + kTransitTime);
  LoadPrototype(kTransitTime);
  ctx.CreateAgent<Agent>(kCarrierName)->Build(nullptr);
  ImpatientBuyer impatient(&ctx);
  impatient.attempt_delay = Duration::Seconds(1);
  impatient.stock.capacity(1);
  impatient.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.carrier = kCarrierName;
  seller.Build(nullptr);
  seller.stock.Push(NewBlankMaterial(1));
  Run();

  auto attempts = Events("Name", "ImpatientBuyer::WhileAwaitingDelivery");
  ASSERT_EQ(1, attempts.rows.size());
  const Time check_time =
      ctx.start_time() + kQuoteWindow + impatient.attempt_delay;
  EXPECT_EQ(check_time.epoch_seconds(), attempts.GetVal<int64_t>("Time"));
  EXPECT_EQ(1, Events("Name", "Rfq").rows.size());
  EXPECT_DOUBLE_EQ(1, impatient.stock.quantity());
  EXPECT_DOUBLE_EQ(1, seller.stock.quantity());
}

// A departed buyer leaves the goods and their full-width metadata in custody.
TEST_F(TransportTests, KeepsShipmentForDepartedBuyer) {
  Start(kQuoteWindow + kTransitTime);
  LoadPrototype(kTransitTime);
  Agent* carrier = ctx.CreateAgent<Agent>(kCarrierName);
  carrier->Build(nullptr);
  Buyer* departing = new Buyer(&ctx);
  departing->Build(nullptr);
  const AgentId buyer_id = departing->id();
  const Time depart = ctx.start_time() + kQuoteWindow;
  const Time arrive = depart + kTransitTime;
  ctx.SchedDecom(departing, depart + Duration::Seconds(1));
  Seller seller(&ctx, kLowPricePerKg);
  seller.carrier = kCarrierName;
  seller.Build(nullptr);
  auto composition = seller.stock.Pop(1)->comp();
  auto goods = Material::Create(&seller, 1, composition);
  seller.stock.Push(goods);
  Run();

  EXPECT_EQ(nullptr, ctx.GetAgent(buyer_id));
  EXPECT_TRUE(Events("Name", "Delivery").rows.empty());
  auto shipments = db.Query("Shipments", nullptr);
  ASSERT_EQ(1, shipments.rows.size());
  EXPECT_FALSE(shipments.GetVal<bool>("Delivered"));
  EXPECT_EQ(buyer_id, shipments.GetVal<int>("ReceiverId"));
  EXPECT_EQ(arrive.epoch_seconds(), shipments.GetVal<int64_t>("ArriveTime"));
  int shipment_id = shipments.GetVal<int>("ShipmentId");
  std::vector<Cond> final_state{
      Cond("AgentId", "==", carrier->id()),
      Cond("SimTime", "==", arrive.epoch_seconds())};
  auto info = db.Query(StatePrefix() + "Info", &final_state);
  ASSERT_EQ(1, info.rows.size());
  using ShipmentTimes = std::map<int, int64_t>;
  using ShipmentObjects = std::map<int, int>;
  auto object_ids = info.GetVal<ShipmentObjects>("in_transit");
  ASSERT_EQ(1, object_ids.count(shipment_id));
  EXPECT_EQ(goods->obj_id(), object_ids.at(shipment_id));
  auto departure_times = info.GetVal<ShipmentTimes>("depart_time");
  ASSERT_EQ(1, departure_times.count(shipment_id));
  EXPECT_EQ(depart.epoch_seconds(), departure_times.at(shipment_id));
  auto orders = Events("Name", "Order");
  ASSERT_EQ(1, orders.rows.size());
  auto conversations = info.GetVal<ShipmentTimes>("conversation");
  ASSERT_EQ(1, conversations.count(shipment_id));
  EXPECT_EQ(orders.GetVal<int64_t>("Conversation"),
            conversations.at(shipment_id));

  auto cargo = db.Query("AgentStateInventories", &final_state);
  ASSERT_EQ(1, cargo.rows.size());
  EXPECT_EQ("in_transit", cargo.GetVal<std::string>("InventoryName"));
  EXPECT_EQ(goods->state_id(), cargo.GetVal<int>("ResourceId"));
}

// An unknown carrier warns and the seller ships directly at order time.
TEST_F(TransportTests, UnknownCarrierFallsBackToDirectDelivery) {
  Start(kQuoteWindow);
  buyer.stock.capacity(1);
  buyer.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.carrier = kCarrierName;
  seller.Build(nullptr);

  const LogLevel previous_level = Logger::ReportLevel();
  Logger::SetReportLevel(LEV_WARN);
  testing::internal::CaptureStdout();
  Run();
  auto log = testing::internal::GetCapturedStdout();
  Logger::SetReportLevel(previous_level);
  EXPECT_NE(std::string::npos, log.find("No carrier named 'Truck'"));
  EXPECT_DOUBLE_EQ(1, buyer.stock.quantity());
  auto delivery = Events("Name", "Delivery");
  ASSERT_EQ(1, delivery.rows.size());
  EXPECT_EQ(seller.id(), delivery.GetVal<int>("FromAgent"));
  EXPECT_EQ(ctx.end_time().epoch_seconds(), delivery.GetVal<int64_t>("Time"));
  EXPECT_TRUE(Events("Name", "ConsignRequest").rows.empty());
  EXPECT_EQ(0, db.Tables().count("Shipments"));
}

// A carrier must enter with a positive transit interval.
TEST_F(TransportTests, RejectsZeroTransitTime) {
  Start(kLongTtl);
  LoadPrototype(Duration());
  Agent* carrier = ctx.CreateAgent<Agent>(kCarrierName);
  EXPECT_THROW(carrier->Build(nullptr), ValueError);
  EXPECT_TRUE(ctx.SuppliersOf("carrier:Truck").empty());
}

// A firm offer to one buyer makes that stock unavailable to a competing RFQ.
TEST_F(RfqPolicyTests, ConcurrentBuyersShareLimitedStock) {
  Start(kQuoteWindow);
  Buyer second(&ctx);
  buyer.stock.capacity(1);
  second.stock.capacity(1);
  buyer.Build(nullptr);
  second.Build(nullptr);
  Seller seller(&ctx, kLowPricePerKg);
  seller.Build(nullptr);
  Run();

  EXPECT_EQ(2, Events("Name", "Rfq").rows.size());
  EXPECT_EQ(1, Events("Name", "Offer").rows.size());
  EXPECT_DOUBLE_EQ(1, buyer.stock.quantity());
  EXPECT_TRUE(second.stock.empty());
}

// Zero or negative intervals cannot schedule a valid RFQ round or expiry.
TEST_F(RfqPolicyTests, RejectsNonpositiveDurations) {
  RfqSellPolicy sell;
  for (Duration invalid : {Duration(), Duration::Seconds(-1)}) {
    EXPECT_THROW(buyer.buy.Init(&buyer, &buyer.stock, "in", "bread", 1,
                                invalid, kRetryDelay), ValueError);
    EXPECT_THROW(buyer.buy.Init(&buyer, &buyer.stock, "in", "bread", 1,
                                kQuoteWindow, invalid), ValueError);
    EXPECT_THROW(sell.Init(&buyer, &buyer.stock, "out", "bread",
                           kLowPricePerKg, invalid), ValueError);
  }
}

// The sixth registered letter records the material state id and buyer's port.
TEST_F(RfqPolicyTests, ConsignmentPayload) {
  auto material = NewBlankMaterial(1);
  Address to{buyer.id(), "in"};
  Seller seller(&ctx, kLowPricePerKg);
  ConsignRequest request(material, to, seller.id(), "bread", kLowPricePerKg);
  EXPECT_EQ(std::type_index(typeid(ConsignRequest)),
            MessageRegistry::Instance().TypeForName(request.TypeName()));
  auto payload = request.ToJson();
  EXPECT_EQ(material->state_id(), payload["material"].asInt());
  EXPECT_EQ(to.agent, payload["deliver_to"]["agent"].asInt());
  EXPECT_EQ(to.port, payload["deliver_to"]["port"].asString());
  EXPECT_EQ(seller.id(), payload["seller"].asInt());
  EXPECT_EQ("bread", payload["commodity"].asString());
  EXPECT_DOUBLE_EQ(kLowPricePerKg, payload["unit_cost"].asDouble());
}

}  // namespace
}  // namespace toolkit
}  // namespace cyclus
