// Defines the discrete-event demo's clock points and elapsed intervals.
// These value types are independent of the simulation kernel and database.

#ifndef CYCLUS_SRC_SIM_TIME_H_
#define CYCLUS_SRC_SIM_TIME_H_

#include <cstdint>
#include <limits>
#include <string>

namespace cyclus {

constexpr int64_t kSecondsPerMinute = 60;
constexpr int64_t kSecondsPerHour = 60 * kSecondsPerMinute;
constexpr int64_t kSecondsPerDay = 24 * kSecondsPerHour;

/// @brief An interval measured in signed, whole seconds.
///
/// Keeping Duration separate from Time lets the compiler catch attempts to
/// add two clock points or compare a point to an interval. Signed intervals
/// represent differences in either direction.
/// @pre Conversions and arithmetic must fit in signed 64-bit seconds.
class Duration {
 public:
  /// Constructs a zero-length interval.
  constexpr Duration() = default;

  /// Constructs an interval from a signed count of seconds.
  static constexpr Duration Seconds(int64_t seconds) {
    Duration duration;
    duration.seconds_ = seconds;
    return duration;
  }

  /// Converts a signed count of minutes to an interval.
  static constexpr Duration Minutes(int64_t minutes) {
    return Seconds(minutes * kSecondsPerMinute);
  }

  /// Converts a signed count of hours to an interval.
  static constexpr Duration Hours(int64_t hours) {
    return Seconds(hours * kSecondsPerHour);
  }

  /// Converts a signed count of fixed 24-hour days to an interval.
  static constexpr Duration Days(int64_t days) {
    return Seconds(days * kSecondsPerDay);
  }

  /// @return the signed length of the interval in whole seconds.
  constexpr int64_t seconds() const { return seconds_; }

  /// Adds two intervals.
  constexpr Duration operator+(Duration other) const {
    return Seconds(seconds_ + other.seconds_);
  }

  /// Subtracts an interval from this one.
  constexpr Duration operator-(Duration other) const {
    return Seconds(seconds_ - other.seconds_);
  }

  /// Scales this interval by a signed whole-number factor.
  constexpr Duration operator*(int64_t count) const {
    return Seconds(seconds_ * count);
  }

  /// Returns whether the intervals have equal lengths.
  constexpr bool operator==(Duration other) const {
    return seconds_ == other.seconds_;
  }

  /// Returns whether the intervals differ in length.
  constexpr bool operator!=(Duration other) const { return !(*this == other); }

  /// Returns whether this interval has the lower signed second count.
  constexpr bool operator<(Duration other) const {
    return seconds_ < other.seconds_;
  }

  /// Returns whether this interval has the higher signed second count.
  constexpr bool operator>(Duration other) const { return other < *this; }
  /// Returns whether this interval's second count is less than or equal to
  /// the other's.
  constexpr bool operator<=(Duration other) const { return !(other < *this); }
  /// Returns whether this interval's second count is greater than or equal to
  /// the other's.
  constexpr bool operator>=(Duration other) const { return !(*this < other); }

 private:
  int64_t seconds_ = 0;
};

/// @brief A simulation clock point measured in seconds from the Unix epoch.
///
/// Negative seconds represent instants before January 1, 1970 at midnight UTC.
/// A default-constructed Time is unset.
/// @pre Arithmetic uses set times, fits in signed 64-bit seconds, and never
/// produces the reserved Unset() value as a clock point.
class Time {
 public:
  /// @brief Constructs a clock point from its raw second count.
  /// @param seconds signed whole seconds from the Unix epoch. The minimum
  /// int64_t value is reserved for Unset().
  static constexpr Time FromEpochSeconds(int64_t seconds) {
    Time time;
    time.seconds_since_epoch_ = seconds;
    return time;
  }

  /// @brief Converts a Gregorian calendar date to a simulation clock point.
  /// @param year calendar year (1400 through 9999).
  /// @param month calendar month (January is 1).
  /// @param day day of the month (the first day is 1).
  /// @return midnight UTC at the start of the specified date.
  /// @throws std::out_of_range if the date is invalid or outside the range.
  static Time FromDate(int year, int month, int day);

  /// @return the reserved value that represents a missing clock point.
  static constexpr Time Unset() { return FromEpochSeconds(kUnsetSeconds); }

  /// @return signed seconds from the Unix epoch or the Unset() sentinel.
  constexpr int64_t epoch_seconds() const { return seconds_since_epoch_; }

  /// @return true if this value represents a clock point, including second -1.
  constexpr bool is_set() const {
    return seconds_since_epoch_ != kUnsetSeconds;
  }

  /// @brief Formats the clock point for logs as an ISO 8601 timestamp.
  /// @return a string in YYYY-MM-DDThh:mm:ssZ form, with Z indicating UTC.
  /// @throws std::out_of_range if unset or outside the FromDate() date range.
  std::string ToIsoString() const;

  /// Shifts the clock point by adding a signed interval.
  constexpr Time operator+(Duration duration) const {
    return FromEpochSeconds(seconds_since_epoch_ + duration.seconds());
  }

  /// Shifts the clock point by subtracting a signed interval.
  constexpr Time operator-(Duration duration) const {
    return FromEpochSeconds(seconds_since_epoch_ - duration.seconds());
  }

  /// @return the signed interval from the other clock point to this one.
  constexpr Duration operator-(Time other) const {
    const int64_t elapsed = seconds_since_epoch_ - other.seconds_since_epoch_;
    return Duration::Seconds(elapsed);
  }

  /// Returns whether the clock points have the same stored second count.
  constexpr bool operator==(Time other) const {
    return seconds_since_epoch_ == other.seconds_since_epoch_;
  }

  /// Returns whether the clock points have different stored second counts.
  constexpr bool operator!=(Time other) const { return !(*this == other); }

  /// Compares clock points by stored seconds, with Unset() sorting first.
  constexpr bool operator<(Time other) const {
    return seconds_since_epoch_ < other.seconds_since_epoch_;
  }

  /// Returns whether this clock point sorts after the other one.
  constexpr bool operator>(Time other) const { return other < *this; }
  /// Returns whether this clock point sorts before or equals the other one.
  constexpr bool operator<=(Time other) const { return !(other < *this); }
  /// Returns whether this clock point sorts after or equals the other one.
  constexpr bool operator>=(Time other) const { return !(*this < other); }

 private:
  static constexpr int64_t kUnsetSeconds = std::numeric_limits<int64_t>::min();
  int64_t seconds_since_epoch_ = kUnsetSeconds;
};

}  // namespace cyclus

#endif  // CYCLUS_SRC_SIM_TIME_H_
