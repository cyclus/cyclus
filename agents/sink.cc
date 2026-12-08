// Receives toast on the Plate in the DES demo. Its buy policy keeps
// ordering while the Plate has room.

#include "sink.h"

namespace cyclus {

Sink::Sink(Context* ctx) : Facility(ctx) {}

void Sink::EnterNotify() {
  Facility::EnterNotify();
  StartBuying(inventory);
}

void Sink::Build(Agent* parent) {
  Facility::Build(parent);
  in_policy_.Kickoff();
}

/// Constructs the sink for the dynamic module and XML loader.
extern "C" Agent* ConstructSink(Context* ctx) {
  return new Sink(ctx);
}

}  // namespace cyclus
