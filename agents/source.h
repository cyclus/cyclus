// Defines the DES demo producer and its outgoing RFQ port. The production
// alarm refills its inventory at a fixed interval.

#ifndef CYCLUS_AGENTS_SOURCE_H_
#define CYCLUS_AGENTS_SOURCE_H_

#include <cstdint>
#include <string>

#include "cyclus.h"

namespace cyclus {

/// Produces batches of a recipe and sells them through an RFQ port.
class Source : public cyclus::Facility {
 public:
  /// Creates a source in the supplied simulation context.
  explicit Source(Context* ctx);

  #pragma cyclus

  /// Connects the selling port to the output inventory. Safe to repeat.
  /// @throws ValueError if the production interval or offer TTL is nonpositive.
  void EnterNotify() override;

  /// Enters the simulation and schedules the first production alarm at entry.
  void Build(Agent* parent) override;

  /// Produces up to one batch and schedules the next production alarm.
  void Produce();

 private:
  #pragma cyclus var {"doc": "Commodity sold through the output port."}
  std::string outcommod;

  #pragma cyclus var {"doc": "Recipe used to create each batch of material."}
  std::string recipe_name;

  #pragma cyclus var {"doc": "Maximum mass produced per batch in kg."}
  double batch_size = 0;

  #pragma cyclus var {"doc": "Seconds between production alarms. Positive."}
  int64_t production_period = 0;

  #pragma cyclus var {"doc": "Maximum mass held in the output buffer in kg."}
  double inventory_capacity = 0;

  #pragma cyclus var {"doc": "Asking price per kg of material."}
  double unit_cost = 0;

  #pragma cyclus var {"doc": "Seconds to hold an offer open. Positive."}
  int64_t offer_ttl = 0;

  #pragma cyclus var {"default": "", \
                     "doc": "Carrier prototype. Empty for direct delivery."}
  std::string carrier;

  #pragma cyclus var {"capacity": "inventory_capacity", \
                     "doc": "Produced material available for sale."}
  cyclus::toolkit::ResBuf<cyclus::Material> outbuf;

  toolkit::RfqSellPolicy out_policy_;
};

}  // namespace cyclus

#endif  // CYCLUS_AGENTS_SOURCE_H_
