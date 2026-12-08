// Runs the discrete-event demo. A single queue orders agent work and
// kernel operations, including the event that ends an idle simulation.
#ifndef CYCLUS_SRC_TIMER_H_
#define CYCLUS_SRC_TIMER_H_

#include <optional>

#include "context.h"
#include "event_log_observer.h"
#include "event_observer.h"
#include "event_queue.h"
#include "kernel_stats.h"

namespace cyclus {

/// Advances the simulation clock from one live event to the next.
class Timer : public EventScheduler {
 public:
  Timer() = default;
  Timer(const Timer&) = delete;
  Timer& operator=(const Timer&) = delete;

  /// Sets the calendar clock and queues completion before any agents build.
  void Initialize(Context* ctx, SimInfo si);
  /// Dispatches through the end instant or a handler's early-stop request.
  void RunSim();
  /// Returns the last dispatch time, or the start instant before dispatch.
  Time time() const override { return now_; }
  /// Returns midnight UTC on the first day of the configured month.
  Time start_time() const { return start_; }
  /// Returns the configured inclusive horizon.
  Time end_time() const { return end_; }

  /// Queues construction at a set time on or after the current instant.
  void SchedBuild(Agent* parent, std::string prototype, Time t);
  /// Replaces any pending decommission for this agent.
  void SchedDecom(Agent* agent, Time t);
  /// Queues a snapshot after agent work at this instant.
  void Snapshot();
  /// Requests finalization immediately after the current dispatch.
  void KillSim() { kill_requested_ = true; }

  /// Queues an alarm and returns its unique sequence number.
  AlarmId ScheduleAlarm(const Address& owner, Duration delay,
                        std::unique_ptr<AlarmBase> alarm) override;
  /// Cancels only a pending alarm owned by this exact port.
  void CancelAlarm(const Address& owner, AlarmId id) override;
  /// Queues delivery at the current instant.
  void Post(MessageEnvelope env) override;
  /// Subscribes an observer. The caller owns it through RunSim().
  void AddObserver(EventObserver* observer);
  /// Returns the sequence number that the next event will receive.
  Seq next_seq() const { return queue_.next_seq(); }

 private:
  friend class Context;
  friend class SimInit;
  /// Cancels a departing agent's alarms on every port and its pending decom.
  void ForgetAgent(AgentId agent);
  /// Resolves the address at delivery time. Returns the outcome for observers.
  std::string Dispatch(Event& event);
  /// Runs a lifecycle or simulation operation on behalf of the kernel.
  std::string DispatchKernel(const KernelOp& op);
  /// Queues a kernel operation at an absolute time and returns its sequence.
  Seq ScheduleOp(Time t, EventClass cls, KernelOp op);

  Context* ctx_ = nullptr;
  Time now_;
  Time start_;
  Time end_;
  bool kill_requested_ = false;
  bool run_started_ = false;
  EventQueue queue_;
  // Checkpoint IDs are local to one simulation, even at the same clock time.
  int64_t next_snapshot_id_ = 0;
  KernelStats stats_;
  // Group by agent for bulk removal. Each live id also remembers its port
  // so two policies within an agent cannot cancel each other's alarms.
  std::map<AgentId, std::map<AlarmId, std::string>> owned_alarms_;
  std::map<AgentId, Seq> decommissions_;
  std::optional<EventLogObserver> event_log_;
  std::vector<EventObserver*> observers_;
};

}  // namespace cyclus
#endif  // CYCLUS_SRC_TIMER_H_
