#pragma once

#include "domain/ServerConfig.h"
#include "domain/UpgradeCheck.h"

// Port for the transport that performs the read-only upgrade check. The
// dashboard only knows that something can check a server; it does not know
// about SSH or APT.
class IUpgradeChecker {
 public:
  virtual ~IUpgradeChecker() = default;

  virtual UpgradeCheckResult check(const ServerConfig& server,
                                   uint16_t connectTimeoutSec) = 0;
};
