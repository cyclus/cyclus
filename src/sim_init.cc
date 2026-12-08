#include "sim_init.h"

#include <limits>

#include "event_record.h"
#include "timer.h"
#include "platform.h"
#include "region.h"

namespace cyclus {

class Dummy : public Region {
 public:
  Dummy(Context* ctx) : Region(ctx) {}
  Dummy* Clone() { return NULL; }
};

void SimInit::Init(Recorder* r, QueryableBackend* b) {
  // DES-DEMO DISCONNECTED: Snapshot reconstruction cannot recover alarms.
  // Full implementation: restore live events and ids before resuming.
  throw StateError("Snapshot initialization is not implemented in DES demo");
}

void SimInit::Restart(QueryableBackend* b, boost::uuids::uuid sim_id, Time t) {
  LoadEventQueue();
}

void SimInit::LoadEventQueue() {
  // DES-DEMO DISCONNECTED: Reading and restoring the live event queue.
  // Full implementation: select a checkpoint and restore its clock, agents,
  // resources and counters. Wire ports through EnterNotify. Rebuild alarms
  // and messages through their registries, resolving material state IDs.
  // Rebuild kernel operations and reinstall the original keys along with
  // the alarm ownership and pending decommission indexes.
  throw StateError("Event queue restoration is not implemented in DES demo");
}

void SimInit::Branch(QueryableBackend* b, boost::uuids::uuid prev_sim_id, Time t,
                     boost::uuids::uuid new_sim_id) {
  throw Error("simulation branching feature not implemented");
}

void SimInit::Snapshot(Context* ctx) {
  const int64_t now = ctx->time().epoch_seconds();
  Timer& timer = *ctx->ti_;
  if (timer.next_snapshot_id_ == std::numeric_limits<int64_t>::max()) {
    throw StateError("Snapshot sequence exhausted");
  }
  const int64_t snapshot_id = timer.next_snapshot_id_++;
  ctx->NewDatum("Snapshots")
      ->AddVal("SnapshotId", snapshot_id)
      ->AddVal("Time", now)
      ->Record();

  // Only deployed agents have live state. Walking the id index also makes
  // snapshot rows reproducible across processes with different addresses.
  for (const auto& entry : ctx->active_agents_) {
    SimInit::SnapAgent(entry.second);
  }

  // A database column has one type across all rows. The event sequence and
  // conversation id require INT64, so widen the older counters at this edge.
  auto save_id = [ctx, now, snapshot_id](const std::string& name, int64_t next) {
    ctx->NewDatum("NextIds")
        ->AddVal("SnapshotId", snapshot_id)
        ->AddVal("Time", now)
        ->AddVal("Object", name)
        ->AddVal("NextId", next)
        ->Record();
  };
  save_id("Agent", Agent::next_id_);
  save_id("Transaction", ctx->trans_id_);
  save_id("Composition", Composition::next_id_);
  save_id("ResourceState", Resource::nextstate_id_);
  save_id("ResourceObj", Resource::nextobj_id_);
  save_id("Product", Product::next_qualid_);
  save_id("Conversation", ctx->conversation_id_);
  save_id("EventSeq", timer.next_seq());

  for (const Event* event : timer.queue_.LiveEvents()) {
    // The queue row stores the event's due time. The checkpoint clock is
    // recorded separately in Snapshots under the same SnapshotId.
    NewEventDatum(*ctx, *event, event->key.time, snapshot_id)->Record();
  }
}

void SimInit::SnapAgent(Agent* m) {
  // call manually without agent impl injected to keep all Agent state in a
  // single, consolidated db table
  m->Agent::Snapshot(DbInit(m, true));

  m->Snapshot(DbInit(m));
  Inventories invs = m->SnapshotInv();
  Context* ctx = m->context();

  Inventories::iterator it;
  for (it = invs.begin(); it != invs.end(); ++it) {
    std::string name = it->first;
    std::vector<Resource::Ptr> inv = it->second;
    for (int i = 0; i < inv.size(); ++i) {
      ctx->NewDatum("AgentStateInventories")
          ->AddVal("AgentId", m->id())
          ->AddVal("SimTime", ctx->time().epoch_seconds())
          ->AddVal("InventoryName", name)
          ->AddVal("ResourceId", inv[i]->state_id())
          ->Record();
    }
  }
}

// DES-DEMO DISCONNECTED: Legacy restore replays build/decom timestep tables.
// Full implementation: restore the snapshot and its ordered queue together.
#if 0
void SimInit::LoadInfo() {
  QueryResult qr = b_->Query("Info", NULL);
  int dur = qr.GetVal<int>("Duration");
  int y0 = qr.GetVal<int>("InitialYear");
  int m0 = qr.GetVal<int>("InitialMonth");
  std::string h = qr.GetVal<std::string>("Handle");
  QueryResult dq = b_->Query("DecayMode", NULL);
  std::string d = dq.GetVal<std::string>("Decay");
  si_ = SimInfo(dur, y0, m0, h, d);

  si_.seed = qr.GetVal<int>("Seed");
  si_.stride = qr.GetVal<int>("Stride");

  si_.parent_sim = qr.GetVal<boost::uuids::uuid>("ParentSimId");

  // Simulations recorded before configurable decay thresholds use the default.
  if (b_->Tables().count("DecayThreshold") != 0) {
    qr = b_->Query("DecayThreshold", NULL);
    si_.decay_eps = qr.GetVal<double>("Epsilon");
  }

  qr = b_->Query("TimeStepDur", NULL);
  // TODO: when the backends support uint64_t, the int template here
  // should be updated to uint64_t.
  si_.dt = qr.GetVal<int>("DurationSecs");

  qr = b_->Query("Epsilon", NULL);
  si_.eps = qr.GetVal<double>("GenericEpsilon");
  si_.eps_rsrc = qr.GetVal<double>("ResourceEpsilon");

  qr = b_->Query("InfoExplicitInv", NULL);
  si_.explicit_inventory = qr.GetVal<bool>("RecordInventory");
  si_.explicit_inventory_compact = qr.GetVal<bool>("RecordInventoryCompact");

  ctx_->InitSim(si_);
}

void SimInit::LoadRecipes() {
  QueryResult qr;
  try {
    qr = b_->Query("Recipes", NULL);
  } catch (std::exception err) {
    return;
  }  // table doesn't exist (okay)

  for (int i = 0; i < qr.rows.size(); ++i) {
    std::string recipe = qr.GetVal<std::string>("Recipe", i);
    int stateid = qr.GetVal<int>("QualId", i);
    Composition::Ptr c = LoadComposition(b_, stateid);
    ctx_->AddRecipe(recipe, c);
  }
}

void SimInit::LoadPackages() {
  QueryResult qr;
  try {
    qr = b_->Query("Packages", NULL);
  } catch (std::exception err) {
    return;
  }  // table doesn't exist (okay)

  for (int i = 0; i < qr.rows.size(); ++i) {
    std::string name = qr.GetVal<std::string>("PackageName", i);
    double fill_min = qr.GetVal<double>("FillMin", i);
    double fill_max = qr.GetVal<double>("FillMax", i);
    std::string strategy = qr.GetVal<std::string>("Strategy", i);

    if (name != Package::unpackaged_name()) {
      ctx_->AddPackage(name, fill_min, fill_max, strategy);
    } else {
      ctx_->RecordPackage(Package::unpackaged());
    }
  }
}

void SimInit::LoadTransportUnits() {
  QueryResult qr;
  try {
    qr = b_->Query("TransportUnits", NULL);
  } catch (std::exception err) {
    return;
  }  // table doesn't exist (okay)

  for (int i = 0; i < qr.rows.size(); ++i) {
    std::string name = qr.GetVal<std::string>("TransportUnitName", i);
    int fill_min = qr.GetVal<int>("FillMin", i);
    int fill_max = qr.GetVal<int>("FillMax", i);
    std::string strategy = qr.GetVal<std::string>("Strategy", i);

    if (name != TransportUnit::unrestricted_name()) {
      ctx_->AddTransportUnit(name, fill_min, fill_max, strategy);
    } else {
      ctx_->RecordTransportUnit(TransportUnit::unrestricted());
    }
  }
}

void* SimInit::LoadPreconditioner(std::string name) {
  using std::map;
  using std::string;
  void* precon = NULL;
  map<string, double> commod_order;
  try {
    QueryResult qr = b_->Query("CommodPriority", NULL);
    for (int i = 0; i < qr.rows.size(); ++i) {
      std::string commod = qr.GetVal<string>("Commodity", i);
      double order = qr.GetVal<double>("SolutionOrder", i);
      commod_order[commod] = order;
    }
  } catch (std::exception err) {
    return NULL;
  }  // table doesn't exist (okay)

  // actually create and return the preconditioner
  if (name == "greedy") {
    precon =
        new GreedyPreconditioner(commod_order, GreedyPreconditioner::REVERSE);
  } else {
    throw ValueError(
        "The name of the preconditioner was not recognized, "
        "got '" +
        name + "'.");
  }
  return precon;
}

ExchangeSolver* SimInit::LoadGreedySolver(bool exclusive,
                                          std::set<std::string> tables) {
  using std::set;
  using std::string;
  ExchangeSolver* solver;
  void* precon = NULL;
  string precon_name = string("greedy");

  string solver_info = string("GreedySolverInfo");
  if (0 < tables.count(solver_info)) {
    QueryResult qr = b_->Query(solver_info, NULL);
    if (qr.rows.size() > 0) {
      precon_name = qr.GetVal<string>("Preconditioner");
    }
  }

  precon = LoadPreconditioner(precon_name);
  if (precon == NULL) {
    solver = new GreedySolver(exclusive);
  } else {
    solver = new GreedySolver(exclusive,
                              reinterpret_cast<GreedyPreconditioner*>(precon));
  }
  return solver;
}

ExchangeSolver* SimInit::LoadCoinSolver(bool exclusive,
                                        std::set<std::string> tables) {
#if CYCLUS_HAS_COIN
  ExchangeSolver* solver;
  double timeout;
  bool verbose, mps;

  std::string solver_info = "CoinSolverInfo";
  if (0 < tables.count(solver_info)) {
    QueryResult qr = b_->Query(solver_info, NULL);
    timeout = qr.GetVal<double>("Timeout");
    verbose = qr.GetVal<bool>("Verbose");
    mps = qr.GetVal<bool>("Mps");
  }

  // set timeout to default if input value is non-positive
  timeout = timeout <= 0 ? ProgSolver::kDefaultTimeout : timeout;
  solver = new ProgSolver("cbc", timeout, exclusive, verbose, mps);
  return solver;
#else
  throw cyclus::Error(
      "Cyclus was not compiled with COIN support, cannot load solver.");
#endif
}

void SimInit::LoadSolverInfo() {
  using std::set;
  using std::string;
  // context will delete solver
  ExchangeSolver* solver;
  string solver_name;
  bool exclusive_orders;

  // load in possible Solver info, needs to be optional to
  // maintain backwards compatibility, defaults above.
  set<string> tables = b_->Tables();
  string solver_info = string("SolverInfo");
  if (0 < tables.count(solver_info)) {
    QueryResult qr = b_->Query(solver_info, NULL);
    if (qr.rows.size() > 0) {
      solver_name = qr.GetVal<string>("Solver");
      exclusive_orders = qr.GetVal<bool>("ExclusiveOrders");
    }
  }

  if (solver_name == "greedy") {
    solver = LoadGreedySolver(exclusive_orders, tables);
  } else if (solver_name == "coin-or") {
    solver = LoadCoinSolver(exclusive_orders, tables);
  } else {
    throw ValueError(
        "The name of the solver was not recognized, "
        "got '" +
        solver_name + "'.");
  }

  ctx_->solver(solver);
}

void SimInit::LoadPrototypes() {
  QueryResult qr = b_->Query("Prototypes", NULL);
  for (int i = 0; i < qr.rows.size(); ++i) {
    std::string proto = qr.GetVal<std::string>("Prototype", i);
    int agentid = qr.GetVal<int>("AgentId", i);
    std::string impl = qr.GetVal<std::string>("Spec", i);
    AgentSpec spec(impl);

    Agent* m = DynamicModule::Make(ctx_, spec);
    m->id_ = agentid;

    // note that we don't filter by SimTime here because prototypes remain
    // static over the life of the simulation and we only snapshot them once
    // when the simulation is initialized.
    std::vector<Cond> conds;
    conds.push_back(Cond("AgentId", "==", agentid));
    CondInjector ci(b_, conds);
    PrefixInjector pi(&ci, "AgentState");

    // call manually without agent impl injected
    m->Agent::InitFrom(&pi);

    pi = PrefixInjector(&ci, "AgentState" + spec.Sanitize());
    m->InitFrom(&pi);
    ctx_->AddPrototype(proto, m);
  }
}

void SimInit::LoadInitialAgents() {
  // DO NOT call the agents' Build methods because the agents might modify the
  // state of their children and/or the simulation in ways that are only meant
  // to be done once; remember that we are initializing agents from a
  // simulation that was already started.

  // find all agents that are alive at the current timestep
  std::vector<Cond> conds;
  conds.push_back(Cond("EnterTime", "<=", t_));
  QueryResult qentry = b_->Query("AgentEntry", &conds);
  std::map<int, int> parentmap;   // map<agentid, parentid>
  std::map<int, Agent*> unbuilt;  // map<agentid, agent_ptr>
  for (int i = 0; i < qentry.rows.size(); ++i) {
    if (t_ > 0 && qentry.GetVal<int>("EnterTime", i) == t_) {
      // agent is scheduled to be built already
      continue;
    }
    int id = qentry.GetVal<int>("AgentId", i);
    std::vector<Cond> conds;
    conds.push_back(Cond("AgentId", "==", id));
    conds.push_back(Cond("ExitTime", "<", t_));
    try {
      QueryResult qexit = b_->Query("AgentExit", &conds);
      if (qexit.rows.size() != 0) {
        continue;  // agent was decomissioned before t_ - skip
      }
    } catch (std::exception err) {
    }  // table doesn't exist (okay)

    // if the agent wasn't decommissioned before t_ create and init it

    std::string proto = qentry.GetVal<std::string>("Prototype", i);
    std::string impl = qentry.GetVal<std::string>("Spec", i);
    AgentSpec spec(impl);
    Agent* m = DynamicModule::Make(ctx_, spec);

    // agent-kernel init
    m->prototype_ = proto;
    m->id_ = id;
    m->enter_time_ = qentry.GetVal<int>("EnterTime", i);
    unbuilt[id] = m;
    parentmap[id] = qentry.GetVal<int>("ParentId", i);

    // agent-custom init
    conds.pop_back();
    conds.push_back(Cond("SimTime", "==", t_));
    CondInjector ci(b_, conds);
    PrefixInjector pi(&ci, "AgentState");
    m->Agent::InitFrom(&pi);
    pi = PrefixInjector(&ci, "AgentState" + spec.Sanitize());
    m->InitFrom(&pi);
  }

  // construct agent hierarchy starting at roots (no parent) down
  std::map<int, Agent*>::iterator it = unbuilt.begin();
  std::vector<Agent*> enter_list;
  while (unbuilt.size() > 0) {
    int id = it->first;
    Agent* m = it->second;
    int parentid = parentmap[id];

    if (parentid == -1) {  // root agent
      m->Connect(NULL);
      agents_[id] = m;
      ++it;
      unbuilt.erase(id);
      enter_list.push_back(m);
    } else if (agents_.count(parentid) > 0) {  // parent is built
      m->Connect(agents_[parentid]);
      agents_[id] = m;
      ++it;
      unbuilt.erase(id);
      enter_list.push_back(m);
    } else {  // parent not built yet
      ++it;
    }
    if (it == unbuilt.end()) {
      it = unbuilt.begin();
    }
  }

  // notify all agents that they are active in a simulation AFTER the
  // parent-child hierarchy has been reconstructed.
  for (int i = 0; i < enter_list.size(); ++i) {
    enter_list[i]->EnterNotify();
  }
}

void SimInit::LoadInventories() {
  std::map<int, Agent*>::iterator it;
  for (it = agents_.begin(); it != agents_.end(); ++it) {
    Agent* m = it->second;
    std::vector<Cond> conds;
    conds.push_back(Cond("SimTime", "==", t_));
    conds.push_back(Cond("AgentId", "==", m->id()));
    QueryResult qr;
    try {
      qr = b_->Query("AgentStateInventories", &conds);
    } catch (std::exception err) {
      return;
    }  // table doesn't exist (okay)

    Inventories invs;
    for (int i = 0; i < qr.rows.size(); ++i) {
      std::string inv_name = qr.GetVal<std::string>("InventoryName", i);
      int state_id = qr.GetVal<int>("ResourceId", i);
      invs[inv_name].push_back(LoadResource(ctx_, b_, state_id));
    }
    m->InitInv(invs);
  }
}

void SimInit::LoadBuildSched() {
  std::vector<Cond> conds;
  conds.push_back(Cond("BuildTime", ">", t_));
  QueryResult qr;
  try {
    qr = b_->Query("BuildSchedule", &conds);
  } catch (std::exception err) {
    return;
  }  // table doesn't exist (okay)

  for (int i = 0; i < qr.rows.size(); ++i) {
    int t = qr.GetVal<int>("BuildTime", i);
    int parentid = qr.GetVal<int>("ParentId", i);
    std::string proto = qr.GetVal<std::string>("Prototype", i);
    ctx_->SchedBuild(agents_[parentid], proto, t);
  }
}

void SimInit::LoadDecomSched() {
  std::vector<Cond> conds;
  conds.push_back(Cond("DecomTime", ">=", t_));
  QueryResult qr;
  try {
    qr = b_->Query("DecomSchedule", &conds);
  } catch (std::exception err) {
    return;
  }  // table doesn't exist (okay)

  for (int i = 0; i < qr.rows.size(); ++i) {
    int t = qr.GetVal<int>("DecomTime", i);
    int agentid = qr.GetVal<int>("AgentId", i);
    ctx_->SchedDecom(agents_[agentid], t);
  }
}

void SimInit::LoadNextIds() {
  std::vector<Cond> conds;
  conds.push_back(Cond("Time", "==", t_));
  QueryResult qr = b_->Query("NextIds", &conds);
  for (int i = 0; i < qr.rows.size(); ++i) {
    std::string obj = qr.GetVal<std::string>("Object", i);
    if (obj == "Agent") {
      Agent::next_id_ = qr.GetVal<int>("NextId", i);
    } else if (obj == "Transaction") {
      ctx_->trans_id_ = qr.GetVal<int>("NextId", i);
    } else if (obj == "Composition") {
      Composition::next_id_ = qr.GetVal<int>("NextId", i);
    } else if (obj == "ResourceState") {
      Resource::nextstate_id_ = qr.GetVal<int>("NextId", i);
    } else if (obj == "ResourceObj") {
      Resource::nextobj_id_ = qr.GetVal<int>("NextId", i);
    } else if (obj == "Product") {
      Product::next_qualid_ = qr.GetVal<int>("NextId", i);
    } else {
      throw IOError("Unexpected value in NextIds table: " + obj);
    }
  }
}

#endif  // Legacy timestep restore

Material::Ptr SimInit::BuildMaterial(QueryableBackend* b, int resid) {
  Timer ti;
  Recorder rec;
  Context ctx(&ti, &rec);

  // manually make this "untracked" to prevent segfaulting and other such
  // terrors because the created context is destructed by SimInit at the end
  // of this function.
  Material::Ptr m = ResCast<Material>(SimInit::LoadResource(&ctx, b, resid));
  m->tracker_.DontTrack();
  m->ctx_ = NULL;
  return m;
}

Product::Ptr SimInit::BuildProduct(QueryableBackend* b, int resid) {
  Timer ti;
  Recorder rec;
  Context ctx(&ti, &rec);

  // manually make this "untracked" to prevent segfaulting and other such
  // terrors because the created context is destructed by SimInit at the end
  // of this function.
  Product::Ptr p = ResCast<Product>(SimInit::LoadResource(&ctx, b, resid));
  p->tracker_.DontTrack();
  p->ctx_ = NULL;
  return p;
}

Resource::Ptr SimInit::LoadResource(Context* ctx, QueryableBackend* b,
                                    int state_id) {
  std::vector<Cond> conds;
  conds.push_back(Cond("ResourceId", "==", state_id));
  QueryResult qr = b->Query("Resources", &conds);
  ResourceType type = qr.GetVal<ResourceType>("Type");
  int obj_id = qr.GetVal<int>("ObjId");

  Resource::Ptr r;
  if (type == Material::kType) {
    r = LoadMaterial(ctx, b, state_id);
  } else if (type == Product::kType) {
    r = LoadProduct(ctx, b, state_id);
  } else {
    throw IOError("Invalid resource type in output database: " + type);
  }

  r->state_id_ = state_id;
  r->obj_id_ = obj_id;
  return r;
}

Material::Ptr SimInit::LoadMaterial(Context* ctx, QueryableBackend* b,
                                    int state_id) {
  // get special material object state
  std::vector<Cond> conds;
  conds.push_back(Cond("ResourceId", "==", state_id));
  QueryResult qr = b->Query("MaterialInfo", &conds);
  Time prev_decay = Time::FromEpochSeconds(qr.GetVal<int64_t>("PrevDecayTime"));

  // get general resource object info
  conds.clear();
  conds.push_back(Cond("ResourceId", "==", state_id));
  qr = b->Query("Resources", &conds);
  double qty = qr.GetVal<double>("Quantity");
  int stateid = qr.GetVal<int>("QualId");

  // create the composition and material
  Composition::Ptr comp = LoadComposition(b, stateid);
  Agent* dummy = new Dummy(ctx);
  Material::Ptr mat = Material::Create(dummy, qty, comp);
  mat->prev_decay_time_ = prev_decay;
  ctx->DelAgent(dummy);

  return mat;
}

Composition::Ptr SimInit::LoadComposition(QueryableBackend* b, int stateid) {
  std::vector<Cond> conds;
  conds.push_back(Cond("QualId", "==", stateid));
  QueryResult qr = b->Query("Compositions", &conds);
  CompMap cm;
  for (int i = 0; i < qr.rows.size(); ++i) {
    int nucid = qr.GetVal<int>("NucId", i);
    double mass_frac = qr.GetVal<double>("MassFrac", i);
    cm[nucid] = mass_frac;
  }
  Composition::Ptr c = Composition::CreateFromMass(cm);
  c->recorded_ = true;
  c->id_ = stateid;
  return c;
}

Product::Ptr SimInit::LoadProduct(Context* ctx, QueryableBackend* b,
                                  int state_id) {
  // get general resource object info
  std::vector<Cond> conds;
  conds.push_back(Cond("ResourceId", "==", state_id));
  QueryResult qr = b->Query("Resources", &conds);
  double qty = qr.GetVal<double>("Quantity");
  int stateid = qr.GetVal<int>("QualId");

  // get special Product internal state
  conds.clear();
  conds.push_back(Cond("QualId", "==", stateid));
  qr = b->Query("Products", &conds);
  std::string quality = qr.GetVal<std::string>("Quality");

  // set static quality-stateid map to have same vals as db
  Product::qualids_[quality] = stateid;

  Agent* dummy = new Dummy(ctx);
  Product::Ptr r = Product::Create(dummy, qty, quality);
  ctx->DelAgent(dummy);
  return r;
}

}  // namespace cyclus
