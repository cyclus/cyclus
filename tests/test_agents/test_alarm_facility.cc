// Exercises fresh XML startup in the DES demo. One alarm records its firing
// time and decommissions the initial facility through the kernel.
#include "cyclus.h"

/// A test-only facility with a first alarm scheduled during construction
/// of the initial agent hierarchy.
class TestAlarmFacility : public cyclus::Facility {
 public:
  /// Creates a prototype or clone with no scheduled work.
  explicit TestAlarmFacility(cyclus::Context* ctx) : cyclus::Facility(ctx) {}

  #pragma cyclus

  /// Arms the facility only after it has entered the active agent index.
  void Build(cyclus::Agent* parent) override {
    cyclus::Facility::Build(parent);
    SetAlarm(cyclus::Duration::Seconds(1), &TestAlarmFacility::Finish);
  }

  /// Leaves a database record so the CLI test can count first-alarm firings.
  void Finish() {
    context()->NewDatum("FirstAlarm")
        ->AddVal("AgentId", id())
        ->AddVal("Time", context()->time().epoch_seconds())
        ->Record();
    context()->SchedDecom(this);
  }
};

CYCLUS_REGISTER_ALARM(TestAlarmFacility, Finish);

/// Constructs the test module's facility for the XML loader.
extern "C" cyclus::Agent* ConstructTestAlarmFacility(cyclus::Context* ctx) {
  return new TestAlarmFacility(ctx);
}
