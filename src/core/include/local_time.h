#pragma once

#include <chrono>
#include <exception>

namespace Core {
// The fields of a local date and time the quest and AI conditions look at,
// numbered as the original's GetLocalTime gave them.
struct LocalTime {
  int minute;     // into the day, 0 - 1439
  int month_day;  // 1 - 31
  int week_day;   // 0 Sunday - 6 Saturday
};

inline LocalTime local_time(std::chrono::local_seconds at) {
  using namespace std::chrono;
  const auto day = floor<days>(at);
  const hh_mm_ss time{at - day};
  return {static_cast<int>(time.hours().count() * 60 + time.minutes().count()),
          static_cast<int>(unsigned{year_month_day{day}.day()}), static_cast<int>(weekday{day}.c_encoding())};
}

// Now, in the server's time zone; UTC where the time zone database is missing.
inline LocalTime local_now() {
  using namespace std::chrono;
  const auto now = floor<seconds>(system_clock::now());
  try {
    return local_time(zoned_time{current_zone(), now}.get_local_time());
  } catch (const std::exception&) {
    return local_time(local_seconds{now.time_since_epoch()});
  }
}
}  // namespace Core
