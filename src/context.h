#ifndef CYCLUS_SRC_CONTEXT_H_
#define CYCLUS_SRC_CONTEXT_H_

#include <map>
#include <set>
#include <string>
#include <stdint.h>

#ifndef CYCPP
// The cyclus preprocessor cannot handle this file since there are two
// unmatch open braces '{' inside of strings that don't have cooresponding
// closed braces '}'
#include <boost/uuid/uuid_generators.hpp>
#endif

#include "composition.h"
#include "agent.h"
#include "greedy_solver.h"
#include "pyhooks.h"
#include "recorder.h"
#include "package.h"

// Defined as 4 seconds longer than a Gaussian year (to make division by 12
// a round number)
const uint64_t cyclusYear = 31558200;

const uint64_t kMonthsPerYear = 12;

const uint64_t cyclusMonth = cyclusYear / kMonthsPerYear;

const uint64_t kDefaultTimeStepDur = cyclusMonth;

const double kDefaultDecayEps = 1e-4;

const uint64_t kDefaultSeed = 20160212;

const uint64_t kDefaultStride = 10000;

class SimInitTest;

namespace cyclus {

class Datum;
class ExchangeSolver;
class Recorder;
class Trader;
class Timer;
class EventScheduler;
class SimInit;
class DynamicModule;
class RandomNumberGenerator;

/// Container for a static simulation-global parameters that both describe
/// the simulation and affect its behavior.
class SimInfo {
 public:
  /// @brief constructs a SimInfo instance with default variables
  /// @return a SimInfo instance
  SimInfo();

  /// @brief constructs a SimInfo instance using some default variables
  /// @param dur simulation duration in number of timesteps
  /// @param y0 start year for the simulation
  /// @param m0 start month for the simulation
  /// @param handle is this simulation's unique simulation handle
  /// @return a SimInfo instance
  SimInfo(int dur, int y0 = 2010, int m0 = 1, std::string handle = "");

  /// @brief constructs a SimInfo instance using no default variables
  /// @param dur simulation duration in number of timesteps
  /// @param y0 start year for the simulation
  /// @param m0 start month for the simulation
  /// @param handle is this simulation's unique simulation handle
  /// @param d the decay data member, "never" for no decay. "manual" otherwise
  /// @return a SimInfo instance
  SimInfo(int dur, int y0, int m0, std::string handle, std::string d);

  /// @brief constructs a SimInfo instance
  /// @param dur simulation duration in number of timesteps
  /// @param parent_sim the uuid of the parent simulation
  /// @param branch_time
  /// @param parent_type a string indicating the type of the parent simulation
  /// @param handle is this simulation's unique simulation handle
  /// @return a SimInfo instance
  SimInfo(int dur, boost::uuids::uuid parent_sim, Time branch_time,
          std::string parent_type, std::string handle = "");

  /// user-defined label associated with a particular simulation
  std::string handle;

  /// "manual" if use of the decay function is allowed, "never" otherwise
  std::string decay;

  /// Fractional decay threshold in [0, 1). Smaller changes may be discarded.
  double decay_eps;

  /// length of the simulation in timesteps (months)
  int duration;

  /// start year for the simulation (e.g. 1973);
  int y0;

  /// start month for the simulation: Jan = 1, ..., Dec = 12
  int m0;

  /// id for the parent simulation if any
  boost::uuids::uuid parent_sim;

  /// One of "init", "branch", "restart" indicating the relationship of this
  /// simulation to its parent simulation.
  std::string parent_type;

  /// Instant of branching, or Unset for a fresh simulation.
  Time branch_time;

  /// Duration in seconds of a single time step in the simulation.
  uint64_t dt;

  /// Epsilon in the simulation.
  double eps;

  /// Epsilon for resources in the simulation.
  double eps_rsrc;

  /// True if per-agent inventories should be explicitly queried/recorded
  /// every time step in a table (i.e. agent ID, Time, Nuclide, Quantity).
  bool explicit_inventory;

  /// True if per-agent inventories should be explicitly queried/recorded
  /// every time step in a table (i.e. agent ID, Time, Quantity,
  /// Composition-object and/or reference).
  bool explicit_inventory_compact;

  /// Record one EventLog row per dispatched event when enabled.
  bool event_log = false;

  /// Seed for random number generator
  uint64_t seed;

