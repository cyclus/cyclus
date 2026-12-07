// Opens one round at a time, chooses a seller at the quote deadline, and
// releases the buyer's reserved buffer space on delivery or rejection.

#include "rfq_buy_policy.h"

#include <algorithm>
#include <utility>

#include "context.h"

namespace cyclus {
namespace toolkit {

CYCLUS_REGISTER_ALARM(RfqBuyPolicy, RequestRound);
CYCLUS_REGISTER_ALARM(RfqBuyPolicy, CloseQuotes);

RfqBuyPolicy::RfqBuyPolicy() {
  OnMessage(&RfqBuyPolicy::HandleOffer);
  OnMessage(&RfqBuyPolicy::HandleDelivery);
  OnMessage(&RfqBuyPolicy::HandleReject);
}

void RfqBuyPolicy::Init(Agent* manager, ResBuf<Material>* buf,
                        std::string port, std::string commodity,
                        double max_per_round, Duration quote_window,
                        Duration retry_delay) {
  if (quote_window <= Duration()) {
    throw ValueError("RFQ quote_window must be positive");
  }
  if (retry_delay <= Duration()) {
    throw ValueError("RFQ retry_delay must be positive");
  }
  manager_ = manager;
  buf_ = buf;
  port_ = std::move(port);
  commodity_ = std::move(commodity);
  max_per_round_ = max_per_round;
  quote_window_ = quote_window;
  retry_delay_ = retry_delay;
}

void RfqBuyPolicy::SetReceiveCallback(
    std::function<void(Material::Ptr)> callback) {
  receive_callback_ = std::move(callback);
}

void RfqBuyPolicy::Start() { manager_->RegisterPort(port_, this); }

void RfqBuyPolicy::Kickoff() {
  // Build order is input order. The first alarm runs after all the initial
  // agents have entered, so even a buyer built first can discover sellers.
  retry_alarm_ = SetAlarm(Duration(), &RfqBuyPolicy::RequestRound);
}

void RfqBuyPolicy::RequestNow() {
  if (retry_alarm_ != kNoAlarm) {
    CancelAlarm(retry_alarm_);
  }
  RequestRound();
}

void RfqBuyPolicy::ScheduleRetry() {
  retry_alarm_ = SetAlarm(retry_delay_, &RfqBuyPolicy::RequestRound);
}

void RfqBuyPolicy::RequestRound() {
  retry_alarm_ = kNoAlarm;
  if (close_alarm_ != kNoAlarm) {
    return;  // The current round is still collecting offers.
  }
  // Goods already ordered will occupy the buffer when they arrive.
  double want = std::min(max_per_round_, buf_->space() - total_on_order_);
  if (want <= eps_rsrc()) {
    return;
  }

  for (const Address& supplier : event_context()->SuppliersOf(commodity_)) {
    if (supplier.agent == manager_->id()) {
      continue;
    }
    // Allocate an id only when there is someone else to ask.
    if (open_conversation_ == kNoConversation) {
      open_conversation_ = event_context()->NextConversationId();
      open_round_want_ = want;
    }
    Send(supplier, Rfq(commodity_, want), open_conversation_);
  }
  if (open_conversation_ == kNoConversation) {
    ScheduleRetry();
    return;
  }
  close_alarm_ =
      SetAlarm(quote_window_, &RfqBuyPolicy::CloseQuotes, open_conversation_);
}

void RfqBuyPolicy::HandleOffer(const MessageHeader& hdr, const Offer& offer) {
  if (open_conversation_ == kNoConversation ||
      hdr.conversation != open_conversation_ || offer.commodity != commodity_ ||
      offer.quantity <= eps_rsrc()) {
    Send(hdr.from, Reject{}, hdr.conversation);
    return;
  }
  offers_.push_back({hdr.from, offer.quantity, offer.unit_cost});
}

void RfqBuyPolicy::CloseQuotes(ConversationId conversation) {
  if (close_alarm_ == kNoAlarm || conversation != open_conversation_) {
    return;
  }
  close_alarm_ = kNoAlarm;
  open_conversation_ = kNoConversation;
  if (offers_.empty()) {
    ScheduleRetry();
    return;
  }

  // min_element returns the first minimum. Keeping arrival order here
  // gives equal-priced offers the kernel's deterministic FIFO tie-break.
  auto winner = std::min_element(
      offers_.begin(), offers_.end(),
      [](const ReceivedOffer& a, const ReceivedOffer& b) {
        return a.unit_cost < b.unit_cost;
      });
  // The demo awards each round to one seller, even for a partial fill.
  // For example, if the cheapest offer covers 80 of 100 kg, order those
  // 80 kg and release the other offers. After delivery the buyer can ask
  // for the remaining 20 kg in a fresh round if that much space is free.
  double qty = std::min(winner->quantity, open_round_want_);
  on_order_[conversation] = qty;
  total_on_order_ += qty;
  Send(winner->from, Order(qty), conversation);
  for (auto offer = offers_.begin(); offer != offers_.end(); ++offer) {
    if (offer != winner) {
      Send(offer->from, Reject{}, conversation);
    }
  }
  offers_.clear();
}

void RfqBuyPolicy::HandleDelivery(const MessageHeader& hdr,
                                  const Delivery& delivery) {
  auto order = on_order_.find(hdr.conversation);
  double qty = delivery.material->quantity();
  if (order == on_order_.end() || qty - order->second > eps_rsrc()) {
    throw ValueError("RFQ delivery exceeds the outstanding order");
  }

  // Push first so a failed receipt leaves the order outstanding. Capture
  // the quantity above because a bulk buffer can absorb the material.
  buf_->Push(delivery.material);
  double remaining = order->second - qty;
  if (remaining <= eps_rsrc()) {
    total_on_order_ -= order->second;
    on_order_.erase(order);
  } else {
    total_on_order_ -= qty;
    order->second = remaining;
  }
  if (on_order_.empty()) {
    total_on_order_ = 0;
  }
  if (receive_callback_) {
    receive_callback_(delivery.material);
  }
  RequestNow();
}

void RfqBuyPolicy::HandleReject(const MessageHeader& hdr, const Reject&) {
  auto order = on_order_.find(hdr.conversation);
  if (order == on_order_.end()) {
    return;
  }
  total_on_order_ -= order->second;
  on_order_.erase(order);
  if (on_order_.empty()) {
    total_on_order_ = 0;
  }
  RequestNow();
}

}  // namespace toolkit
}  // namespace cyclus
