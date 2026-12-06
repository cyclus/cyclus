// Test facility for M2 that exercises cycpp-generated input and state methods
// for signed 64-bit values.

#include <cstdint>

#include "cyclus.h"

/// Facility with a required INT64 input and an optional INT64 default.
class TestInt64Facility : public cyclus::Facility {
 public:
  /// Creates a test facility in the given simulation context.
  explicit TestInt64Facility(cyclus::Context* ctx)
      : cyclus::Facility(ctx), epoch_seconds(0), default_epoch_seconds(0) {}

  #pragma cyclus

  /// Leaves the state intact at the start of the timestep.
  void Tick() override {}

  /// Leaves the state intact at the end of the timestep.
  void Tock() override {}

 private:
  #pragma cyclus var {"doc": "Time in seconds since the Unix epoch."}
  int64_t epoch_seconds;

  #pragma cyclus var {"default": -9223372036854775808, \
                      "doc": "Default time in seconds since the Unix epoch."}
  int64_t default_epoch_seconds;
};

/// Constructs the test facility when the XML loader loads its module.
extern "C" cyclus::Agent* ConstructTestInt64Facility(cyclus::Context* ctx) {
  return new TestInt64Facility(ctx);
}
