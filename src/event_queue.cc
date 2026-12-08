// Implements FIFO tie-breaking and lazy cancellation for the demo's heap.

#include "event_queue.h"

#include <algorithm>
#include <limits>

#include "error.h"

namespace cyclus {
namespace {

// The heap algorithms put the greatest element first by default. Reversing
// the key comparison puts the earliest event at the front instead.
bool Later(const Event& left, const Event& right) {
  return right.key < left.key;
}

}  // namespace

Seq EventQueue::Push(Event event) {
  if (!event.key.time.is_set()) {
    throw ValueError("Cannot enqueue an event at an unset time");
  }
  // Starting at zero, this allows 2^63 - 1 successful pushes (about 9.22
  // quintillion). Stop before the next increment would overflow int64_t.
  if (next_seq_ == std::numeric_limits<Seq>::max()) {
    throw StateError("Event sequence exhausted");
  }
  // Every push gets a unique id, even at a new time. The same number breaks
  // FIFO ties, identifies the event for cancellation, and names it in logs.
  const Seq seq = next_seq_++;
  event.key.seq = seq;
  heap_.push_back(std::move(event));
  std::push_heap(heap_.begin(), heap_.end(), Later);
  live_.insert(seq);
  ++stats_.pushes;
  stats_.peak_size = std::max(stats_.peak_size, heap_.size());
  return seq;
}

// Picture the vector as a binary tree with its root at the front. Each
// parent's key is at least as early as its children's, so the root is the
// earliest event. Siblings can appear in either order. On insertion,
// push_heap moves the new entry up until that parent-child rule holds.
// On removal, pop_heap puts the old root in the last slot and restores
// the rule for the remaining entries. We can then move the event out.
Event EventQueue::PopHead() {
  std::pop_heap(heap_.begin(), heap_.end(), Later);
  Event head = std::move(heap_.back());
  heap_.pop_back();
  return head;
}

void EventQueue::DiscardCancelledHeads() {
  while (!heap_.empty() && cancelled_.erase(heap_.front().key.seq) != 0) {
    PopHead();
  }
}

std::optional<EventKey> EventQueue::PeekKey() {
  DiscardCancelledHeads();
  if (heap_.empty()) {
    return std::nullopt;
  }
  return heap_.front().key;
}

std::optional<Event> EventQueue::PopNext() {
  DiscardCancelledHeads();
  if (heap_.empty()) {
    return std::nullopt;
  }
  Event event = PopHead();
  live_.erase(event.key.seq);
  // This records a diagnostic peak. For example, a heap with two pending
  // events and one cancelled event goes from 1/3 cancelled to 1/2 when a
  // pending event is popped. Cancel() checks the current counts separately
  // to decide whether to compact.
  UpdatePeakFraction();
  return event;
}

std::vector<const Event*> EventQueue::LiveEvents() const {
  // Heap storage is only partly ordered and may still hold cancelled events.
  // Sort pointers so the snapshot preserves dispatch order without moving
  // alarms or changing the queue's state and statistics.
  std::vector<const Event*> events;
  events.reserve(live_.size());
  for (const Event& event : heap_) {
    if (live_.count(event.key.seq) != 0) {
      events.push_back(&event);
    }
  }
  std::sort(events.begin(), events.end(),
            [](const Event* left, const Event* right) {
              return left->key < right->key;
            });
  return events;
}

void EventQueue::UpdatePeakFraction() {
  if (!heap_.empty()) {
    double fraction = static_cast<double>(cancelled_.size()) / heap_.size();
    stats_.peak_cancelled_fraction =
        std::max(stats_.peak_cancelled_fraction, fraction);
  }
}

void EventQueue::Cancel(Seq seq) {
  if (live_.erase(seq) == 0) {
    return;
  }
  cancelled_.insert(seq);
  ++stats_.cancels;
  UpdatePeakFraction();
  if (heap_.size() >= kCompactionMinHeapSize &&
      cancelled_.size() > kCompactionCancelledFraction * heap_.size()) {
    Compact();
  }
}

void EventQueue::Compact() {
  // Move survivors into fresh storage to release the dead entries' memory.
  // Their original sequence numbers still decide FIFO ties after make_heap.
  std::vector<Event> survivors;
  survivors.reserve(live_.size());
  for (auto& event : heap_) {
    if (cancelled_.count(event.key.seq) == 0) {
      survivors.push_back(std::move(event));
    }
  }
  heap_.swap(survivors);
  std::make_heap(heap_.begin(), heap_.end(), Later);
  cancelled_.clear();
  ++stats_.compactions;
}

}  // namespace cyclus
