// Declares the shared database encoding for dispatched and pending DES events.

#ifndef CYCLUS_SRC_EVENT_RECORD_H_
#define CYCLUS_SRC_EVENT_RECORD_H_

#include <optional>

#include "event.h"

namespace cyclus {

class Context;
class Datum;

/// Creates an EventLog datum, or an EventQueueSnapshot datum when given a
/// checkpoint ID. The caller adds any dispatch outcome and records the datum.
Datum* NewEventDatum(Context& ctx, const Event& event, Time time,
                     std::optional<int64_t> snapshot_id = std::nullopt);

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_RECORD_H_
