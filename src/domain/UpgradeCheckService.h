#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>
#include <map>
#include <vector>

#include "domain/IUpgradeChecker.h"
#include "domain/UpgradeCheck.h"

class ServerRegistry;

// Schedules upgrade checks one at a time. The TFT task starts a manual check
// with request() and keeps rendering while the shared poll task runs it;
// takeResult() hands the manual result back exactly once. Automatic checks
// (after the second SSH poll following boot and daily at local midnight) queue
// every enabled server that has "Check for upgrades" enabled, store the latest
// result per server and expose their progress for the dashboard footer.
class UpgradeCheckService {
 public:
  UpgradeCheckService(IUpgradeChecker& checker, ServerRegistry& registry)
      : checker_(checker), registry_(registry) {}

  void begin();

  // Starts a manual check for the given server. Returns false when a check is
  // already pending or running, or when its previous result has not been
  // collected yet.
  bool request(const ServerConfig& server, uint16_t timeoutSec);

  // True from the moment a manual or automatic job is accepted until the worker
  // stores its last finished result. Used to keep the regular SSH poller out
  // of the way.
  bool isBusy() const { return busy_.load(std::memory_order_relaxed); }

  // Copies the completed manual result once, then clears it. Returns false when
  // no manual result is waiting.
  bool takeResult(UpgradeCheckResult& out);

  // Called by the poll task. Returns immediately when no request is pending;
  // otherwise blocks until the transport returns.
  void runPending();

  // Called by the poll task after each completed SSH metrics poll. The second
  // poll after boot requests one automatic upgrade-check round.
  void noteSshPollFinished();

  // Called periodically by the poll task. Starts an automatic round for every
  // enabled server with allowUpgradeCheck when the second-poll or local
  // midnight trigger is due. Leaves the regular poller alone while busy.
  void scheduleAutomatic();

  // Latest stored upgrade result for a server (manual or automatic). Returns
  // false when that server has not been checked yet.
  bool resultFor(const String& serverId, UpgradeCheckResult& out) const;

  // Progress of the automatic upgrade poll currently running, 0..1. Returns 0
  // when no automatic round is active.
  float progress() const;

 private:
  bool midnightTriggerDueLocked();

  IUpgradeChecker& checker_;
  ServerRegistry& registry_;

  mutable SemaphoreHandle_t mutex_ = nullptr;
  std::atomic<bool> busy_{false};

  bool pending_ = false;
  ServerConfig pendingServer_;
  uint16_t pendingTimeoutSec_ = 10;

  UpgradeCheckResult result_;
  bool resultReady_ = false;

  // Automatic round state. The queue is processed one server per runPending()
  // call so the poll task can show progress and yield between hosts.
  std::vector<ServerConfig> autoServers_;
  size_t autoIndex_ = 0;
  size_t autoDone_ = 0;
  uint16_t autoTimeoutSec_ = 10;
  bool autoActive_ = false;
  std::atomic<bool> autoInFlight_{false};
  std::atomic<uint16_t> autoDoneCount_{0};
  std::atomic<uint16_t> autoTotalCount_{0};

  // Automatic schedule state.
  uint8_t sshPollCount_ = 0;
  bool autoTriggerPending_ = false;
  int32_t lastMidnightDay_ = INT32_MIN;

  // Latest result per server id, shared with the TFT and the web UI.
  std::map<String, UpgradeCheckResult> results_;
};
