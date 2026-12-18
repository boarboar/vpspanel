#pragma once

#include <Arduino.h>

// A monitored Linux host. This is pure data: no networking, no storage.
struct ServerConfig {
  String id;        // stable identifier generated when the server is added
  String name;      // human readable label (falls back to host)
  String host;      // hostname or IP address
  uint16_t port = 22;
  String user;      // SSH login
  String password;  // SSH password (stored in NVS, see README)
  bool enabled = true;
  // Opt-in for the on-device "Check for upgrades" command. Off by default and
  // controlled from the web Servers page.
  bool allowUpgradeCheck = false;

  String displayName() const {
    return name.length() > 0 ? name : host;
  }

  String endpoint() const {
    return host + ":" + String(port);
  }
};
