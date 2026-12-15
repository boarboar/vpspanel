#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>

#include "domain/IUpgradeChecker.h"
#include "domain/UpgradeCheck.h"

// Schedules one upgrade check at a time. The TFT task starts a check with
// request() and keeps rendering while the shared poll task runs it;
// takeResult() hands the finished result back exactly once.
class UpgradeCheckService {
 public:
  explicit UpgradeCheckService(IUpgradeChecker& checker) : checker_(checker) {}

  void begin();

  // Starts a check for the given server. Returns false when a check is already
  // pending or running, or when its previous result has not been collected yet.
  bool request(const ServerConfig& server, uint16_t timeoutSec);

  // True from the moment request() accepts the job until the worker stores the
  // finished result. Used to keep the regular SSH poller out of the way.
  bool isBusy() const { return busy_.load(std::memory_order_relaxed); }

  // Copies the completed result once, then clears it. Returns false when no
  // result is waiting.
  bool takeResult(UpgradeCheckResult& out);

  // Called by the poll task. Returns immediately when no request is pending;
  // otherwise blocks until the transport returns.
  void runPending();

 private:
  IUpgradeChecker& checker_;

  mutable SemaphoreHandle_t mutex_ = nullptr;
  std::atomic<bool> busy_{false};

  bool pending_ = false;
  ServerConfig pendingServer_;
  uint16_t pendingTimeoutSec_ = 10;

  UpgradeCheckResult result_;
  bool resultReady_ = false;
};
