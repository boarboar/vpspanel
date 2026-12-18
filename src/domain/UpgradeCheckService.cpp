#include "domain/UpgradeCheckService.h"

#include <ctime>
#include <set>

#include "domain/ServerRegistry.h"
#include "domain/WorldTime.h"

void UpgradeCheckService::begin() {
  if (mutex_ == nullptr) mutex_ = xSemaphoreCreateMutex();
}

bool UpgradeCheckService::request(const ServerConfig& server, uint16_t timeoutSec) {
  if (mutex_ == nullptr) return false;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool accepted = !pending_ && !autoActive_ &&
                        !busy_.load(std::memory_order_relaxed) && !resultReady_;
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
  bool manual = false;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (pending_) {
    manual = true;
    server = pendingServer_;
    timeoutSec = pendingTimeoutSec_;
    pending_ = false;
  } else if (autoActive_ && autoIndex_ < autoServers_.size()) {
    server = autoServers_[autoIndex_++];
    timeoutSec = autoTimeoutSec_;
    autoInFlight_.store(true, std::memory_order_relaxed);
  } else {
    xSemaphoreGive(mutex_);
    return;
  }
  xSemaphoreGive(mutex_);

  UpgradeCheckResult result = checker_.check(server, timeoutSec);

  xSemaphoreTake(mutex_, portMAX_DELAY);
  results_[server.id] = result;

  if (manual) {
    result_ = result;
    resultReady_ = true;
    busy_.store(false, std::memory_order_relaxed);
  } else {
    autoInFlight_.store(false, std::memory_order_relaxed);
    ++autoDone_;
    autoDoneCount_.store(static_cast<uint16_t>(autoDone_), std::memory_order_relaxed);
    if (autoIndex_ >= autoServers_.size()) {
      autoActive_ = false;
      autoServers_.clear();
      autoIndex_ = 0;
      autoDone_ = 0;
      autoDoneCount_.store(0, std::memory_order_relaxed);
      autoTotalCount_.store(0, std::memory_order_relaxed);
      busy_.store(false, std::memory_order_relaxed);
    }
  }
  xSemaphoreGive(mutex_);
}

void UpgradeCheckService::noteSshPollFinished() {
  if (mutex_ == nullptr) return;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (sshPollCount_ < 2) {
    ++sshPollCount_;
    if (sshPollCount_ == 2) autoTriggerPending_ = true;
  }
  xSemaphoreGive(mutex_);
}

bool UpgradeCheckService::midnightTriggerDueLocked() {
  const uint32_t epoch = WorldTime::now();
  if (epoch == 0) return false;

  const time_t when = static_cast<time_t>(epoch);
  struct tm local;
  if (localtime_r(&when, &local) == nullptr) return false;

  // tm_year counts from 1900 and tm_yday is 0..365, enough to identify a local
  // calendar day without any date formatting.
  const int32_t day = static_cast<int32_t>(local.tm_year) * 400 + local.tm_yday;
  if (lastMidnightDay_ == INT32_MIN) {
    lastMidnightDay_ = day;
    return false;
  }
  if (day != lastMidnightDay_) {
    lastMidnightDay_ = day;
    return true;
  }
  return false;
}

void UpgradeCheckService::scheduleAutomatic() {
  if (mutex_ == nullptr) return;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (pending_ || autoActive_ || busy_.load(std::memory_order_relaxed) || resultReady_) {
    xSemaphoreGive(mutex_);
    return;
  }

  bool due = autoTriggerPending_;
  if (midnightTriggerDueLocked()) due = true;
  if (!due) {
    xSemaphoreGive(mutex_);
    return;
  }
  autoTriggerPending_ = false;
  xSemaphoreGive(mutex_);

  const std::vector<ServerConfig> servers = registry_.servers();
  const uint16_t timeoutSec = registry_.settings().sshTimeoutSec;
  std::vector<ServerConfig> eligible;
  eligible.reserve(servers.size());
  for (const auto& server : servers) {
    if (server.enabled && server.allowUpgradeCheck) eligible.push_back(server);
  }

  xSemaphoreTake(mutex_, portMAX_DELAY);
  // A manual request may have slipped in while the registry was queried.
  if (pending_ || autoActive_ || busy_.load(std::memory_order_relaxed) || resultReady_) {
    autoTriggerPending_ = true;
    xSemaphoreGive(mutex_);
    return;
  }

  // Drop cached results for servers that were removed from the configuration.
  std::set<String> knownIds;
  for (const auto& server : servers) knownIds.insert(server.id);
  for (auto it = results_.begin(); it != results_.end();) {
    if (knownIds.count(it->first) == 0) {
      it = results_.erase(it);
    } else {
      ++it;
    }
  }

  if (eligible.empty()) {
    xSemaphoreGive(mutex_);
    return;
  }

  autoServers_ = std::move(eligible);
  autoIndex_ = 0;
  autoDone_ = 0;
  autoTimeoutSec_ = timeoutSec;
  autoActive_ = true;
  autoInFlight_.store(false, std::memory_order_relaxed);
  autoDoneCount_.store(0, std::memory_order_relaxed);
  autoTotalCount_.store(static_cast<uint16_t>(autoServers_.size()),
                        std::memory_order_relaxed);
  busy_.store(true, std::memory_order_relaxed);
  xSemaphoreGive(mutex_);
}

bool UpgradeCheckService::resultFor(const String& serverId,
                                    UpgradeCheckResult& out) const {
  if (mutex_ == nullptr) return false;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const auto it = results_.find(serverId);
  const bool found = it != results_.end();
  if (found) out = it->second;
  xSemaphoreGive(mutex_);
  return found;
}

float UpgradeCheckService::progress() const {
  const uint16_t total = autoTotalCount_.load(std::memory_order_relaxed);
  if (total == 0) return 0.0f;
  float done = static_cast<float>(autoDoneCount_.load(std::memory_order_relaxed));
  if (autoInFlight_.load(std::memory_order_relaxed)) done += 0.5f;
  const float fraction = done / static_cast<float>(total);
  return fraction > 1.0f ? 1.0f : fraction;
}
