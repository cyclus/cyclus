// Writes the demo's run totals and per-agent dispatch counts.

#include "kernel_stats.h"

#include <algorithm>

#include "context.h"

namespace cyclus {

void KernelStats::CountDispatch(const Event& event, int events_at_instant) {
  ++events_dispatched_;
  max_events_at_instant_ =
      std::max(max_events_at_instant_, int64_t{events_at_instant});

  // Use the queued address so failed deliveries still count toward their
  // intended agent. Kernel operations have no agent address.
  if (event.target.agent != kNoAgent) {
    ++events_by_agent_[event.target.agent];
  }

  switch (event.key.cls) {
    case EventClass::kAlarm:
      ++alarms_;
      break;
    case EventClass::kMessage:
      ++messages_;
      break;
    case EventClass::kBuild:
      ++builds_;
      break;
    case EventClass::kDecom:
      ++decoms_;
      break;
    case EventClass::kSnapshot:
    case EventClass::kSimEnd:
      break;
  }
}

void KernelStats::Record(Context& ctx, const EventQueueStats& queue) const {
  ctx.NewDatum("KernelStats")
      ->AddVal("EventsDispatched", events_dispatched_)
      ->AddVal("Alarms", alarms_)
      ->AddVal("Messages", messages_)
      ->AddVal("Builds", builds_)
      ->AddVal("Decoms", decoms_)
      ->AddVal("AlarmsCancelled", alarms_cancelled_)
      ->AddVal("PeakQueueSize", static_cast<int64_t>(queue.peak_size))
      ->AddVal("PeakCancelledFraction", queue.peak_cancelled_fraction)
      ->AddVal("MaxEventsInOneInstant", max_events_at_instant_)
      ->AddVal("Compactions", queue.compactions)
      ->Record();

  for (const auto& entry : events_by_agent_) {
    ctx.NewDatum("KernelStatsByAgent")
        ->AddVal("AgentId", entry.first)
        ->AddVal("EventsTargeted", entry.second)
        ->Record();
  }
}

}  // namespace cyclus
