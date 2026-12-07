// Answers RFQs, manages the lifetime of reservations, and records each
// successful order as the seller sends its material to the buyer.

#include "rfq_sell_policy.h"

#include <algorithm>
#include <utility>

#include "context.h"
#include "transaction_recorder.h"

namespace cyclus {
namespace toolkit {

CYCLUS_REGISTER_ALARM(RfqSellPolicy, ExpireOffer);

RfqSellPolicy::RfqSellPolicy() {
  OnMessage(&RfqSellPolicy::HandleRfq);
  OnMessage(&RfqSellPolicy::HandleOrder);
  OnMessage(&RfqSellPolicy::HandleReject);
}

void RfqSellPolicy::Init(Agent* manager, ResBuf<Material>* buf,
                         std::string port, std::string commodity,
                         double unit_cost, Duration offer_ttl,
                         std::string carrier_prototype) {
  if (offer_ttl <= Duration()) {
    throw ValueError("RFQ offer_ttl must be positive");
  }
  if (!carrier_prototype.empty()) {
    throw ValueError("Direct RFQ delivery requires an empty carrier name");
  }
  manager_ = manager;
  buf_ = buf;
  port_ = std::move(port);
  commodity_ = std::move(commodity);
  unit_cost_ = unit_cost;
  offer_ttl_ = offer_ttl;
}

void RfqSellPolicy::Start() {
  manager_->RegisterPort(port_, this);
  event_context()->RegisterSupplier(commodity_, address());
}

void RfqSellPolicy::HandleRfq(const MessageHeader& hdr, const Rfq& rfq) {
  double available = buf_->quantity() - total_reserved_;
  double qty = std::min(available, rfq.quantity);
  if (rfq.commodity != commodity_ || qty <= eps_rsrc() ||
      reserved_qty_.count(hdr.conversation)) {
    return;
  }

  // Keep the goods in the output buffer until an order actually ships.
  expiry_alarm_[hdr.conversation] =
      SetAlarm(offer_ttl_, &RfqSellPolicy::ExpireOffer, hdr.conversation);
  reserved_qty_[hdr.conversation] = qty;
  total_reserved_ += qty;
  Send(hdr.from, Offer(commodity_, qty, unit_cost_), hdr.conversation);
}

void RfqSellPolicy::HandleOrder(const MessageHeader& hdr, const Order& order) {
  auto offer = reserved_qty_.find(hdr.conversation);
  if (offer == reserved_qty_.end() || order.quantity <= eps_rsrc()) {
    Release(hdr.conversation);
    Send(hdr.from, Reject{}, hdr.conversation);
    return;
  }

  double qty = std::min(order.quantity, offer->second);
  Material::Ptr material = buf_->Pop(qty, eps_rsrc());
  Release(hdr.conversation);
  material->unit_value(unit_cost_);
  Delivery delivery(material, manager_->id(), commodity_, unit_cost_);
  RecordTransaction(event_context(), hdr.from.agent, delivery);
  Send(hdr.from, std::move(delivery), hdr.conversation);
}

void RfqSellPolicy::HandleReject(const MessageHeader& hdr, const Reject&) {
  Release(hdr.conversation);
}

void RfqSellPolicy::ExpireOffer(ConversationId conversation) {
  Release(conversation);
}

void RfqSellPolicy::Release(ConversationId conversation) {
  auto offer = reserved_qty_.find(conversation);
  if (offer == reserved_qty_.end()) {
    return;
  }
  // Expiry and a late rejection can both arrive. The kernel also accepts
  // cancellation of the currently firing expiry as a no-op.
  CancelAlarm(expiry_alarm_.at(conversation));
  expiry_alarm_.erase(conversation);
  total_reserved_ -= offer->second;
  reserved_qty_.erase(offer);
  if (reserved_qty_.empty()) {
    total_reserved_ = 0;
  }
}

}  // namespace toolkit
}  // namespace cyclus
