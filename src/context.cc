#include "platform.h"
#include "context.h"

#include <vector>
#include <boost/uuid/uuid_generators.hpp>
#if CYCLUS_IS_PARALLEL
#include <omp.h>
#endif  // CYCLUS_IS_PARALLEL

#include "error.h"
#include "exchange_solver.h"
#include "logger.h"
#include "pyhooks.h"
#include "sim_init.h"
#include "timer.h"
#include "random_number_generator.h"
#include "version.h"
#include <chrono>
#include <limits>

namespace cyclus {

double cy_eps = 1e-6;
double cy_eps_rsrc = 1e-6;

SimInfo::SimInfo()
    : duration(0),
      y0(0),
      m0(0),
      dt(kDefaultTimeStepDur),
      decay("manual"),
      decay_eps(kDefaultDecayEps),
      explicit_inventory(false),
      explicit_inventory_compact(false),
      parent_sim(boost::uuids::nil_uuid()),
      parent_type("init"),
      seed(kDefaultSeed),
      stride(kDefaultStride) {}

SimInfo::SimInfo(int dur, int y0, int m0, std::string handle)
    : duration(dur),
      y0(y0),
      m0(m0),
      dt(kDefaultTimeStepDur),
      decay("manual"),
      decay_eps(kDefaultDecayEps),
      handle(handle),
      explicit_inventory(false),
      explicit_inventory_compact(false),
      parent_sim(boost::uuids::nil_uuid()),
      parent_type("init"),
      seed(kDefaultSeed),
      stride(kDefaultStride) {}

SimInfo::SimInfo(int dur, int y0, int m0, std::string handle, std::string d)
    : duration(dur),
      y0(y0),
      m0(m0),
      dt(kDefaultTimeStepDur),
      decay(d),
      decay_eps(kDefaultDecayEps),
      handle(handle),
      explicit_inventory(false),
      explicit_inventory_compact(false),
      parent_sim(boost::uuids::nil_uuid()),
      parent_type("init"),
      seed(kDefaultSeed),
      stride(kDefaultStride) {}

SimInfo::SimInfo(int dur, boost::uuids::uuid parent_sim, Time branch_time,
                 std::string parent_type, std::string handle)
    : duration(dur),
      y0(-1),
      m0(-1),
      dt(kDefaultTimeStepDur),
      decay("manual"),
      decay_eps(kDefaultDecayEps),
      parent_sim(parent_sim),
      parent_type(parent_type),
      branch_time(branch_time),
      explicit_inventory(false),
      explicit_inventory_compact(false),
      handle(handle),
      seed(kDefaultSeed),
      stride(kDefaultStride) {}

Context::Context(Timer* ti, Recorder* rec)
    : ti_(ti), rec_(rec), solver_(NULL), trans_id_(0), si_(0) {
  rng_ = new RandomNumberGenerator();
}

Context::~Context() {
  if (solver_ != NULL) {
    delete solver_;
  }
  if (rng_ != NULL) {
    delete rng_;
  }
  // A parent's destructor detaches its children. The context owns every
  // remaining agent and prototype, including those detached children.
  while (!agent_list_.empty()) {
    DelAgent(*agent_list_.begin());
  }
}

void Context::DelAgent(Agent* m) {
  int n = agent_list_.erase(m);
  if (n == 1) {
    PyDelAgent(m->id());
    delete m;
    m = NULL;
  }
}

void Context::SchedBuild(Agent* parent, std::string prototype, Time t) {
  if (!t.is_set()) {
    t = time();
  }
  ti_->SchedBuild(parent, prototype, t);
  NewDatum("BuildSchedule")
      ->AddVal("ParentId", parent ? parent->id() : kNoAgent)
      ->AddVal("Prototype", prototype)
      ->AddVal("SchedTime", time().epoch_seconds())
      ->AddVal("BuildTime", t.epoch_seconds())
      ->Record();
}

void Context::SchedDecom(Agent* agent, Time t) {
  if (!t.is_set()) {
    t = time();
  }
  ti_->SchedDecom(agent, t);
  NewDatum("DecomSchedule")
      ->AddVal("AgentId", agent->id())
      ->AddVal("SchedTime", time().epoch_seconds())
      ->AddVal("DecomTime", t.epoch_seconds())
      ->Record();
}

boost::uuids::uuid Context::sim_id() {
  return rec_->sim_id();
}

void Context::AddPrototype(std::string name, Agent* p) {
  AddPrototype(name, p, false);
}

void Context::AddPrototype(std::string name, Agent* p, bool overwrite) {
  if (!overwrite && protos_.find(name) != protos_.end()) {
    throw KeyError("Prototype name " + name + " has already been added" +
                   " and cannot be overwritten.");
  }

  protos_[name] = p;
  // explicit snapshot required for in situ (non-xml) prototype addition
  SimInit::SnapAgent(p);
  NewDatum("Prototypes")
      ->AddVal("Prototype", name)
      ->AddVal("AgentId", p->id())
      ->AddVal("Spec", p->spec())
      ->Record();

  std::string spec = p->spec();
  if (rec_ver_.count(spec) == 0) {
    rec_ver_.insert(spec);
    NewDatum("AgentVersions")
        ->AddVal("Spec", spec)
        ->AddVal("Version", p->version())
        ->Record();
  }
}

void Context::AddRecipe(std::string name, Composition::Ptr c) {
  recipes_[name] = c;
  NewDatum("Recipes")
      ->AddVal("Recipe", name)
      ->AddVal("QualId", c->id())
      ->Record();
}

Composition::Ptr Context::GetRecipe(std::string name) {
  if (recipes_.count(name) == 0) {
    throw KeyError("Invalid recipe name " + name);
  }
  return recipes_[name];
}

void Context::AddPackage(std::string name, double fill_min, double fill_max,
                         std::string strategy) {
  if (packages_.count(name) == 0) {
    Package::Ptr pkg = Package::Create(name, fill_min, fill_max, strategy);
    packages_[name] = pkg;
    RecordPackage(pkg);
  } else {
    throw KeyError("Package " + name + " already exists!");
  }
}

void Context::RecordPackage(Package::Ptr pkg) {
  NewDatum("Packages")
      ->AddVal("PackageName", pkg->name())
      ->AddVal("FillMin", pkg->fill_min())
      ->AddVal("FillMax", pkg->fill_max())
      ->AddVal("Strategy", pkg->strategy())
      ->Record();
}

Package::Ptr Context::GetPackage(std::string name) {
  if (name == Package::unpackaged_name()) {
    return Package::unpackaged();
  }
  if (packages_.size() == 0) {
    throw KeyError("No user-created packages exist");
  }
  if (packages_.count(name) == 0) {
    throw KeyError("Invalid package name " + name);
  }
  return packages_[name];
}

void Context::AddTransportUnit(std::string name, int fill_min, int fill_max,
                               std::string strategy) {
  if (transport_units_.count(name) == 0) {
    TransportUnit::Ptr tu =
        TransportUnit::Create(name, fill_min, fill_max, strategy);
    transport_units_[name] = tu;
    RecordTransportUnit(tu);
  } else {
    throw KeyError("TransportUnit " + name + " already exists!");
  }
}

void Context::RecordTransportUnit(TransportUnit::Ptr tu) {
  NewDatum("TransportUnits")
      ->AddVal("TransportUnitName", tu->name())
      ->AddVal("FillMin", tu->fill_min())
      ->AddVal("FillMax", tu->fill_max())
      ->AddVal("Strategy", tu->strategy())
      ->Record();
}

/// Retrieve a registered transport unit
TransportUnit::Ptr Context::GetTransportUnit(std::string name) {
  if (name == TransportUnit::unrestricted_name()) {
    return TransportUnit::unrestricted();
  }
  if (transport_units_.size() == 0) {
    throw KeyError("No user-created transport units exist");
  }
  if (transport_units_.count(name) == 0) {
    throw KeyError("Invalid transport unit name " + name);
  }
  return transport_units_[name];
}

void Context::InitSim(SimInfo si) {
  if (!(si.decay_eps >= 0.0 && si.decay_eps < 1.0)) {
    throw ValueError("decay_eps must be finite and satisfy 0 <= decay_eps < 1");
  }

  ti_->Initialize(this, si);
  NewDatum("Info")
      ->AddVal("Handle", si.handle)
      ->AddVal("InitialYear", si.y0)
      ->AddVal("InitialMonth", si.m0)
      ->AddVal("Duration", si.duration)
      ->AddVal("Seed", static_cast<int>(si.seed))
      ->AddVal("Stride", static_cast<int>(si.stride))
      ->AddVal("ParentSimId", si.parent_sim)
      ->AddVal("ParentType", si.parent_type)
      ->AddVal("BranchTime", si.branch_time.epoch_seconds())
      ->AddVal("CyclusVersion", std::string(version::core()))
      ->AddVal("CyclusVersionDescribe", std::string(version::describe()))
      ->AddVal("SqliteVersion", std::string(version::sqlite3()))
      ->AddVal("Hdf5Version", std::string(version::hdf5()))
      ->AddVal("BoostVersion", std::string(version::boost()))
      ->AddVal("LibXML2Version", std::string(version::xml2()))
      ->AddVal("CoinCBCVersion", std::string(version::coincbc()))
      ->Record();

  NewDatum("DecayMode")->AddVal("Decay", si.decay)->Record();

  NewDatum("DecayThreshold")->AddVal("Epsilon", si.decay_eps)->Record();

  NewDatum("InfoExplicitInv")
      ->AddVal("RecordInventory", si.explicit_inventory)
      ->AddVal("RecordInventoryCompact", si.explicit_inventory_compact)
      ->Record();

  NewDatum("TimeStepDur")
      ->AddVal("DurationSecs", static_cast<int64_t>(si.dt))
      ->Record();

  NewDatum("Epsilon")
      ->AddVal("GenericEpsilon", si.eps)
      ->AddVal("ResourceEpsilon", si.eps_rsrc)
      ->Record();

  NewDatum("XMLPPInfo")
      ->AddVal("LibXMLPlusPlusVersion", std::string(version::xmlpp()))
      ->Record();

  si_ = si;
  rng_->Initialize(si);
}

ConversationId Context::NextConversationId() {
  if (conversation_id_ == std::numeric_limits<ConversationId>::max()) {
    throw StateError("Conversation ids exhausted");
  }
  return conversation_id_++;
}

Time Context::time() {
  return ti_->time();
}

Time Context::start_time() const {
  return ti_->start_time();
}

Time Context::end_time() const {
  return ti_->end_time();
}

EventScheduler& Context::event_scheduler() const {
  return *ti_;
}

void Context::RegisterAgent(Agent* agent) {
  auto entry = active_agents_.emplace(agent->id(), agent);
  if (entry.second) {
    ++n_prototypes_[agent->prototype()];
    ++n_specs_[agent->spec()];
  } else if (entry.first->second != agent) {
    throw KeyError("Duplicate active agent id");
  }
}

void Context::UnregisterAgent(Agent* agent) {
  if (GetAgent(agent->id()) != agent) {
    return;
  }
  active_agents_.erase(agent->id());
  --n_prototypes_[agent->prototype()];
  --n_specs_[agent->spec()];
  ti_->ForgetAgent(agent->id());
  for (auto& entry : suppliers_) {
    auto& ports = entry.second;
    auto it = ports.lower_bound({agent->id(), ""});
    while (it != ports.end() && it->agent == agent->id()) {
      it = ports.erase(it);
    }
  }
}

Agent* Context::GetAgent(AgentId id) const {
  auto found = active_agents_.find(id);
  return found == active_agents_.end() ? nullptr : found->second;
}

void Context::RegisterSupplier(const std::string& directory_key,
                               const Address& who) {
  Agent* agent = GetAgent(who.agent);
  if (!agent || !agent->FindPort(who.port)) {
    throw KeyError("Unknown supplier address " + who.ToString());
  }
  suppliers_[directory_key].insert(who);
}

std::vector<Address> Context::SuppliersOf(
    const std::string& directory_key) const {
  auto entry = suppliers_.find(directory_key);
  if (entry == suppliers_.end()) {
    return {};
  }
  return {entry->second.begin(), entry->second.end()};
}

int Context::random() {
  return rng_->random();
}

double Context::random_01() {
  return rng_->random_01();
}

int Context::random_uniform_int(int low, int high) {
  return rng_->random_uniform_int(low, high);
}

int MillisecondsToSeed(int64_t ms) {
  // Milliseconds since the Unix epoch do not fit in an int, so fold them into
  // [1, INT_MAX] instead of letting the narrowing conversion wrap negative.
  // The seed must be positive because it is recorded in the Info table and a
  // recorded seed has to be valid as the input file's seed (a
  // nonNegativeInteger, where 0 means generate a seed) to reproduce the
  // simulation.
  uint64_t folded = static_cast<uint64_t>(ms) % std::numeric_limits<int>::max();
  return static_cast<int>(folded) + 1;
}

int Context::date_time_int(){
  auto time = std::chrono::system_clock::now().time_since_epoch();
  return MillisecondsToSeed(
      std::chrono::duration_cast<std::chrono::milliseconds>(time).count());
}

double Context::random_uniform_real(double low, double high) {
  return rng_->random_uniform_real(low, high);
}

double Context::random_normal_real(double mean, double std_dev, double low,
                                   double high) {
  return rng_->random_normal_real(mean, std_dev, low, high);
}

int Context::random_normal_int(double mean, double std_dev, int low, int high) {
  return rng_->random_normal_int(mean, std_dev, low, high);
}

Datum* Context::NewDatum(std::string title) {
  return rec_->NewDatum(title);
}

void Context::Snapshot() {
  ti_->Snapshot();
}

void Context::KillSim() {
  ti_->KillSim();
}

}  // namespace cyclus
