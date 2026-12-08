// Registers the RFQ letters once in libcyclus and encodes their payloads
// for the event log. A material is identified by its resource state id.

#include "rfq_messages.h"

#include <utility>

namespace cyclus {
namespace toolkit {

CYCLUS_REGISTER_MESSAGE(Rfq);
CYCLUS_REGISTER_MESSAGE(Offer);
CYCLUS_REGISTER_MESSAGE(Order);
CYCLUS_REGISTER_MESSAGE(Reject);
CYCLUS_REGISTER_MESSAGE(ConsignRequest);
CYCLUS_REGISTER_MESSAGE(Delivery);

Rfq::Rfq(std::string commodity, double quantity)
    : commodity(std::move(commodity)), quantity(quantity) {}

Json::Value Rfq::ToJson() const {
  Json::Value body;
  body["commodity"] = commodity;
  body["quantity"] = quantity;
  return body;
}

Offer::Offer(std::string commodity, double quantity, double unit_cost)
    : commodity(std::move(commodity)), quantity(quantity),
      unit_cost(unit_cost) {}

Json::Value Offer::ToJson() const {
  Json::Value body;
  body["commodity"] = commodity;
  body["quantity"] = quantity;
  body["unit_cost"] = unit_cost;
  return body;
}

Order::Order(double quantity) : quantity(quantity) {}

Json::Value Order::ToJson() const {
  Json::Value body;
  body["quantity"] = quantity;
  return body;
}

Json::Value Reject::ToJson() const { return Json::Value(Json::objectValue); }

ConsignRequest::ConsignRequest(Material::Ptr material, Address deliver_to,
                              AgentId seller, std::string commodity,
                              double unit_cost)
    : material(std::move(material)), deliver_to(std::move(deliver_to)),
      seller(seller), commodity(std::move(commodity)), unit_cost(unit_cost) {}

Json::Value ConsignRequest::ToJson() const {
  Json::Value body;
  body["material"] = material->state_id();
  body["deliver_to"]["agent"] = deliver_to.agent;
  body["deliver_to"]["port"] = deliver_to.port;
  body["seller"] = seller;
  body["commodity"] = commodity;
  body["unit_cost"] = unit_cost;
  return body;
}

Delivery::Delivery(Material::Ptr material, AgentId seller,
                   std::string commodity, double unit_cost)
    : material(std::move(material)), seller(seller),
      commodity(std::move(commodity)), unit_cost(unit_cost) {}

Json::Value Delivery::ToJson() const {
  Json::Value body;
  body["material"] = material->state_id();
  body["seller"] = seller;
  body["commodity"] = commodity;
  body["unit_cost"] = unit_cost;
  return body;
}

}  // namespace toolkit
}  // namespace cyclus
