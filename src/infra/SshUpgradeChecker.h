#pragma once

#include "domain/IUpgradeChecker.h"

// Runs the read-only APT upgrade check over SSH using LibSSH-ESP32. The SSH
// login password is also fed to sudo on the channel's stdin, so it never
// appears in a remote command line or in the process list.
class SshUpgradeChecker : public IUpgradeChecker {
 public:
  UpgradeCheckResult check(const ServerConfig& server,
                           uint16_t connectTimeoutSec) override;
};
