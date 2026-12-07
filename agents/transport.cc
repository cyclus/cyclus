// Moves consigned material through the DES demo and records when it arrives.
// The arrival alarm supplies the entire transit delay.

#include "transport.h"

namespace cyclus {

CYCLUS_REGISTER_ALARM(Transport, Arrive);

Transport::Transport(Context* ctx) : Facility(ctx) {
  OnMessage(&Transport::HandleConsign);
}

void Transport::EnterNotify() {
  if (transit_time <= 0) {
    throw ValueError("Transport transit_time must be positive (seconds)");
  }
  Facility::EnterNotify();
  context()->RegisterSupplier("carrier:" + prototype(), address());
}

void Transport::HandleConsign(const MessageHeader& hdr,
                              const toolkit::ConsignRequest& request) {
  int shipment_id = next_shipment_id++;
  in_transit[shipment_id] = request.material;
  receiving_agent[shipment_id] = request.deliver_to.agent;
  receiving_port[shipment_id] = request.deliver_to.port;
  seller[shipment_id] = request.seller;
  commodity[shipment_id] = request.commodity;
  unit_cost[shipment_id] = request.unit_cost;
  conversation[shipment_id] = hdr.conversation;
  depart_time[shipment_id] = context()->time().epoch_seconds();
  SetAlarm(Duration::Seconds(transit_time), &Transport::Arrive, shipment_id);
}

void Transport::Arrive(int shipment_id) {
  Address buyer{receiving_agent.at(shipment_id),
                receiving_port.at(shipment_id)};
  Material::Ptr material = in_transit[shipment_id];
  bool delivered = context()->GetAgent(buyer.agent) != nullptr;

  // The carrier has custody. The delivery still credits the original seller
  // and uses the conversation under which the buyer reserved buffer space.
  if (delivered) {
    Send(buyer, toolkit::Delivery(material, seller.at(shipment_id),
                                 commodity.at(shipment_id),
                                 unit_cost.at(shipment_id)),
         conversation.at(shipment_id));
  } else {
    CLOG(LEV_WARN) << "Carrier " << address().ToString() << " kept shipment "
                   << shipment_id << " because buyer " << buyer.ToString()
                   << " has left the simulation";
  }

  context()->NewDatum("Shipments")
      ->AddVal("ShipmentId", shipment_id)
      ->AddVal("CarrierId", id())
      ->AddVal("SellerId", seller.at(shipment_id))
      ->AddVal("ReceiverId", buyer.agent)
      ->AddVal("ResourceId", material->state_id())
      ->AddVal("Commodity", commodity.at(shipment_id))
      ->AddVal("DepartTime", depart_time.at(shipment_id))
      ->AddVal("ArriveTime", context()->time().epoch_seconds())
      ->AddVal("Delivered", delivered)
      ->Record();

  // A failed delivery remains in custody and is included in snapshots.
  if (delivered) {
    in_transit.erase(shipment_id);
    receiving_agent.erase(shipment_id);
    receiving_port.erase(shipment_id);
    seller.erase(shipment_id);
    commodity.erase(shipment_id);
    unit_cost.erase(shipment_id);
    conversation.erase(shipment_id);
    depart_time.erase(shipment_id);
  }
}

/// Constructs the carrier for the dynamic module and XML loader.
extern "C" Agent* ConstructTransport(Context* ctx) {
  return new Transport(ctx);
}

}  // namespace cyclus
