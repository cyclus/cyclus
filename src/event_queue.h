// Declares the demo's time-ordered queue, cancellation, and measurements
// used to assess heap growth during a run.

#ifndef CYCLUS_SRC_EVENT_QUEUE_H_
#define CYCLUS_SRC_EVENT_QUEUE_H_

#include <cstddef>
#include <optional>
#include <unordered_set>
#include <vector>

#include "event.h"

namespace cyclus {

// Cancellation marks an event so it will be skipped when it reaches the
// front. A cancelled event far in the future can occupy memory for a long
// time. When a cancellation leaves more than half of a heap of at least
// 1024 entries cancelled, compact it: rebuild the heap with just the events
// still due to run. The minimum size avoids frequent rebuilds of tiny heaps.
constexpr std::size_t kCompactionMinHeapSize = 1024;
constexpr double kCompactionCancelledFraction = 0.5;

/// Diagnostics accumulated over the queue's lifetime. The three totals use
/// Seq, an alias for int64_t, so they can count a whole run even on systems
/// with 32-bit int. They count operations. A peak size counts entries held
/// at one time, so it uses the container's size type.
struct EventQueueStats {
  Seq pushes = 0;
  Seq cancels = 0;  ///< Counts successful cancellations only.
  Seq compactions = 0;
  std::size_t peak_size = 0;  ///< Physical entries, including cancelled ones.
  double peak_cancelled_fraction = 0;
};

/// A min-heap ordered by (time, class, seq), with lazy cancellation by seq.
class EventQueue {
 public:
  /// Stamps the event with its FIFO sequence and returns that sequence.
  Seq Push(Event event);
  /// Removes and returns the earliest live event, or an empty optional.
  std::optional<Event> PopNext();
  /// Returns the earliest live key. May discard cancelled entries.
  std::optional<EventKey> PeekKey();
  /// Cancels a pending event. Unknown and completed ids have no effect.
  void Cancel(Seq seq);
  /// Returns the sequence to save with the simulation counters.
  Seq next_seq() const { return next_seq_; }
  /// Returns live entries in dispatch-key order without changing the queue.
  /// The returned pointers are valid only until the queue is modified.
  std::vector<const Event*> LiveEvents() const;
  /// Returns cumulative counters, including peaks observed before compaction.
  const EventQueueStats& stats() const { return stats_; }

 private:
  Event PopHead();
  void DiscardCancelledHeads();
  void Compact();
  void UpdatePeakFraction();

  // priority_queue::top() gives a const reference. A vector heap lets us
  // pop_heap first and move the alarm out of the final slot.
  std::vector<Event> heap_;
  // An id moves from live to cancelled at most once. Membership checks keep
  // duplicate, stale, or future cancellations from affecting later pushes.
  std::unordered_set<Seq> live_;
  std::unordered_set<Seq> cancelled_;
  Seq next_seq_ = 0;
  EventQueueStats stats_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_QUEUE_H_
