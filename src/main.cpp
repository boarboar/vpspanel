#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_bt.h>
#include <esp_sntp.h>

#if __has_include("config/wifi_credentials.h")
#include "config/wifi_credentials.h"
#else
#error "Missing src/config/wifi_credentials.h - copy src/config/wifi_credentials.example.h and fill it in."
#endif

#include "libssh_esp32.h"

#include "config/display_config.h"
#include "config/time_config.h"
#include "domain/MonitorService.h"
#include "domain/ServerRegistry.h"
#include "domain/UpgradeCheckService.h"
#include "domain/WorldTime.h"
#include "infra/NvsServerStore.h"
#include "infra/NvsWifiCredentialStore.h"
#include "infra/PingProvider.h"
#include "infra/SshMetricsProvider.h"
#include "infra/SshUpgradeChecker.h"
#include "infra/StatusLed.h"
#include "presentation/ConsoleView.h"
#include "presentation/TftDashboard.h"
#include "presentation/WebDashboard.h"

#ifndef WIFI_HOSTNAME
#define WIFI_HOSTNAME "vpspanel"
#endif

// The loop task runs the web server; SSH gets its own task (below).
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

constexpr uint32_t kPollTaskStack = 40 * 1024;
constexpr UBaseType_t kPollTaskPriority = 1;
constexpr uint32_t kPingTaskStack = 8 * 1024;
constexpr UBaseType_t kPingTaskPriority = 1;
constexpr uint32_t kWifiConnectTimeoutMs = 20000;
// How often the background reconnection logic retries after a failed
// association or after the link goes down.
constexpr uint32_t kWifiRetryIntervalMs = 60000;
// Give a freshly established link a moment to settle (DHCP/DNS, radio
// calibration) before the first SSH poll. Polling immediately after the
// association made the first server fail.
constexpr uint32_t kPollStartDelayMs = 3000;

// Composition root: concrete implementations are chosen here and wired into
// the domain services.
NvsServerStore serverStore;
NvsWifiCredentialStore wifiCredentials;
ServerRegistry registry(serverStore);
SshMetricsProvider metricsProvider;
SshUpgradeChecker upgradeChecker;
UpgradeCheckService upgradeService(upgradeChecker, registry);
PingProvider pingProvider;
MonitorService monitor(registry, metricsProvider, pingProvider);
ConsoleView consoleView;
WebDashboard webDashboard(registry, monitor, upgradeService);
TftDashboard tftDashboard(monitor, registry, upgradeService);
StatusLed statusLed;

// Filled from NVS in setup(); the compile-time values are the fallback for a
// fresh device or one whose saved credentials were erased.
String wifiSsid = WIFI_SSID;
String wifiPassword = WIFI_PASSWORD;

TaskHandle_t pollTaskHandle = nullptr;
TaskHandle_t pingTaskHandle = nullptr;
uint32_t lastWifiAttemptMs = 0;
// Cumulative number of successful Wi-Fi connection establishments since boot.
// The initial association counts as 1; each successful re-establishment after
// a link drop or setup reconnect adds one. Failed attempts do not increment it,
// and it is deliberately never reset.
uint32_t wifiConnectionCount = 0;
// Background association attempts during the current disconnected period, for
// serial logging only.
uint32_t wifiRetryCount = 0;
// millis() before which the poll task must not start a cycle. 0 means "no
// pending delay"; the poll task clears it once the deadline has passed.
uint32_t pollNotBeforeMs = 0;
bool wifiWasConnected = false;
bool mdnsStarted = false;
bool webDashboardStarted = false;
bool webServerRestartPending = false;
bool networkSuspended = false;

const char* wifiStatusName(wl_status_t status) {
  switch (status) {
    case WL_IDLE_STATUS:      return "idle";
    case WL_NO_SSID_AVAIL:    return "no SSID available";
    case WL_SCAN_COMPLETED:   return "scan completed";
    case WL_CONNECTED:        return "connected";
    case WL_CONNECT_FAILED:   return "connect failed";
    case WL_CONNECTION_LOST:  return "connection lost";
    case WL_DISCONNECTED:     return "disconnected";
    case WL_STOPPED:          return "stopped";
    default:                  return "unknown";
  }
}

void startMdns() {
  if (mdnsStarted) return;
  mdnsStarted = MDNS.begin(WIFI_HOSTNAME);
  if (mdnsStarted) {
    MDNS.addService("http", "tcp", 80);
  }
  consoleView.printMdns(mdnsStarted);
}

