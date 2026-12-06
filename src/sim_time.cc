// Converts the discrete-event demo's clock points between epoch seconds and
// UTC calendar dates. Boost stays out of the public time header.

#include "sim_time.h"

#include <locale>
#include <sstream>
#include <stdexcept>

#include <boost/date_time/gregorian/gregorian.hpp>
#include <boost/date_time/posix_time/posix_time.hpp>

namespace cyclus {
namespace {

namespace gregorian = boost::gregorian;
namespace posix_time = boost::posix_time;

// Time counts seconds from midnight UTC on January 1, 1970, the Unix epoch.
constexpr int kUnixEpochYear = 1970;
constexpr int kJanuary = 1;
constexpr int kFirstDayOfMonth = 1;

/// @return the Gregorian date corresponding to epoch second zero.
gregorian::date UnixEpoch() {
  return gregorian::date(kUnixEpochYear, kJanuary, kFirstDayOfMonth);
}

}  // namespace

Time Time::FromDate(int year, int month, int day) {
  // Check the int arguments before Boost narrows them to unsigned shorts.
  // Boost's date constructor then checks the actual length of the month.
  if (year < gregorian::greg_year::min() ||
      year > gregorian::greg_year::max() ||
      month < gregorian::greg_month::min() ||
      month > gregorian::greg_month::max() ||
      day < gregorian::greg_day::min() || day > gregorian::greg_day::max()) {
    throw std::out_of_range("Date is outside the Gregorian calendar range");
  }

  const gregorian::date date(year, month, day);
  const int64_t days = (date - UnixEpoch()).days();
  return FromEpochSeconds(days * kSecondsPerDay);
}

std::string Time::ToIsoString() const {
  if (!is_set()) {
    throw std::out_of_range("Cannot format an unset simulation time");
  }

  int64_t days = epoch_seconds() / kSecondsPerDay;
  int64_t seconds_of_day = epoch_seconds() % kSecondsPerDay;
  // C++ division truncates toward zero. Epoch second -1 belongs to the
  // previous day, with a positive offset of 23:59:59 from its midnight.
  if (seconds_of_day < 0) {
    --days;
    seconds_of_day += kSecondsPerDay;
  }

  const gregorian::date epoch = UnixEpoch();
  const gregorian::date first_date(gregorian::min_date_time);
  const gregorian::date last_date(gregorian::max_date_time);
  if (days < (first_date - epoch).days() ||
      days > (last_date - epoch).days()) {
    throw std::out_of_range("Simulation time is outside the Gregorian range");
  }

  const gregorian::date date = epoch + gregorian::days(days);
  const posix_time::ptime timestamp(date, posix_time::seconds(seconds_of_day));

  // Use the classic locale so log timestamps have the same format on every
  // machine. The stream's locale owns the Boost formatting facet.
  std::ostringstream iso;
  iso.imbue(std::locale(std::locale::classic(),
                        new posix_time::time_facet("%Y-%m-%dT%H:%M:%SZ")));
  iso << timestamp;
  return iso.str();
}

}  // namespace cyclus
