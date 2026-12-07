// Defines the DES demo carrier. It holds material between a seller's
// dispatch and the buyer's receipt, and snapshots each shipment's metadata.

#ifndef CYCLUS_AGENTS_TRANSPORT_H_
#define CYCLUS_AGENTS_TRANSPORT_H_

#include <cstdint>
#include <map>
#include <string>

#include "cyclus.h"

namespace cyclus {

/// Carries material for an RFQ trade with a fixed transit time.
class Transport : public cyclus::Facility {
 public:
  /// Creates a carrier and registers its incoming consignment handler.
  explicit Transport(Context* ctx);

  #pragma cyclus

  /// Advertises the carrier under its prototype name. Safe to repeat.
  /// @throws ValueError if the configured transit time is nonpositive.
  void EnterNotify() override;

  /// Attempts delivery and records the shipment at its scheduled arrival.
  /// @param shipment_id carrier-local identifier of a shipment in custody.
  void Arrive(int shipment_id);

 private:
  void HandleConsign(const MessageHeader& hdr,
                     const toolkit::ConsignRequest& request);

  #pragma cyclus var {"doc": "Time in transit in seconds. Must be positive."}
  int64_t transit_time = 0;

  // All maps are keyed by a carrier-local shipment id, which is also the
  // arrival alarm's only argument. int keys fit the ResMap backend.
  #pragma cyclus var {"doc": "Material in carrier custody by shipment ID."}
  cyclus::toolkit::ResMap<int, cyclus::Material> in_transit;

  // The XML input configures transit time. Consignments fill the maps below.
  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "ID of the agent receiving each shipment."}
  std::map<int, int> receiving_agent;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "Delivery port within the receiving agent. " \
                            "An empty port addresses the agent itself."}
  std::map<int, std::string> receiving_port;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "ID of the original seller for each shipment."}
  std::map<int, int> seller;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "Commodity name for each shipment."}
  std::map<int, std::string> commodity;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "Seller's agreed price per kg of material."}
  std::map<int, double> unit_cost;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "ID of the RFQ conversation for each shipment."}
  std::map<int, int64_t> conversation;

  #pragma cyclus var {"internal": True, "default": {}, \
                     "doc": "Departure time of each shipment in Unix seconds."}
  std::map<int, int64_t> depart_time;

  #pragma cyclus var {"internal": True, "default": 0, \
                     "doc": "Next carrier-local shipment ID to assign."}
  int next_shipment_id = 0;
};

}  // namespace cyclus

#endif  // CYCLUS_AGENTS_TRANSPORT_H_
