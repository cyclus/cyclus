// Implements address resolution on the sending side and type-based message
// dispatch on the receiving side for demo event targets.

#include "event_target.h"

#include "agent.h"
#include "logger.h"

namespace cyclus {

Address EventTarget::address() const {
  return {event_owner()->id(), event_port()};
}

Context* EventTarget::event_context() const {
  return event_owner()->context();
}

void EventTarget::CancelAlarm(AlarmId id) {
  event_scheduler().CancelAlarm(address(), id);
}

DispatchResult EventTarget::DeliverMessage(const MessageEnvelope& env) {
  if (!env.body) {
    throw ValueError("Cannot deliver a message with an empty body");
  }
  auto found = message_handlers_.find(typeid(*env.body));
  if (found == message_handlers_.end()) {
    CLOG(LEV_WARN) << "Unhandled " << env.body->TypeName() << " at "
                   << address().ToString();
    return DispatchResult::kUnhandled;
  }
  found->second(env);
  return DispatchResult::kHandled;
}

}  // namespace cyclus
