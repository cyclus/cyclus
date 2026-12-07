// Defines the alarm clock and mailbox shared by the demo's agents and
// policies. A small scheduler interface lets tests run before the Timer swap.

#ifndef CYCLUS_SRC_EVENT_TARGET_H_
#define CYCLUS_SRC_EVENT_TARGET_H_

#include <functional>
#include <map>
#include <memory>
#include <typeindex>
#include <utility>

#include "alarm_registry.h"
#include "message.h"

namespace cyclus {

class Agent;
class Context;

/// The kernel services needed by an event-handling object.
class EventScheduler {
 public:
  virtual ~EventScheduler() = default;
  /// Returns the current simulation instant. The name follows Timer::time()
  /// and Context::time(). The event kernel will expose this instant as Time.
  virtual Time time() const = 0;
  /// Queues an alarm for its owner after a nonnegative delay in seconds.
  /// An absolute deadline can be expressed as a delay of deadline - time().
  virtual AlarmId ScheduleAlarm(const Address& owner, Duration delay,
                                std::unique_ptr<AlarmBase> alarm) = 0;
  /// Cancels a pending alarm if it belongs to the caller.
  virtual void CancelAlarm(const Address& owner, AlarmId id) = 0;
  /// Queues a letter at the current time for dispatch after Send returns.
  virtual void Post(MessageEnvelope env) = 0;
};

/// Returned to the kernel for observation after a delivery attempt.
enum class DispatchResult { kHandled, kUnhandled };

/// A port that receives messages and schedules member functions on itself.
class EventTarget {
 public:
  EventTarget() = default;
  virtual ~EventTarget() = default;
  // C++ would normally generate these two operations to copy the members.
  // Copying a handler lambda would copy its captured 'this' pointer, so
  // delivering to the copy would call the original object. '= delete' makes
  // both copy construction and copy assignment compile-time errors. Each
  // new target registers its own handlers in its constructor.
  EventTarget(const EventTarget&) = delete;
  EventTarget& operator=(const EventTarget&) = delete;

  /// Returns the owning agent (the object itself for an agent).
  virtual Agent* event_owner() const = 0;
  /// Returns the port name. An empty name addresses the agent itself.
  virtual std::string event_port() const = 0;
  /// Combines the owning agent's id and the port name.
  Address address() const;

  /// Dispatches by concrete body type. A missing handler logs a warning.
  /// @return whether this target invoked a registered handler.
  DispatchResult DeliverMessage(const MessageEnvelope& env);

 protected:
  /// Returns the scheduler for this simulation.
  virtual EventScheduler& event_scheduler() const = 0;
  /// Returns the simulation context of the owning agent.
  Context* event_context() const;

  /// Queues a registered member function on this target.
  /// For a facility with a handler Inspect(int batch, double limit):
  /// @code
  /// inspection_alarm_ = SetAlarm(Duration::Days(5), &MyFac::Inspect,
  ///                              batch, limit);
  /// @endcode
  /// The method pointer selects the operation. The call lists its arguments
  /// separately, and the target is implicitly this facility.
  /// @param delay nonnegative simulated interval, in whole seconds.
  /// @return the queue sequence used to cancel the alarm.
  /// @throws KeyError if the member function has no registered name.
  template <class T, class... Params, class... Given>
  AlarmId SetAlarm(Duration delay, void (T::*handler)(Params...),
                   Given&&... args) {
    if (delay < Duration()) {
      throw ValueError("An alarm delay must be nonnegative");
    }
    if (dynamic_cast<T*>(this) == nullptr) {
      throw ValueError("Alarm handler must be a member of this target");
    }
    // Params comes from the method, Given from the call. MemberAlarm stores
    // the converted values in its tuple (see the walkthrough in alarm.h).
    auto name = AlarmRegistry::Instance().NameOf(handler);
    auto alarm = std::make_unique<MemberAlarm<T, Params...>>(
        std::move(name), handler, std::forward<Given>(args)...);
    return event_scheduler().ScheduleAlarm(address(), delay, std::move(alarm));
  }

  /// Asks the kernel to cancel an alarm on behalf of this port. Keep the id
  /// only if the model might cancel that occurrence, e.g. one inspection
  /// id in a member or one expiry id per outstanding offer. The kernel is
  /// responsible for cancelling an agent's pending alarms at decommission.
  void CancelAlarm(AlarmId id);

  /// Queues a typed message. The recipient runs on a later dispatch.
  /// @throws KeyError if the body's recorded name or type is unregistered.
  template <class M>
  void Send(const Address& to, M body, ConversationId conversation) {
    if (MessageRegistry::Instance().TypeForName(body.TypeName()) != typeid(M)) {
      throw KeyError(std::string("Message type mismatch for ") +
                     body.TypeName());
    }
    EventScheduler& scheduler = event_scheduler();
    MessageHeader header{address(), to, conversation, scheduler.time()};
    scheduler.Post({header, std::make_shared<const M>(std::move(body))});
  }

  /// Registers a void callback for incoming messages of type M.
  template <class T, class M>
  void OnMessage(void (T::*handler)(const MessageHeader&, const M&)) {
    static_assert(std::is_base_of_v<MessageBody, M>,
                  "Message handlers must accept a MessageBody subtype");
    // Store one callable shape for all body types. Only the matching type's
    // lambda runs: DeliverMessage looks up the dynamic type of *env.body.
    // The recipient chooses the operation when it builds its own table.
    message_handlers_[typeid(M)] = [this, handler](const MessageEnvelope& env) {
      T& self = dynamic_cast<T&>(*this);
      (self.*handler)(env.header, static_cast<const M&>(*env.body));
    };
  }

 private:
  std::map<std::type_index, std::function<void(const MessageEnvelope&)>>
      message_handlers_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_TARGET_H_
