#include "domain/MonitorService.h"

#include <set>

#include "domain/WorldTime.h"

namespace {

uint32_t markMillis() {
  const uint32_t now = millis();
  return now == 0 ? 1 : now;  // 0 is used as "never"
}

}  // namespace

MonitorService::MonitorService(ServerRegistry& registry, IMetricsProvider& provider,
                               IPingProvider& pingProvider)
    : registry_(registry), provider_(provider), pingProvider_(pingProvider) {}

void MonitorService::begin() {
  if (mutex_ == nullptr) {
    mutex_ = xSemaphoreCreateMutex();
  }
}

void MonitorService::setListener(Listener* listener) {
  listener_ = listener;
}

bool MonitorService::pollDue() {
  if (immediateRequest_.exchange(false)) return true;

  const uint32_t now = millis();
  if (lastCycleAtMs_ == 0) return true;

  const uint32_t intervalMs = static_cast<uint32_t>(registry_.settings().sshIntervalSec) * 1000UL;
  return (now - lastCycleAtMs_) >= intervalMs;
}

void MonitorService::requestPoll() {
  immediateRequest_.store(true);
}

bool MonitorService::isPolling() const {
  return polling_.load();
}

uint32_t MonitorService::lastCycleAtMs() const {
  return lastCycleAtMs_;
}

float MonitorService::pollProgress() const {
  if (!polling_.load()) return 0.0f;
  const uint16_t total = pollTotal_.load();
  if (total == 0) return 0.0f;
  return static_cast<float>(pollDone_.load()) / static_cast<float>(total);
}

bool MonitorService::pingDue() {
  if (immediatePingRequest_.exchange(false)) return true;

  const uint32_t now = millis();
  if (lastPingCycleAtMs_ == 0) return true;

  const uint32_t intervalMs = static_cast<uint32_t>(registry_.settings().pingIntervalSec) * 1000UL;
  return (now - lastPingCycleAtMs_) >= intervalMs;
}

void MonitorService::requestPing() {
  immediatePingRequest_.store(true);
}

bool MonitorService::isPinging() const {
  return pinging_.load();
}

uint32_t MonitorService::lastPingCycleAtMs() const {
  return lastPingCycleAtMs_;
}

void MonitorService::pollAll() {
  polling_.store(true);

  const std::vector<ServerConfig> servers = registry_.servers();
  const uint16_t timeoutSec = registry_.settings().sshTimeoutSec;
  const uint32_t cycleStart = millis();

  size_t enabledCount = 0;
  for (const auto& server : servers) {
    if (server.enabled) ++enabledCount;
  }
  pollTotal_.store(static_cast<uint16_t>(enabledCount));
  pollDone_.store(0);

  if (listener_) listener_->onCycleStarted(servers.size());

  size_t polled = 0;
  for (const auto& server : servers) {
    if (!server.enabled) continue;

    if (listener_) listener_->onPollStarted(server);

    const uint32_t started = millis();
    const MetricsFetchResult fetched = provider_.fetch(server, timeoutSec);
    ServerMetrics metrics = fetched.metrics;
    metrics.valid = true;
    metrics.polledAtMs = markMillis();
    metrics.durationMs = millis() - started;

    {
      Guard guard(mutex_);
      const auto previous = metrics_.find(server.id);
      metrics.totalPolls =
          previous == metrics_.end() ? 0 : previous->second.totalPolls;
      metrics.successfulPolls =
          previous == metrics_.end() ? 0 : previous->second.successfulPolls;
      if (metrics.totalPolls != UINT32_MAX) ++metrics.totalPolls;
      if (metrics.ok) {
        metrics.consecutiveFailures = 0;
        metrics.everSucceeded = true;
        if (metrics.successfulPolls != UINT32_MAX) ++metrics.successfulPolls;
      } else {
        metrics.everSucceeded =
            previous != metrics_.end() && previous->second.everSucceeded;
        const uint8_t failures =
            previous == metrics_.end() ? 0 : previous->second.consecutiveFailures;
        metrics.consecutiveFailures = failures < 255 ? failures + 1 : 255;
      }
      metrics_[server.id] = metrics;

      // Keep the last few raw outputs (or failures) for the TFT log screen.
      String text = metrics.ok ? fetched.output : metrics.error;
      text.replace('\r', ' ');
      text.replace('\n', ' ');
      if (text.length() == 0) {
        text = metrics.ok ? "(no output)" : "(unknown error)";
      } else if (text.length() > kPollLogTextMax) {
        text = text.substring(0, kPollLogTextMax - 3) + "...";
      }

      PollLog& log = pollLogs_[server.id];
      PollLogEntry& entry = log.entries[log.next];
      entry.atMs = metrics.polledAtMs;
      entry.worldTimeSec = WorldTime::now();
      entry.ok = metrics.ok;
      entry.text = text;
      log.next = static_cast<uint8_t>((log.next + 1) % kPollLogEntries);
      if (log.count < kPollLogEntries) ++log.count;
    }

    if (listener_) listener_->onPollFinished(server, metrics);
    ++polled;
    pollDone_.store(static_cast<uint16_t>(polled));

    // Let the network stack and the web server breathe between hosts.
    vTaskDelay(pdMS_TO_TICKS(20));
  }

  // Drop measurements of servers that were removed from the configuration.
  {
    std::set<String> knownIds;
    for (const auto& server : servers) knownIds.insert(server.id);

    Guard guard(mutex_);
    for (auto it = metrics_.begin(); it != metrics_.end();) {
      if (knownIds.count(it->first) == 0) {
        it = metrics_.erase(it);
      } else {
        ++it;
      }
    }
    for (auto it = pollLogs_.begin(); it != pollLogs_.end();) {
      if (knownIds.count(it->first) == 0) {
        it = pollLogs_.erase(it);
      } else {
        ++it;
      }
    }
  }

  lastCycleAtMs_ = markMillis();
  polling_.store(false);
  pollDone_.store(0);
  pollTotal_.store(0);

  if (listener_) listener_->onCycleFinished(polled, millis() - cycleStart);
}

