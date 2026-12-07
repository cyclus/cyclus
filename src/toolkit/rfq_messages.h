// Defines the six letters exchanged by RFQ trading ports in the DES demo.
// The envelope supplies the addresses and conversation id for every letter.
// Each body describes one step. To add a step, give its MessageBody a stable
// name and JSON encoding, register it once in a .cc file, and use OnMessage
// in the receiving policy to define how it changes the conversation.

#ifndef CYCLUS_SRC_TOOLKIT_RFQ_MESSAGES_H_
#define CYCLUS_SRC_TOOLKIT_RFQ_MESSAGES_H_

#include "material.h"
#include "message.h"

namespace cyclus {
namespace toolkit {

/// A buyer asks how much of a commodity a supplier can offer.
struct Rfq : MessageBody {
  /// Requests up to quantity kg of commodity.
  Rfq(std::string commodity, double quantity);
  const char* TypeName() const override { return "Rfq"; }
  Json::Value ToJson() const override;
  std::string commodity;
  double quantity;
};

/// The demo models spot trades. The seller reserves stock on hand at the
/// quoted price and ships when it accepts the order. A future forward
/// contract would also commit the seller to a quantity due on an agreed date.
struct Offer : MessageBody {
  /// Quotes a price per kg for up to quantity kg of commodity.
  Offer(std::string commodity, double quantity, double unit_cost);
  const char* TypeName() const override { return "Offer"; }
  Json::Value ToJson() const override;
  std::string commodity;
  double quantity;
  double unit_cost;
};

/// Accepts all or part of one offer in this conversation.
struct Order : MessageBody {
  /// Orders quantity kg from the winning seller.
  explicit Order(double quantity);
  const char* TypeName() const override { return "Order"; }
  Json::Value ToJson() const override;
  double quantity;
};

/// Declines an offer or reports that an order could no longer be filled.
struct Reject : MessageBody {
  const char* TypeName() const override { return "Reject"; }
  Json::Value ToJson() const override;
};

/// In M6b the seller will send this to the Transport agent to hand over
/// custody of goods addressed to the buyer. M6 ships by direct Delivery.
struct ConsignRequest : MessageBody {
  /// Describes the goods, destination and original commercial terms.
  ConsignRequest(Material::Ptr material, Address deliver_to, AgentId seller,
                 std::string commodity, double unit_cost);
  const char* TypeName() const override { return "ConsignRequest"; }
  Json::Value ToJson() const override;
  Material::Ptr material;
  Address deliver_to;
  AgentId seller;
  std::string commodity;
  double unit_cost;
};

/// Transfers the actual material to the buyer under the accepted offer.
struct Delivery : MessageBody {
  /// Identifies the original seller even when the sender is a carrier.
  Delivery(Material::Ptr material, AgentId seller, std::string commodity,
           double unit_cost);
  const char* TypeName() const override { return "Delivery"; }
  Json::Value ToJson() const override;
  Material::Ptr material;
  AgentId seller;
  std::string commodity;
  double unit_cost;
};

}  // namespace toolkit
}  // namespace cyclus

#endif  // CYCLUS_SRC_TOOLKIT_RFQ_MESSAGES_H_
