#include "null_region.h"

namespace cyclus {

NullRegion::NullRegion(cyclus::Context* ctx) : cyclus::Region(ctx) {}

NullRegion::~NullRegion() {}

// Inherit Agent::EnterNotify so region entry updates the context counts.

extern "C" cyclus::Agent* ConstructNullRegion(cyclus::Context* ctx) {
  return new NullRegion(ctx);
}

}  // namespace cyclus
