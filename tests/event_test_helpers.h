// Supplies an owning agent and a recording scheduler for standalone demo
// targets. Tests decide exactly when to fire an alarm or deliver a letter.

#ifndef CYCLUS_TESTS_EVENT_TEST_HELPERS_H_
#define CYCLUS_TESTS_EVENT_TEST_HELPERS_H_

#include <gtest/gtest.h>

#include "event_target.h"
#include "test_agents/test_agent.h"
#include "timer.h"

namespace cyclus {
namespace event_tests {

// Keep the most recent request for inspection. Using a fake here isolates
// the target API from the queue ordering and ownership logic of the kernel.
class FakeScheduler : public EventScheduler {
 public:
  Time time() const override { return Time::FromEpochSeconds(kSecondsPerDay); }

  AlarmId ScheduleAlarm(const Address& owner, Duration delay,
                        std::unique_ptr<AlarmBase> alarm) override {
    alarm_owner = owner;
    alarm_delay = delay;
    pending = std::move(alarm);
    return next_id++;
  }

  void CancelAlarm(const Address& owner, AlarmId id) override {
    cancel_owner = owner;
    cancel_id = id;
  }

  void Post(MessageEnvelope env) override { letter = std::move(env); }

  Address alarm_owner;
  Duration alarm_delay;
  std::unique_ptr<AlarmBase> pending;
  AlarmId next_id = 0;
  Address cancel_owner;
  AlarmId cancel_id = kNoAlarm;
  MessageEnvelope letter;
};

class TestPort : public EventTarget {
 public:
  TestPort(Agent* owner, std::string port, EventScheduler& scheduler)
      : owner_(owner), port_(std::move(port)), scheduler_(scheduler) {}

  Agent* event_owner() const override { return owner_; }
  std::string event_port() const override { return port_; }
  using EventTarget::CancelAlarm;
  using EventTarget::Send;
  using EventTarget::SetAlarm;

 protected:
  EventScheduler& event_scheduler() const override { return scheduler_; }

 private:
  Agent* owner_;
  std::string port_;
  EventScheduler& scheduler_;
};

class EventTargetFixture : public ::testing::Test {
 protected:
  // The legacy context supplies a real Agent id. The simulation never runs.
  Timer timer;
  Recorder recorder;
  Context context{&timer, &recorder};
  TestAgent owner{&context};
  FakeScheduler scheduler;
};

}  // namespace event_tests
}  // namespace cyclus

#endif  // CYCLUS_TESTS_EVENT_TEST_HELPERS_H_
