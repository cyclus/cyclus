// Declares the seller-side recording step for a completed RFQ trade.

#ifndef CYCLUS_SRC_TOOLKIT_TRANSACTION_RECORDER_H_
#define CYCLUS_SRC_TOOLKIT_TRANSACTION_RECORDER_H_

#include "rfq_messages.h"

namespace cyclus {
class Context;

namespace toolkit {

/// Writes one Transactions row at dispatch time, using the original trading
/// agents and the state id of the material the seller is shipping.
void RecordTransaction(Context* ctx, AgentId buyer, const Delivery& delivery);

}  // namespace toolkit
}  // namespace cyclus

#endif  // CYCLUS_SRC_TOOLKIT_TRANSACTION_RECORDER_H_
