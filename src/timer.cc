// Dispatches demo alarms, messages and lifecycle operations in queue order.
#include "timer.h"

#include <limits>
#include <sstream>

#include "logger.h"
#include "sim_init.h"

namespace cyclus {
namespace {

// Both values are demo choices. A high ceiling leaves room for bursts of
// simultaneous work while bounding a runaway chain of zero-delay events.
constexpr int kMaxEventsPerInstant = 1'000'000;
// Include the last eight dispatched events plus the event that trips the
// guard so its error message gives a short sample of the repeating work.
constexpr int kRecentEventCount = 8;

// Label an event for the zero-delay loop error. RunSim counts these labels
// only near the ceiling. Seeing the handler and port (or the kernel action)
// helps the modeler find what keeps scheduling work at the same instant.
std::string DescribeEvent(const Event& event) {
  if (auto* alarm = std::get_if<std::unique_ptr<AlarmBase>>(&event.body)) {
    return (*alarm)->HandlerName() + " at " + event.target.ToString();
  }
  if (auto* letter = std::get_if<MessageEnvelope>(&event.body)) {
    return std::string(letter->body->TypeName()) + " at " +
           event.target.ToString();
  }
  const auto& op = std::get<KernelOp>(event.body);
  switch (op.kind) {
    case KernelOp::Kind::kBuild:
      return "build " + op.prototype + " under " + std::to_string(op.parent);
    case KernelOp::Kind::kDecom:
      return "decommission " + std::to_string(op.agent);
    case KernelOp::Kind::kSnapshot:
      return "snapshot";
    case KernelOp::Kind::kSimEnd:
      return "simulation end";
  }
  throw StateError("Unknown kernel operation");
}

// Time arithmetic requires a representable result. Validate user-supplied
// lengths before multiplying or adding them to a calendar instant.
Time Deadline(Time from, Duration delay) {
  if (!from.is_set() || delay < Duration() ||
      from.epoch_seconds() >
          std::numeric_limits<int64_t>::max() - delay.seconds()) {
    throw ValueError("Invalid or overflowing event deadline");
  }
  return from + delay;
}

}  // namespace

void Timer::Initialize(Context* ctx, SimInfo si) {
  if (ctx_ || !ctx) {
    throw StateError("Timer needs one context per simulation");
  }
  // The demo keeps the existing XML units for duration and agent lifetime.
  // Multiply those counts by dt to obtain seconds. Once the horizon is set,
  // the clock advances directly to the next queued event, even within one dt.
  if (si.duration < 0 ||
      si.dt > std::numeric_limits<int64_t>::max() /
                  static_cast<uint64_t>(std::max(1, si.duration))) {
    throw ValueError("Invalid input duration or overflow converting dt units "
                     "to seconds");
  }
  // The legacy input specifies a month and year, so start at midnight UTC
  // on day one. A full implementation could accept an explicit UTC date and
  // time, allowing a run to start at a particular second of a historical day.
  start_ = Time::FromDate(si.y0, si.m0, 1);
  end_ = Deadline(start_, Duration::Seconds(si.dt) * si.duration);
  now_ = start_;
  ctx_ = ctx;
  if (si.event_log) {
    AddObserver(&event_log_.emplace(*ctx_));
  }
  ScheduleOp(end_, EventClass::kSimEnd, {KernelOp::Kind::kSimEnd});
}

Seq Timer::ScheduleOp(Time t, EventClass cls, KernelOp op) {
  if (!ctx_ || !t.is_set() || t < now_) {
    throw ValueError("Kernel operation needs a present or future time");
  }
  return queue_.Push({{t, cls}, {}, std::move(op)});
}

void Timer::SchedBuild(Agent* parent, std::string prototype, Time t) {
  ScheduleOp(t, EventClass::kBuild,
             {KernelOp::Kind::kBuild, std::move(prototype),
              parent ? parent->id() : kNoAgent});
}

void Timer::SchedDecom(Agent* agent, Time t) {
  if (!agent) {
    throw ValueError("Cannot schedule decommission without an agent");
  }
  AgentId id = agent->id();
  Seq seq = ScheduleOp(t, EventClass::kDecom,
                       {KernelOp::Kind::kDecom, "", kNoAgent, id});
  auto previous = decommissions_.find(id);
  if (previous != decommissions_.end()) {
    queue_.Cancel(previous->second);
  }
  decommissions_[id] = seq;
}

void Timer::Snapshot() {
  ScheduleOp(now_, EventClass::kSnapshot, {KernelOp::Kind::kSnapshot});
}

AlarmId Timer::ScheduleAlarm(const Address& owner, Duration delay,
                             std::unique_ptr<AlarmBase> alarm) {
  if (!alarm) {
    throw ValueError("Cannot schedule an empty alarm");
  }
  Time t = Deadline(now_, delay);
  AlarmId id = queue_.Push({{t, EventClass::kAlarm}, owner, std::move(alarm)});
  owned_alarms_[owner.agent].emplace(id, owner.port);
  return id;
}

void Timer::CancelAlarm(const Address& owner, AlarmId id) {
  auto agent = owned_alarms_.find(owner.agent);
  if (agent == owned_alarms_.end()) {
    return;
  }
  auto alarm = agent->second.find(id);
  if (alarm != agent->second.end() && alarm->second == owner.port) {
    queue_.Cancel(id);
    stats_.CountAlarmCancellation();
    agent->second.erase(alarm);
  }
}

void Timer::ForgetAgent(AgentId id) {
  auto alarms = owned_alarms_.find(id);
  if (alarms != owned_alarms_.end()) {
    for (const auto& entry : alarms->second) {
      queue_.Cancel(entry.first);
      stats_.CountAlarmCancellation();
    }
    owned_alarms_.erase(alarms);
  }
  auto decom = decommissions_.find(id);
  if (decom != decommissions_.end()) {
    queue_.Cancel(decom->second);
    decommissions_.erase(decom);
  }
}

void Timer::Post(MessageEnvelope env) {
  if (!now_.is_set() || !env.body) {
    throw ValueError("Posting needs a running clock and a message body");
  }
  queue_.Push({{now_, EventClass::kMessage}, env.header.to, std::move(env)});
}

void Timer::AddObserver(EventObserver* observer) {
  if (!observer) {
    throw ValueError("Cannot register an empty observer");
  }
  observers_.push_back(observer);
}

std::string Timer::DispatchKernel(const KernelOp& op) {
  switch (op.kind) {
    case KernelOp::Kind::kBuild: {
      Agent* parent = ctx_->GetAgent(op.parent);
      if (!parent && op.parent != kNoAgent) {
        CLOG(LEV_WARN) << "Build parent has left: " << op.parent;
        return "undeliverable";
      }
      Agent* child = ctx_->CreateAgent<Agent>(op.prototype);
      child->Build(parent);
      if (parent) {
        parent->BuildNotify(child);
      }
      break;
    }
    case KernelOp::Kind::kDecom: {
      Agent* agent = ctx_->GetAgent(op.agent);
      decommissions_.erase(op.agent);
      if (!agent) {
        return "undeliverable";
      }
      if (agent->parent()) {
        agent->parent()->DecomNotify(agent);
      }
      // UnregisterAgent removes every port's alarms and directory entries.
      agent->Decommission();
      break;
    }
    case KernelOp::Kind::kSnapshot:
      SimInit::Snapshot(ctx_);
      break;
    case KernelOp::Kind::kSimEnd:
      break;
  }
  return "ok";
}

std::string Timer::Dispatch(Event& event) {
  if (auto* op = std::get_if<KernelOp>(&event.body)) {
    return DispatchKernel(*op);
  }
  auto* alarm = std::get_if<std::unique_ptr<AlarmBase>>(&event.body);
  if (alarm) {
    // This alarm is firing. Its handler may cancel or set other alarms.
    owned_alarms_.at(event.target.agent).erase(event.key.seq);
  }
  Agent* agent = ctx_->GetAgent(event.target.agent);
  EventTarget* target = agent ? agent->FindPort(event.target.port) : nullptr;
  if (!target) {
    const LogLevel level = alarm ? LEV_ERROR : LEV_WARN;
    CLOG(level)
        << "Missing event recipient " << event.target.ToString();
    return agent ? "no_such_port" : "undeliverable";
  }
  if (alarm) {
    (*alarm)->Fire(*target);
    return "ok";
  }
  auto result = target->DeliverMessage(std::get<MessageEnvelope>(event.body));
  return result == DispatchResult::kHandled ? "ok" : "unhandled";
}

void Timer::RunSim() {
  if (!ctx_ || run_started_) {
    throw StateError("RunSim needs a freshly initialized timer");
  }
  // Handlers may change state before throwing. A partially dispatched run
  // cannot be resumed safely by calling RunSim a second time.
  run_started_ = true;
  // DES-DEMO DISCONNECTED: Tick, DRE, Tock and Decision phases are retired.
  // Full implementation: use events for trading and periodic services.
  // DES-DEMO DISCONNECTED: Per-step inventories, progress and Python polling.
  // Full implementation: give each service an event or observation schedule.
  int count = 0;
  std::map<std::string, int> recent;
  while (auto event = queue_.PopNext()) {
    if (event->key.time < now_) {
      throw StateError("Event queue moved the clock backwards");
    }
    if (event->key.time > now_) {
      now_ = event->key.time;
      count = 0;
      recent.clear();
    }
    ++count;
    if (count > kMaxEventsPerInstant - kRecentEventCount) {
      ++recent[DescribeEvent(*event)];
    }
    if (count > kMaxEventsPerInstant) {
      std::ostringstream msg;
      msg << "Too many events at " << now_.ToIsoString()
          << ". Recent events (including the pending dispatch):";
      for (const auto& entry : recent) {
        msg << " " << entry.second << " x " << entry.first;
      }
      throw StateError(msg.str());
    }
    std::string outcome = Dispatch(*event);
    stats_.CountDispatch(*event, count);
    for (EventObserver* observer : observers_) {
      observer->OnDispatch(*event, now_, outcome);
    }
    if (kill_requested_ || event->key.cls == EventClass::kSimEnd) {
      break;
    }
  }

  ctx_->NewDatum("Finish")
      ->AddVal("EarlyTerm", kill_requested_)
      ->AddVal("EndTime", now_.epoch_seconds())
      ->Record();
  for (EventObserver* observer : observers_) {
    observer->OnRunEnd(now_);
  }
  stats_.Record(*ctx_, queue_.stats());
  SimInit::Snapshot(ctx_);
}

}  // namespace cyclus
