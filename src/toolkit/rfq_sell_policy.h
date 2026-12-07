// Provides a selling port for an agent's output buffer. Firm offers reserve
// stock until the buyer orders, declines, or lets the offer expire.

#ifndef CYCLUS_SRC_TOOLKIT_RFQ_SELL_POLICY_H_
#define CYCLUS_SRC_TOOLKIT_RFQ_SELL_POLICY_H_

#include "event_target.h"
#include "res_buf.h"
#include "rfq_messages.h"

namespace cyclus {
namespace toolkit {

/// Sells one commodity from a buffer owned by the managing agent.
class RfqSellPolicy : public EventTarget {
 public:
  /// Connects incoming RFQs, orders and rejections to their handlers.
  RfqSellPolicy();
  /// Wires the port on entry. The manager and buffer must outlive the policy.
  /// @param unit_cost price per kg.
  /// @param offer_ttl offer time to live, measured from when the seller
  /// makes the offer. An order must reach the seller before expiry.
  /// @param carrier_prototype preferred carrier, or empty for direct delivery.
  /// @throws ValueError for a nonpositive TTL.
  void Init(Agent* manager, ResBuf<Material>* buf, std::string port,
            std::string commodity, double unit_cost, Duration offer_ttl,
            std::string carrier_prototype = "");
  /// Registers this port and advertises its commodity. Safe to repeat.
  void Start();
  /// Returns the agent that owns the stock.
  Agent* event_owner() const override { return manager_; }
  /// Returns the name under which the agent receives RFQs.
  std::string event_port() const override { return port_; }
  /// Alarm handler that releases an unanswered offer.
  void ExpireOffer(ConversationId conversation);

 private:
  void HandleRfq(const MessageHeader& hdr, const Rfq& rfq);
  void HandleOrder(const MessageHeader& hdr, const Order& order);
  void HandleReject(const MessageHeader& hdr, const Reject&);
  void Release(ConversationId conversation);

  Agent* manager_ = nullptr;
  ResBuf<Material>* buf_ = nullptr;
  std::string port_;
  std::string commodity_;
  double unit_cost_ = 0;
  Duration offer_ttl_;
  std::string carrier_prototype_;
  std::map<ConversationId, double> reserved_qty_;
  std::map<ConversationId, AlarmId> expiry_alarm_;
  double total_reserved_ = 0;
};

}  // namespace toolkit
}  // namespace cyclus

#endif  // CYCLUS_SRC_TOOLKIT_RFQ_SELL_POLICY_H_
