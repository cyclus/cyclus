// Defines letters between ports in the discrete-event demo and records
// stable message type names for the event log and future snapshots.

#ifndef CYCLUS_SRC_MESSAGE_H_
#define CYCLUS_SRC_MESSAGE_H_

#include <map>
#include <memory>
#include <string>
#include <typeindex>

#include <boost/preprocessor/cat.hpp>

#include "event_address.h"
#include "pyne.h"
#include "sim_time.h"

namespace cyclus {

using ConversationId = int64_t;
constexpr ConversationId kNoConversation = -1;

/// Routing information that accompanies a message through the queue.
struct MessageHeader {
  Address from;
  Address to;
  ConversationId conversation = kNoConversation;
  Time sent_at;
};

/// Interface for the data that a particular kind of message carries.
struct MessageBody {
  virtual ~MessageBody() = default;
  /// Returns the registered name used by the event log and snapshots.
  virtual const char* TypeName() const = 0;
  /// Returns the payload in a form suitable for recording.
  virtual Json::Value ToJson() const = 0;
};

/// A queued letter. Sharing its immutable body makes copies inexpensive.
struct MessageEnvelope {
  MessageHeader header;
  std::shared_ptr<const MessageBody> body;
};

/// Associates a persisted message name with its concrete C++ type.
class MessageRegistry {
 public:
  /// Returns the registry shared by the core and loaded agent libraries.
  static MessageRegistry& Instance();
  /// Returns the type for a registered name or throws KeyError.
  std::type_index TypeForName(const std::string& name) const;

 private:
  friend class MessageRegistration;
  MessageRegistry() = default;
  // typeid(M) describes a type at runtime. std::type_index wraps it in a
  // copyable, comparable value. For example a stored type_index for Offer
  // can be compared with typeid(*body) after a letter leaves the queue.
  std::map<std::string, std::type_index> types_;
};

/// Records a message name while the library defining that type is loaded.
class MessageRegistration {
 public:
  /// Registers the type, throwing KeyError if the name is already in use.
  MessageRegistration(std::string name, std::type_index type);
  /// Removes the type information before its library unloads.
  ~MessageRegistration();
  MessageRegistration(const MessageRegistration&) = delete;
  MessageRegistration& operator=(const MessageRegistration&) = delete;

 private:
  std::string name_;
};

// A unique file-local variable registers the name when this module loads.
#define CYCLUS_REGISTER_MESSAGE(M)                                       \
  static const ::cyclus::MessageRegistration                             \
      BOOST_PP_CAT(cyclus_message_, __LINE__)(#M, typeid(M))

}  // namespace cyclus

#endif  // CYCLUS_SRC_MESSAGE_H_