// Start (or restart after a reconnect) the SNTP client. The ESP32 internal RTC
// keeps the time between syncs; every successful NTP update also corrects any
// drift, so losing Wi-Fi for a while does not stop the clock.
void startTimeSync() {
  const String timezone = registry.settings().timezone;
  configTzTime(timezone.c_str(), VPSPANEL_NTP_SERVER1, VPSPANEL_NTP_SERVER2);
  // Apply the hourly interval to the SNTP client that configTzTime just
  // started; without the restart the new value waits for the current interval.
  sntp_set_sync_interval(kVpspanelNtpSyncIntervalMs);
  sntp_restart();
  Serial.printf("Time: NTP sync started (every %lu min, TZ %s)\n",
                static_cast<unsigned long>(kVpspanelNtpSyncIntervalMs / 60000UL),
                timezone.c_str());
}

// Starts a fresh association attempt.
void beginWifiStation() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(WIFI_HOSTNAME);
  WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
  WiFi.setTxPower(WIFI_POWER_11dBm);
  lastWifiAttemptMs = millis();
}

// Periodic retry. Aborts a half-finished attempt first: the Wi-Fi driver
// ignores esp_wifi_connect() while it still believes a connection attempt is
// running, which would silently drop the retry.
void retryWifiStation() {
  WiFi.disconnect(false, false);  // abort a pending attempt, keep radio/config
  beginWifiStation();
}

// The Wi-Fi setup screen needs the radio quiet: both the boot-time association
// attempt and SSH polling otherwise compete with the display task while the
// user is trying to navigate. Everything is restored as soon as the screen
// closes.
void suspendNetworkForSetup() {
  if (networkSuspended) return;
  networkSuspended = true;

  Serial.println(F("Setup: network suspended"));
  if (mdnsStarted) {
    MDNS.end();
    mdnsStarted = false;
  }
  if (webDashboardStarted) {
    webDashboard.suspend();
    webServerRestartPending = true;
  }
  WiFi.disconnect(true);  // also powers the radio down
  WiFi.mode(WIFI_OFF);
  wifiWasConnected = false;
  wifiRetryCount = 0;
}

void resumeNetworkAfterSetup() {
  if (!networkSuspended) return;
  networkSuspended = false;

  String ssid;
  String password;
  if (tftDashboard.takeWifiCredentials(ssid, password)) {
    wifiSsid = ssid;
    wifiPassword = password;
    if (wifiCredentials.save(wifiSsid, wifiPassword)) {
      Serial.println(F("Setup: Wi-Fi credentials saved"));
    } else {
      Serial.println(F("Setup: could not save Wi-Fi credentials"));
    }
    Serial.printf("Setup: reconnecting Wi-Fi to \"%s\"\n", wifiSsid.c_str());
  } else {
    Serial.println(F("Setup: reconnecting Wi-Fi"));
  }

  beginWifiStation();
  wifiWasConnected = false;
}

void maintainSetupNetwork() {
  if (tftDashboard.isSetupOpen()) {
    suspendNetworkForSetup();
  } else {
    resumeNetworkAfterSetup();
  }
}

// Clears everything the user configured, then reboots. The empty Wi-Fi marker
// makes the next boot open the setup dialog instead of falling back to the
// compile-time credentials.
void performFactoryReset() {
  Serial.println(F("Factory reset: clearing configuration and Wi-Fi credentials"));

  const bool settingsCleared = serverStore.clear();
  const bool wifiCleared = wifiCredentials.clear();

  Serial.printf("Factory reset: settings %s, Wi-Fi %s\n",
                settingsCleared ? "cleared" : "clear failed",
                wifiCleared ? "cleared" : "clear failed");
  Serial.flush();
  ESP.restart();
}

