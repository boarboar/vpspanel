#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

// Rolling average of successful ICMP round trip times over a one hour window.
//
// Samples are aggregated into one-minute buckets instead of storing every
// probe. At the fastest allowed ping interval (5 s) a single hour would need
// 720 floats per server; 60 buckets keep the memory footprint small while
// still giving a true sliding one-hour average with minute granularity.
class RttWindow {
 public:
  static constexpr uint32_t kBucketMs = 60UL * 1000UL;
  static constexpr size_t kBucketCount = 60;  // 60 minutes

  // Adds one successful RTT sample taken at `nowMs`.
  void add(uint32_t nowMs, float rttMs) {
    if (isnan(rttMs) || rttMs < 0) return;

    const uint32_t minute = nowMs / kBucketMs;
    Bucket& bucket = buckets_[minute % kBucketCount];
    if (bucket.count == 0 || bucket.minute != minute) {
      bucket.minute = minute;
      bucket.sum = 0;
      bucket.count = 0;
    }
    bucket.sum += rttMs;
    ++bucket.count;
  }

  // Average of all samples inside the last hour, or NAN when there are none.
  float averageMs(uint32_t nowMs) const {
    const uint32_t nowMinute = nowMs / kBucketMs;
    float sum = 0;
    uint32_t count = 0;

    for (const Bucket& bucket : buckets_) {
      if (bucket.count == 0) continue;
      // Unsigned subtraction handles millis()/minute wraparound correctly.
      if ((nowMinute - bucket.minute) >= kBucketCount) continue;
      sum += bucket.sum;
      count += bucket.count;
    }

    return count > 0 ? sum / static_cast<float>(count) : NAN;
  }

 private:
  struct Bucket {
    uint32_t minute = 0;  // minute index this bucket currently holds
    float sum = 0;        // sum of the RTT samples in this minute
    uint16_t count = 0;   // number of samples in this minute
  };

  Bucket buckets_[kBucketCount] = {};
};
