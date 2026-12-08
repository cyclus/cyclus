// Encodes event keys, addresses and payloads for both DES event tables.

#include "event_record.h"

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

Datum* NewEventDatum(Context& ctx, const Event& event, Time time,
                     std::optional<int64_t> snapshot_id) {
  const char* cls = ClassName(event.key.cls);
  const char* kind = "kernel";
  std::string name = cls;
  Address from;
  ConversationId conversation = kNoConversation;
  Json::Value payload;

  if (auto* alarm = std::get_if<std::unique_ptr<AlarmBase>>(&event.body)) {
    kind = "alarm";
    name = (*alarm)->HandlerName();
    payload = (*alarm)->ArgsAsJson();
  } else if (auto* message = std::get_if<MessageEnvelope>(&event.body)) {
    kind = "message";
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

  Datum* datum = ctx.NewDatum(snapshot_id ? "EventQueueSnapshot" : "EventLog");
  if (snapshot_id) {
    datum->AddVal("SnapshotId", *snapshot_id)
        ->AddVal("Kind", std::string(kind));
  }
  return datum->AddVal("Time", time.epoch_seconds())
      ->AddVal("Seq", event.key.seq)
      ->AddVal("Class", std::string(cls))
      ->AddVal("TargetAgent", event.target.agent)
      ->AddVal("TargetPort", event.target.port)
      ->AddVal("Name", name)
      ->AddVal("FromAgent", from.agent)
      ->AddVal("FromPort", from.port)
      ->AddVal("Conversation", conversation)
      ->AddVal("Payload", json);
}

}  // namespace cyclus
