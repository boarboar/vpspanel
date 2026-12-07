#pragma once

#include <stdint.h>

// ---------------------------------------------------------------------------
// World clock / NTP
// ---------------------------------------------------------------------------
//
// The ESP32 internal RTC is kept in sync over SNTP. POSIX TZ strings invert
// the UTC offset, so GMT+3 is written as "UTC-3". The value below is the
// compile-time default; it can be overridden at runtime from the web UI
// (Servers -> Settings) and is persisted in NVS. Use a full POSIX rule such as
// "CET-1CEST,M3.5.0,M10.5.0/3" for daylight-saving zones. Override the default
// with -DVPSPANEL_TZ=\"...\".

#ifndef VPSPANEL_TZ
#define VPSPANEL_TZ "UTC-3"
#endif

#ifndef VPSPANEL_NTP_SERVER1
#define VPSPANEL_NTP_SERVER1 "pool.ntp.org"
#endif

#ifndef VPSPANEL_NTP_SERVER2
#define VPSPANEL_NTP_SERVER2 "time.google.com"
#endif

#ifndef VPSPANEL_NTP_SYNC_INTERVAL_MS
#define VPSPANEL_NTP_SYNC_INTERVAL_MS (60UL * 60UL * 1000UL)
#endif

constexpr uint32_t kVpspanelNtpSyncIntervalMs = VPSPANEL_NTP_SYNC_INTERVAL_MS;
