#pragma once

#include <ctime>
#include <stdlib.h>
#include <stdint.h>

// Wall-clock helpers built on the ESP32 internal RTC. NTP keeps it accurate;
// before the first sync, time() starts near the Unix epoch and must not be
// mistaken for a real date.
namespace WorldTime {

constexpr uint32_t kValidSinceEpoch = 1609459200;  // 2021-01-01T00:00:00Z

// Applies a POSIX TZ string ("UTC-3", "CET-1CEST,M3.5.0,M10.5.0/3", ...) to the
// C library. localtime_r() then renders timestamps in that zone; the RTC itself
// always stays in UTC.
inline void setTimezone(const char* tz) {
  if (tz == nullptr || tz[0] == '\0') return;
  setenv("TZ", tz, 1);
  tzset();
}

inline bool isValid(uint32_t epochSec) {
  return epochSec >= kValidSinceEpoch;
}

// Current world time in seconds since the Unix epoch, or 0 while unsynced.
inline uint32_t now() {
  const time_t current = time(nullptr);
  if (current < static_cast<time_t>(kValidSinceEpoch)) return 0;
  return static_cast<uint32_t>(current);
}

}  // namespace WorldTime
