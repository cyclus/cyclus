// Keeps the demo's message registry in libcyclus so dynamically loaded
// agents and the simulation kernel consult the same table.

#include "message.h"

#include <utility>

#include "error.h"

namespace cyclus {

MessageRegistry& MessageRegistry::Instance() {
  // A function-local static is initialized on the first call. A plug-in can
  // register its types during loading without depending on the order that
  // globals in the core and other plug-ins are initialized.
  static MessageRegistry registry;
  return registry;
}

MessageRegistration::MessageRegistration(std::string name, std::type_index type)
    : name_(std::move(name)) {
  if (!MessageRegistry::Instance().types_.emplace(name_, type).second) {
    throw KeyError("Conflicting registration for message " + name_);
  }
}

MessageRegistration::~MessageRegistration() {
  MessageRegistry::Instance().types_.erase(name_);
}

std::type_index MessageRegistry::TypeForName(const std::string& name) const {
  auto found = types_.find(name);
  if (found == types_.end()) {
    throw KeyError("Unregistered message " + name);
  }
  return found->second;
}

}  // namespace cyclus