void connectWifiDuringBoot() {
  if (wifiSsid.isEmpty()) {
    Serial.println(F("Wi-Fi: no credentials configured, opening setup"));
    tftDashboard.openSetupForBoot();
#if !VPSPANEL_HAS_DISPLAY
    // Without a display there is no way to enter credentials, so do not wait
    // for the association timeout; the background retry will keep trying.
    return;
#endif
  } else {
    consoleView.printWifiConnecting(wifiSsid.c_str());
    statusLed.setWifiConnecting(true);
    beginWifiStation();
  }

  const uint32_t started = millis();
  uint32_t lastDotMs = started;
  while (WiFi.status() != WL_CONNECTED && (millis() - started) < kWifiConnectTimeoutMs) {
    maintainSetupNetwork();

    const bool setupOpen = tftDashboard.isSetupOpen();
    statusLed.setWifiConnecting(!setupOpen && !wifiSsid.isEmpty());
    statusLed.update();

#if VPSPANEL_HAS_DISPLAY
    // The display task has not started yet; keep servicing the splash screen
    // so A can open the Wi-Fi setup while the station associates.
    tftDashboard.update();
#endif

    if (!setupOpen && !wifiSsid.isEmpty() && (millis() - lastDotMs) >= 250) {
      lastDotMs = millis();
      Serial.print('.');
    }
    delay(10);
  }

  if (WiFi.status() == WL_CONNECTED) {
    statusLed.setWifiConnecting(false);
    statusLed.update();
    consoleView.printWifiConnected(WiFi.localIP().toString());
    ++wifiConnectionCount;
    wifiRetryCount = 0;
    wifiWasConnected = true;
    pollNotBeforeMs = millis() + kPollStartDelayMs;
    startMdns();
    startTimeSync();
  } else {
    Serial.println(F("\nWi-Fi: not connected yet, retrying in the background"));
  }
}

void maintainWifi() {
  const bool connected = WiFi.status() == WL_CONNECTED;

  if (connected) {
    if (!wifiWasConnected) {
      if (webServerRestartPending) {
        // The listening socket was closed when the link went down (or when the
        // setup screen suspended the network); reopen it now that an IP
        // address is available again.
        webDashboard.resume();
        webServerRestartPending = false;
      }
      consoleView.printWifiConnected(WiFi.localIP().toString());
      startMdns();
      startTimeSync();
      ++wifiConnectionCount;
      wifiRetryCount = 0;
      wifiWasConnected = true;
      pollNotBeforeMs = millis() + kPollStartDelayMs;
      monitor.requestPoll();
      monitor.requestPing();
    }
    return;
  }

  if (wifiWasConnected) {
    consoleView.printWifiLost();
    wifiWasConnected = false;
    // Give the core's own reconnect a full interval from the moment the link
    // was lost before forcing a fresh association.
    lastWifiAttemptMs = millis();

    // Sockets and mDNS do not survive the link going down: close the listening
    // socket now and recreate it (and mDNS) once an IP address is back.
    if (webDashboardStarted) {
      webDashboard.suspend();
      webServerRestartPending = true;
    }
    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted = false;
    }
  }

  if ((millis() - lastWifiAttemptMs) >= kWifiRetryIntervalMs) {
    ++wifiRetryCount;
    Serial.printf("Wi-Fi: reconnect attempt %u (status: %s)\n",
                  static_cast<unsigned>(wifiRetryCount),
                  wifiStatusName(WiFi.status()));
    retryWifiStation();
  }
}

