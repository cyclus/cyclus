// Defines the final buyer in the DES demo. An incoming RFQ policy fills
// its inventory up to the configured capacity.

#ifndef CYCLUS_AGENTS_SINK_H_
#define CYCLUS_AGENTS_SINK_H_

#include <cstdint>
#include <string>
#include <vector>

#include "cyclus.h"

namespace cyclus {

/// Buys and stores one commodity through an incoming RFQ port.
class Sink : public cyclus::Facility {
 public:
  /// Creates a sink in the supplied simulation context.
  explicit Sink(Context* ctx);

  #pragma cyclus

  /// Connects the buying port to the inventory. Safe to repeat.
  /// @throws ValueError if the quote window or retry delay is nonpositive.
  void EnterNotify() override;

  /// Enters the simulation and schedules the first buying round.
  void Build(Agent* parent) override;

 private:
  #include "rfq_buy_policy.cycpp.h"

  #pragma cyclus var {"doc": "Maximum mass held or on order, in kg."}
  double capacity = 0;

  #pragma cyclus var {"capacity": "capacity", \
                     "doc": "Material received from RFQ orders."}
  cyclus::toolkit::ResBuf<cyclus::Material> inventory;
};

}  // namespace cyclus

#endif  // CYCLUS_AGENTS_SINK_H_
