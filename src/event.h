// Defines the move-only records stored in the demo kernel's event queue.

#ifndef CYCLUS_SRC_EVENT_H_
#define CYCLUS_SRC_EVENT_H_

#include <cstdint>
#include <memory>
#include <tuple>
#include <variant>

#include "alarm.h"
#include "message.h"

namespace cyclus {

/// The scheduling priorities, listed from first to last. At each pop,
/// an alarm at the earliest queued time goes before any message at that time,
/// so production can run before a request sees the inventory. Within each
/// class all handler or message types share one priority and ties use seq.
enum class EventClass : uint8_t {
  kBuild, kAlarm, kMessage, kDecom, kSnapshot, kSimEnd
};

/// Dispatch order. The queue assigns seq to break ties in arrival order.
struct EventKey {
  Time time;
  EventClass cls;
  Seq seq = 0;

  /// Compares time first, then class, then insertion sequence.
  bool operator<(const EventKey& other) const {
    return std::tie(time, cls, seq) <
           std::tie(other.time, other.cls, other.seq);
  }
};

/// Data for an event that the kernel handles itself.
struct KernelOp {
  enum class Kind { kBuild, kDecom, kSnapshot, kSimEnd };
  Kind kind;
  std::string prototype;      ///< Prototype name for a build.
  AgentId parent = kNoAgent;  ///< Parent for a build.
  AgentId agent = kNoAgent;   ///< Agent to decommission.
};

/// One queue entry, addressed to an agent port or to the kernel itself.
struct Event {
  EventKey key;
  Address target;

  // A variant holds exactly one of these three types. For example, posting
  // a letter makes MessageEnvelope the active alternative. Dispatch can use
  // std::visit to call a handler for whichever alternative is active.
  // The unique_ptr gives one event ownership of its alarm, so moving an
  // event transfers ownership and copying an event is a compile-time error.
  //
  // Suppose Storage agent 12 calls SetAlarm(delay, &Storage::FinishProcessing,
  // qty). Its key is {now + delay, kAlarm, seq assigned by Push}, its target
  // is {12, ""}, and its body owns a MemberAlarm with the method pointer,
  // registered name, and a copy of qty. At dispatch the kernel will resolve
  // {12, ""} to that Storage instance and Fire will call FinishProcessing(qty).
  std::variant<std::unique_ptr<AlarmBase>, MessageEnvelope, KernelOp> body;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_H_
