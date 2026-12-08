// Records dispatched events for the demo's optional EventLog table.

#ifndef CYCLUS_SRC_EVENT_LOG_OBSERVER_H_
#define CYCLUS_SRC_EVENT_LOG_OBSERVER_H_

#include "event_observer.h"

namespace cyclus {

class Context;

/// Writes one database row for each dispatch, including dropped messages.
class EventLogObserver : public EventObserver {
 public:
  /// Uses the simulation context to record rows during the run.
  explicit EventLogObserver(Context& ctx) : ctx_(ctx) {}

  /// Records the address, outcome, and compact JSON payload of an event.
  void OnDispatch(const Event& event, Time now,
                  const std::string& outcome) override;

 private:
  Context& ctx_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_LOG_OBSERVER_H_
