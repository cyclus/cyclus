// Accumulates the demo's always-on dispatch and alarm cancellation counts.

#ifndef CYCLUS_SRC_KERNEL_STATS_H_
#define CYCLUS_SRC_KERNEL_STATS_H_

#include <map>

#include "event_queue.h"

namespace cyclus {

class Context;

/// Counts dispatches independently of the optional EventLog.
class KernelStats {
 public:
  /// Counts one completed dispatch and updates the maximum per instant.
  void CountDispatch(const Event& event, int events_at_instant);

  /// Counts one successful cancellation of a pending alarm.
  void CountAlarmCancellation() { ++alarms_cancelled_; }

  /// Writes the run totals and one row per addressed agent.
  void Record(Context& ctx, const EventQueueStats& queue) const;

 private:
  int64_t events_dispatched_ = 0;
  int64_t alarms_ = 0;
  int64_t messages_ = 0;
  int64_t builds_ = 0;
  int64_t decoms_ = 0;
  int64_t alarms_cancelled_ = 0;
  int64_t max_events_at_instant_ = 0;
  std::map<AgentId, int64_t> events_by_agent_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_KERNEL_STATS_H_
