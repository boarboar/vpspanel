#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>
#include <map>
#include <vector>

#include "domain/AppSettings.h"
#include "domain/IMetricsProvider.h"
#include "domain/IPingProvider.h"
#include "domain/PingResult.h"
#include "domain/RttWindow.h"
#include "domain/ServerConfig.h"
#include "domain/ServerMetrics.h"
#include "domain/ServerRegistry.h"

// Business logic: decides when servers must be polled, performs the polls and
// keeps the latest result per server. The SSH metrics and the ICMP ping checks
// have independent schedules, state and result maps; they only share the server
// list. It knows nothing about Serial, HTTP or lwIP.
class MonitorService {
 public:
  struct Snapshot {
    ServerConfig server;
    ServerMetrics metrics;
    PingResult ping;
  };

  // One entry of the SSH poll history shown by the TFT log screen. The text is
  // the raw command output on success or the provider's error message on
  // failure. At most kPollLogEntries are kept per server.
  struct PollLogEntry {
    uint32_t atMs = 0;          // millis() when the poll finished
    uint32_t worldTimeSec = 0;  // Unix time of the poll, 0 when NTP was not synced
    bool ok = false;
    String text;
  };

  static constexpr size_t kPollLogEntries = 5;
  // Each entry is truncated to this many characters so the history has a hard
  // upper bound: kMaxServers * kPollLogEntries * kPollLogTextMax (~20 KB for
  // the 16-server limit) plus the small per-entry bookkeeping.
  static constexpr size_t kPollLogTextMax = 256;

  // Presentation layers subscribe here to receive poll events.
  class Listener {
   public:
    virtual ~Listener() = default;
    virtual void onCycleStarted(size_t serverCount) { (void)serverCount; }
    virtual void onPollStarted(const ServerConfig& server) { (void)server; }
    virtual void onPollFinished(const ServerConfig& server, const ServerMetrics& metrics) {
      (void)server;
      (void)metrics;
    }
    virtual void onCycleFinished(size_t polledCount, uint32_t durationMs) {
      (void)polledCount;
      (void)durationMs;
    }

    virtual void onPingCycleStarted(size_t serverCount) { (void)serverCount; }
    virtual void onPingFinished(const ServerConfig& server, const PingResult& ping) {
      (void)server;
      (void)ping;
    }
    virtual void onPingCycleFinished(size_t polledCount, uint32_t durationMs) {
      (void)polledCount;
      (void)durationMs;
    }
  };

  MonitorService(ServerRegistry& registry, IMetricsProvider& provider, IPingProvider& pingProvider);

  void begin();
  void setListener(Listener* listener);

  // --- SSH metrics polling -------------------------------------------------
  // True when the configured interval elapsed or the web UI asked for an
  // immediate poll (the request flag is consumed by this call).
  bool pollDue();

  void pollAll();
  void requestPoll();

  bool isPolling() const;
  uint32_t lastCycleAtMs() const;

  // Progress of the SSH poll currently running, 0..1. Returns 0 when no poll
  // is in progress.
  float pollProgress() const;

  // --- ICMP ping polling ---------------------------------------------------
  // Same contract as pollDue()/pollAll(), but driven by its own interval and
  // request flag so unreachable or slow SSH hosts never delay ping updates.
  bool pingDue();

  void pingAll();
  void requestPing();

  bool isPinging() const;
  uint32_t lastPingCycleAtMs() const;

  std::vector<Snapshot> snapshots() const;

  // SSH poll history for one server, newest first. Returns an empty vector when
  // no poll has completed yet.
  std::vector<PollLogEntry> pollLog(const String& serverId) const;

 private:
  struct Guard {
    explicit Guard(SemaphoreHandle_t mutex) : mutex_(mutex) {
      if (mutex_) xSemaphoreTake(mutex_, portMAX_DELAY);
    }
    ~Guard() {
      if (mutex_) xSemaphoreGive(mutex_);
    }
    SemaphoreHandle_t mutex_;
  };

  // Fixed-size ring buffer, so each server can never retain more than
  // kPollLogEntries outputs regardless of how long the device runs.
  struct PollLog {
    PollLogEntry entries[kPollLogEntries];
    uint8_t next = 0;   // index that receives the next entry
    uint8_t count = 0;  // number of valid entries, 0..kPollLogEntries
  };

  ServerRegistry& registry_;
  IMetricsProvider& provider_;
  IPingProvider& pingProvider_;
  Listener* listener_ = nullptr;

  mutable SemaphoreHandle_t mutex_ = nullptr;
  std::map<String, ServerMetrics> metrics_;
  std::map<String, PingResult> pings_;
  std::map<String, RttWindow> rttWindows_;
  std::map<String, PollLog> pollLogs_;

  std::atomic<bool> immediateRequest_{false};
  std::atomic<bool> polling_{false};
  std::atomic<uint16_t> pollDone_{0};
  std::atomic<uint16_t> pollTotal_{0};
  uint32_t lastCycleAtMs_ = 0;

  std::atomic<bool> immediatePingRequest_{false};
  std::atomic<bool> pinging_{false};
  uint32_t lastPingCycleAtMs_ = 0;
};
