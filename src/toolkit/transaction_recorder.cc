// Writes the familiar Transactions columns for a sale through the RFQ market.

#include "transaction_recorder.h"

#include "context.h"

namespace cyclus {
namespace toolkit {

// Preserve the Transactions columns used by existing trade analyses. UnitCost
// is the accepted price per kg. The buyer applies no price modifier, so
// UnitCostMod is zero and ArcCost equals UnitCost. In a negotiated market,
// record the agreed price here. A buyer's willingness to pay and earlier
// quotes are separate terms that would need their own records if exposed.
void RecordTransaction(Context* ctx, AgentId buyer, const Delivery& delivery) {
  ctx->NewDatum("Transactions")
      ->AddVal("TransactionId", ctx->NextTransactionID())
      ->AddVal("SenderId", delivery.seller)
      ->AddVal("ReceiverId", buyer)
      ->AddVal("ResourceId", delivery.material->state_id())
      ->AddVal("Commodity", delivery.commodity)
      ->AddVal("Time", ctx->time().epoch_seconds())
      ->AddVal("UnitCost", delivery.unit_cost)
      ->AddVal("UnitCostMod", 0.0)
      ->AddVal("ArcCost", delivery.unit_cost)
      ->Record();
}

}  // namespace toolkit
}  // namespace cyclus
