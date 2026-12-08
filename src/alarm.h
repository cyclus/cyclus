// Stores a self-alarm's member function and bound values until the event
// kernel resolves its target address and fires it.

#ifndef CYCLUS_SRC_ALARM_H_
#define CYCLUS_SRC_ALARM_H_

#include <cstdint>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

#include "pyne.h"  // Cyclus's bundled Json::Value.

namespace cyclus {

class EventTarget;
using Seq = int64_t;
using AlarmId = Seq;
constexpr AlarmId kNoAlarm = -1;

/// The queue owns alarms through this common interface. Each MemberAlarm
/// below knows a particular C++ signature. A virtual call to Fire reaches
/// that concrete implementation without the queue knowing the signature.
/// This technique is called type erasure.
struct AlarmBase {
  virtual ~AlarmBase() = default;
  /// Invokes the stored handler on the target resolved by the kernel.
  virtual void Fire(EventTarget& target) = 0;
  /// Returns the stable registered name used in logs and snapshots.
  virtual const std::string& HandlerName() const = 0;
  /// Returns the bound values as a JSON array in parameter order.
  virtual Json::Value ArgsAsJson() const = 0;
};

/// True when T can be stored in a demo alarm and written directly to JSON.
/// Each std::is_same_v asks at compile time whether T is exactly that type.
/// For example, kAlarmValue<std::string> is true and
/// kAlarmValue<const std::string&> is false. Checking before std::decay_t
/// matters because decay would turn both declarations into std::string.
/// A caller can still pass a local string to a handler taking std::string
/// by value. The tuple owns a copy after that local goes out of scope.
///
/// These five types are a demo choice. Type erasure could also carry a Bid
/// or a Material::Ptr. Saving and restoring either would require defining
/// what is owned by the alarm and how to reconstruct it in another process.
/// A facility can schedule InspectFront() with no arguments and use
/// toolkit::MatQuery on its own nonempty inventory.Peek() when it fires.
/// To inspect one particular shipment, keep the material under a local
/// shipment id and pass that id to InspectShipment(int).
template <class T>
constexpr bool kAlarmValue = std::is_same_v<T, int> ||
                             std::is_same_v<T, int64_t> ||
                             std::is_same_v<T, double> ||
                             std::is_same_v<T, bool> ||
                             std::is_same_v<T, std::string>;

/// An alarm for a member function of T, with its arguments stored by value.
template <class T, class... Params>
class MemberAlarm : public AlarmBase {
  // Params is a parameter pack: zero or more types from the handler. For
  // FinishProcessing(double), Params contains just double. A member function
  // pointer identifies which operation to run but does not bind an object.
  using Handler = void (T::*)(Params...);
  // The fold checks each parameter. For (int, double) this expands to
  // kAlarmValue<int> && kAlarmValue<double>. An empty pack passes too.
  // A false result makes the compiler reject that handler signature.
  static_assert((kAlarmValue<Params> && ...),
                "Alarm parameters must be small values passed by value");

 public:
  /// Binds the arguments at scheduling time, after registry lookup.
  template <class... Given>
  MemberAlarm(std::string name, Handler handler, Given&&... given)
      : name_(std::move(name)),
        handler_(handler),
        args_(std::forward<Given>(given)...) {
    // Given is a separate pack for the caller's expressions. Both
    // m->quantity() and an int literal can initialize a double parameter.
    // std::forward preserves whether each expression was an lvalue (copy a
    // string) or an rvalue (move a temporary string) into the typed tuple.
    // Also catch pointer arguments that would silently convert to bool.
    static_assert((!std::is_pointer_v<std::remove_reference_t<Given>> && ...),
                  "Pass a small value or id to an alarm, never a pointer");
  }

  /// Calls the handler with the saved values on the resolved target.
  void Fire(EventTarget& target) override {
    // dynamic_cast also detects a wrongly resolved port during dispatch.
    T& self = dynamic_cast<T&>(target);
    // std::apply unpacks the tuple into separate arguments. For a single
    // quantity this becomes (self.*handler_)(quantity). For an empty tuple
    // the same expression calls (self.*handler_)() with no arguments.
    std::apply([&](const auto&... values) { (self.*handler_)(values...); },
               args_);
  }

  /// Returns the registered Class::Method name.
  const std::string& HandlerName() const override { return name_; }

  /// Serializes each tuple element, preserving the order of the arguments.
  Json::Value ArgsAsJson() const override {
    Json::Value array(Json::arrayValue);
    std::apply([&](const auto&... values) {
      (array.append(JsonValue(values)), ...);
    }, args_);
    return array;
  }

 private:
  // JsonCpp's 64-bit overload can use a different C++ spelling from int64_t.
  static Json::Value JsonValue(int64_t value) {
    return Json::Value(static_cast<Json::Int64>(value));
  }

  template <class V>
  static Json::Value JsonValue(const V& value) {
    return Json::Value(value);
  }

  std::string name_;
  Handler handler_;
  // A tuple has one slot per parameter, optionally of different types.
  // std::decay_t gives each slot an ordinary value type. The queued alarm
  // owns its copies even after the caller's variables go out of scope.
  std::tuple<std::decay_t<Params>...> args_;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_ALARM_H_
