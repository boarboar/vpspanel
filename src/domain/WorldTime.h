#pragma once

#include <ctime>
#include <stdint.h>

// Wall-clock helpers built on the ESP32 internal RTC. NTP keeps it accurate;
// before the first sync, time() starts near the Unix epoch and must not be
// mistaken for a real date.
namespace WorldTime {

constexpr uint32_t kValidSinceEpoch = 1609459200;  // 2021-01-01T00:00:00Z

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
