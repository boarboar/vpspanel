#include "infra/NvsWifiCredentialStore.h"

#include <Preferences.h>

bool NvsWifiCredentialStore::load(String& ssid, String& password) const {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return false;

  // The marker distinguishes "no credentials saved yet" (use the compile-time
  // fallback) from "credentials deliberately cleared" (ssid/password are empty
  // and the boot flow must ask the user to set them up again).
  const bool configured = prefs.isKey(kConfiguredKey) || prefs.isKey(kSsidKey);
  const String storedSsid = prefs.getString(kSsidKey, "");
  const String storedPassword = prefs.getString(kPasswordKey, "");
  prefs.end();

  if (!configured) return false;

  ssid = storedSsid;
  password = storedPassword;
  return true;
}

bool NvsWifiCredentialStore::save(const String& ssid, const String& password) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return false;

  const bool ssidWritten = prefs.putString(kSsidKey, ssid) == ssid.length();
  const bool passwordWritten =
      prefs.putString(kPasswordKey, password) == password.length();
  const bool markerWritten = prefs.putBool(kConfiguredKey, true) == 1;
  prefs.end();

  return ssidWritten && passwordWritten && markerWritten;
}

bool NvsWifiCredentialStore::clear() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return false;

  prefs.remove(kSsidKey);
  prefs.remove(kPasswordKey);
  const bool markerWritten = prefs.putBool(kConfiguredKey, true) == 1;
  prefs.end();

  return markerWritten;
}
