// Converts the demo kernel's dispatch records into EventLog rows.

#include "event_log_observer.h"

#include "context.h"

namespace cyclus {
namespace {

const char* ClassName(EventClass cls) {
  switch (cls) {
    case EventClass::kBuild:
      return "build";
    case EventClass::kAlarm:
      return "alarm";
    case EventClass::kMessage:
      return "message";
    case EventClass::kDecom:
      return "decom";
    case EventClass::kSnapshot:
      return "snapshot";
    case EventClass::kSimEnd:
      return "sim_end";
  }
  throw StateError("Unknown event class");
}

}  // namespace

void EventLogObserver::OnDispatch(const Event& event, Time now,
                                  const std::string& outcome) {
  const char* cls = ClassName(event.key.cls);
  std::string name = cls;
  Address from;
  ConversationId conversation = kNoConversation;
  Json::Value payload;

  if (auto* alarm = std::get_if<std::unique_ptr<AlarmBase>>(&event.body)) {
    name = (*alarm)->HandlerName();
    payload = (*alarm)->ArgsAsJson();
  } else if (auto* message = std::get_if<MessageEnvelope>(&event.body)) {
    name = message->body->TypeName();
    from = message->header.from;
    conversation = message->header.conversation;
    payload = message->body->ToJson();
  } else {
    // Kernel events have a kernel address. Keep lifecycle arguments in
    // the payload so the log still identifies the affected prototype or id.
    const auto& op = std::get<KernelOp>(event.body);
    payload = Json::Value(Json::objectValue);
    if (op.kind == KernelOp::Kind::kBuild) {
      payload["prototype"] = op.prototype;
      payload["parent"] = op.parent;
    } else if (op.kind == KernelOp::Kind::kDecom) {
      payload["agent"] = op.agent;
    }
  }

  // This version of FastWriter appends a newline to each JSON value.
  std::string json = Json::FastWriter().write(payload);
  json.pop_back();

  ctx_.NewDatum("EventLog")
      ->AddVal("Time", now.epoch_seconds())
      ->AddVal("Seq", event.key.seq)
      ->AddVal("Class", std::string(cls))
      ->AddVal("TargetAgent", event.target.agent)
      ->AddVal("TargetPort", event.target.port)
      ->AddVal("Name", name)
      ->AddVal("FromAgent", from.agent)
      ->AddVal("FromPort", from.port)
      ->AddVal("Conversation", conversation)
      ->AddVal("Payload", json)
      ->AddVal("Outcome", outcome)
      ->Record();
}

}  // namespace cyclus
