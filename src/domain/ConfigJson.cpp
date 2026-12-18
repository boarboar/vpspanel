#include "domain/ConfigJson.h"

namespace {

bool readU16(JsonObject obj, const char* key, const char* label, uint16_t min, uint16_t max,
             uint16_t& out, String& error) {
  JsonVariant value = obj[key];
  if (value.isNull()) {
    error = String(label) + " is missing";
    return false;
  }
  if (!value.is<long>()) {
    error = String(label) + " must be a number";
    return false;
  }
  const long number = value.as<long>();
  if (number < min || number > max) {
    error = String(label) + " must be between " + String(static_cast<unsigned>(min)) + " and " +
            String(static_cast<unsigned>(max));
    return false;
  }
  out = static_cast<uint16_t>(number);
  return true;
}

bool readString(JsonObject obj, const char* key, const char* label, String& out, size_t maxLength,
                bool required, bool trim, String& error) {
  JsonVariant value = obj[key];
  if (value.isNull()) {
    if (required) {
      error = String(label) + " is missing";
      return false;
    }
    return true;
  }
  if (!value.is<const char*>()) {
    error = String(label) + " must be a string";
    return false;
  }
  String text = value.as<String>();
  if (trim) text.trim();
  if (required && text.length() == 0) {
    error = String(label) + " is required";
    return false;
  }
  if (text.length() > maxLength) {
    error = String(label) + " is too long";
    return false;
  }
  out = text;
  return true;
}

}  // namespace

namespace ConfigJson {

void write(JsonDocument& doc, const AppSettings& settings,
           const std::vector<ServerConfig>& servers) {
  doc["version"] = kSchemaVersion;

  JsonObject settingsObj = doc["settings"].to<JsonObject>();
  settingsObj["sshSec"] = settings.sshIntervalSec;
  settingsObj["pingSec"] = settings.pingIntervalSec;
  settingsObj["sshTimeoutSec"] = settings.sshTimeoutSec;
  settingsObj["tz"] = settings.timezone;

  JsonArray array = doc["servers"].to<JsonArray>();
  for (const auto& server : servers) {
    JsonObject obj = array.add<JsonObject>();
    obj["id"] = server.id;
    obj["name"] = server.name;
    obj["host"] = server.host;
    obj["port"] = server.port;
    obj["user"] = server.user;
    obj["password"] = server.password;
    obj["enabled"] = server.enabled;
    obj["allowUpgradeCheck"] = server.allowUpgradeCheck;
  }
}

String serialize(const AppSettings& settings, const std::vector<ServerConfig>& servers) {
  JsonDocument doc;
  write(doc, settings, servers);

  String payload;
  payload.reserve(256 + servers.size() * 192);
  serializeJson(doc, payload);
  return payload;
}

bool parse(const String& payload, AppSettings& settings, std::vector<ServerConfig>& servers,
           String& error) {
  error = "";

  if (payload.length() == 0) {
    error = "The backup file is empty";
    return false;
  }
  if (payload.length() > kMaxPayloadBytes) {
    error = "The backup file is too large";
    return false;
  }

  JsonDocument doc;
  if (deserializeJson(doc, payload) != DeserializationError::Ok) {
    error = "The selected file is not valid JSON";
    return false;
  }

  JsonObject root = doc.as<JsonObject>();
  if (root.isNull()) {
    error = "The backup must contain a JSON object";
    return false;
  }

  JsonVariant version = root["version"];
  if (!version.isNull()) {
    if (!version.is<long>()) {
      error = "Backup version must be a number";
      return false;
    }
    const long value = version.as<long>();
    if (value < 1 || value > kSchemaVersion) {
      error = "Unsupported backup version";
      return false;
    }
  }

  JsonObject settingsObj = root["settings"].as<JsonObject>();
  if (settingsObj.isNull()) {
    error = "The backup has no settings object";
    return false;
  }
  if (!readU16(settingsObj, "sshSec", "SSH poll interval", AppSettings::kMinSshIntervalSec,
               AppSettings::kMaxSshIntervalSec, settings.sshIntervalSec, error)) {
    return false;
  }
  if (!readU16(settingsObj, "pingSec", "Ping interval", AppSettings::kMinPingIntervalSec,
               AppSettings::kMaxPingIntervalSec, settings.pingIntervalSec, error)) {
    return false;
  }
  if (!readU16(settingsObj, "sshTimeoutSec", "SSH timeout", AppSettings::kMinSshTimeoutSec,
               AppSettings::kMaxSshTimeoutSec, settings.sshTimeoutSec, error)) {
    return false;
  }
  if (!readString(settingsObj, "tz", "Timezone", settings.timezone,
                  AppSettings::kMaxTimezoneLen, true, true, error)) {
    return false;
  }

  JsonArray array = root["servers"].as<JsonArray>();
  if (array.isNull()) {
    error = "The backup has no servers array";
    return false;
  }
  if (array.size() > kMaxServers) {
    error = "The backup contains more than " + String(static_cast<unsigned>(kMaxServers)) +
            " servers";
    return false;
  }

  servers.clear();
  servers.reserve(array.size());
  for (JsonObject obj : array) {
    ServerConfig server;
    if (!readString(obj, "id", "Server id", server.id, 32, false, true, error) ||
        !readString(obj, "name", "Server name", server.name, 32, false, true, error) ||
        !readString(obj, "host", "Server host", server.host, 128, true, true, error) ||
        !readString(obj, "user", "SSH user", server.user, 64, true, true, error) ||
        !readString(obj, "password", "SSH password", server.password, 128, false, false, error)) {
      return false;
    }

    JsonVariant port = obj["port"];
    if (port.isNull()) {
      server.port = 22;
    } else {
      if (!port.is<long>()) {
        error = "Server port must be a number";
        return false;
      }
      const long value = port.as<long>();
      if (value < 1 || value > 65535) {
        error = "Server port must be between 1 and 65535";
        return false;
      }
      server.port = static_cast<uint16_t>(value);
    }

    JsonVariant enabled = obj["enabled"];
    if (!enabled.isNull()) {
      if (!enabled.is<bool>()) {
        error = "Server enabled flag must be true or false";
        return false;
      }
      server.enabled = enabled.as<bool>();
    }

    JsonVariant allowUpgradeCheck = obj["allowUpgradeCheck"];
    if (!allowUpgradeCheck.isNull()) {
      if (!allowUpgradeCheck.is<bool>()) {
        error = "Server upgrade check flag must be true or false";
        return false;
      }
      server.allowUpgradeCheck = allowUpgradeCheck.as<bool>();
    }

    servers.push_back(server);
  }

  return true;
}

}  // namespace ConfigJson
