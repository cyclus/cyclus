// Pins down event ordering and cancellation independently of Timer. Tests
// inspect queue keys without running a simulation or dispatching a payload.

#include "event_queue.h"

#include <gtest/gtest.h>

namespace cyclus {
namespace {

constexpr Time kEpoch = Time::FromEpochSeconds(0);
constexpr Time kLater = kEpoch + Duration::Seconds(1);

Event SnapshotAt(Time time) {
  KernelOp snapshot{KernelOp::Kind::kSnapshot, ""};
  return {{time, EventClass::kSnapshot}, {}, snapshot};
}

// Earlier times win over class, then class wins over insertion sequence.
TEST(EventQueueTests, OrdersByTimeClassAndFifo) {
  static_assert(!std::is_copy_constructible_v<Event>);
  static_assert(std::is_move_constructible_v<Event>);
  EventQueue queue;
  Seq later = queue.Push({{kLater, EventClass::kBuild}, {},
                          KernelOp{KernelOp::Kind::kBuild, "Storage"}});
  Seq snapshot = queue.Push(SnapshotAt(kEpoch));
  Seq decom = queue.Push({{kEpoch, EventClass::kDecom}, {},
                          KernelOp{KernelOp::Kind::kDecom, "", kNoAgent, 1}});
  Seq first = queue.Push({{kEpoch, EventClass::kMessage}, {},
                          MessageEnvelope{}});
  Seq second = queue.Push({{kEpoch, EventClass::kMessage}, {},
                           MessageEnvelope{}});
  Seq alarm = queue.Push({{kEpoch, EventClass::kAlarm}, {},
                          std::unique_ptr<AlarmBase>{}});
  Seq build = queue.Push({{kEpoch, EventClass::kBuild}, {},
                          KernelOp{KernelOp::Kind::kBuild, "Source"}});
  for (Seq expected : {build, alarm, first, second, decom, snapshot, later}) {
    auto key = queue.PeekKey();
    ASSERT_TRUE(key);
    EXPECT_EQ(expected, key->seq);
    auto event = queue.PopNext();
    ASSERT_TRUE(event);
    EXPECT_EQ(expected, event->key.seq);
  }
  EXPECT_FALSE(queue.PeekKey());
  EXPECT_FALSE(queue.PopNext());
}

// A handler can enqueue an earlier class at the same instant between pops.
TEST(EventQueueTests, NewlyQueuedEarlierClassRunsNext) {
  EventQueue queue;
  queue.Push({{kEpoch, EventClass::kMessage}, {}, MessageEnvelope{}});
  queue.Push({{kEpoch, EventClass::kMessage}, {}, MessageEnvelope{}});
  ASSERT_TRUE(queue.PopNext());
  Seq alarm = queue.Push({{kEpoch, EventClass::kAlarm}, {},
                          std::unique_ptr<AlarmBase>{}});
  auto next = queue.PopNext();
  ASSERT_TRUE(next);
  EXPECT_EQ(alarm, next->key.seq);
}

// Peek and pop both discard cancelled heads, including a dead final entry.
TEST(EventQueueTests, CancelSkipsOnlyPendingEvents) {
  EventQueue queue;
  queue.Cancel(0);  // A future id cannot cancel a subsequent push.
  Seq first = queue.Push(SnapshotAt(kEpoch));
  Seq live = queue.Push(SnapshotAt(kEpoch));
  Seq last = queue.Push(SnapshotAt(kLater));
  queue.Cancel(first);
  queue.Cancel(first);
  queue.Cancel(last);
  auto key = queue.PeekKey();
  ASSERT_TRUE(key);
  EXPECT_EQ(live, key->seq);
  auto event = queue.PopNext();
  ASSERT_TRUE(event);
  EXPECT_EQ(live, event->key.seq);
  queue.Cancel(live);  // Already dispatched.
  EXPECT_FALSE(queue.PopNext());
  constexpr Seq kSuccessfulCancels = 2;
  EXPECT_EQ(kSuccessfulCancels, queue.stats().cancels);
  EXPECT_DOUBLE_EQ(1, queue.stats().peak_cancelled_fraction);
}

// Crossing (but not reaching) one-half dead compacts a large heap once.
TEST(EventQueueTests, CompactionPreservesSurvivorsAndFifo) {
  EventQueue queue;
  std::vector<Seq> ids;
  for (std::size_t i = 0; i < kCompactionMinHeapSize; ++i) {
    ids.push_back(queue.Push(SnapshotAt(kEpoch)));
  }
  // Cancel alternating ids. Surviving ids retain their original order even
  // though compaction traverses the heap's internal vector.
  for (std::size_t i = 0; i < ids.size(); i += 2) {
    queue.Cancel(ids[i]);
  }
  EXPECT_EQ(0, queue.stats().compactions);
  queue.Cancel(ids.back());
  EXPECT_EQ(1, queue.stats().compactions);
  EXPECT_EQ(ids.size(), queue.stats().peak_size);
  EXPECT_EQ(ids.size(), queue.stats().pushes);
  EXPECT_EQ(ids.size() / 2 + 1, queue.stats().cancels);
  EXPECT_GT(queue.stats().peak_cancelled_fraction,
            kCompactionCancelledFraction);
  for (std::size_t i = 1; i < ids.size() - 1; i += 2) {
    auto event = queue.PopNext();
    ASSERT_TRUE(event);
    EXPECT_EQ(ids[i], event->key.seq);
  }
  EXPECT_FALSE(queue.PopNext());
}

// Directory order compares agent id first, even if port names sort oppositely.
TEST(EventQueueTests, AddressOrderAndSpelling) {
  Address agent{1, ""};
  Address in{1, "in"};
  Address out{1, "out"};
  Address earlier{0, "out"};
  EXPECT_LT(earlier, agent);
  EXPECT_LT(agent, in);
  EXPECT_LT(in, out);
  EXPECT_EQ("1:", agent.ToString());
  EXPECT_EQ("1:in", in.ToString());
}

}  // namespace
}  // namespace cyclus
