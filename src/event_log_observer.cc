// Converts the demo kernel's dispatch records into EventLog rows.

#include "event_log_observer.h"

#include "context.h"
#include "event_record.h"

namespace cyclus {

void EventLogObserver::OnDispatch(const Event& event, Time now,
                                  const std::string& outcome) {
  NewEventDatum(ctx_, event, now)->AddVal("Outcome", outcome)->Record();
}

}  // namespace cyclus
