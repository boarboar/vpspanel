#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include <vector>

#include "domain/AppSettings.h"
#include "domain/ServerConfig.h"

// JSON representation of the persisted configuration. NVS and the web
// backup/restore feature share the same schema. Wi-Fi credentials are stored
// separately in NvsWifiCredentialStore and are deliberately not part of this
// document.
namespace ConfigJson {

constexpr uint16_t kSchemaVersion = 2;
constexpr size_t kMaxServers = 16;  // keep in sync with ServerRegistry::kMaxServers
constexpr size_t kMaxPayloadBytes = 32 * 1024;

void write(JsonDocument& doc, const AppSettings& settings,
           const std::vector<ServerConfig>& servers);

String serialize(const AppSettings& settings, const std::vector<ServerConfig>& servers);

// Parses and validates a backup document. On failure returns false and fills
// error with a message suitable for the web UI.
bool parse(const String& payload, AppSettings& settings, std::vector<ServerConfig>& servers,
           String& error);

}  // namespace ConfigJson
