// Turns bread into toast in the DES demo. A processing alarm changes
// which commodity the same material is offered under.

#include "storage.h"

namespace cyclus {

CYCLUS_REGISTER_ALARM(Storage, FinishProcessing);

Storage::Storage(Context* ctx) : Facility(ctx) {}

void Storage::EnterNotify() {
  if (residence_time <= 0) {
    throw ValueError("Storage residence_time must be positive (seconds)");
  }
  Facility::EnterNotify();
  StartBuying(processing);
  in_policy_.SetReceiveCallback([this](Material::Ptr material) {
    SetAlarm(Duration::Seconds(residence_time), &Storage::FinishProcessing,
             material->quantity());
  });
  out_policy_.Init(this, &ready, "out", outcommod, unit_cost,
                   Duration::Seconds(offer_ttl), carrier);
  out_policy_.Start();
}

void Storage::Build(Agent* parent) {
  Facility::Build(parent);
  in_policy_.Kickoff();
}

void Storage::FinishProcessing(double quantity) {
  // Every batch stays for the same interval, so the first arrival finishes
  // first. The FIFO buffer holds the material while its alarm carries only
  // the mass received.
  ready.Push(processing.Pop(quantity, eps_rsrc()));
  in_policy_.RequestNow();
}

/// Constructs the processing facility for the dynamic module and XML loader.
extern "C" Agent* ConstructStorage(Context* ctx) {
  return new Storage(ctx);
}

}  // namespace cyclus
