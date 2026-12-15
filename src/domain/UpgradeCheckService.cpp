#include "domain/UpgradeCheckService.h"

void UpgradeCheckService::begin() {
  if (mutex_ == nullptr) mutex_ = xSemaphoreCreateMutex();
}

bool UpgradeCheckService::request(const ServerConfig& server, uint16_t timeoutSec) {
  if (mutex_ == nullptr) return false;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool accepted = !pending_ && !busy_.load(std::memory_order_relaxed) &&
                        !resultReady_;
  if (accepted) {
    pendingServer_ = server;
    pendingTimeoutSec_ = timeoutSec;
    pending_ = true;
    busy_.store(true, std::memory_order_relaxed);
  }
  xSemaphoreGive(mutex_);

  return accepted;
}

bool UpgradeCheckService::takeResult(UpgradeCheckResult& out) {
  if (mutex_ == nullptr) return false;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ready = resultReady_;
  if (ready) {
    out = result_;
    result_ = UpgradeCheckResult{};
    resultReady_ = false;
  }
  xSemaphoreGive(mutex_);

  return ready;
}

void UpgradeCheckService::runPending() {
  if (mutex_ == nullptr) return;

  ServerConfig server;
  uint16_t timeoutSec = 10;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (!pending_) {
    xSemaphoreGive(mutex_);
    return;
  }
  server = pendingServer_;
  timeoutSec = pendingTimeoutSec_;
  pending_ = false;
  xSemaphoreGive(mutex_);

  UpgradeCheckResult result = checker_.check(server, timeoutSec);

  xSemaphoreTake(mutex_, portMAX_DELAY);
  result_ = result;
  resultReady_ = true;
  busy_.store(false, std::memory_order_relaxed);
  xSemaphoreGive(mutex_);
}
