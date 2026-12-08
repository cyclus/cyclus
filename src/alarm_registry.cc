// Owns the shared alarm catalog and the demo's snapshot factory stub.

#include "alarm_registry.h"

#include <algorithm>

namespace cyclus {

AlarmRegistry& AlarmRegistry::Instance() {
  // Construct on the first call, including a call from a plug-in's static
  // registration variable. Keeping the definition in the core library gives
  // the scheduler and all plug-ins the same catalog.
  static AlarmRegistry registry;
  return registry;
}

AlarmRegistration::~AlarmRegistration() {
  AlarmRegistry::Instance().Remove(name_, signature_);
}

void AlarmRegistry::Remove(const std::string& name, std::type_index signature) {
  by_name_.erase(name);
  auto bucket = by_signature_.find(signature);
  auto& names = bucket->second;
  names.erase(std::find(names.begin(), names.end(), name));
  if (names.empty()) {
    by_signature_.erase(bucket);
  }
}

std::unique_ptr<AlarmBase> AlarmRegistry::Rebuild(
    const std::string& name, const Json::Value& args) const {
  if (by_name_.count(name) == 0) {
    throw KeyError("Unregistered alarm " + name);
  }
  // The demo records the stable name and JSON arguments. Restore would use
  // a per-signature factory to decode that array and construct a MemberAlarm.
  throw StateError("Alarm restore not implemented in DES demo: " + name);
}

}  // namespace cyclus
