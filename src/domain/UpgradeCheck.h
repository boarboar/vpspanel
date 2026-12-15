#pragma once

#include <Arduino.h>

// Result of one "check for upgrades" operation. A successful check is
// read-only: it refreshes the APT package lists and counts the packages that
// can be upgraded, but never installs anything.
struct UpgradeCheckResult {
  enum class Status : uint8_t {
    None,
    Ok,
    Error,
  };

  Status status = Status::None;
  uint32_t packageCount = 0;
  bool linuxImage = false;
  String error;  // human readable failure, set when status == Error
};