void MonitorService::pingAll() {
  pinging_.store(true);

  const std::vector<ServerConfig> servers = registry_.servers();
  const uint32_t cycleStart = millis();

  if (listener_) listener_->onPingCycleStarted(servers.size());

  size_t polled = 0;
  for (const auto& server : servers) {
    if (!server.enabled) continue;

    PingResult ping = pingProvider_.ping(server);
    ping.valid = true;  // an attempt was made, even if the lookup itself failed
    ping.polledAtMs = markMillis();

    {
      Guard guard(mutex_);
      const auto previous = pings_.find(server.id);
      if (ping.reachable) {
        ping.consecutiveFailures = 0;
        ping.everReachable = true;
      } else {
        ping.everReachable =
            previous != pings_.end() && previous->second.everReachable;
        const uint8_t failures =
            previous == pings_.end() ? 0 : previous->second.consecutiveFailures;
        ping.consecutiveFailures = failures < 255 ? failures + 1 : 255;
      }

      RttWindow& window = rttWindows_[server.id];
      if (ping.reachable) window.add(ping.polledAtMs, ping.rttMs);
      ping.avgRtt1h = window.averageMs(ping.polledAtMs);

      pings_[server.id] = ping;
    }

    if (listener_) listener_->onPingFinished(server, ping);
    ++polled;

    // The ICMP probes are cheap, but yielding keeps the web server responsive.
    vTaskDelay(pdMS_TO_TICKS(20));
  }

  // Drop probes of servers that were removed from the configuration.
  {
    std::set<String> knownIds;
    for (const auto& server : servers) knownIds.insert(server.id);

    Guard guard(mutex_);
    for (auto it = pings_.begin(); it != pings_.end();) {
      if (knownIds.count(it->first) == 0) {
        it = pings_.erase(it);
      } else {
        ++it;
      }
    }
    for (auto it = rttWindows_.begin(); it != rttWindows_.end();) {
      if (knownIds.count(it->first) == 0) {
        it = rttWindows_.erase(it);
      } else {
        ++it;
      }
    }
  }

  lastPingCycleAtMs_ = markMillis();
  pinging_.store(false);

  if (listener_) listener_->onPingCycleFinished(polled, millis() - cycleStart);
}

std::vector<MonitorService::Snapshot> MonitorService::snapshots() const {
  const std::vector<ServerConfig> servers = registry_.servers();
  const uint32_t now = millis();
  std::vector<Snapshot> result;
  result.reserve(servers.size());

  Guard guard(mutex_);
  for (const auto& server : servers) {
    Snapshot snapshot;
    snapshot.server = server;

    auto metricsIt = metrics_.find(server.id);
    if (metricsIt != metrics_.end()) {
      snapshot.metrics = metricsIt->second;
    }

    auto pingIt = pings_.find(server.id);
    if (pingIt != pings_.end()) {
      snapshot.ping = pingIt->second;
    }

    // Recompute the window average at read time so it keeps sliding even when
    // no new probes arrive (Wi-Fi down, server paused, ...).
    auto windowIt = rttWindows_.find(server.id);
    if (windowIt != rttWindows_.end()) {
      snapshot.ping.avgRtt1h = windowIt->second.averageMs(now);
    }

    result.push_back(snapshot);
  }
  return result;
}

std::vector<MonitorService::PollLogEntry> MonitorService::pollLog(
    const String& serverId) const {
  std::vector<PollLogEntry> result;

  Guard guard(mutex_);
  const auto it = pollLogs_.find(serverId);
  if (it == pollLogs_.end() || it->second.count == 0) return result;

  result.reserve(it->second.count);
  for (size_t i = 0; i < it->second.count; ++i) {
    // Walk backwards from the newest slot so the TFT can render top-down.
    const size_t index =
        (it->second.next + kPollLogEntries - 1 - i) % kPollLogEntries;
    result.push_back(it->second.entries[index]);
  }
  return result;
}
