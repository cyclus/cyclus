// Defines the DES demo's processing facility. It buys bread, holds it
// for a fixed residence time, and offers the finished material as toast.

#ifndef CYCLUS_AGENTS_STORAGE_H_
#define CYCLUS_AGENTS_STORAGE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "cyclus.h"

namespace cyclus {

/// Buys and processes one commodity for sale under another name.
class Storage : public cyclus::Facility {
 public:
  /// Creates a processing facility in the supplied simulation context.
  explicit Storage(Context* ctx);

  #pragma cyclus

  /// Connects the RFQ ports and the processing callback. Safe to repeat.
  /// @throws ValueError if the residence time or an RFQ interval is
  /// nonpositive.
  void EnterNotify() override;

  /// Enters the simulation and schedules the first buying round.
  void Build(Agent* parent) override;

  /// Moves the finished batch to the selling buffer and asks for more input.
  /// @param quantity Mass of the batch in kg.
  void FinishProcessing(double quantity);

 private:
  #include "rfq_buy_policy.cycpp.h"

  #pragma cyclus var {"doc": "Commodity sold after processing."}
  std::string outcommod;

  #pragma cyclus var {"doc": "Seconds each batch spends processing. Positive."}
  int64_t residence_time = 0;

  #pragma cyclus var {"doc": "Maximum mass processing or on order, in kg."}
  double processing_capacity = 0;

  #pragma cyclus var {"doc": "Asking price per kg of finished material."}
  double unit_cost = 0;

  #pragma cyclus var {"doc": "Seconds to hold an offer open. Positive."}
  int64_t offer_ttl = 0;

  #pragma cyclus var {"default": "", \
                     "doc": "Carrier prototype. Empty for direct delivery."}
  std::string carrier;

  #pragma cyclus var {"capacity": "processing_capacity", \
                     "doc": "Received batches still being processed."}
  cyclus::toolkit::ResBuf<cyclus::Material> processing;

  #pragma cyclus var {"doc": "Finished batches available for sale."}
  cyclus::toolkit::ResBuf<cyclus::Material> ready;

  toolkit::RfqSellPolicy out_policy_;
};

}  // namespace cyclus

#endif  // CYCLUS_AGENTS_STORAGE_H_
