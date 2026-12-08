// Produces the bread in the DES demo. The selling policy handles offers
// and dispatch from the stock produced by this agent's alarms.

#include "source.h"

#include <algorithm>

namespace cyclus {

CYCLUS_REGISTER_ALARM(Source, Produce);

Source::Source(Context* ctx) : Facility(ctx) {}

void Source::EnterNotify() {
  if (production_period <= 0) {
    throw ValueError("Source production_period must be positive (seconds)");
  }
  Facility::EnterNotify();
  out_policy_.Init(this, &outbuf, "out", outcommod, unit_cost,
                   Duration::Seconds(offer_ttl), carrier);
  out_policy_.Start();
}

void Source::Build(Agent* parent) {
  Facility::Build(parent);
  SetAlarm(Duration(), &Source::Produce);
}

void Source::Produce() {
  double quantity = std::min(batch_size, outbuf.space());
  if (quantity > eps_rsrc()) {
    outbuf.Push(Material::Create(this, quantity,
                                 context()->GetRecipe(recipe_name)));
  }

  // Try again even when full. The next batch may have room after a sale.
  SetAlarm(Duration::Seconds(production_period), &Source::Produce);
}

/// Constructs the source for the dynamic module and XML loader.
extern "C" Agent* ConstructSource(Context* ctx) {
  return new Source(ctx);
}

}  // namespace cyclus
