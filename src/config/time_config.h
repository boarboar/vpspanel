#pragma once

#include <stdint.h>

// ---------------------------------------------------------------------------
// World clock / NTP
// ---------------------------------------------------------------------------
//
// The ESP32 internal RTC is kept in sync over SNTP. POSIX TZ strings invert
// the UTC offset, so GMT+3 is written as "UTC-3". The default zone has a fixed
// offset and no daylight-saving transitions. Override these values with
// -DVPSPANEL_TZ=\"...\" and the matching build flags if another zone is needed.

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
