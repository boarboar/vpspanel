#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "domain/MonitorService.h"
#include "domain/ServerRegistry.h"
#include "domain/UpgradeCheckService.h"

// Presentation adapter: HTTP dashboard, server management, settings, firmware
// upload and JSON API. It only translates HTTP <-> domain calls; no polling
// logic lives here.
class WebDashboard {
 public:
  WebDashboard(ServerRegistry& registry, MonitorService& monitor,
               UpgradeCheckService& upgradeService, uint16_t port = 80);

  void begin();
  void handle();

  // True after a firmware upload completed successfully. The main loop waits
  // briefly so the HTTP response can leave the device, then reboots.
  bool rebootPending() const { return rebootPending_; }

  // Stop/restart listening without re-registering the HTTP handlers. Used
  // while the display's Wi-Fi setup screen has the network switched off.
  void suspend();
  void resume();

 private:
  void handleDashboard();
  void handleServersPage();
  void handleSaveServer();
  void handleDeleteServer();
  void handleSettingsPage();
  void handleSaveSettings();
  void handleConfigBackup();
  void handleConfigRestore();
  void handleFirmwareUpdate();
  void handleFirmwareUpload();
  void handleApiMetrics();
  void handleApiPoll();
  void handleNotFound();

  String renderPage(const String& title, const String& activeNav, const String& content) const;
  void redirectTo(const String& location);
  void sendJsonResult(int status, bool ok, const String& message);

  WebServer server_;
  ServerRegistry& registry_;
  MonitorService& monitor_;
  UpgradeCheckService& upgradeService_;
  bool firmwareUploadStarted_ = false;
  bool rebootPending_ = false;
};
