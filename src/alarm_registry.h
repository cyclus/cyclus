// Associates the demo's alarm handlers with stable names. Plug-ins register
// on load so an alarm can be named as soon as its owner schedules it.

#ifndef CYCLUS_SRC_ALARM_REGISTRY_H_
#define CYCLUS_SRC_ALARM_REGISTRY_H_

#include <any>
#include <map>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include <boost/preprocessor/cat.hpp>

#include "alarm.h"
#include "error.h"

namespace cyclus {

/// Process-wide catalog of alarm methods used by loaded archetypes.
///
/// A member pointer such as &Storage::FinishProcessing lets C++ call the
/// method in this process. The log and a future restart need a name that
/// still means the same thing in another run. When the archetype loads, it
/// registers the pointer under "Storage::FinishProcessing". SetAlarm looks
/// up that name and saves it alongside the pointer and the bound arguments.
/// Dispatch uses the pointer directly. A future restore could use the name
/// and saved arguments to rebuild the call after loading the archetype.
class AlarmRegistry {
 public:
  /// Returns the shared registry, initialized on its first use.
  static AlarmRegistry& Instance();

  /// Returns the stable name, or throws KeyError on first use of an
  /// unregistered handler. A C++ type name helps locate the missing macro.
  template <class T, class... Params>
  std::string NameOf(void (T::*handler)(Params...)) const {
    // Member pointers can only be compared within the same signature.
    // type_index gives us a comparable key for that signature. For example,
    // two Storage methods taking double share a bucket and can be compared
    // with ==. A Source method taking no arguments goes in another bucket.
    auto bucket = by_signature_.find(typeid(MemberAlarm<T, Params...>));
    if (bucket != by_signature_.end()) {
      for (const auto& name : bucket->second) {
        if (Handler<decltype(handler)>(name) == handler) {
          return name;
        }
      }
    }
    throw KeyError(std::string("Unregistered alarm handler on ") +
                   typeid(T).name() + ". Use CYCLUS_REGISTER_ALARM.");
  }

  /// Finds a registered member pointer by name and expected signature.
  /// @throws KeyError if the name is missing or the signature differs.
  template <class Method>
  Method Handler(const std::string& name) const {
    auto found = by_name_.find(name);
    if (found != by_name_.end()) {
      // std::any holds a copy of the original pointer with its exact type.
      // Asking for its address with any_cast returns null on a mismatch.
      const Method* method = std::any_cast<Method>(&found->second);
      if (method != nullptr) {
        return *method;
      }
    }
    throw KeyError("No alarm with the requested signature named " + name);
  }

  /// Snapshot restore stub. Throws KeyError for an unknown name and
  /// StateError for a registered handler pending restart support.
  std::unique_ptr<AlarmBase> Rebuild(const std::string& name,
                                     const Json::Value& args) const;

 private:
  friend class AlarmRegistration;
  AlarmRegistry() = default;
  void Remove(const std::string& name, std::type_index signature);
  std::map<std::string, std::any> by_name_;
  std::map<std::type_index, std::vector<std::string>> by_signature_;
};

/// Owns one registry entry for the lifetime of its agent library.
class AlarmRegistration {
 public:
  /// Registers a name and method. Each needs one registration in a .cc file.
  template <class T, class... Params>
  AlarmRegistration(std::string name, void (T::*handler)(Params...))
      : name_(std::move(name)), signature_(typeid(MemberAlarm<T, Params...>)) {
    auto& registry = AlarmRegistry::Instance();
    auto& bucket = registry.by_signature_[signature_];
    for (const auto& known : bucket) {
      if (registry.Handler<decltype(handler)>(known) == handler) {
        throw KeyError("Alarm already registered as " + known);
      }
    }
    if (!registry.by_name_.emplace(name_, handler).second) {
      throw KeyError("Conflicting registration for alarm " + name_);
    }
    bucket.push_back(name_);
  }

  /// Removes the method and type information before its library unloads.
  ~AlarmRegistration();
  AlarmRegistration(const AlarmRegistration&) = delete;
  AlarmRegistration& operator=(const AlarmRegistration&) = delete;

 private:
  std::string name_;
  std::type_index signature_;
};

// In the archetype's .cc file, put this at namespace scope once per handler:
//   CYCLUS_REGISTER_ALARM(Storage, FinishProcessing);
// That names a method for all Storage instances. Later, an individual
// Storage calls SetAlarm(delay, &Storage::FinishProcessing, qty) to put one
// invocation on the queue. __LINE__ only names the file-local variable.
#define CYCLUS_REGISTER_ALARM(Class, Method)                             \
  static const ::cyclus::AlarmRegistration                               \
      BOOST_PP_CAT(cyclus_alarm_, __LINE__)(#Class "::" #Method,          \
                                           &Class::Method)

}  // namespace cyclus

#endif  // CYCLUS_SRC_ALARM_REGISTRY_H_
