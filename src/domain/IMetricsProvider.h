#pragma once

#include "domain/ServerConfig.h"
#include "domain/ServerMetrics.h"

// Result of one metrics fetch. The raw output is kept separate from the parsed
// metrics so the poll log can show what the host actually returned without
// retaining it for every server in the metrics map.
struct MetricsFetchResult {
  ServerMetrics metrics;
  String output;  // raw command output; empty when the fetch failed early
};

// Port for the actual metrics transport. The domain service only knows that
// something can fetch metrics for a server; it does not know about SSH.
class IMetricsProvider {
 public:
  virtual ~IMetricsProvider() = default;

  virtual MetricsFetchResult fetch(const ServerConfig& server, uint16_t timeoutSec) = 0;
};
