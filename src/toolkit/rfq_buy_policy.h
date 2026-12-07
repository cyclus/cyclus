// Provides the RFQ buying port of a demo agent. Each round collects firm
// offers for one commodity and orders from at most one seller.

#ifndef CYCLUS_SRC_TOOLKIT_RFQ_BUY_POLICY_H_
#define CYCLUS_SRC_TOOLKIT_RFQ_BUY_POLICY_H_

#include <functional>
#include <vector>

#include "event_target.h"
#include "res_buf.h"
#include "rfq_messages.h"

namespace cyclus {
namespace toolkit {

/// Buys material for a buffer and accounts for goods still on order.
class RfqBuyPolicy : public EventTarget {
 public:
  /// Connects incoming offers, deliveries and rejections to their handlers.
  RfqBuyPolicy();
  /// Wires the port on entry. The manager and buffer must outlive the policy.
  /// @param max_per_round largest purchase lot (kg) sought in one round.
  /// For example, a toaster with room for 2 kg can order 1 kg at a time.
  /// @param quote_window interval for offers to arrive before selection.
  /// @param retry_delay interval before trying again after an empty round.
  /// @throws ValueError if either interval is nonpositive.
  void Init(Agent* manager, ResBuf<Material>* buf, std::string port,
            std::string commodity, double max_per_round, Duration quote_window,
            Duration retry_delay);
  /// Registers this port without opening a round. Safe to repeat on entry.
  void Start();
  /// Defers the first round until the kernel runs. Call once from Build().
  void Kickoff();
  /// Asks for stock now if a round is not already open.
  void RequestNow();
  /// Runs the owner's callback after each delivery enters its buffer.
  void SetReceiveCallback(std::function<void(Material::Ptr)> callback);
  /// Returns the agent that owns the receiving buffer.
  Agent* event_owner() const override { return manager_; }
  /// Returns the name of the receiving port.
  std::string event_port() const override { return port_; }
  /// Alarm handler for the initial round and any subsequent retries.
  void RequestRound();
  /// Deadline alarm that selects the cheapest offer for a live round.
  void CloseQuotes(ConversationId conversation);

 private:
  struct ReceivedOffer {
    Address from;
    double quantity;
    double unit_cost;
  };

  void HandleOffer(const MessageHeader& hdr, const Offer& offer);
  void HandleDelivery(const MessageHeader& hdr, const Delivery& delivery);
  void HandleReject(const MessageHeader& hdr, const Reject&);
  void ScheduleRetry();

  Agent* manager_ = nullptr;
  ResBuf<Material>* buf_ = nullptr;
  std::string port_;
  std::string commodity_;
  double max_per_round_ = 0;
  Duration quote_window_;
  Duration retry_delay_;
  std::function<void(Material::Ptr)> receive_callback_;

  ConversationId open_conversation_ = kNoConversation;
  double open_round_want_ = 0;
  std::vector<ReceivedOffer> offers_;
  AlarmId close_alarm_ = kNoAlarm;
  AlarmId retry_alarm_ = kNoAlarm;
  std::map<ConversationId, double> on_order_;
  double total_on_order_ = 0;
};

}  // namespace toolkit
}  // namespace cyclus

#endif  // CYCLUS_SRC_TOOLKIT_RFQ_BUY_POLICY_H_
