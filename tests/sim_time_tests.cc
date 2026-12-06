// Tests the discrete-event demo's time types without constructing a Timer,
// a Context, or a database.

#include "sim_time.h"

#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include <boost/date_time/posix_time/posix_time.hpp>
#include <gtest/gtest.h>

namespace cyclus {
namespace {

constexpr int kEpochYear = 1970;
constexpr int kDemoStartYear = 2026;
constexpr int64_t kDemoStartEpochSeconds = 1'767'225'600;
constexpr int64_t kLastSecondBeforeEpoch = -1;

// std::declval supplies operands for checking the expression's type without
// constructing either operand. std::void_t turns a valid expression type
// into void so that only a type supporting T + T selects the specialization.
template <class T, class = void>
struct CanAddToItself : std::false_type {};

template <class T>
struct CanAddToItself<T, std::void_t<decltype(std::declval<T>() +
                                            std::declval<T>())>>
    : std::true_type {};

static_assert(!CanAddToItself<Time>::value, "Two clock points cannot be added");
static_assert(CanAddToItself<Duration>::value, "Two intervals can be added");

// The Unix epoch is midnight UTC on January 1, 1970.
TEST(SimTimeTests, UnixEpochIsZero) {
  EXPECT_EQ(0, Time::FromDate(kEpochYear, 1, 1).epoch_seconds());
}

// 1970 through 2025 have 56 common-year lengths plus 14 leap days, so
// (56 * 365 + 14) * 86,400 gives 1,767,225,600 seconds.
TEST(SimTimeTests, DemoStartDateHasKnownEpochSeconds) {
  EXPECT_EQ(kDemoStartEpochSeconds,
            Time::FromDate(kDemoStartYear, 1, 1).epoch_seconds());
}

// The day before the epoch has a negative timestamp.
TEST(SimTimeTests, PreEpochDateIsNegative) {
  constexpr int kDecember = 12;
  constexpr int kLastDayOfDecember = 31;
  EXPECT_EQ(-kSecondsPerDay,
            Time::FromDate(kEpochYear - 1, kDecember, kLastDayOfDecember)
                .epoch_seconds());
}

// Time plus or minus an interval stays a Time, and two points give an interval.
TEST(SimTimeTests, ClockArithmeticKeepsPointsAndIntervalsSeparate) {
  constexpr Time start = Time::FromEpochSeconds(kDemoStartEpochSeconds);
  constexpr Duration interval = Duration::Minutes(1);
  constexpr Time end = start + interval;

  static_assert(end - start == interval, "A difference gives an interval");
  EXPECT_EQ(start, end - interval);
  EXPECT_EQ(-kSecondsPerMinute, (start - end).seconds());
  EXPECT_LT(start, end);
}

// Duration factories, signed arithmetic, and comparisons use seconds.
TEST(SimTimeTests, DurationUsesSignedSeconds) {
  constexpr int64_t kHoursPerDay = 24;
  constexpr int64_t kMinutesPerHour = 60;
  constexpr int64_t kSecondsInOneHour = 3'600;
  constexpr int64_t kReverseDirection = -1;
  constexpr Duration day = Duration::Days(1);
  constexpr Duration hour = Duration::Hours(1);
  constexpr Duration minute = Duration::Minutes(1);

  static_assert(day == hour * kHoursPerDay, "Hours compose a day");
  static_assert(hour == minute * kMinutesPerHour, "Minutes compose an hour");
  EXPECT_EQ(hour, Duration::Seconds(kSecondsInOneHour));  // Hours to seconds.
  EXPECT_EQ(day, (day - hour) + hour);  // Subtraction and addition cancel.
  EXPECT_EQ(0, Duration().seconds());
  EXPECT_LT(minute * kReverseDirection, Duration());
}

// The default and explicit unset values leave epoch second -1 available.
TEST(SimTimeTests, UnsetIsNotTheLastSecondBeforeEpoch) {
  constexpr Time unset = Time::Unset();
  constexpr Time last_second = Time::FromEpochSeconds(kLastSecondBeforeEpoch);
  EXPECT_EQ(std::numeric_limits<int64_t>::min(), unset.epoch_seconds());
  EXPECT_EQ(unset, Time());
  EXPECT_FALSE(unset.is_set());
  EXPECT_TRUE(last_second.is_set());
  EXPECT_NE(unset, last_second);
}

// ISO formatting round-trips whole seconds on both sides of the Unix epoch.
TEST(SimTimeTests, IsoStringRoundTripsAcrossTheEpoch) {
  namespace posix_time = boost::posix_time;
  const posix_time::ptime epoch =
      posix_time::from_iso_extended_string("1970-01-01T00:00:00");
  constexpr int64_t kDemoOffsetMinutes = 36;
  constexpr Time demo_time = Time::FromEpochSeconds(kDemoStartEpochSeconds) +
                             Duration::Minutes(kDemoOffsetMinutes);
  constexpr Time last_second = Time::FromEpochSeconds(kLastSecondBeforeEpoch);

  // ISO 8601 uses Z to mark a timestamp with a UTC offset of zero.
  EXPECT_EQ("2026-01-01T00:36:00Z", demo_time.ToIsoString());
  EXPECT_EQ("1969-12-31T23:59:59Z", last_second.ToIsoString());
  for (Time time : {last_second, demo_time}) {
    const std::string iso = time.ToIsoString();
    ASSERT_FALSE(iso.empty());
    ASSERT_EQ('Z', iso.back());
    // Boost's parser takes only the date and time, so strip the UTC suffix.
    const posix_time::ptime parsed =
        posix_time::from_iso_extended_string(iso.substr(0, iso.size() - 1));
    EXPECT_EQ(time, Time::FromEpochSeconds((parsed - epoch).total_seconds()));
  }
}

// Calendar conversion rejects invalid dates and unformattable raw seconds.
TEST(SimTimeTests, CalendarConversionChecksItsRange) {
  constexpr int kFebruary = 2;
  constexpr int kLeapDay = 29;
  constexpr int kYearPastBoostRange = 10'000;
  EXPECT_THROW(Time::FromDate(kDemoStartYear, kFebruary, kLeapDay),
               std::out_of_range);
  EXPECT_THROW(Time::FromDate(kYearPastBoostRange, 1, 1), std::out_of_range);
  EXPECT_THROW(Time::Unset().ToIsoString(), std::out_of_range);
  EXPECT_THROW(Time::FromEpochSeconds(std::numeric_limits<int64_t>::max())
                   .ToIsoString(),
               std::out_of_range);
}

}  // namespace
}  // namespace cyclus
