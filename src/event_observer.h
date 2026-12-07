// Defines the read-only view of dispatch used by the demo's observers.
#ifndef CYCLUS_SRC_EVENT_OBSERVER_H_
#define CYCLUS_SRC_EVENT_OBSERVER_H_

#include "event.h"

namespace cyclus {

/// Receives events after dispatch, while the event and its payload are alive.
class EventObserver {
 public:
  virtual ~EventObserver() = default;
  /// Receives the dispatch instant and outcome, including dropped messages.
  virtual void OnDispatch(const Event& event, Time now,
                          const std::string& outcome) = 0;
  /// Called once after normal completion or an early stop.
  virtual void OnRunEnd(Time now) {}
};

}  // namespace cyclus
#endif  // CYCLUS_SRC_EVENT_OBSERVER_H_