  /// Stride length. Currently unused, but available for future development
  /// that may wish to initiate multiple random number generators from the
  /// same seed, skipping forward in the sequence by the stride length times
  /// some parameter, such as the agent_id.
  uint64_t stride;
};

/// Folds a time in milliseconds into a seed in [1, INT_MAX], which is valid as
/// the input file's seed.
int MillisecondsToSeed(int64_t ms);

/// A simulation context provides access to necessary simulation-global
/// functions and state. All code that writes to the output database, needs to
/// know simulation time, creates/builds facilities, and/or uses loaded
/// composition recipes will need a context pointer. In general, all global
/// state should be accessed through a simulation context.
///
/// @warning the context takes ownership of and manages the lifetime/destruction
/// of all agents constructed with it (including Cloned agents). Agents should
/// generally NEVER be allocated on the stack.
/// @warning the context takes ownership of the solver and will manage its
/// destruction.
class Context {
 public:
  friend class ::SimInitTest;
  friend class SimInit;
  friend class Agent;
  friend class Timer;

  /// Creates a new context working with the specified timer and datum manager.
  /// The timer does not have to be initialized (yet).
  Context(Timer* ti, Recorder* rec);

  /// Clean up resources including destructing the solver and all agents the
  /// context is aware of.
  ~Context();

  /// See Recorder::sim_id documentation.
  boost::uuids::uuid sim_id();

  /// Adds a prototype to a simulation-wide accessible list, a prototype **can
  /// not** be added more than once.
  /// @param name the prototype name
  /// @param m a pointer to the agent prototype
  /// @param overwrite, allow overwrites to the prototype listing, default:
  /// false
  /// @throws if overwrite is false and a prototype name has already been added
  /// @{
  void AddPrototype(std::string name, Agent* m);
  void AddPrototype(std::string name, Agent* m, bool overwrite);
  /// @}

  /// Registers an agent as a participant in resource exchanges. Agents should
  /// register from their Deploy method.
  inline void RegisterTrader(Trader* e) { traders_.insert(e); }

  /// Unregisters an agent as a participant in resource exchanges.
  inline void UnregisterTrader(Trader* e) { traders_.erase(e); }

  /// @return the current set of traders registered for resource exchange.
  inline const std::set<Trader*>& traders() const { return traders_; }

  /// Create a new agent by cloning the named prototype. The returned agent is
  /// not initialized as a simulation participant.
  ///
  /// @warning this method should generally NOT be used by agents.
  template <class T> T* CreateAgent(std::string proto_name) {
    if (protos_.count(proto_name) == 0) {
      throw KeyError("Invalid prototype name " + proto_name);
    }

    Agent* m = protos_[proto_name];
    if (m == NULL) {
      throw KeyError("Null prototype for " + proto_name);
    }
    T* casted(NULL);
    Agent* clone = m->Clone();
    if (clone == NULL) {
      throw StateError("Clone operation failed for " + proto_name);
    }
    casted = dynamic_cast<T*>(clone);
    if (casted == NULL) {
      PyDelAgent(clone->id());
      DelAgent(clone);
      throw CastError("Invalid cast for prototype " + proto_name);
    }
    return casted;
  }

  /// Destructs and cleans up m (and it's children recursively).
  ///
  /// @warning this method should generally NOT be used by agents.
  void DelAgent(Agent* m);

  /// Queues construction. An omitted time means the current instant.
  void SchedBuild(Agent* parent, std::string prototype, Time t = Time::Unset());

  /// Queues decommissioning. An omitted time means the current instant.
  void SchedDecom(Agent* agent, Time t = Time::Unset());

  /// Adds a composition recipe to a simulation-wide accessible list.
  /// Agents should NOT add their own recipes.
  void AddRecipe(std::string name, Composition::Ptr c);

  /// Retrieve a registered recipe.  This is intended for retrieving
  /// compositions loaded from an input file(s) at the start of a
  /// simulation and NOT for communicating compositions between facilities
  /// during the simulation.
  Composition::Ptr GetRecipe(std::string name);

  // DES-DEMO DISCONNECTED: Context no longer registers timestep listeners.
  // Full implementation: register event targets and observers on entry.

  /// Initializes the simulation time parameters. Should only be called once -
  /// NOT idempotent.
  void InitSim(SimInfo si);

  /// Returns the current instant in the simulation.
  virtual Time time();
  /// Returns the first instant available to initial agents.
  Time start_time() const;
  /// Returns the configured inclusive simulation horizon.
  Time end_time() const;
  /// Returns the live agent with this id, or nullptr after it has left.
  Agent* GetAgent(AgentId id) const;
  /// Advertises an address once per directory key. A seller uses its
  /// commodity (e.g. "bread"). A carrier uses "carrier:" plus its prototype.
  void RegisterSupplier(const std::string& directory_key, const Address& who);
  /// Returns matching supplier addresses in (agent id, port) order.
  std::vector<Address> SuppliersOf(const std::string& directory_key) const;
  /// Allocates an id shared by the messages in one conversation.
  ConversationId NextConversationId();
  /// Provides the alarm clock and mailbox for targets in this context.
  EventScheduler& event_scheduler() const;

