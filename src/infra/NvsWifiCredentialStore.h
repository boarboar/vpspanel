#pragma once

#include <Arduino.h>

// Persists the Wi-Fi credentials entered on the TFT setup dialog in NVS so the
// station can reconnect after a reboot without reflashing.
class NvsWifiCredentialStore {
 public:
  // Returns false when no credentials have been saved yet, in which case the
  // caller keeps its compile-time defaults.
  bool load(String& ssid, String& password) const;

  bool save(const String& ssid, const String& password);

  // Removes the stored network name and password but keeps a marker so the next
  // boot knows the credentials were deliberately cleared (rather than never
  // configured) and opens the setup dialog instead of the compile-time fallback.
  bool clear();

 private:
  static constexpr const char* kNamespace = "wifi";
  static constexpr const char* kSsidKey = "ssid";
  static constexpr const char* kPasswordKey = "pass";
  static constexpr const char* kConfiguredKey = "configured";
};