// Runs SSH polls on a dedicated task so the web UI stays responsive while a
// remote host is slow or unreachable. The same task also performs the
// read-only upgrade check, because both operations need an SSH session and the
// regular poller is kept idle while a check is running.
void pollTask(void*) {
  for (;;) {
    // The link was just established: wait for it to settle before touching
    // SSH. The deadline is one-shot, so it is cleared once it has passed.
    if (pollNotBeforeMs != 0 &&
        static_cast<int32_t>(millis() - pollNotBeforeMs) >= 0) {
      pollNotBeforeMs = 0;
    }

    // A requested upgrade check owns this task until it finishes. The display
    // task keeps running, so the progress screen stays responsive.
    if (upgradeService.isBusy()) {
      upgradeService.runPending();
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    // Do not start a new poll while the user is in the Wi-Fi setup screen: the
    // SSH connection would compete with the display for the radio/CPU.
    if (!tftDashboard.isSetupOpen() && WiFi.status() == WL_CONNECTED) {
      if (pollNotBeforeMs == 0 && monitor.pollDue()) {
        monitor.pollAll();
        upgradeService.noteSshPollFinished();
      }
      // Runs after the second SSH poll and once per local calendar day at
      // midnight for every enabled server with upgrade checks allowed.
      upgradeService.scheduleAutomatic();
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ICMP pings have their own task and schedule, so a slow SSH cycle (or a host
// whose SSH port hangs) never delays reachability updates.
void pingTask(void*) {
  for (;;) {
    if (!tftDashboard.isSetupOpen()) {
      if (WiFi.status() == WL_CONNECTED && monitor.pingDue()) {
        monitor.pingAll();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

#if VPSPANEL_HAS_DISPLAY
// SPI drawing gets its own small task: a slow panel refresh must not delay
// HTTP requests or the SSH poller. The panel itself is initialised earlier in
// setup(), before Wi-Fi, so the splash screen is visible while the station
// associates; this task only replaces it with the dashboard.
//
// update() throttles its own redraws internally (1 s for the dashboard), so
// the loop only needs to be fast enough to notice a new poll cycle promptly.
// Buttons are sampled by their own task, so a slow SPI transfer cannot make
// this loop miss a tap.
void displayTask(void*) {
  for (;;) {
    tftDashboard.update();
    // 10 ms keeps the UI responsive; the renderer itself throttles SPI traffic
    // to once per second.
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
#endif

}  // namespace

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
  // The USB Serial/JTAG CDC write blocks for up to ~2 s when the host stops
  // reading (for example, when no serial monitor is open). The system-menu
  // actions log from the display task, so that backpressure looked like a
  // delayed button press. Logging is best-effort: drop output instead of
  // stalling the UI.
  Serial.setTxTimeoutMs(0);
#endif
  delay(300);
  esp_bt_controller_disable();

  consoleView.printBanner();

  if (wifiCredentials.load(wifiSsid, wifiPassword)) {
    if (wifiSsid.isEmpty()) {
      Serial.println(F("Wi-Fi: stored credentials are empty"));
    } else {
      Serial.println(F("Wi-Fi: using credentials saved in flash"));
    }
  }

  statusLed.begin();

#if VPSPANEL_HAS_DISPLAY
  // Bring the panel up before touching the network. Initialising it after the
  // Wi-Fi association left the display blank for several seconds.
  tftDashboard.begin(wifiSsid, wifiPassword);
  Serial.println(F("Display: splash screen shown"));
#endif
  tftDashboard.setFactoryResetHandler(performFactoryReset);
  tftDashboard.setWifiConnectionCountProvider([]() { return wifiConnectionCount; });

  registry.begin();
  // Apply the persisted timezone before the clock is first rendered. NTP only
  // stores UTC; the TZ string controls how localtime_r() displays it.
  WorldTime::setTimezone(registry.settings().timezone.c_str());
  monitor.begin();
  monitor.setListener(&consoleView);
  upgradeService.begin();

  // Both the metrics poller and the upgrade checker use libssh. Initialise it
  // once before the poll task starts so the one-time crypto setup is not raced.
  libssh_begin();

  consoleView.printConfiguration(registry.servers(), registry.settings(),
                                 registry.loadedFromStore());

  connectWifiDuringBoot();

  webDashboard.begin();
  webDashboardStarted = true;
  consoleView.printFreeHeap();

#if VPSPANEL_HAS_DISPLAY
  // The setup screen may still be open from the splash; its network suspension
  // closed no server yet, but the listener started while Wi-Fi was off, so ask
  // maintainWifi() to reopen it after the radio comes back.
  if (tftDashboard.isSetupOpen()) webServerRestartPending = true;

  // Let the splash screen hand over to the dashboard once the boot-time Wi-Fi
  // attempt is over. The display task takes over button polling from here.
  tftDashboard.finishBoot();

  if (xTaskCreate(displayTask, "display", 10 * 1024, nullptr, 1, nullptr) != pdPASS) {
    Serial.println(F("display: could not start task"));
  } else {
    Serial.println(F("Display: ILI9341 dashboard started"));
  }
#endif

  if (xTaskCreate(pollTask, "vps-poll", kPollTaskStack, nullptr, kPollTaskPriority,
                  &pollTaskHandle) != pdPASS) {
    Serial.println(F("FATAL: could not start the polling task"));
  }

  if (xTaskCreate(pingTask, "vps-ping", kPingTaskStack, nullptr, kPingTaskPriority,
                  &pingTaskHandle) != pdPASS) {
    Serial.println(F("FATAL: could not start the ping task"));
  }
}

void loop() {
  maintainSetupNetwork();

  const bool setupOpen = tftDashboard.isSetupOpen();
  if (!setupOpen) {
    webDashboard.handle();

    // A firmware upload only starts a reboot once the complete image has been
    // written. Keep serving for a moment so the HTTP response reaches the
    // browser before the connection is torn down by the restart.
    if (webDashboard.rebootPending()) {
      Serial.println(F("OTA: firmware installed, rebooting"));
      Serial.flush();
      const uint32_t started = millis();
      while ((millis() - started) < 1500) {
        webDashboard.handle();
        delay(10);
      }
      ESP.restart();
    }

    maintainWifi();
  }

  statusLed.setWifiConnecting(!setupOpen && WiFi.status() != WL_CONNECTED);
  statusLed.setPolling(!setupOpen && (monitor.isPolling() || monitor.isPinging()));
  statusLed.update();

  delay(2);
}
