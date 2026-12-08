// Defines the address shared by event records and message headers in the
// discrete-event demo. Both can name a port without including each other.

#ifndef CYCLUS_SRC_EVENT_ADDRESS_H_
#define CYCLUS_SRC_EVENT_ADDRESS_H_

#include <string>
#include <tuple>

namespace cyclus {

using AgentId = int;
constexpr AgentId kNoAgent = -1;

/// A port names an event recipient within one agent. A Storage agent can
/// own a buying policy on "in" and a selling policy on "out". They share an
/// agent id, so the name tells the kernel which object's handler to call.
/// Two buying policies can likewise have distinct names. The empty port
/// addresses the agent itself, for example its FinishProcessing alarm.
struct Address {
  AgentId agent = kNoAgent;
  std::string port;

  /// Orders directory entries by agent id, then by port name.
  bool operator<(const Address& other) const {
    return std::tie(agent, port) < std::tie(other.agent, other.port);
  }

  /// Returns whether both addresses identify the same port on the same agent.
  bool operator==(const Address& other) const {
    return agent == other.agent && port == other.port;
  }

  /// Formats an address for diagnostics, for example "12:in".
  std::string ToString() const { return std::to_string(agent) + ":" + port; }
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_EVENT_ADDRESS_H_