  /// Adds a package type to a simulation-wide accessible list.
  /// Agents should NOT add their own packages.
  void AddPackage(std::string name, double fill_min = 0,
                  double fill_max = std::numeric_limits<double>::max(),
                  std::string strategy = "first");

  /// Records package information. Should be used first on unpackaged, then
  /// to record user-declared packages
  void RecordPackage(Package::Ptr);

  /// Retrieve a registered package.
  Package::Ptr GetPackage(std::string name);

  /// Adds a transport unit type to a simulation-wide accessible list.
  /// Agents should NOT add their own transport units.
  void AddTransportUnit(std::string name, int fill_min = 0,
                        int fill_max = std::numeric_limits<int>::max(),
                        std::string strategy = "first");

  /// Records transport unit information. Should be used first on unrestricted,
  /// then to record user-declared transport units
  void RecordTransportUnit(TransportUnit::Ptr);

  /// Retrieve a registered transport unit.
  TransportUnit::Ptr GetTransportUnit(std::string name);

  int random();

  /// Generates a random number on the range [0,1)]
  double random_01();

  /// Returns a random number from a uniform integer distribution.
  int random_uniform_int(int low, int high);

  //returns an integer representation of the date-time to seed the simulation
  int date_time_int();

  /// Returns a random number from a uniform real distribution.
  double random_uniform_real(double low, double high);

  /// Returns a random number from a normal distribution.
  double random_normal_real(double mean, double std_dev, double low = 0,
                            double high = std::numeric_limits<double>::max());

  /// Returns a random number from a lognormal distribution.
  int random_normal_int(double mean, double std_dev, int low = 0,
                        int high = std::numeric_limits<int>::max());

  /// Returns the duration of a single time step in seconds.
  inline uint64_t dt() { return si_.dt; };

  /// Returns the seed for the random number generator.
  inline uint64_t seed() { return si_.seed; };

  /// Returns the stride for the random number generator.
  inline uint64_t stride() { return si_.stride; };

  /// Return static simulation info.
  inline SimInfo sim_info() const { return si_; }

  /// See Recorder::NewDatum documentation.
  Datum* NewDatum(std::string title);

  /// Queues a snapshot after agent work at the current instant.
  void Snapshot();

  /// Requests an early stop after the current event.
  void KillSim();

  /// @return the next transaction id
  inline int NextTransactionID() { return trans_id_++; }

  /// Returns the exchange solver associated with this context
  ExchangeSolver* solver() {
    if (solver_ == NULL) {
      solver_ = new GreedySolver(false, NULL);
    }
    return solver_;
  }

  /// sets the solver associated with this context
  void solver(ExchangeSolver* solver) {
    solver_ = solver;
    solver_->sim_ctx(this);
  }

  /// @return the number of agents of a given prototype currently in the
  /// simulation
  inline int n_prototypes(std::string type) { return n_prototypes_[type]; }

  /// @return the number of agents of a given implementation currently in the
  /// simulation
  inline int n_specs(std::string impl) { return n_specs_[impl]; }

  /// @return a const reference to the set of all agents in the simulation
  inline const std::set<Agent*>& GetAgentList() const { return agent_list_; }

 private:
  /// Registers an agent as a participant in the simulation.
  void RegisterAgent(Agent* agent);
  /// Removes the agent, all its supplier addresses, and pending alarms.
  void UnregisterAgent(Agent* agent);

  std::map<AgentId, Agent*> active_agents_;
  std::map<std::string, std::set<Address>> suppliers_;
  ConversationId conversation_id_ = 0;

  /// contains archetype specs of all agents for which version have already
  /// been recorded in the db
  std::set<std::string> rec_ver_;

  std::map<std::string, Agent*> protos_;
  std::map<std::string, Composition::Ptr> recipes_;
  std::map<std::string, Package::Ptr> packages_;
  std::map<std::string, TransportUnit::Ptr> transport_units_;
  std::set<Agent*> agent_list_;
  std::set<Trader*> traders_;
  std::map<std::string, int> n_prototypes_;
  std::map<std::string, int> n_specs_;

  SimInfo si_;
  Timer* ti_;
  ExchangeSolver* solver_;
  Recorder* rec_;
  int trans_id_;
  RandomNumberGenerator* rng_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_CONTEXT_H_
