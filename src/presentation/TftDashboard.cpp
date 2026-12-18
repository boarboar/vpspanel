#include "presentation/TftDashboard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <set>

#if VPSPANEL_HAS_DISPLAY

#include <WiFi.h>

#include "config/build_info.h"
#include "config/input_config.h"
#include "domain/HealthStatus.h"
#include "domain/WorldTime.h"
#include "presentation/TftTheme.h"

// TFT_eSPI gets its pins from platformio.ini build_flags. These asserts fail
// the build if those flags drift from src/config/display_config.h, so the
// library and the dashboard can never silently use different pins.
static_assert(TFT_MISO == VPSPANEL_TFT_MISO, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_MOSI == VPSPANEL_TFT_MOSI, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_SCLK == VPSPANEL_TFT_SCLK, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_CS == VPSPANEL_TFT_CS, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_DC == VPSPANEL_TFT_DC, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_RST == VPSPANEL_TFT_RST, "TFT_eSPI pins do not match display_config.h");
static_assert(TFT_BL == VPSPANEL_TFT_BL, "TFT_eSPI backlight does not match display_config.h");
static_assert(TFT_WIDTH == 240 && TFT_HEIGHT == 320, "Expected a 240x320 ILI9341 panel");

namespace {

constexpr int kHeaderH = 24;
constexpr int kFooterY = 224;  // 16 px tall footer

// Six cards share the space between header and footer. The gauge titles are
// written inside the bars, so the card needs only the title row and the gauge
// row and all six fit on the 240 px tall panel.
constexpr int kCardX = 5;
constexpr int kCardW = 310;
constexpr int kCardH = 31;
constexpr int kCardGap = 2;
constexpr int kCardY0 = 27;

// Usage gauges inside a card, relative to its top-left corner. The gauge
// titles sit over the bars ("CPU: 5%"), which removes the separate label row.
constexpr int kCardTitleY = 2;
constexpr int kCardMetaY = 6;
constexpr int kCardBodyY = 18;
constexpr int kCardBodyH = kCardH - 20;
constexpr int kGaugeY = 19;
constexpr int kGaugeH = 10;
constexpr int kGaugeGap = 6;
constexpr int kGaugeCount = 3;
constexpr int kGaugeWidth =
    (kCardW - 20 - (kGaugeCount - 1) * kGaugeGap) / kGaugeCount;

// First row of a card: title on the left, then availability, the ping state and
// the SSH state. Ping and chip use font 1, which keeps nearly the full card
// width for the title while still fitting at the right edge. The ping state is
// left aligned at a fixed x so every value ("OK 12ms (14ms)", "OK", "DOWN", ...)
// lines up horizontally across cards. The wide ping field leaves room for the
// one hour average in round brackets after the current RTT.
constexpr int kCardPingX = kCardW - 174;
constexpr int kCardPingW = 110;
constexpr int kCardChipClearX = kCardW - 54;
constexpr int kCardChipClearW = 44;

// Header Wi-Fi signal icon: four bars growing from left to right. The icon is
// right-aligned with a small margin, and the status text stops just before it.
constexpr int kHeaderSignalLevels = 4;
constexpr int kHeaderSignalBarW = 3;
constexpr int kHeaderSignalBarGap = 2;
constexpr int kHeaderSignalW =
    kHeaderSignalLevels * kHeaderSignalBarW +
    (kHeaderSignalLevels - 1) * kHeaderSignalBarGap;
constexpr int kHeaderSignalX = kScreenW - 8 - kHeaderSignalW;
constexpr int kHeaderSignalBottomY = 19;
constexpr int kHeaderStatusClearX = kScreenW - 160;
constexpr int kHeaderStatusRightX = kHeaderSignalX - 6;

// Availability sits on the title row, right-aligned with the CPU gauge. The
// value alone is shown because the label would leave too little room for the
// server name; the colour and position identify it.
constexpr int kCardAvailabilityW = 26;
constexpr int kCardNameMaxWidth =
    kGaugeWidth - kCardAvailabilityW - 6;

static_assert(kGaugeY >= kCardTitleY + 17, "gauge labels must stay below the title row");
static_assert(kGaugeY + kGaugeH <= kCardH - 1, "usage gauges must fit inside a card");
static_assert(kCardBodyY + kCardBodyH <= kCardH - 1, "card body must fit inside a card");
static_assert(kCardNameMaxWidth >= 56, "the card title needs a usable width");
static_assert(kCardPingX + kCardPingW <= kCardChipClearX,
              "the ping field must not overlap the SSH chip");

// How often the panel contents are re-evaluated. Actual SPI traffic only
// happens for fields whose value or colour changed in the meantime.
constexpr uint32_t kRefreshMs = 1000;
constexpr uint32_t kPageMs = 7000;

// The detail screen carries a poll-age field that only changes once a second,
// so redrawing it faster than this is pointless.
constexpr uint32_t kDetailRefreshMs = 250;

// After closing the setup screen, keep the resumed splash visible for a moment
// even if the boot-time Wi-Fi attempt has already finished.
constexpr uint32_t kSplashResumeHoldMs = 2000;

// Detail screen layout: two compact identity lines (name with uptime and the
// endpoint, then availability/ping/average), three usage sections (CPU, memory,
// disk) and a two-column info section. The bottom row holds the
// Back/Log/Service actions.
constexpr int kDetailHeaderH = 28;
constexpr int kDetailIdentityY = 30;
constexpr int kDetailIdentityMaxWidth = 110;
constexpr int kDetailEndpointClearX = 177;
constexpr int kDetailEndpointClearW = 133;
constexpr int kDetailUptimeRight = kDetailEndpointClearX - 6;
constexpr int kDetailStatsY = 50;
constexpr int kDetailPingX = 88;
constexpr int kDetailPingMaxWidth = 74;
constexpr int kDetailPingClearX = 164;
constexpr int kDetailAvgRightX = 268;
constexpr int kDetailAvgClearX = 166;
constexpr int kDetailAvgClearW = kDetailAvgRightX - kDetailAvgClearX;
constexpr int kDetailChipClearX = 270;
constexpr int kDetailChipClearW = 40;
constexpr int kDetailIdentityDividerY = 64;
constexpr int kDetailCpuY = 66;
constexpr int kDetailMemY = 100;
constexpr int kDetailDiskY = 134;
constexpr int kDetailInfoY = 168;
constexpr int kDetailSectionH = 34;
constexpr int kDetailTitleDY = 2;
constexpr int kDetailValueDY = 10;
constexpr int kDetailBarX = 10;
constexpr int kDetailBarW = 300;
constexpr int kDetailBarH = 5;
constexpr int kDetailGaugeDY = 26;
constexpr int kDetailInfoLine1Y = 179;
constexpr int kDetailInfoLine2Y = 190;
constexpr int kDetailInfoColumn1End = 155;
constexpr int kDetailInfoColumn2X = 166;
constexpr int kDetailInfoColumn2End = kScreenW - 10;

// Bottom action row. It uses the same three-column button layout as the system
// menu rows: one highlighted item, moved with A/C and activated with B.
constexpr int kDetailButtonY = 208;
constexpr int kDetailButtonH = 22;
constexpr int kDetailButtonGap = 6;
constexpr int kDetailButtonCount = 3;
constexpr int kDetailButtonW =
    (kScreenW - 20 - (kDetailButtonCount - 1) * kDetailButtonGap) / kDetailButtonCount;

constexpr uint8_t kDetailButtonBack = 0;
constexpr uint8_t kDetailButtonLog = 1;
constexpr uint8_t kDetailButtonService = 2;
const char* const kDetailButtonLabels[kDetailButtonCount] = {"Back", "Log", "Service"};

static_assert(kDetailIdentityY + 16 <= kDetailStatsY,
              "the identity row must fit above the stats row");
static_assert(kDetailStatsY + 8 < kDetailIdentityDividerY,
              "the identity stats line must fit above the divider");
static_assert(kDetailInfoY + kDetailSectionH <= kDetailButtonY,
              "detail sections must fit above the action row");
static_assert(kDetailGaugeDY + kDetailBarH < kDetailSectionH, "detail bars must fit");
static_assert(kDetailInfoLine2Y + 8 <= kDetailButtonY, "detail info lines must fit");
static_assert(kDetailButtonY + kDetailButtonH <= kScreenH, "detail buttons must fit");

// Poll-log screen: a header with the server name, a scrollable list of poll
// entries and a footer with the button hints. Font 1 is used throughout so the
// raw command output stays readable.
constexpr int kLogHeaderH = 28;
constexpr int kLogFirstY = 30;
constexpr int kLogFooterY = 222;
constexpr int kLogLineH = 10;
constexpr int kLogVisibleLines = (kLogFooterY - kLogFirstY) / kLogLineH;
constexpr int kLogCharsPerLine = (kScreenW - 20) / 6;

static_assert(kLogVisibleLines >= 10, "the log screen needs a usable viewport");
static_assert(kLogCharsPerLine >= 20, "the log screen needs a usable line width");

// System menu layout: one full-width row per item, with the instructions in
// the footer.
constexpr int kMenuHeaderH = 28;
constexpr int kMenuX = 10;
constexpr int kMenuW = kScreenW - 20;
constexpr int kMenuFirstY = 38;
// Six rows must fit above the footer hint, so the row and gap are tighter than
// the old five-item layout.
constexpr int kMenuRowH = 24;
constexpr int kMenuGap = 4;
constexpr int kMenuFooterY = 218;

constexpr uint8_t kMenuBack = 0;
constexpr uint8_t kMenuInfo = 1;
constexpr uint8_t kMenuSettings = 2;
constexpr uint8_t kMenuPollNow = 3;
constexpr uint8_t kMenuReboot = 4;
constexpr uint8_t kMenuFactoryReset = 5;
constexpr uint8_t kMenuItemCount = 6;

const char* const kMenuLabels[kMenuItemCount] = {
    "Back", "Info", "Settings", "Poll now", "Reboot", "Factory reset"};

static_assert(kMenuFirstY + (kMenuItemCount - 1) * (kMenuRowH + kMenuGap) + kMenuRowH <=
                  kMenuFooterY - 10,
              "system menu items must fit above the footer");

// Factory-reset confirmation: a modal box drawn over the system menu.
constexpr int kResetDialogX = 16;
constexpr int kResetDialogY = 42;
constexpr int kResetDialogW = kScreenW - 32;
constexpr int kResetDialogH = 156;
constexpr int kResetDialogPad = 14;
constexpr int kResetTitleY = kResetDialogY + 12;
constexpr int kResetWarningY = kResetDialogY + 42;
constexpr int kResetWarningStep = 18;
constexpr int kResetButtonY = kResetDialogY + kResetDialogH - 40;
constexpr int kResetButtonH = 28;
constexpr int kResetButtonGap = 10;
constexpr int kResetButtonW =
    (kResetDialogW - 2 * kResetDialogPad - kResetButtonGap) / 2;

constexpr uint8_t kResetCancel = 0;
constexpr uint8_t kResetConfirm = 1;
constexpr uint8_t kResetButtonCount = 2;
const char* const kResetButtonLabels[kResetButtonCount] = {"Cancel", "Reset"};

static_assert(kResetWarningY + 2 * kResetWarningStep + 16 <= kResetButtonY,
              "factory-reset warning must fit above the buttons");
static_assert(kResetButtonY + kResetButtonH <= kResetDialogY + kResetDialogH,
              "factory-reset buttons must fit inside the dialog");

// Service menu: the same one-row-per-item layout as the system menu, with only
// two entries today.
constexpr int kServiceHeaderH = 28;
constexpr int kServiceX = 10;
constexpr int kServiceW = kScreenW - 20;
constexpr int kServiceFirstY = 38;
constexpr int kServiceRowH = 28;
constexpr int kServiceGap = 6;
constexpr int kServiceFooterY = 218;

constexpr uint8_t kServiceBack = 0;
constexpr uint8_t kServiceCheck = 1;
constexpr uint8_t kServiceItemCount = 2;
const char* const kServiceLabels[kServiceItemCount] = {"Back",
                                                       "Check for upgrades"};

static_assert(kServiceFirstY + (kServiceItemCount - 1) * (kServiceRowH + kServiceGap) +
                      kServiceRowH <= kServiceFooterY - 10,
              "service menu items must fit above the footer");

// Upgrade-check confirmation dialog, drawn over the service menu. The warning
// is word-wrapped manually because it is longer than the factory-reset text.
constexpr int kUpgradeDialogX = 12;
constexpr int kUpgradeDialogY = 28;
constexpr int kUpgradeDialogW = kScreenW - 24;
constexpr int kUpgradeDialogH = 184;
constexpr int kUpgradeDialogPad = 12;
constexpr int kUpgradeTitleY = kUpgradeDialogY + 10;
constexpr int kUpgradeWarningY = kUpgradeDialogY + 38;
constexpr int kUpgradeWarningStep = 11;
constexpr int kUpgradeNoteY = kUpgradeWarningY + 4 * kUpgradeWarningStep + 7;
constexpr int kUpgradeButtonY = kUpgradeDialogY + kUpgradeDialogH - 38;
constexpr int kUpgradeButtonH = 28;
constexpr int kUpgradeButtonGap = 10;
constexpr int kUpgradeButtonW =
    (kUpgradeDialogW - 2 * kUpgradeDialogPad - kUpgradeButtonGap) / 2;

constexpr uint8_t kUpgradeCancel = 0;
constexpr uint8_t kUpgradeProceed = 1;
constexpr uint8_t kUpgradeButtonCount = 2;
const char* const kUpgradeButtonLabels[kUpgradeButtonCount] = {"Cancel",
                                                               "Proceed"};

static_assert(kUpgradeNoteY + 10 <= kUpgradeButtonY,
              "upgrade warning and note must fit above the buttons");
static_assert(kUpgradeButtonY + kUpgradeButtonH <= kUpgradeDialogY + kUpgradeDialogH,
              "upgrade buttons must fit inside the dialog");

// System info screen: a label/value row per metric, with the back hint in the
// footer. Eleven rows fit between the header and the footer; the tighter row
// step keeps them on screen without moving to two columns.
constexpr int kInfoHeaderH = 28;
constexpr int kInfoRowX = 10;
constexpr int kInfoRowW = kScreenW - 20;
constexpr int kInfoFirstY = 30;
constexpr int kInfoRowH = 16;
constexpr int kInfoRowStep = 17;
constexpr int kInfoLabelW = 96;
constexpr int kInfoFooterY = 220;

static_assert(kInfoFirstY + (11 - 1) * kInfoRowStep + kInfoRowH <= kInfoFooterY,
              "system info rows must fit above the footer");

// Settings screen layout: one label/value row per setting, plus a Back row.
constexpr int kSettingsHeaderH = 28;
constexpr int kSettingsX = 10;
constexpr int kSettingsW = kScreenW - 20;
constexpr int kSettingsFirstY = 38;
constexpr int kSettingsRowH = 25;
constexpr int kSettingsGap = 4;
constexpr int kSettingsFooterY = 218;

constexpr uint8_t kSettingsWifi = 0;
constexpr uint8_t kSettingsSsh = 1;
constexpr uint8_t kSettingsSshTimeout = 2;
constexpr uint8_t kSettingsPing = 3;
constexpr uint8_t kSettingsTimezone = 4;
constexpr uint8_t kSettingsBack = 5;
constexpr uint8_t kSettingsRowCount = 6;

const char* const kSettingsLabels[kSettingsRowCount] = {
    "WiFi", "SSH poll", "SSH timeout", "Ping poll", "Timezone", "Back"};

static_assert(kSettingsFirstY + (kSettingsRowCount - 1) * (kSettingsRowH + kSettingsGap) +
                      kSettingsRowH <=
                  kSettingsFooterY - 4,
              "settings rows must fit above the footer");

// Timezone editing works with fixed UTC offsets in half-hour steps. The POSIX
// strings stored in AppSettings invert the sign (UTC+3 is "UTC-3"), so both the
// parser and the formatter take care of that.
constexpr int kTimezoneStepMin = 30;
constexpr int kTimezoneMinMin = -12 * 60;
constexpr int kTimezoneMaxMin = 14 * 60;

bool parseFixedTimezone(const String& tz, int& minutes) {
  String text = tz;
  text.trim();
  if (text.length() == 0) return false;

  int index = 0;
  if (text.startsWith("UTC")) {
    index = 3;
  } else if (text.startsWith("GMT")) {
    index = 3;
  } else {
    return false;
  }

  if (index >= static_cast<int>(text.length()) || text == "UTC0" || text == "GMT0") {
    minutes = 0;
    return true;
  }

  const char signChar = text[index++];
  if (signChar != '+' && signChar != '-') return false;
  // POSIX offsets are inverted: "UTC-3" is three hours east of UTC.
  const int sign = signChar == '-' ? 1 : -1;

  int hours = 0;
  int digits = 0;
  while (index < static_cast<int>(text.length()) && text[index] >= '0' &&
         text[index] <= '9') {
    hours = hours * 10 + (text[index] - '0');
    ++digits;
    ++index;
    if (digits > 2) return false;
  }
  if (digits == 0) return false;

  int mins = 0;
  if (index < static_cast<int>(text.length())) {
    if (text[index] != ':') return false;
    ++index;
    digits = 0;
    while (index < static_cast<int>(text.length()) && text[index] >= '0' &&
           text[index] <= '9') {
      mins = mins * 10 + (text[index] - '0');
      ++digits;
      ++index;
      if (digits > 2) return false;
    }
    if (digits == 0) return false;
  }
  if (index != static_cast<int>(text.length())) return false;
  if (mins >= 60) return false;

  const int total = sign * (hours * 60 + mins);
  if (total < kTimezoneMinMin || total > kTimezoneMaxMin) return false;

  minutes = total;
  return true;
}

String formatPosixTimezone(int minutes) {
  if (minutes == 0) return "UTC0";

  const bool east = minutes > 0;
  const int absolute = east ? minutes : -minutes;

  String tz = "UTC";
  tz += east ? '-' : '+';
  tz += String(absolute / 60);
  if (absolute % 60 != 0) {
    tz += ':';
    if (absolute % 60 < 10) tz += '0';
    tz += String(absolute % 60);
  }
  return tz;
}

String formatTimezoneLabel(const String& tz) {
  int minutes = 0;
  if (!parseFixedTimezone(tz, minutes)) return tz;

  if (minutes == 0) return "UTC";

  const bool east = minutes > 0;
  const int absolute = east ? minutes : -minutes;

  String label = "GMT";
  label += east ? '+' : '-';
  label += String(absolute / 60);
  if (absolute % 60 != 0) {
    label += ':';
    if (absolute % 60 < 10) label += '0';
    label += String(absolute % 60);
  }
  return label;
}

// Coarser steps for long polling intervals: reaching one hour in five-second
// increments would take hundreds of button presses.
int intervalStep(uint16_t value) {
  if (value < 60) return 5;
  if (value < 300) return 15;
  if (value < 600) return 30;
  return 60;
}

// Fine control near the lower timeout limit, coarser steps above it. The whole
// 2-60 s range is reachable with a reasonable number of button presses.
int timeoutStep(uint16_t value) {
  if (value < 10) return 1;
  if (value < 30) return 5;
  return 10;
}

int cardY(size_t slot) {
  return kCardY0 + static_cast<int>(slot) * (kCardH + kCardGap);
}

String fitText(const String& text, size_t maxChars) {
  if (text.length() <= maxChars) return text;
  if (maxChars <= 3) return text.substring(0, maxChars);
  return text.substring(0, maxChars - 3) + "...";
}

// Truncate `text` so that it fits into `maxWidth` pixels of `font`. Unlike
// fitText() this respects the proportional fonts, so long values never run
// into the neighbouring field.
String ellipsize(TFT_eSPI& tft, const String& text, uint8_t font, int maxWidth) {
  if (maxWidth <= 0) return String();
  if (tft.textWidth(text, font) <= maxWidth) return text;

  String truncated = text;
  while (truncated.length() > 0 && tft.textWidth(truncated + "...", font) > maxWidth) {
    truncated.remove(truncated.length() - 1);
  }
  return truncated.length() > 0 ? truncated + "..." : String();
}

void drawBar(TFT_eSPI& tft, int x, int y, int width, int height, float percent,
             uint16_t color) {
  tft.fillRect(x, y, width, height, kPanel2);
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  const int filled = static_cast<int>((width * percent) / 100.0f + 0.5f);
  if (filled > 0) tft.fillRect(x, y, filled, height, color);
}

// Font 1 word wrap, used for SSH error messages.
void drawWrapped(TFT_eSPI& tft, const String& text, int x, int y, int maxX, int maxLines,
                 uint16_t color, uint16_t background) {
  const int maxChars = (maxX - x) / 6;
  if (maxChars < 8 || maxLines < 1) return;

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(color, background);

  String line;
  int lines = 0;
  int start = 0;

  while (start <= static_cast<int>(text.length()) && lines < maxLines) {
    const int space = text.indexOf(' ', start);
    const String word = space < 0 ? text.substring(start) : text.substring(start, space);
    const String candidate = line.length() > 0 ? line + " " + word : word;

    if (candidate.length() > static_cast<size_t>(maxChars) && line.length() > 0) {
      tft.drawString(fitText(line, maxChars), x, y + lines * 10, 1);
      ++lines;
      line = word;
    } else {
      line = candidate;
    }

    if (space < 0) break;
    start = space + 1;
  }

  if (lines < maxLines && line.length() > 0) {
    tft.drawString(fitText(line, maxChars), x, y + lines * 10, 1);
  }
}

float usagePercent(float used, float total) {
  if (isnan(used) || isnan(total) || total <= 0) return NAN;
  return 100.0f * used / total;
}

// Rounded CPU/memory/disk percentages for the three card gauges. -1 means the
// metric has no data and the gauge is drawn as "n/a".
void gaugePercents(const ServerMetrics& metrics, int out[kGaugeCount]) {
  const float values[kGaugeCount] = {
      metrics.cpuPercent,
      usagePercent(metrics.memUsedMb, metrics.memTotalMb),
      usagePercent(metrics.diskUsedMb, metrics.diskTotalMb),
  };
  for (int i = 0; i < kGaugeCount; ++i) {
    int percent = -1;
    if (!isnan(values[i])) {
      percent = static_cast<int>(lroundf(values[i]));
      if (percent < 0) percent = 0;
      if (percent > 100) percent = 100;
    }
    out[i] = percent;
  }
}

// Disk volumes are shown in GB once they reach 1 GiB; smaller ones stay in MB.
String formatDiskUsage(float usedMb, float totalMb) {
  const float percent = usagePercent(usedMb, totalMb);
  if (isnan(percent)) return "n/a";

  String text;
  if (totalMb >= 1024.0f) {
    text = String(usedMb / 1024.0f, 1) + "/" + String(totalMb / 1024.0f, 1) + " GB";
  } else {
    text = String(static_cast<int>(lroundf(usedMb))) + "/" +
           String(static_cast<int>(lroundf(totalMb))) + " MB";
  }
  return text + " (" + String(static_cast<int>(lroundf(percent))) + "%)";
}

String formatUptime(float seconds) {
  if (isnan(seconds) || seconds < 0) return "n/a";

  const uint32_t total = static_cast<uint32_t>(seconds + 0.5f);
  const uint32_t days = total / 86400;
  const uint32_t hours = (total % 86400) / 3600;
  const uint32_t minutes = (total % 3600) / 60;
  const uint32_t secs = total % 60;

  if (days > 0) return String(days) + "d " + String(hours) + "h";
  if (hours > 0) return String(hours) + "h " + String(minutes) + "m";
  if (minutes > 0) return String(minutes) + "m " + String(secs) + "s";
  return String(secs) + "s";
}

// Poll timestamps stay relative to boot even when world time is available, so
// the log remains meaningful before the first NTP sync. "T+HH:MM:SS" makes the
// reference point explicit without needing a date.
String formatLogTime(uint32_t atMs) {
  const uint32_t total = atMs / 1000;
  const unsigned long hours = total / 3600;
  const unsigned long minutes = (total % 3600) / 60;
  const unsigned long seconds = total % 60;

  char buffer[24];
  snprintf(buffer, sizeof(buffer), "T+%02lu:%02lu:%02lu", hours, minutes, seconds);
  return String(buffer);
}

// Local wall-clock time from the internal RTC, kept in sync by SNTP. Before the
// first successful sync the RTC is at the epoch, so show placeholders instead
// of a plausible-looking 1970 time.
String formatClockTime(uint32_t epochSec) {
  if (!WorldTime::isValid(epochSec)) return "--:--:--";

  const time_t when = static_cast<time_t>(epochSec);
  struct tm local;
  if (localtime_r(&when, &local) == nullptr) return "--:--:--";

  char buffer[12];
  snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", local.tm_hour, local.tm_min,
           local.tm_sec);
  return String(buffer);
}

String formatClockTime() { return formatClockTime(WorldTime::now()); }

// Current Wi-Fi signal strength. WiFi.RSSI() is only meaningful while the
// station is associated, so show a placeholder instead of a stale reading.
String formatWifiSignal() {
  if (WiFi.status() != WL_CONNECTED) return "n/a";
  return String(WiFi.RSSI()) + " dBm";
}

// Map the station RSSI to the four header icon levels: 1 = weak, 4 = excellent.
int wifiSignalLevel(int rssi) {
  if (rssi >= -60) return 4;
  if (rssi >= -70) return 3;
  if (rssi >= -80) return 2;
  return 1;
}

// __DATE__ is "Mmm dd yyyy" with the day space-padded ("Dec  7 2026"). Collapse
// the padding so the value fits comfortably next to its label.
String formatBuildDate() {
  String date = VPSPANEL_BUILD_DATE;
  date.replace("  ", " ");
  return date;
}

// Word-wrap a log message into font-1 lines. Newlines are flattened first
// because each poll entry is rendered as a single block of text.
void appendWrappedLines(const String& text, int maxChars, std::vector<String>& out) {
  if (maxChars < 1) return;

  String normalized = text;
  normalized.replace('\r', ' ');
  normalized.replace('\n', ' ');
  normalized.replace('\t', ' ');

  String line;
  int start = 0;
  while (start <= static_cast<int>(normalized.length())) {
    const int space = normalized.indexOf(' ', start);
    String word = space < 0 ? normalized.substring(start) : normalized.substring(start, space);

    // A single token longer than the line (e.g. a URL or a long error) is
    // split into chunks instead of overflowing the panel.
    while (static_cast<int>(word.length()) > maxChars) {
      if (line.length() > 0) {
        out.push_back(line);
        line = "";
      }
      out.push_back(word.substring(0, maxChars));
      word = word.substring(maxChars);
    }

    const String candidate = line.length() > 0 ? line + " " + word : word;
    if (static_cast<int>(candidate.length()) > maxChars && line.length() > 0) {
      out.push_back(line);
      line = word;
    } else {
      line = candidate;
    }

    if (space < 0) break;
    start = space + 1;
  }

  if (line.length() > 0) out.push_back(line);
  if (out.empty()) out.push_back("");
}

// Round trip time in whole milliseconds (the lwIP ping session reports
// millisecond resolution).
String formatRtt(float rttMs) {
  if (isnan(rttMs) || rttMs < 0) return "--";
  return String(static_cast<int>(lroundf(rttMs)));
}

// Human-readable byte count for the system info screen.
String formatBytes(uint32_t bytes) {
  if (bytes >= 1024UL * 1024UL) {
    return String(bytes / (1024.0f * 1024.0f), 1) + " MB";
  }
  if (bytes >= 1024UL) return String(bytes / 1024.0f, 1) + " KB";
  return String(bytes) + " B";
}

// Availability is shown in three coarse bands: red below 50%, yellow from 50%
// to 95% and green above 95%. Without any completed poll there is no value.
uint16_t availabilityColor(float percent) {
  if (isnan(percent)) return kMuted;
  // Use the same rounded value that is printed, so a displayed "95%" is never
  // painted green and a displayed "50%" is never painted red.
  const int rounded = static_cast<int>(lroundf(percent));
  if (rounded < 50) return kErr;
  if (rounded > 95) return kOk;
  return kYellow;
}

String formatAvailability(float percent) {
  if (isnan(percent)) return "n/a";
  return String(static_cast<int>(lroundf(percent))) + "%";
}

// Colour of a health level. The first two failed attempts keep the OK label
// but turn yellow and then orange; only the third one becomes red.
uint16_t healthColor(HealthLevel level) {
  switch (level) {
    case HealthLevel::Ok: return kOk;
    case HealthLevel::Warn1: return kYellow;
    case HealthLevel::Warn2: return kOrange;
    case HealthLevel::Error: return kErr;
    case HealthLevel::Paused:
    case HealthLevel::Waiting:
    case HealthLevel::Unavailable:
    default: return kMuted;
  }
}

// SSH state chip label: the first two failures still count as OK.
const char* sshLabel(HealthLevel level) {
  switch (level) {
    case HealthLevel::Paused: return "PAUSED";
    case HealthLevel::Error: return "ERROR";
    case HealthLevel::Waiting: return "WAIT";
    case HealthLevel::Unavailable: return "n/a";
    case HealthLevel::Ok:
    case HealthLevel::Warn1:
    case HealthLevel::Warn2:
    default: return "OK";
  }
}

// Compact first-row form: "OK 12ms (14ms)", "DOWN", "..." while waiting, "n/a"
// when the server is paused. During the first two failures the last known state
// is still "OK", only its colour changes. The value in round brackets is the
// rolling one hour average RTT.
void formatPingShort(const PingResult& ping, bool enabled, String& text, uint16_t& color) {
  const HealthLevel level = healthLevel(enabled, ping.valid, ping.reachable,
                                        ping.everReachable, ping.consecutiveFailures);
  switch (level) {
    case HealthLevel::Paused: text = "n/a"; break;
    case HealthLevel::Waiting: text = "..."; break;
    case HealthLevel::Unavailable: text = "n/a"; break;
    case HealthLevel::Ok: text = "OK " + formatRtt(ping.rttMs) + "ms"; break;
    case HealthLevel::Warn1:
    case HealthLevel::Warn2: text = "OK"; break;
    case HealthLevel::Error: text = "DOWN"; break;
  }
  color = healthColor(level);

  // Only meaningful states show the historical average; paused/waiting hosts
  // have nothing to average yet.
  const bool showAverage =
      !isnan(ping.avgRtt1h) &&
      (level == HealthLevel::Ok || level == HealthLevel::Warn1 ||
       level == HealthLevel::Warn2 || level == HealthLevel::Error);
  if (showAverage) {
    text += " (" + formatRtt(ping.avgRtt1h) + "ms)";
  }
}

// Detail-section form: "PING 12 ms", "PING DOWN", ...
void formatPingLong(const PingResult& ping, bool enabled, String& text, uint16_t& color) {
  const HealthLevel level = healthLevel(enabled, ping.valid, ping.reachable,
                                        ping.everReachable, ping.consecutiveFailures);
  switch (level) {
    case HealthLevel::Paused: text = "PING n/a"; break;
    case HealthLevel::Waiting: text = "PING ..."; break;
    case HealthLevel::Unavailable: text = "PING n/a"; break;
    case HealthLevel::Ok: text = "PING " + formatRtt(ping.rttMs) + " ms"; break;
    case HealthLevel::Warn1:
    case HealthLevel::Warn2: text = "PING OK"; break;
    case HealthLevel::Error: text = "PING DOWN"; break;
  }
  color = healthColor(level);
}

// Gauge fills are a little deeper than kErr/kOk so the white percentage text
// stays legible on both the used (red) and the free (green) part.
constexpr uint16_t kGaugeUsed = rgb565(206, 61, 61);
constexpr uint16_t kGaugeFree = rgb565(30, 145, 92);

// Four-bar Wi-Fi signal icon in the header. Level 0 (offline) paints all bars
// as inactive; otherwise the first `level` bars are coloured by quality.
void drawWifiSignalIcon(TFT_eSPI& tft, int level, bool online) {
  static const int kBarHeights[kHeaderSignalLevels] = {4, 7, 10, 13};

  uint16_t activeColor = kOk;
  if (level <= 1) {
    activeColor = kErr;
  } else if (level == 2) {
    activeColor = kWarn;
  }

  // Clear the whole icon area first so a falling signal level removes the
  // bars that are no longer lit.
  tft.fillRect(kHeaderSignalX, kHeaderSignalBottomY - kBarHeights[kHeaderSignalLevels - 1],
               kHeaderSignalW, kBarHeights[kHeaderSignalLevels - 1], kPanel);

  for (int i = 0; i < kHeaderSignalLevels; ++i) {
    const int barX = kHeaderSignalX + i * (kHeaderSignalBarW + kHeaderSignalBarGap);
    const int barH = kBarHeights[i];
    const bool active = online && i < level;
    tft.fillRect(barX, kHeaderSignalBottomY - barH, kHeaderSignalBarW, barH,
                 active ? activeColor : kLine);
  }
}

// A pill-shaped usage gauge: the green track is the free part and the red
// overlay is the used part. The title and percentage are written on top in
// white ("CPU: 5%"), so they stay readable over either colour. `percent` < 0
// means "no data". `dim` keeps the gauge in place while a host is merely
// suspect (one or two failed SSH polls), so the warning-coloured state chip
// stays the strongest signal.
void drawUsageGauge(TFT_eSPI& tft, int x, int y, int width, int height, const char* label,
                    int percent, bool dim) {
  const int radius = height / 2;

  const uint16_t textColor = dim ? kMuted : kText;
  const uint16_t freeColor = dim ? dimRgb565(kGaugeFree) : kGaugeFree;
  const uint16_t usedColor = dim ? dimRgb565(kGaugeUsed) : kGaugeUsed;

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(textColor);

  const String prefix = String(label) + ": ";

  if (percent < 0) {
    tft.fillRoundRect(x, y, width, height, radius, kPanel2);
    tft.drawRoundRect(x, y, width, height, radius, kLine);
    tft.drawString(prefix + "n/a", x + width / 2, y + height / 2, 1);
    tft.setTextDatum(TL_DATUM);
    return;
  }

  tft.fillRoundRect(x, y, width, height, radius, freeColor);

  const int used = (width * percent + 50) / 100;
  if (used > 0) {
    // Round the used part on both ends so it reads as a gauge rather than a
    // rectangle glued onto the green track.
    const int usedRadius = used < height ? used / 2 : radius;
    tft.fillRoundRect(x, y, used, height, usedRadius, usedColor);
  }

  tft.drawRoundRect(x, y, width, height, radius, kLine);
  tft.drawString(prefix + String(percent) + "%", x + width / 2, y + height / 2, 1);
  tft.setTextDatum(TL_DATUM);
}

}  // namespace

TftDashboard::TftDashboard(MonitorService& monitor, ServerRegistry& registry,
                           UpgradeCheckService& upgradeService)
    : tft_(),
      monitor_(monitor),
      registry_(registry),
      upgradeService_(upgradeService),
      setupDialog_(tft_) {}

void TftDashboard::begin(const String& wifiSsid, const String& wifiPassword) {
  tft_.init();
  tft_.setRotation(VPSPANEL_TFT_ROTATION);

  buttons_.begin();

  wifiSsid_ = wifiSsid;
  wifiPassword_ = wifiPassword;
  view_ = View::Splash;
  setupDialog_.close();

  drawSplash(wifiSsid_);

  initialized_ = true;
  lastPageMs_ = millis();
}

void TftDashboard::finishBoot() {
  bootFinished_ = true;
}

void TftDashboard::openSetupForBoot() {
  if (view_ == View::Setup) return;
  openSetup();
  Serial.println(F("WiFi setup: opened at boot"));
}

void TftDashboard::update() {
  if (!initialized_) return;

  const uint32_t now = millis();

  // Buttons must be serviced even when the incremental renderer decides that
  // there is nothing to redraw.
  handleButtons(now);

  if (view_ == View::Dashboard && selecting_ &&
      (now - lastSelectionActivityMs_) >= VPSPANEL_SELECTION_TIMEOUT_MS) {
    exitSelection(now);
  }

  // The setup dialog has no live data; it redraws itself only when its
  // selection changes.
  if (view_ == View::Setup) {
    setupDialog_.update();
    return;
  }

  // The factory-reset confirmation is a modal box over the system menu. Only
  // the two buttons are repainted when the selection moves.
  if (view_ == View::FactoryResetConfirm) {
    if (!factoryResetDrawn_) {
      if (!menuDrawn_) {
        drawSystemMenu();
        menuDrawn_ = true;
        menuDrawnSelection_ = menuSelection_;
      }
      drawFactoryResetConfirm();
      factoryResetDrawn_ = true;
      factoryResetDrawnSelection_ = factoryResetSelection_;
    } else if (factoryResetSelection_ != factoryResetDrawnSelection_) {
      drawFactoryResetButton(factoryResetDrawnSelection_, false);
      drawFactoryResetButton(factoryResetSelection_, true);
      factoryResetDrawnSelection_ = factoryResetSelection_;
    }
    return;
  }

  // Service menu, opened from a server's detail screen. It reuses the system
  // menu row style but keeps its own state so Back returns to Detail.
  if (view_ == View::ServiceMenu) {
    if (!serviceFrameDrawn_) {
      drawServiceMenu();
      serviceFrameDrawn_ = true;
      serviceDrawnSelection_ = serviceSelection_;
    } else if (serviceSelection_ != serviceDrawnSelection_) {
      drawServiceMenuRow(serviceDrawnSelection_);
      drawServiceMenuRow(serviceSelection_);
      serviceDrawnSelection_ = serviceSelection_;
    }
    return;
  }

  // The upgrade warning is a modal over the service menu.
  if (view_ == View::UpgradeConfirm) {
    if (!serviceFrameDrawn_) {
      drawServiceMenu();
      serviceFrameDrawn_ = true;
      serviceDrawnSelection_ = serviceSelection_;
    }

    if (!upgradeDialogDrawn_) {
      drawUpgradeConfirm();
      upgradeDialogDrawn_ = true;
      upgradeDialogDrawnSelection_ = upgradeDialogSelection_;
    } else if (upgradeDialogSelection_ != upgradeDialogDrawnSelection_) {
      drawUpgradeConfirmButton(upgradeDialogDrawnSelection_, false);
      drawUpgradeConfirmButton(upgradeDialogSelection_, true);
      upgradeDialogDrawnSelection_ = upgradeDialogSelection_;
    }
    return;
  }

  // The check runs on the shared SSH task. Animate the elapsed time while it
  // is pending, then switch to the one-shot result screen.
  if (view_ == View::UpgradeChecking) {
    UpgradeCheckResult result;
    if (!upgradeService_.takeResult(result)) {
      if (!upgradeProgressFrameDrawn_) {
        drawUpgradeProgressFrame();
        upgradeProgressFrameDrawn_ = true;
        upgradeProgressDrawnMs_ = 0;
      }
      if ((now - upgradeProgressDrawnMs_) >= 500) {
        renderUpgradeProgress(now);
        upgradeProgressDrawnMs_ = now;
      }
      return;
    }

    upgradeResult_ = result;
    view_ = View::UpgradeResult;
    upgradeResultDrawn_ = false;
    Serial.printf("Service: upgrade check finished (%s, %lu packages, linux=%s)\n",
                  upgradeResult_.status == UpgradeCheckResult::Status::Ok ? "ok"
                                                                         : "failed",
                  static_cast<unsigned long>(upgradeResult_.packageCount),
                  upgradeResult_.linuxImage ? "yes" : "no");
  }

  if (view_ == View::UpgradeResult) {
    if (!upgradeResultDrawn_) {
      drawUpgradeResult();
      upgradeResultDrawn_ = true;
    }
    return;
  }

  // The system menu is static apart from its selection highlight. Only the
  // deselected and newly selected rows are repainted when the selection moves;
  // the header, the other rows and the footer are left untouched.
  if (view_ == View::SystemMenu) {
    if (!menuDrawn_) {
      drawSystemMenu();
      menuDrawn_ = true;
      menuDrawnSelection_ = menuSelection_;
    } else if (menuSelection_ != menuDrawnSelection_) {
      drawSystemMenuRow(menuDrawnSelection_);
      drawSystemMenuRow(menuSelection_);
      menuDrawnSelection_ = menuSelection_;
    }
    return;
  }

  // The system info values only change slowly; refresh once per second.
  if (view_ == View::SystemInfo) {
    if (!infoFrameDrawn_) {
      drawSystemInfoFrame();
      infoFrameDrawn_ = true;
      lastInfoRefreshMs_ = now;
    } else if ((now - lastInfoRefreshMs_) < kRefreshMs) {
      return;
    }
    renderSystemInfo();
    lastInfoRefreshMs_ = now;
    return;
  }

  // Settings screen: repaint only the changed row and the footer hint.
  if (view_ == View::Settings) {
    if (!settingsFrameDrawn_) {
      drawSettingsScreen();
      settingsFrameDrawn_ = true;
      settingsDrawnSelection_ = settingsSelection_;
      settingsDrawnEditing_ = settingsEditing_;
      settingsRowDirty_ = false;
      settingsFooterDirty_ = false;
      return;
    }

    if (settingsSelection_ != settingsDrawnSelection_) {
      const uint8_t previous = settingsDrawnSelection_;
      settingsDrawnSelection_ = settingsSelection_;
      drawSettingsRow(previous);
      drawSettingsRow(settingsSelection_);
    } else if (settingsRowDirty_) {
      drawSettingsRow(settingsSelection_);
      settingsRowDirty_ = false;
    }

    if (settingsEditing_ != settingsDrawnEditing_ || settingsFooterDirty_) {
      drawSettingsFooter();
      settingsDrawnEditing_ = settingsEditing_;
      settingsFooterDirty_ = false;
    }
    return;
  }

  // The poll log is a snapshot of the last few SSH polls. Redraw it only on
  // open, on scroll and when a new poll cycle completes.
  if (view_ == View::Log) {
    ServerConfig server;
    if (!registry_.find(detailId_, server)) {
      closeLog();
      return;
    }

    if (!logFrameDrawn_) {
      drawLogFrame();
      logFrameDrawn_ = true;
      logScroll_ = 0;
      logCycleSeenMs_ = monitor_.lastCycleAtMs();
      renderLog();
    } else {
      const uint32_t cycle = monitor_.lastCycleAtMs();
      if (cycle != logCycleSeenMs_) {
        logCycleSeenMs_ = cycle;
        renderLog();
      }
    }
    return;
  }

  if (view_ == View::Splash) {
    // The splash stays visible while the station associates, which is also the
    // only time A opens the Wi-Fi setup screen.
    if (!bootFinished_) return;
    if (static_cast<int32_t>(now - splashHoldUntilMs_) < 0) return;
    view_ = View::Dashboard;
  }

  if (view_ == View::Detail) {
    // Only the poll-age field changes, and only once a second, so there is no
    // point redrawing the detail screen on every update() call.
    if (detail_.frameDrawn && (now - lastRenderMs_) < kDetailRefreshMs) return;

    const std::vector<MonitorService::Snapshot> snapshots = visibleSnapshots();
    const MonitorService::Snapshot* detail = nullptr;
    for (const auto& snapshot : snapshots) {
      if (snapshot.server.id == detailId_) {
        detail = &snapshot;
        break;
      }
    }

    if (detail == nullptr) {
      // The server disappeared from the configuration while its page was up.
      closeDetail(now);
    } else {
      if (!detail_.frameDrawn) {
        drawDetailFrame();
        detail_.frameDrawn = true;
      }
      renderDetail(*detail);
      lastRenderMs_ = now;
      return;
    }
  }

  const uint32_t cycle = monitor_.lastCycleAtMs();
  const bool newCycle = cycle != lastCycleSeenMs_;
  const bool forced = forceRender_;
  forceRender_ = false;

  if (hasRendered_ && !newCycle && !forced && (now - lastRenderMs_) < kRefreshMs) return;
  lastCycleSeenMs_ = cycle;

  const std::vector<MonitorService::Snapshot> snapshots = visibleSnapshots();
  size_t pages = snapshots.empty()
                     ? 1
                     : (snapshots.size() + kServersPerPage - 1) / kServersPerPage;

  if (snapshots.empty()) {
    if (selecting_) exitSelection(now);
  } else if (selecting_) {
    // The selection may point past the end after a server was removed. The
    // selected card also decides which page is visible while selecting, so
    // the move buttons can move across page boundaries.
    if (selectedIndex_ >= snapshots.size()) selectedIndex_ = snapshots.size() - 1;
    page_ = selectedIndex_ / kServersPerPage;
  }

  // Automatic paging is suspended while a card is selected; the user drives
  // the page with the move buttons instead.
  if (!selecting_ && pages > 1 && hasRendered_ && (now - lastPageMs_) >= kPageMs) {
    page_ = (page_ + 1) % pages;
    lastPageMs_ = now;
  }
  if (page_ >= pages) page_ = 0;

  if (!hasRendered_) {
    // Only the splash screen has to be erased; after that the dashboard is
    // updated field by field.
    tft_.fillScreen(kBg);
  }

  renderDashboard(snapshots, pages);

  lastRenderMs_ = now;
  if (!hasRendered_) {
    hasRendered_ = true;
    lastPageMs_ = now;
  }
}

void TftDashboard::drawSplash(const String& wifiSsid) {
  // The splash is also redrawn when the setup screen closes, so it must clear
  // the whole panel instead of drawing over the setup widgets.
  tft_.fillScreen(kBg);

  tft_.setTextDatum(MC_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("VPS MONITOR", kScreenW / 2, kScreenH / 2 - 40, 4);

  // Tell the user which network the device is about to join; the panel stays
  // on this screen until the first dashboard render.
  const String label = "Wi-Fi: " + wifiSsid;
  tft_.setTextColor(kText, kBg);
  tft_.drawString(ellipsize(tft_, label, 2, kScreenW - 20), kScreenW / 2,
                  kScreenH / 2 + 6, 2);

  const bool online = WiFi.status() == WL_CONNECTED;
  tft_.setTextColor(online ? kOk : kMuted, kBg);
  tft_.drawString(online ? "connected" : "connecting...", kScreenW / 2,
                  kScreenH / 2 + 32, 1);

  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("press A to setup WiFi", kScreenW / 2, kScreenH - 18, 1);
}

std::vector<MonitorService::Snapshot> TftDashboard::visibleSnapshots() const {
  std::vector<MonitorService::Snapshot> snapshots = monitor_.snapshots();
  snapshots.erase(std::remove_if(snapshots.begin(), snapshots.end(),
                                 [](const MonitorService::Snapshot& snapshot) {
                                   return !snapshot.server.enabled;
                                 }),
                  snapshots.end());
  return snapshots;
}

void TftDashboard::renderDashboard(const std::vector<MonitorService::Snapshot>& snapshots,
                                   size_t pages) {
  static_assert(kCardY0 + static_cast<int>(kServersPerPage) * kCardH +
                        (static_cast<int>(kServersPerPage) - 1) * kCardGap <= kFooterY,
                "server cards must fit between the header and the footer");

  // Capture the newest good gauges before rendering. This covers servers on
  // other pages too, so a page switch never loses the last known values.
  rememberGoodGauges();

  tft_.startWrite();

  ensureChrome();
  updateHeader();
  updateFooter(pages);

  if (snapshots.empty()) {
    // The cards are replaced by one tall card; make sure they are redrawn from
    // scratch once data shows up again.
    for (auto& card : cards_) {
      if (card.drawn || card.blank) card = CardCache{};
    }
    drawEmptyCard();
    tft_.endWrite();
    return;
  }

  if (emptyDrawn_) {
    // Leaving the empty state: the space between the two cards belonged to the
    // single tall card and must go back to the screen background.
    tft_.fillRect(0, kHeaderH, kScreenW, kFooterY - kHeaderH, kBg);
    emptyDrawn_ = false;
    for (auto& card : cards_) card = CardCache{};
  }

  const size_t first = page_ * kServersPerPage;
  for (size_t slot = 0; slot < kServersPerPage; ++slot) {
    const size_t index = first + slot;
    if (index < snapshots.size()) {
      renderCard(snapshots[index], slot, selecting_ && index == selectedIndex_);
    } else {
      CardCache& card = cards_[slot];
      if (!card.blank) {
        tft_.fillRoundRect(kCardX, cardY(slot), kCardW, kCardH, 8, kBg);
        card = CardCache{};
        card.blank = true;
      }
    }
  }

  tft_.endWrite();
}

void TftDashboard::ensureChrome() {
  if (chromeDrawn_) return;

  tft_.fillRect(0, 0, kScreenW, kHeaderH, kPanel);
  tft_.fillRect(0, kFooterY, kScreenW, kScreenH - kFooterY, kPanel);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kPanel);
  tft_.drawString("VPS MONITOR", 8, 4, 2);

  headerRight_.valid = false;
  headerTime_.valid = false;
  headerSignal_ = SignalCache{};
  footerLeft_.valid = false;
  footerPage_.valid = false;
  chromeDrawn_ = true;
}

void TftDashboard::updateHeader() {
  const String ip = WiFi.localIP().toString();
  const bool online = WiFi.status() == WL_CONNECTED && ip != "0.0.0.0";

  drawField(headerTime_, formatClockTime(), 104, 4, 2, kText, kScreenW - 148);
  // The right-hand header field carries the address (or the offline notice)
  // and the Wi-Fi signal icon so link problems are visible without opening a
  // menu. The clock ends near x=158, so the text field still fits the longest
  // IPv4 address next to the icon.
  drawRightField(headerRight_, online ? ip : String("WiFi offline"), kHeaderStatusRightX,
                 8, kHeaderStatusClearX, kHeaderStatusRightX - kHeaderStatusClearX, 1,
                 online ? kMuted : kErr);

  const int level = online ? wifiSignalLevel(WiFi.RSSI()) : 0;
  if (!headerSignal_.valid || headerSignal_.level != level ||
      headerSignal_.online != online) {
    drawWifiSignalIcon(tft_, level, online);
    headerSignal_.level = static_cast<uint8_t>(level);
    headerSignal_.online = online;
    headerSignal_.valid = true;
  }
}

void TftDashboard::updateFooter(size_t pages) {
  const bool upgradePolling = upgradeService_.isBusy();
  const uint16_t color = upgradePolling
                             ? kAccent
                             : ((monitor_.isPolling() || monitor_.isPinging())
                                    ? kWarn
                                    : (selecting_ ? kSelected : kMuted));

  // The progress bar occupies the right end of the footer, matching the width
  // of the card gauges. An automatic upgrade poll paints it blue; a regular
  // SSH metrics poll paints it yellow. Ping cycles never drive it. The page
  // indicator moves just to its left.
  constexpr int kPollBarH = 8;  // font 1 line height
  const int barX = kScreenW - 8 - kGaugeWidth;
  const int barY = kFooterY + 4;

  const int pageRight = barX - 6;
  const int pageClearX = pageRight - 26;
  const int textRight = pageClearX - 4;

  const String left = ellipsize(tft_, footerText(), 1, textRight - 8);
  drawField(footerLeft_, left, 8, kFooterY + 4, 1, color, textRight);

  String label;
  if (pages > 1) label = String(page_ + 1) + "/" + String(pages);
  drawRightField(footerPage_, label, pageRight, kFooterY + 4, pageClearX, 26, 1, kMuted);

  float progress = 0.0f;
  uint16_t barColor = kYellow;
  if (upgradePolling) {
    progress = upgradeService_.progress();
    barColor = kAccent;
  } else if (monitor_.isPolling()) {
    // Only an active SSH poll drives the bar; ping cycles never touch it.
    progress = monitor_.pollProgress();
  }
  drawBar(tft_, barX, barY, kGaugeWidth, kPollBarH, progress * 100.0f, barColor);
}

void TftDashboard::drawCardChrome(int x, int y, bool selected) {
  tft_.fillRoundRect(x, y, kCardW, kCardH, 8, kPanel);
  tft_.drawRoundRect(x, y, kCardW, kCardH, 8, selected ? kSelected : kLine);
}

void TftDashboard::drawCardBorder(int x, int y, bool selected) {
  tft_.drawRoundRect(x, y, kCardW, kCardH, 8, selected ? kSelected : kLine);
}

void TftDashboard::rememberGoodGauges() {
  const std::vector<MonitorService::Snapshot> snapshots = monitor_.snapshots();
  std::set<String> knownIds;

  for (const auto& snapshot : snapshots) {
    knownIds.insert(snapshot.server.id);
    if (snapshot.metrics.valid && snapshot.metrics.ok) {
      gaugePercents(snapshot.metrics, lastGauges_[snapshot.server.id].percent);
    }
  }

  // Forget servers that were removed (or renamed) in the configuration.
  for (auto it = lastGauges_.begin(); it != lastGauges_.end();) {
    if (knownIds.count(it->first) == 0) {
      it = lastGauges_.erase(it);
    } else {
      ++it;
    }
  }
}

void TftDashboard::renderCard(const MonitorService::Snapshot& snapshot, size_t slot,
                              bool selected) {
  CardCache& cache = cards_[slot];
  if (cache.blank) cache = CardCache{};

  const ServerConfig& server = snapshot.server;
  const ServerMetrics& metrics = snapshot.metrics;
  const int x = kCardX;
  const int y = cardY(slot);

  if (!cache.drawn) {
    drawCardChrome(x, y, selected);
    cache = CardCache{};
    cache.drawn = true;
    cache.selected = selected;
  } else if (cache.selected != selected) {
    drawCardBorder(x, y, selected);
    cache.selected = selected;
  }

  // ---- fixed top row: name/host, availability, ping and SSH state ---------
  const String suffix = " (" + server.endpoint() + ")";
  const int suffixWidth = tft_.textWidth(suffix, 2);
  String title;
  if (suffixWidth + 30 <= kCardNameMaxWidth) {
    title = ellipsize(tft_, server.displayName(), 2, kCardNameMaxWidth - suffixWidth) + suffix;
  } else {
    // Not enough room for the endpoint: keep the (usually shorter) name
    // readable instead; the full endpoint is on the detail screen.
    title = ellipsize(tft_, server.displayName(), 2, kCardNameMaxWidth);
  }
  drawField(cache.name, title, x + 10, y + kCardTitleY, 2, kText,
            x + 10 + kCardNameMaxWidth);

  const float availability = metrics.availabilityPercent();
  const int availabilityRight = x + 10 + kGaugeWidth;
  drawRightField(cache.availability, formatAvailability(availability), availabilityRight,
                 y + kCardMetaY, availabilityRight - kCardAvailabilityW,
                 kCardAvailabilityW, 1, availabilityColor(availability));

  String pingText;
  uint16_t pingColor = kMuted;
  formatPingShort(snapshot.ping, server.enabled, pingText, pingColor);
  drawField(cache.ping, pingText, x + kCardPingX, y + kCardMetaY, 1, pingColor,
            x + kCardPingX + kCardPingW);

  const HealthLevel sshLevel = healthLevel(server.enabled, metrics.valid, metrics.ok,
                                           metrics.everSucceeded, metrics.consecutiveFailures);

  UpgradeCheckResult upgrade;
  const bool upgradeKnown = upgradeService_.resultFor(server.id, upgrade);
  const bool linuxUpgrade = server.allowUpgradeCheck && upgradeKnown &&
                            upgrade.status == UpgradeCheckResult::Status::Ok &&
                            upgrade.linuxImage;
  const int upgradeRightX = x + kCardChipClearX - 2;
  const int upgradeClearX = x + kCardPingX + kCardPingW;
  drawRightField(cache.upgradeFlag, linuxUpgrade ? "U" : "", upgradeRightX,
                 y + kCardMetaY, upgradeClearX, upgradeRightX - upgradeClearX, 1,
                 kAccent);

  drawRightField(cache.chip, sshLabel(sshLevel), x + kCardW - 10, y + kCardMetaY,
                 x + kCardChipClearX, kCardChipClearW, 1, healthColor(sshLevel));

  // ---- body: layout may change between waiting/error/metrics -------------
  // The first failures keep the gauges on screen (dimmed) so the card still
  // shows the layout the user expects; only the error threshold replaces them
  // with the last poll error.
  const bool suspect = metrics.valid && !metrics.ok && sshLevel != HealthLevel::Error;
  CardLayout layout = CardLayout::Waiting;
  if (metrics.valid) {
    layout = (suspect || metrics.ok) ? CardLayout::Metrics : CardLayout::Error;
  }

  if (layout != cache.layout) {
    // Different widgets will occupy the body, so clear it once. This only
    // happens on real state changes (first data, error start/end), not on
    // every refresh.
    tft_.fillRect(x + 6, y + kCardBodyY, kCardW - 12, kCardBodyH, kPanel);
    cache.layout = layout;
    cache.note.valid = false;
    cache.error.valid = false;
    for (auto& gauge : cache.gauges) gauge = GaugeCache{};
  }

  if (layout == CardLayout::Waiting) {
    const String note = server.enabled ? "waiting for first poll..." : "polling is paused";
    drawField(cache.note, note, x + 10, y + kCardBodyY + 3, 1, kMuted, x + kCardW - 10);
    return;
  }

  if (layout == CardLayout::Error) {
    const uint16_t errorColor = healthColor(sshLevel);
    const String errorText = ellipsize(tft_, metrics.error, 1, kCardW - 20);
    if (!cache.error.valid || cache.error.text != errorText ||
        cache.error.color != errorColor) {
      // A longer previous message must not leave fragments behind.
      tft_.fillRect(x + 6, y + kCardBodyY, kCardW - 12, kCardBodyH, kPanel);
      drawField(cache.error, errorText, x + 10, y + kCardBodyY + 3, 1, errorColor,
                x + kCardW - 10);
    }
    return;
  }

  // ---- CPU / memory / disk usage gauges ----------------------------------
  static const char* const kGaugeLabels[kGaugeCount] = {"CPU", "MEM", "DISK"};
  int percents[kGaugeCount];
  gaugePercents(metrics, percents);

  // A failed poll has no metrics: during the warning states keep showing the
  // last successful values, dimmed, rather than replacing them with "n/a".
  if (suspect) {
    const auto last = lastGauges_.find(server.id);
    if (last != lastGauges_.end()) {
      for (int i = 0; i < kGaugeCount; ++i) percents[i] = last->second.percent[i];
    }
  }

  for (int i = 0; i < kGaugeCount; ++i) {
    const int percent = percents[i];
    GaugeCache& gauge = cache.gauges[i];
    if (gauge.valid && gauge.percent == percent && gauge.dim == suspect) continue;

    const int gaugeX = x + 10 + i * (kGaugeWidth + kGaugeGap);
    drawUsageGauge(tft_, gaugeX, y + kGaugeY, kGaugeWidth, kGaugeH, kGaugeLabels[i],
                   percent, suspect);
    gauge.percent = percent;
    gauge.dim = suspect;
    gauge.valid = true;
  }
}

void TftDashboard::drawEmptyCard() {
  const int x = kCardX;
  const int y = kCardY0;
  const int height =
      kCardH * static_cast<int>(kServersPerPage) + kCardGap * (static_cast<int>(kServersPerPage) - 1);

  // When every configured server is paused there is nothing to show, but the
  // panel must not claim that no servers exist.
  const bool allPaused = !registry_.servers().empty();

  if (!emptyDrawn_ || emptyAllPaused_ != allPaused) {
    tft_.fillRoundRect(x, y, kCardW, height, 8, kPanel);
    tft_.drawRoundRect(x, y, kCardW, height, 8, kLine);

    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(kText, kPanel);
    tft_.drawString(allPaused ? "No active servers" : "No servers configured", x + 14,
                    y + 14, 2);

    tft_.setTextColor(kMuted, kPanel);
    tft_.drawString(allPaused ? "All servers are paused in the web UI:"
                              : "Add a host in the web interface:",
                    x + 14, y + 44, 1);

    emptyUrl_.valid = false;
    emptyDrawn_ = true;
    emptyAllPaused_ = allPaused;
  }

  const String ip = WiFi.localIP().toString();
  const bool online = WiFi.status() == WL_CONNECTED && ip != "0.0.0.0";

  drawField(emptyUrl_,
            online ? ("http://" + ip + "/servers") : String("connect to Wi-Fi first"),
            x + 14, y + 62, 2, online ? kAccent : kErr, x + kCardW - 14);
}

void TftDashboard::drawField(TextField& field, const String& value, int x, int y,
                             uint8_t font, uint16_t color, int clearToX) {
  if (field.valid && field.text == value && field.color == color) return;

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(color, kPanel);
  tft_.drawString(value, x, y, font);

  // Opaque text already repainted the glyph cells; only the area to the right
  // of the new value can still hold pixels of a previously longer value.
  const int right = x + tft_.textWidth(value, font);
  if (clearToX > right) {
    tft_.fillRect(right, y, clearToX - right, tft_.fontHeight(font), kPanel);
  }

  field.text = value;
  field.color = color;
  field.valid = true;
}

void TftDashboard::drawRightField(TextField& field, const String& value, int rightX,
                                  int y, int clearX, int clearW, uint8_t font,
                                  uint16_t color) {
  if (field.valid && field.text == value && field.color == color) return;

  // Right-aligned text grows to the left, so shrinking values need the whole
  // field area cleared before the new text is drawn.
  if (field.valid && field.text != value) {
    tft_.fillRect(clearX, y - 2, clearW, tft_.fontHeight(font) + 4, kPanel);
  }

  if (value.length() > 0) {
    tft_.setTextDatum(TR_DATUM);
    tft_.setTextColor(color, kPanel);
    tft_.drawString(value, rightX, y, font);
  }

  field.text = value;
  field.color = color;
  field.valid = true;
}

String TftDashboard::footerText() const {
  if (selecting_) return "A/C: card | B: details";

  const AppSettings settings = registry_.settings();
  String text = "ssh " + String(settings.sshIntervalSec) + "s / ping " +
                String(settings.pingIntervalSec) + "s";

  if (upgradeService_.isBusy()) return text + " | checking upgrades...";
  if (monitor_.isPolling()) return text + " | polling...";
  if (monitor_.isPinging()) return text + " | pinging...";

  const uint32_t last = monitor_.lastCycleAtMs();
  if (last == 0) return text + " | waiting for data";

  const uint32_t ageSec = (millis() - last) / 1000;
  if (ageSec < 60) return text + " | " + String(ageSec) + "s ago";
  if (ageSec < 3600) return text + " | " + String(ageSec / 60) + " min ago";
  return text + " | " + String(ageSec / 3600) + " h ago";
}

void TftDashboard::handleButtons(uint32_t now) {
  const uint8_t pressed = buttons_.poll();
  if (pressed == 0) return;

  // The A+B chord opens the system menu from the dashboard or a detail screen.
  if (pressed & ButtonInput::kChordAB) {
    if (view_ == View::Dashboard || view_ == View::Detail) openSystemMenu();
    return;
  }

  if (view_ == View::FactoryResetConfirm) {
    if (pressed & ButtonInput::kButtonA) moveFactoryResetConfirm(-1);
    if (pressed & ButtonInput::kButtonB) moveFactoryResetConfirm(1);
    if (pressed & ButtonInput::kButtonC) activateFactoryResetConfirm();
    return;
  }

  if (view_ == View::ServiceMenu) {
    // Same role mapping as the system menu: A/C move and B (logical C)
    // activates the highlighted action.
    if (pressed & ButtonInput::kButtonA) moveServiceMenu(-1);
    if (pressed & ButtonInput::kButtonB) moveServiceMenu(1);
    if (pressed & ButtonInput::kButtonC) activateServiceMenu();
    return;
  }

  if (view_ == View::UpgradeConfirm) {
    if (pressed & ButtonInput::kButtonA) moveUpgradeConfirm(-1);
    if (pressed & ButtonInput::kButtonB) moveUpgradeConfirm(1);
    if (pressed & ButtonInput::kButtonC) activateUpgradeConfirm();
    return;
  }

  if (view_ == View::UpgradeChecking) {
    // The check is already running; ignore presses until it completes.
    return;
  }

  if (view_ == View::UpgradeResult) {
    if (pressed & ButtonInput::kButtonC) closeUpgradeResult();
    return;
  }

  if (view_ == View::SystemMenu) {
    // Physical A/C move, physical B activates (the same role mapping as the
    // dashboard and the Wi-Fi setup keyboard).
    if (pressed & ButtonInput::kButtonA) moveSystemMenu(-1);
    if (pressed & ButtonInput::kButtonB) moveSystemMenu(1);
    if (pressed & ButtonInput::kButtonC) activateSystemMenu();
    return;
  }

  if (view_ == View::SystemInfo) {
    // Physical B returns to the system menu. With the B/C swap this is the
    // logical C role, matching the other screens.
    if (pressed & ButtonInput::kButtonC) closeSystemInfo();
    return;
  }

  if (view_ == View::Settings) {
    // A previous "saved"/"failed" notice is dismissed by the next press.
    if (settingsNotice_.length() > 0) {
      settingsNotice_ = "";
      settingsFooterDirty_ = true;
    }

    if (settingsEditing_) {
      // Physical A/C adjust the value, physical B confirms and saves.
      if (pressed & ButtonInput::kButtonA) adjustSettings(-1);
      if (pressed & ButtonInput::kButtonB) adjustSettings(1);
      if (pressed & ButtonInput::kButtonC) {
        settingsEditing_ = false;
        applySettings();
        settingsRowDirty_ = true;
        settingsFooterDirty_ = true;
      }
      return;
    }

    if (pressed & ButtonInput::kButtonA) moveSettings(-1);
    if (pressed & ButtonInput::kButtonB) moveSettings(1);
    if (pressed & ButtonInput::kButtonC) activateSettings();
    return;
  }

  if (view_ == View::Log) {
    // Physical B (logical C) returns to the detail screen; physical A/C
    // (logical A/B) scroll the wrapped output.
    if (pressed & ButtonInput::kButtonC) {
      closeLog();
      return;
    }
    if (pressed & ButtonInput::kButtonA) scrollLog(-1);
    if (pressed & ButtonInput::kButtonB) scrollLog(1);
    return;
  }

  if (view_ == View::Splash) {
    // A is only special on the boot splash; on the dashboard it stays free.
    if (pressed & ButtonInput::kButtonA) openSetup();
    return;
  }

  if (view_ == View::Setup) {
    const WifiSetupDialog::Result result = setupDialog_.handleButtons(pressed);
    if (result != WifiSetupDialog::Result::None) {
      closeSetup(now, result == WifiSetupDialog::Result::Ok);
    }
    return;
  }

  if (view_ == View::Detail) {
    // Same roles as the system menu: A/C move the highlighted action and B
    // activates it. Back closes the screen, Log opens the poll history and
    // Service opens the per-server service menu.
    if (pressed & ButtonInput::kButtonA) moveDetailButton(-1);
    if (pressed & ButtonInput::kButtonB) moveDetailButton(1);
    if (pressed & ButtonInput::kButtonC) activateDetailButton(now);
    return;
  }

  if (!selecting_) {
    // A short details-button press enters Selection mode; the move buttons do
    // nothing on the dashboard.
    if (pressed & ButtonInput::kButtonC) enterSelection(now);
    return;
  }

  // Any button press counts as activity for the timeout.
  lastSelectionActivityMs_ = now;

  if (pressed & ButtonInput::kButtonA) moveSelection(-1, now);
  if (pressed & ButtonInput::kButtonB) moveSelection(1, now);

  if (selecting_ && (pressed & ButtonInput::kButtonC)) {
    const std::vector<MonitorService::Snapshot> snapshots = visibleSnapshots();
    if (selectedIndex_ < snapshots.size()) {
      openDetail(snapshots[selectedIndex_].server.id);
    }
  }
}

void TftDashboard::openSetup() {
  // The dialog is reachable from the boot splash and from the settings screen;
  // remember which one has to be repainted when it closes.
  setupReturnView_ = view_;
  view_ = View::Setup;
  setupDialog_.open(wifiSsid_, wifiPassword_);
}

void TftDashboard::closeSetup(uint32_t now, bool ok) {
  // OK applies the entered credentials; Cancel keeps the current ones.
  if (ok) {
    wifiSsid_ = setupDialog_.ssid();
    wifiPassword_ = setupDialog_.password();
  }

  Serial.println(ok ? F("WiFi setup: credentials submitted") : F("WiFi setup: cancelled"));

  setupDialog_.close();

  if (setupReturnView_ == View::Settings) {
    view_ = View::Settings;
    settingsFrameDrawn_ = false;  // the dialog overwrote the whole screen
    settingsEditing_ = false;
    settingsDrawnEditing_ = false;
    settingsRowDirty_ = false;
    settingsFooterDirty_ = false;
  } else {
    view_ = View::Splash;
    splashHoldUntilMs_ = now + kSplashResumeHoldMs;
    drawSplash(wifiSsid_);
  }
  setupReturnView_ = View::Splash;
}

void TftDashboard::openSystemMenu() {
  selecting_ = false;
  detailId_ = "";
  resetDetail();
  view_ = View::SystemMenu;
  menuSelection_ = kMenuBack;
  menuDrawn_ = false;
  Serial.println(F("Menu: system menu opened"));
}

void TftDashboard::closeSystemMenu(uint32_t now) {
  view_ = View::Dashboard;
  menuDrawn_ = false;
  invalidateDashboard();
  lastPageMs_ = now;
  Serial.println(F("Menu: closed"));
}

void TftDashboard::moveSystemMenu(int delta) {
  int next = static_cast<int>(menuSelection_) + delta;
  if (next < 0) next = kMenuItemCount - 1;
  if (next >= kMenuItemCount) next = 0;
  menuSelection_ = static_cast<uint8_t>(next);
}

void TftDashboard::activateSystemMenu() {
  switch (menuSelection_) {
    case kMenuBack:
      closeSystemMenu(millis());
      break;
    case kMenuInfo:
      openSystemInfo();
      break;
    case kMenuSettings:
      openSettings();
      break;
    case kMenuPollNow:
      Serial.println(F("Menu: poll now"));
      monitor_.requestPoll();
      closeSystemMenu(millis());
      break;
    case kMenuReboot:
      Serial.println(F("Menu: rebooting"));
      Serial.flush();
      ESP.restart();
      break;
    case kMenuFactoryReset:
      openFactoryResetConfirm();
      break;
    default:
      break;
  }
}

void TftDashboard::openFactoryResetConfirm() {
  view_ = View::FactoryResetConfirm;
  factoryResetSelection_ = kResetCancel;
  factoryResetDrawnSelection_ = kResetCancel;
  factoryResetDrawn_ = false;
  Serial.println(F("Menu: factory reset confirmation opened"));
}

void TftDashboard::closeFactoryResetConfirm() {
  view_ = View::SystemMenu;
  factoryResetDrawn_ = false;
  // Force the menu to repaint, since the dialog overwrote part of it.
  menuDrawn_ = false;
  Serial.println(F("Menu: factory reset cancelled"));
}

void TftDashboard::moveFactoryResetConfirm(int delta) {
  int next = static_cast<int>(factoryResetSelection_) + delta;
  if (next < 0) next = kResetButtonCount - 1;
  if (next >= kResetButtonCount) next = 0;
  factoryResetSelection_ = static_cast<uint8_t>(next);
}

void TftDashboard::activateFactoryResetConfirm() {
  if (factoryResetSelection_ == kResetCancel) {
    closeFactoryResetConfirm();
    return;
  }

  Serial.println(F("Menu: factory reset confirmed"));
  if (factoryResetHandler_ != nullptr) {
    factoryResetHandler_();
    return;
  }

  // No handler installed (for example a build without the firmware wiring):
  // fail safe by rebooting without touching the configuration.
  Serial.println(F("Menu: factory reset handler missing, rebooting"));
  Serial.flush();
  ESP.restart();
}

void TftDashboard::openSystemInfo() {
  view_ = View::SystemInfo;
  infoFrameDrawn_ = false;
  lastInfoRefreshMs_ = 0;
  for (auto& value : infoValues_) value.valid = false;
  Serial.println(F("Menu: system info opened"));
}

void TftDashboard::closeSystemInfo() {
  view_ = View::SystemMenu;
  infoFrameDrawn_ = false;
  // Force the menu to repaint, since the info screen overwrote it.
  menuDrawn_ = false;
  Serial.println(F("Menu: system info closed"));
}

void TftDashboard::drawSystemInfoFrame() {
  static const char* const kLabels[kSystemInfoRows] = {
      "Free RAM", "Free Flash", "Free PSRAM", "Chip temp",  "Uptime",      "SSID",
      "WiFi MAC", "IP address", "WiFi signal", "Connections", "Build date"};

  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kInfoHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("SYSTEM INFO", 8, 5, 2);

  for (size_t i = 0; i < kSystemInfoRows; ++i) {
    const int y = kInfoFirstY + static_cast<int>(i) * kInfoRowStep;

    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(kMuted, kPanel);
    tft_.drawString(kLabels[i], kInfoRowX, y + 4, 1);

    tft_.drawFastHLine(kInfoRowX, y + kInfoRowH, kInfoRowW, kLine);
  }

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("B: back", kInfoRowX, kInfoFooterY, 1);
}

void TftDashboard::renderSystemInfo() {
  const uint32_t psramSize = ESP.getPsramSize();

  String values[kSystemInfoRows];
  values[0] = formatBytes(ESP.getFreeHeap());
  values[1] = formatBytes(ESP.getFreeSketchSpace());
  values[2] = psramSize > 0 ? formatBytes(ESP.getFreePsram()) : "none";
  values[3] = String(temperatureRead(), 1) + " C";
  values[4] = formatUptime(millis() / 1000.0f);
  values[5] = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : "not connected";
  values[6] = WiFi.macAddress();
  values[7] = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "-";
  values[8] = formatWifiSignal();
  values[9] = wifiConnectionCountProvider_ != nullptr
                  ? String(wifiConnectionCountProvider_())
                  : String("-");
  values[10] = formatBuildDate();

  for (size_t i = 0; i < kSystemInfoRows; ++i) {
    const int y = kInfoFirstY + static_cast<int>(i) * kInfoRowStep;
    drawField(infoValues_[i], ellipsize(tft_, values[i], 2, kScreenW - 20 - kInfoLabelW),
              kInfoRowX + kInfoLabelW, y, 2, kText, kScreenW - 10);
  }
}

void TftDashboard::openSettings() {
  view_ = View::Settings;
  settingsDraft_ = registry_.settings();
  settingsSelection_ = kSettingsWifi;
  settingsDrawnSelection_ = kSettingsWifi;
  settingsEditing_ = false;
  settingsDrawnEditing_ = false;
  settingsRowDirty_ = false;
  settingsFooterDirty_ = false;
  settingsNotice_ = "";
  settingsFrameDrawn_ = false;
  Serial.println(F("Menu: settings opened"));
}

void TftDashboard::closeSettings() {
  view_ = View::SystemMenu;
  settingsEditing_ = false;
  settingsFrameDrawn_ = false;
  // The settings screen overwrote the menu, so it has to be repainted.
  menuDrawn_ = false;
  Serial.println(F("Menu: settings closed"));
}

void TftDashboard::moveSettings(int delta) {
  int next = static_cast<int>(settingsSelection_) + delta;
  if (next < 0) next = kSettingsRowCount - 1;
  if (next >= kSettingsRowCount) next = 0;
  settingsSelection_ = static_cast<uint8_t>(next);
}

void TftDashboard::activateSettings() {
  settingsNotice_ = "";

  switch (settingsSelection_) {
    case kSettingsWifi:
      openSettingsWifi();
      break;
    case kSettingsSsh:
    case kSettingsSshTimeout:
    case kSettingsPing:
    case kSettingsTimezone:
      settingsEditing_ = true;
      settingsRowDirty_ = true;
      settingsFooterDirty_ = true;
      break;
    case kSettingsBack:
      closeSettings();
      break;
    default:
      break;
  }
}

void TftDashboard::openSettingsWifi() {
  Serial.println(F("Settings: WiFi setup opened"));
  openSetup();
}

void TftDashboard::adjustSettings(int delta) {
  switch (settingsSelection_) {
    case kSettingsSsh: {
      const int step = intervalStep(settingsDraft_.sshIntervalSec);
      int value = static_cast<int>(settingsDraft_.sshIntervalSec) + delta * step;
      if (value < AppSettings::kMinSshIntervalSec) value = AppSettings::kMinSshIntervalSec;
      if (value > AppSettings::kMaxSshIntervalSec) value = AppSettings::kMaxSshIntervalSec;
      settingsDraft_.sshIntervalSec = static_cast<uint16_t>(value);
      break;
    }
    case kSettingsSshTimeout: {
      const int step = timeoutStep(settingsDraft_.sshTimeoutSec);
      int value = static_cast<int>(settingsDraft_.sshTimeoutSec) + delta * step;
      if (value < AppSettings::kMinSshTimeoutSec) value = AppSettings::kMinSshTimeoutSec;
      if (value > AppSettings::kMaxSshTimeoutSec) value = AppSettings::kMaxSshTimeoutSec;
      settingsDraft_.sshTimeoutSec = static_cast<uint16_t>(value);
      break;
    }
    case kSettingsPing: {
      const int step = intervalStep(settingsDraft_.pingIntervalSec);
      int value = static_cast<int>(settingsDraft_.pingIntervalSec) + delta * step;
      if (value < AppSettings::kMinPingIntervalSec) value = AppSettings::kMinPingIntervalSec;
      if (value > AppSettings::kMaxPingIntervalSec) value = AppSettings::kMaxPingIntervalSec;
      settingsDraft_.pingIntervalSec = static_cast<uint16_t>(value);
      break;
    }
    case kSettingsTimezone: {
      int minutes = 0;
      // A custom POSIX rule (for example a daylight-saving zone set on the web
      // page) starts editing at UTC; the first adjustment replaces it with a
      // fixed offset, which is the only form the three-button UI can edit.
      if (!parseFixedTimezone(settingsDraft_.timezone, minutes)) minutes = 0;
      int next = minutes + delta * kTimezoneStepMin;
      if (next < kTimezoneMinMin) next = kTimezoneMaxMin;
      if (next > kTimezoneMaxMin) next = kTimezoneMinMin;
      settingsDraft_.timezone = formatPosixTimezone(next);
      break;
    }
    default:
      return;
  }

  settingsRowDirty_ = true;
}

void TftDashboard::applySettings() {
  const AppSettings before = registry_.settings();
  const bool changed = before.sshIntervalSec != settingsDraft_.sshIntervalSec ||
                       before.sshTimeoutSec != settingsDraft_.sshTimeoutSec ||
                       before.pingIntervalSec != settingsDraft_.pingIntervalSec ||
                       before.timezone != settingsDraft_.timezone;
  if (!changed) return;

  if (!registry_.updateSettings(settingsDraft_)) {
    settingsNotice_ = "Save failed";
    settingsDraft_ = registry_.settings();
    Serial.println(F("Settings: could not save the settings"));
  } else {
    const AppSettings saved = registry_.settings();
    settingsDraft_ = saved;
    // Apply the timezone immediately so the clock in the header switches zone
    // without a reboot.
    if (before.timezone != saved.timezone) {
      WorldTime::setTimezone(saved.timezone.c_str());
    }
    settingsNotice_ = "Saved";
    monitor_.requestPoll();
    monitor_.requestPing();
    Serial.printf("Settings: SSH %us, timeout %us, ping %us, TZ %s\n",
                  static_cast<unsigned>(saved.sshIntervalSec),
                  static_cast<unsigned>(saved.sshTimeoutSec),
                  static_cast<unsigned>(saved.pingIntervalSec), saved.timezone.c_str());
  }

  settingsFooterDirty_ = true;
}

String TftDashboard::settingsValue(uint8_t index) const {
  switch (index) {
    case kSettingsWifi:
      return wifiSsid_.length() > 0 ? wifiSsid_ : String("not set");
    case kSettingsSsh:
      return String(settingsDraft_.sshIntervalSec) + " s";
    case kSettingsSshTimeout:
      return String(settingsDraft_.sshTimeoutSec) + " s";
    case kSettingsPing:
      return String(settingsDraft_.pingIntervalSec) + " s";
    case kSettingsTimezone:
      return formatTimezoneLabel(settingsDraft_.timezone);
    default:
      return String();
  }
}

void TftDashboard::drawSettingsScreen() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kSettingsHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("SETTINGS", 8, 5, 2);

  for (uint8_t i = 0; i < kSettingsRowCount; ++i) drawSettingsRow(i);
  drawSettingsFooter();
}

void TftDashboard::drawSettingsRow(uint8_t index) {
  const int y = kSettingsFirstY + static_cast<int>(index) * (kSettingsRowH + kSettingsGap);
  const bool selected = index == settingsSelection_;
  const uint16_t background = selected ? kPanel2 : kPanel;

  // Repainting the whole row rectangle removes the old fill, border and marker.
  tft_.fillRoundRect(kSettingsX, y, kSettingsW, kSettingsRowH, 6, background);
  tft_.drawRoundRect(kSettingsX, y, kSettingsW, kSettingsRowH, 6,
                     selected ? kSelected : kLine);

  if (selected) {
    tft_.fillRect(kSettingsX + 6, y + 8, 4, kSettingsRowH - 16, kSelected);
  }

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(selected ? kSelected : kText, background);
  tft_.drawString(kSettingsLabels[index], kSettingsX + 16, y + 6, 2);

  String value = settingsValue(index);
  if (selected && settingsEditing_) value = "< " + value + " >";

  const int valueRight = kSettingsX + kSettingsW - 12;
  const int labelWidth = tft_.textWidth(kSettingsLabels[index], 2);
  const int maxWidth = valueRight - (kSettingsX + 16 + labelWidth + 8);
  const String shown = ellipsize(tft_, value, 2, maxWidth);

  tft_.setTextDatum(MR_DATUM);
  tft_.setTextColor(selected ? kSelected : kMuted, background);
  tft_.drawString(shown, valueRight, y + kSettingsRowH / 2, 2);
  tft_.setTextDatum(TL_DATUM);
}

void TftDashboard::drawSettingsFooter() {
  tft_.fillRect(0, kSettingsFooterY - 4, kScreenW, kScreenH - (kSettingsFooterY - 4), kPanel);

  tft_.setTextDatum(TL_DATUM);
  if (settingsNotice_.length() > 0) {
    tft_.setTextColor(settingsNotice_ == "Saved" ? kOk : kErr, kPanel);
    tft_.drawString(settingsNotice_, kSettingsX, kSettingsFooterY, 1);
  } else {
    tft_.setTextColor(kMuted, kPanel);
    tft_.drawString(settingsEditing_ ? "A/C: adjust   B: save" : "A/C: move   B: select",
                    kSettingsX, kSettingsFooterY, 1);
  }
}

void TftDashboard::enterSelection(uint32_t now) {
  const std::vector<MonitorService::Snapshot> snapshots = visibleSnapshots();
  if (snapshots.empty()) return;
  selecting_ = true;

  // Start with the first card of the page that is currently visible.
  selectedIndex_ = page_ * kServersPerPage;
  if (selectedIndex_ >= snapshots.size()) selectedIndex_ = snapshots.size() - 1;

  lastSelectionActivityMs_ = now;
  lastPageMs_ = now;
  forceRender_ = true;
}

void TftDashboard::moveSelection(int delta, uint32_t now) {
  const std::vector<MonitorService::Snapshot> snapshots = visibleSnapshots();

  if (snapshots.empty()) {
    exitSelection(now);
    return;
  }

  if (selectedIndex_ >= snapshots.size()) selectedIndex_ = snapshots.size() - 1;

  const size_t count = snapshots.size();
  if (delta < 0) {
    selectedIndex_ = (selectedIndex_ + count - 1) % count;
  } else {
    selectedIndex_ = (selectedIndex_ + 1) % count;
  }

  page_ = selectedIndex_ / kServersPerPage;
  lastSelectionActivityMs_ = now;
  lastPageMs_ = now;
  forceRender_ = true;
}

void TftDashboard::exitSelection(uint32_t now) {
  if (!selecting_) return;

  selecting_ = false;
  lastPageMs_ = now;
  forceRender_ = true;
}

void TftDashboard::openDetail(const String& serverId) {
  view_ = View::Detail;
  detailId_ = serverId;
  resetDetail();
  detail_.frameDrawn = false;
  lastPageMs_ = millis();
}

void TftDashboard::closeDetail(uint32_t now) {
  view_ = View::Dashboard;
  detailId_ = "";
  resetDetail();
  invalidateDashboard();

  // Returning from the detail screen restarts the Selection-mode timeout.
  // Use the caller's timestamp: a later millis() would make the subtraction in
  // update()'s timeout check underflow and exit Selection mode immediately.
  if (selecting_) lastSelectionActivityMs_ = now;
}

void TftDashboard::resetDetail() {
  detail_ = DetailCache{};
  detailButtonSelection_ = kDetailButtonBack;
}

void TftDashboard::invalidateDashboard() {
  chromeDrawn_ = false;
  emptyDrawn_ = false;
  headerRight_ = TextField{};
  headerTime_ = TextField{};
  headerSignal_ = SignalCache{};
  footerLeft_ = TextField{};
  footerPage_ = TextField{};
  emptyUrl_ = TextField{};
  for (auto& card : cards_) card = CardCache{};
  hasRendered_ = false;
  lastPageMs_ = millis();
}

void TftDashboard::drawDetailFrame() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kDetailHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("SERVER DETAIL", 8, 5, 2);

  tft_.setTextDatum(TR_DATUM);
  tft_.setTextColor(kMuted, kBg);
  tft_.drawString("A/C: move  B: ok", kScreenW - 8, 8, 1);

  tft_.setTextDatum(TL_DATUM);
  tft_.drawFastHLine(10, kDetailIdentityDividerY, kScreenW - 20, kLine);
  tft_.drawFastHLine(10, kDetailMemY - 2, kScreenW - 20, kLine);
  tft_.drawFastHLine(10, kDetailDiskY - 2, kScreenW - 20, kLine);
  tft_.drawFastHLine(10, kDetailInfoY - 2, kScreenW - 20, kLine);
  tft_.drawFastHLine(10, kDetailButtonY - 4, kScreenW - 20, kLine);

  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("CPU", 10, kDetailCpuY + kDetailTitleDY, 1);
  tft_.drawString("MEMORY", 10, kDetailMemY + kDetailTitleDY, 1);
  tft_.drawString("DISK", 10, kDetailDiskY + kDetailTitleDY, 1);
  tft_.drawString("INFO", 10, kDetailInfoY + kDetailTitleDY, 1);

  drawDetailButtons();
}

void TftDashboard::drawDetailButtons() {
  for (uint8_t i = 0; i < kDetailButtonCount; ++i) drawDetailButton(i);
}

void TftDashboard::drawDetailButton(uint8_t index) {
  if (index >= kDetailButtonCount) return;

  const int x = 10 + static_cast<int>(index) * (kDetailButtonW + kDetailButtonGap);
  const bool selected = index == detailButtonSelection_;
  const uint16_t background = selected ? kPanel2 : kPanel;

  tft_.fillRoundRect(x, kDetailButtonY, kDetailButtonW, kDetailButtonH, 6, background);
  tft_.drawRoundRect(x, kDetailButtonY, kDetailButtonW, kDetailButtonH, 6,
                     selected ? kSelected : kLine);

  if (selected) {
    tft_.fillRect(x + 6, kDetailButtonY + 7, 4, kDetailButtonH - 14, kSelected);
  }

  tft_.setTextDatum(MC_DATUM);
  tft_.setTextColor(selected ? kSelected : kText, background);
  tft_.drawString(kDetailButtonLabels[index], x + kDetailButtonW / 2 + 4,
                  kDetailButtonY + kDetailButtonH / 2, 2);
  tft_.setTextDatum(TL_DATUM);
}

void TftDashboard::moveDetailButton(int delta) {
  int next = static_cast<int>(detailButtonSelection_) + delta;
  if (next < 0) next = kDetailButtonCount - 1;
  if (next >= kDetailButtonCount) next = 0;

  if (static_cast<uint8_t>(next) == detailButtonSelection_) return;

  const uint8_t previous = detailButtonSelection_;
  detailButtonSelection_ = static_cast<uint8_t>(next);

  tft_.startWrite();
  drawDetailButton(previous);
  drawDetailButton(detailButtonSelection_);
  tft_.endWrite();
}

void TftDashboard::activateDetailButton(uint32_t now) {
  switch (detailButtonSelection_) {
    case kDetailButtonBack:
      closeDetail(now);
      break;
    case kDetailButtonLog:
      openLog();
      break;
    case kDetailButtonService:
      openServiceMenu();
      break;
    default:
      break;
  }
}

void TftDashboard::renderDetail(const MonitorService::Snapshot& snapshot) {
  const ServerConfig& server = snapshot.server;
  const ServerMetrics& metrics = snapshot.metrics;
  const PingResult& ping = snapshot.ping;

  tft_.startWrite();

  // ---- identity: name, uptime and endpoint share the first line ---------
  const String name = ellipsize(tft_, server.displayName(), 2, kDetailIdentityMaxWidth);
  const bool nameChanged = !detail_.name.valid || detail_.name.text != name;
  drawField(detail_.name, name, 10, kDetailIdentityY, 2, kText,
            kDetailEndpointClearX - 4);
  if (nameChanged) detail_.uptime.valid = false;

  String uptimeText;
  uint16_t uptimeColor = kMuted;
  if (!isnan(metrics.uptimeSec)) {
    uptimeText = "up " + formatUptime(metrics.uptimeSec);
    uptimeColor = kText;
  } else {
    uptimeText = "up n/a";
  }
  const int uptimeX = 10 + tft_.textWidth(name, 2) + 8;
  drawField(detail_.uptime,
            ellipsize(tft_, uptimeText, 1, kDetailUptimeRight - uptimeX), uptimeX,
            kDetailIdentityY + 4, 1, uptimeColor, kDetailUptimeRight);

  String endpoint = server.user.length() > 0 ? server.user + "@" + server.endpoint()
                                             : server.endpoint();
  endpoint = ellipsize(tft_, endpoint, 1, kDetailEndpointClearW);
  drawRightField(detail_.endpoint, endpoint, kScreenW - 10, kDetailIdentityY + 4,
                 kDetailEndpointClearX, kDetailEndpointClearW, 1, kMuted);

  const HealthLevel sshLevel = healthLevel(server.enabled, metrics.valid, metrics.ok,
                                           metrics.everSucceeded, metrics.consecutiveFailures);

  // ---- stats: availability, ping, one hour average and the SSH chip ------
  const float availability = metrics.availabilityPercent();
  drawField(detail_.availability, "AVAIL " + formatAvailability(availability), 10,
            kDetailStatsY, 1, availabilityColor(availability), 84);

  String pingText;
  uint16_t pingColor = kMuted;
  formatPingLong(snapshot.ping, server.enabled, pingText, pingColor);
  drawField(detail_.ping, ellipsize(tft_, pingText, 1, kDetailPingMaxWidth),
            kDetailPingX, kDetailStatsY, 1, pingColor, kDetailPingClearX);

  String avgText;
  uint16_t avgColor = kMuted;
  if (!isnan(ping.avgRtt1h)) {
    avgText = "(" + formatRtt(ping.avgRtt1h) + " ms)";
    avgColor = kText;
  } else {
    avgText = "(n/a)";
  }
  drawRightField(detail_.avgRtt, ellipsize(tft_, avgText, 1, kDetailAvgClearW),
                 kDetailAvgRightX, kDetailStatsY, kDetailAvgClearX, kDetailAvgClearW,
                 1, avgColor);

  drawRightField(detail_.chip, sshLabel(sshLevel), kScreenW - 10, kDetailStatsY,
                 kDetailChipClearX, kDetailChipClearW, 1, healthColor(sshLevel));

  // ---- CPU: model, usage gauge, load average and core count --------------
  const int cpuY = kDetailCpuY + kDetailValueDY;
  const String cpuModel = metrics.cpuModel.length() > 0 ? metrics.cpuModel : "n/a";
  drawField(detail_.cpuModel,
            ellipsize(tft_, cpuModel, 1, kScreenW - 10 - 34), 34,
            kDetailCpuY + kDetailTitleDY, 1, kMuted, kScreenW - 10);
  if (!isnan(metrics.cpuPercent)) {
    const float percent = metrics.cpuPercent;
    const String cpu = String(static_cast<int>(lroundf(percent))) + "%";
    drawField(detail_.cpu, cpu, 10, cpuY, 2, kAccent, 90);

    int filled = static_cast<int>(kDetailBarW * percent / 100.0f + 0.5f);
    filled = filled < 0 ? 0 : (filled > kDetailBarW ? kDetailBarW : filled);
    const uint16_t color = percent >= 90 ? kErr : kAccent;
    if (filled != detail_.cpuBarFilled || color != detail_.cpuBarColor) {
      drawBar(tft_, kDetailBarX, kDetailCpuY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
              percent, color);
      detail_.cpuBarFilled = filled;
      detail_.cpuBarColor = color;
    }
  } else {
    drawField(detail_.cpu, "n/a", 10, cpuY, 2, kMuted, 90);
    if (detail_.cpuBarFilled >= 0) {
      tft_.fillRect(kDetailBarX, kDetailCpuY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
                    kPanel);
      detail_.cpuBarFilled = -1;
      detail_.cpuBarColor = 0;
    }
  }

  String loadText;
  if (isnan(metrics.load1)) {
    loadText = "LA n/a";
  } else {
    loadText = "LA " + (metrics.load1 < 10 ? String(metrics.load1, 2)
                                           : String(metrics.load1, 1));
  }
  drawField(detail_.load, loadText, 95, cpuY, 2, isnan(metrics.load1) ? kMuted : kText,
            230);

  const bool coresKnown = !isnan(metrics.cpuCores) && metrics.cpuCores > 0;
  String coresText = "n/a";
  if (coresKnown) {
    const int cores = static_cast<int>(lroundf(metrics.cpuCores));
    coresText = String(cores) + (cores == 1 ? " core" : " cores");
  }
  drawRightField(detail_.cores, coresText, kScreenW - 10, cpuY, 232, 78, 2,
                 coresKnown ? kText : kMuted);

  // ---- memory ------------------------------------------------------------
  if (!isnan(metrics.memUsedMb) && !isnan(metrics.memTotalMb) && metrics.memTotalMb > 0) {
    const float percent = 100.0f * metrics.memUsedMb / metrics.memTotalMb;
    const String memory =
        String(static_cast<int>(lroundf(metrics.memUsedMb))) + "/" +
        String(static_cast<int>(lroundf(metrics.memTotalMb))) + " MB (" +
        String(static_cast<int>(lroundf(percent))) + "%)";
    drawField(detail_.mem, memory, 10, kDetailMemY + kDetailValueDY, 2, kText,
              kScreenW - 10);

    int filled = static_cast<int>(kDetailBarW * percent / 100.0f + 0.5f);
    filled = filled < 0 ? 0 : (filled > kDetailBarW ? kDetailBarW : filled);
    const uint16_t color = percent >= 90 ? kErr : kAccent;
    if (filled != detail_.barFilled || color != detail_.barColor) {
      drawBar(tft_, kDetailBarX, kDetailMemY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
              percent, color);
      detail_.barFilled = filled;
      detail_.barColor = color;
    }
  } else {
    drawField(detail_.mem, "n/a", 10, kDetailMemY + kDetailValueDY, 2, kMuted,
              kScreenW - 10);
    if (detail_.barFilled >= 0) {
      tft_.fillRect(kDetailBarX, kDetailMemY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
                    kPanel);
      detail_.barFilled = -1;
      detail_.barColor = 0;
    }
  }

  // ---- disk: same layout as memory ---------------------------------------
  if (!isnan(metrics.diskUsedMb) && !isnan(metrics.diskTotalMb) &&
      metrics.diskTotalMb > 0) {
    const float percent = 100.0f * metrics.diskUsedMb / metrics.diskTotalMb;
    drawField(detail_.disk, formatDiskUsage(metrics.diskUsedMb, metrics.diskTotalMb), 10,
              kDetailDiskY + kDetailValueDY, 2, kText, kScreenW - 10);

    int filled = static_cast<int>(kDetailBarW * percent / 100.0f + 0.5f);
    filled = filled < 0 ? 0 : (filled > kDetailBarW ? kDetailBarW : filled);
    const uint16_t color = percent >= 90 ? kErr : kAccent;
    if (filled != detail_.diskBarFilled || color != detail_.diskBarColor) {
      drawBar(tft_, kDetailBarX, kDetailDiskY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
              percent, color);
      detail_.diskBarFilled = filled;
      detail_.diskBarColor = color;
    }
  } else {
    drawField(detail_.disk, "n/a", 10, kDetailDiskY + kDetailValueDY, 2, kMuted,
              kScreenW - 10);
    if (detail_.diskBarFilled >= 0) {
      tft_.fillRect(kDetailBarX, kDetailDiskY + kDetailGaugeDY, kDetailBarW, kDetailBarH,
                    kPanel);
      detail_.diskBarFilled = -1;
      detail_.diskBarColor = 0;
    }
  }

  // ---- info: one line each for SSH, ping and TCP sessions -----------------
  const HealthLevel pingLevel = healthLevel(server.enabled, ping.valid, ping.reachable,
                                            ping.everReachable, ping.consecutiveFailures);

  String sshInfo;
  uint16_t sshInfoColor = kMuted;
  switch (sshLevel) {
    case HealthLevel::Paused:
      sshInfo = "SSH: paused";
      break;
    case HealthLevel::Waiting:
      sshInfo = "SSH: waiting for first poll...";
      break;
    case HealthLevel::Ok:
      sshInfo = "SSH: OK";
      sshInfoColor = kText;
      break;
    default:
      sshInfo = "SSH: " + String(metrics.consecutiveFailures) + " failed - " +
                metrics.error;
      sshInfoColor = healthColor(sshLevel);
      break;
  }

  String tcpInfo;
  uint16_t tcpInfoColor = kMuted;
  if (!isnan(metrics.tcpSessions)) {
    tcpInfo = "TCP: " + String(static_cast<int>(lroundf(metrics.tcpSessions))) + " active";
    tcpInfoColor = kText;
  } else {
    tcpInfo = "TCP: n/a";
  }

  String pingInfo;
  uint16_t pingInfoColor = kMuted;
  switch (pingLevel) {
    case HealthLevel::Paused:
      pingInfo = "PING: paused";
      break;
    case HealthLevel::Waiting:
      pingInfo = "PING: waiting for first probe...";
      break;
    case HealthLevel::Ok:
      pingInfo = "PING: OK " + formatRtt(ping.rttMs) + " ms";
      pingInfoColor = kText;
      break;
    default:
      pingInfo = "PING: " + String(ping.consecutiveFailures) + " failed - " + ping.error;
      pingInfoColor = healthColor(pingLevel);
      break;
  }

  UpgradeCheckResult upgrade;
  const bool upgradeKnown = upgradeService_.resultFor(server.id, upgrade);
  String upgradeInfo;
  uint16_t upgradeInfoColor = kMuted;
  if (!server.allowUpgradeCheck) {
    upgradeInfo = "UPG: off";
  } else if (!upgradeKnown) {
    upgradeInfo = "UPG: n/a";
  } else if (upgrade.status != UpgradeCheckResult::Status::Ok) {
    upgradeInfo = "UPG: failed";
    upgradeInfoColor = kErr;
  } else {
    upgradeInfo = "UPG: " + String(static_cast<unsigned long>(upgrade.packageCount)) +
                  (upgrade.packageCount == 1 ? " pkg" : " pkgs");
    if (upgrade.linuxImage) upgradeInfo += " (Linux)";
    upgradeInfoColor = (upgrade.packageCount > 0 || upgrade.linuxImage) ? kAccent : kText;
  }

  // Two columns: SSH and ping share the first row, TCP sessions and the latest
  // upgrade check share the second.
  drawField(detail_.info,
            ellipsize(tft_, sshInfo, 1, kDetailInfoColumn1End - 10), 10,
            kDetailInfoLine1Y, 1, sshInfoColor, kDetailInfoColumn1End);
  drawField(detail_.pingInfo,
            ellipsize(tft_, pingInfo, 1, kDetailInfoColumn2End - kDetailInfoColumn2X),
            kDetailInfoColumn2X, kDetailInfoLine1Y, 1, pingInfoColor,
            kDetailInfoColumn2End);
  drawField(detail_.tcpInfo,
            ellipsize(tft_, tcpInfo, 1, kDetailInfoColumn1End - 10), 10,
            kDetailInfoLine2Y, 1, tcpInfoColor, kDetailInfoColumn1End);
  drawField(detail_.upgradeInfo,
            ellipsize(tft_, upgradeInfo, 1, kDetailInfoColumn2End - kDetailInfoColumn2X),
            kDetailInfoColumn2X, kDetailInfoLine2Y, 1, upgradeInfoColor,
            kDetailInfoColumn2End);

  tft_.endWrite();
}

void TftDashboard::openLog() {
  if (detailId_.length() == 0) return;

  view_ = View::Log;
  logFrameDrawn_ = false;
  logScroll_ = 0;
  logLineCount_ = 0;
  logCycleSeenMs_ = monitor_.lastCycleAtMs();
  Serial.println(F("Log: poll log opened"));
}

void TftDashboard::closeLog() {
  view_ = View::Detail;
  resetDetail();
  lastPageMs_ = millis();
  Serial.println(F("Log: poll log closed"));
}

void TftDashboard::drawLogFrame() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kLogHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("POLL LOG", 8, 5, 2);

  ServerConfig server;
  String name;
  if (registry_.find(detailId_, server)) name = server.displayName();
  tft_.setTextDatum(TR_DATUM);
  tft_.setTextColor(kMuted, kBg);
  tft_.drawString(ellipsize(tft_, name, 1, 190), kScreenW - 8, 8, 1);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("A/C: scroll   B: back   T+ boot, () world time", 8, kLogFooterY, 1);
}

void TftDashboard::renderLog() {
  const std::vector<MonitorService::PollLogEntry> entries = monitor_.pollLog(detailId_);

  struct Line {
    String text;
    uint16_t color;
  };
  std::vector<Line> lines;
  lines.reserve(entries.size() *
                (MonitorService::kPollLogTextMax / kLogCharsPerLine + 3));

  for (const auto& entry : entries) {
    String stamp = formatLogTime(entry.atMs);
    if (WorldTime::isValid(entry.worldTimeSec)) {
      stamp += " (" + formatClockTime(entry.worldTimeSec) + ")";
    }
    lines.push_back({stamp + (entry.ok ? "  OK" : "  ERR"), entry.ok ? kOk : kErr});

    std::vector<String> wrapped;
    wrapped.reserve(MonitorService::kPollLogTextMax / kLogCharsPerLine + 2);
    appendWrappedLines(entry.text, kLogCharsPerLine, wrapped);
    for (const auto& line : wrapped) lines.push_back({line, kText});
  }
  if (lines.empty()) lines.push_back({"No polls yet.", kMuted});

  logLineCount_ = lines.size();
  const size_t maxScroll =
      logLineCount_ > kLogVisibleLines ? logLineCount_ - kLogVisibleLines : 0;
  if (logScroll_ > maxScroll) logScroll_ = maxScroll;

  tft_.fillRect(0, kLogHeaderH, kScreenW, kLogFooterY - kLogHeaderH, kPanel);

  tft_.setTextDatum(TL_DATUM);
  for (size_t i = 0; i < kLogVisibleLines && logScroll_ + i < lines.size(); ++i) {
    const Line& line = lines[logScroll_ + i];
    tft_.setTextColor(line.color, kPanel);
    tft_.drawString(line.text, 10, kLogFirstY + static_cast<int>(i) * kLogLineH, 1);
  }

  // Thin scroll indicator on the right edge when the log does not fit.
  if (logLineCount_ > kLogVisibleLines) {
    const int trackX = kScreenW - 6;
    const int trackH = kLogVisibleLines * kLogLineH;
    tft_.fillRect(trackX, kLogFirstY, 2, trackH, kPanel2);
    const int thumbH = static_cast<int>(trackH * kLogVisibleLines / logLineCount_);
    const int thumbY = kLogFirstY + static_cast<int>(trackH * logScroll_ / logLineCount_);
    tft_.fillRect(trackX, thumbY, 2, thumbH < 4 ? 4 : thumbH, kAccent);
  }
}

void TftDashboard::scrollLog(int delta) {
  if (logLineCount_ <= kLogVisibleLines) return;

  const size_t maxScroll = logLineCount_ - kLogVisibleLines;
  int next = static_cast<int>(logScroll_) + delta;
  if (next < 0) next = 0;
  if (next > static_cast<int>(maxScroll)) next = static_cast<int>(maxScroll);
  if (static_cast<size_t>(next) == logScroll_) return;

  logScroll_ = static_cast<size_t>(next);
  renderLog();
}

void TftDashboard::openServiceMenu() {
  if (detailId_.length() == 0) return;

  ServerConfig server;
  if (registry_.find(detailId_, server)) {
    serviceServerName_ = server.displayName();
  } else {
    serviceServerName_ = detailId_;
  }

  view_ = View::ServiceMenu;
  serviceSelection_ = kServiceBack;
  serviceDrawnSelection_ = kServiceBack;
  serviceFrameDrawn_ = false;
  upgradeDialogDrawn_ = false;
  upgradeProgressFrameDrawn_ = false;
  upgradeResultDrawn_ = false;
  upgradeResult_ = UpgradeCheckResult{};
  Serial.println(F("Service: menu opened"));
}

void TftDashboard::closeServiceMenu() {
  view_ = View::Detail;
  resetDetail();
  serviceFrameDrawn_ = false;
  lastPageMs_ = millis();
  Serial.println(F("Service: menu closed"));
}

void TftDashboard::moveServiceMenu(int delta) {
  int next = static_cast<int>(serviceSelection_) + delta;
  if (next < 0) next = kServiceItemCount - 1;
  if (next >= kServiceItemCount) next = 0;
  serviceSelection_ = static_cast<uint8_t>(next);
}

void TftDashboard::activateServiceMenu() {
  switch (serviceSelection_) {
    case kServiceBack:
      closeServiceMenu();
      break;
    case kServiceCheck: {
      ServerConfig server;
      if (registry_.find(detailId_, server) && !server.allowUpgradeCheck) {
        upgradeResult_ = UpgradeCheckResult{};
        upgradeResult_.status = UpgradeCheckResult::Status::Error;
        upgradeResult_.error =
            "Upgrade check is disabled for this server. Enable \"Check for upgrades\" "
            "in the web interface on the Servers page.";
        view_ = View::UpgradeResult;
        upgradeResultDrawn_ = false;
        Serial.println(F("Service: upgrade check rejected (disabled in web UI)"));
        break;
      }
      openUpgradeConfirm();
      break;
    }
    default:
      break;
  }
}

void TftDashboard::drawServiceMenu() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kServiceHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("SERVICE", 8, 5, 2);

  tft_.setTextDatum(TR_DATUM);
  tft_.setTextColor(kMuted, kBg);
  tft_.drawString(ellipsize(tft_, serviceServerName_, 1, 190), kScreenW - 8, 8, 1);

  for (uint8_t i = 0; i < kServiceItemCount; ++i) drawServiceMenuRow(i);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("A/C: move   B: select", kServiceX, kServiceFooterY, 1);
}

void TftDashboard::drawServiceMenuRow(uint8_t index) {
  const int y = kServiceFirstY +
                static_cast<int>(index) * (kServiceRowH + kServiceGap);
  const bool selected = index == serviceSelection_;
  const uint16_t background = selected ? kPanel2 : kPanel;

  tft_.fillRoundRect(kServiceX, y, kServiceW, kServiceRowH, 6, background);
  tft_.drawRoundRect(kServiceX, y, kServiceW, kServiceRowH, 6,
                     selected ? kSelected : kLine);

  if (selected) {
    tft_.fillRect(kServiceX + 6, y + 8, 4, kServiceRowH - 16, kSelected);
  }

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(selected ? kSelected : kText, background);
  tft_.drawString(kServiceLabels[index], kServiceX + 16, y + 8, 2);
}

void TftDashboard::openUpgradeConfirm() {
  view_ = View::UpgradeConfirm;
  upgradeDialogSelection_ = kUpgradeCancel;
  upgradeDialogDrawnSelection_ = kUpgradeCancel;
  upgradeDialogDrawn_ = false;
  Serial.println(F("Service: upgrade confirmation opened"));
}

void TftDashboard::closeUpgradeConfirm() {
  view_ = View::ServiceMenu;
  // The dialog overwrote part of the menu, so repaint it in full.
  serviceFrameDrawn_ = false;
  upgradeDialogDrawn_ = false;
  Serial.println(F("Service: upgrade confirmation cancelled"));
}

void TftDashboard::moveUpgradeConfirm(int delta) {
  int next = static_cast<int>(upgradeDialogSelection_) + delta;
  if (next < 0) next = kUpgradeButtonCount - 1;
  if (next >= kUpgradeButtonCount) next = 0;
  upgradeDialogSelection_ = static_cast<uint8_t>(next);
}

void TftDashboard::activateUpgradeConfirm() {
  if (upgradeDialogSelection_ == kUpgradeCancel) {
    closeUpgradeConfirm();
    return;
  }
  startUpgradeCheck();
}

void TftDashboard::startUpgradeCheck() {
  ServerConfig server;
  if (!registry_.find(detailId_, server)) {
    upgradeResult_ = UpgradeCheckResult{};
    upgradeResult_.status = UpgradeCheckResult::Status::Error;
    upgradeResult_.error = "Server is no longer configured";
    view_ = View::UpgradeResult;
    upgradeResultDrawn_ = false;
    return;
  }

  if (!server.allowUpgradeCheck) {
    upgradeResult_ = UpgradeCheckResult{};
    upgradeResult_.status = UpgradeCheckResult::Status::Error;
    upgradeResult_.error =
        "Upgrade check is disabled for this server. Enable \"Check for upgrades\" "
        "in the web interface on the Servers page.";
    view_ = View::UpgradeResult;
    upgradeResultDrawn_ = false;
    Serial.println(F("Service: upgrade check rejected (disabled in web UI)"));
    return;
  }

  serviceServerName_ = server.displayName();
  const bool accepted =
      upgradeService_.request(server, registry_.settings().sshTimeoutSec);
  if (!accepted) {
    upgradeResult_ = UpgradeCheckResult{};
    upgradeResult_.status = UpgradeCheckResult::Status::Error;
    upgradeResult_.error = "An upgrade check is already running";
    view_ = View::UpgradeResult;
    upgradeResultDrawn_ = false;
    return;
  }

  view_ = View::UpgradeChecking;
  upgradeProgressFrameDrawn_ = false;
  upgradeProgressStartedMs_ = millis();
  upgradeProgressDrawnMs_ = 0;
  Serial.printf("Service: checking upgrades for %s\n", server.displayName().c_str());
}

void TftDashboard::drawUpgradeConfirm() {
  // Offset shadow, then the dialog itself.
  tft_.fillRoundRect(kUpgradeDialogX + 4, kUpgradeDialogY + 4, kUpgradeDialogW,
                     kUpgradeDialogH, 10, kBg);
  tft_.fillRoundRect(kUpgradeDialogX, kUpgradeDialogY, kUpgradeDialogW,
                     kUpgradeDialogH, 10, kPanel2);
  tft_.drawRoundRect(kUpgradeDialogX, kUpgradeDialogY, kUpgradeDialogW,
                     kUpgradeDialogH, 10, kAccent);

  const int textX = kUpgradeDialogX + kUpgradeDialogPad;

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kPanel2);
  tft_.drawString("CHECK FOR UPGRADES", textX, kUpgradeTitleY, 2);

  // Wrapped by hand so the fixed layout stays predictable. Each line stays
  // inside the dialog once drawn with font 1.
  static const char* const kLines[] = {
      "This function is implemented for",
      "apt pkg manager only. It's",
      "assumed that this user is",
      "sudoer. It will take time.",
  };
  tft_.setTextColor(kText, kPanel2);
  for (uint8_t i = 0; i < 4; ++i) {
    tft_.drawString(kLines[i], textX, kUpgradeWarningY + i * kUpgradeWarningStep, 1);
  }

  tft_.setTextColor(kMuted, kPanel2);
  tft_.drawString("No packages will be upgraded.", textX, kUpgradeNoteY, 1);

  for (uint8_t i = 0; i < kUpgradeButtonCount; ++i) {
    drawUpgradeConfirmButton(i, i == upgradeDialogSelection_);
  }
}

void TftDashboard::drawUpgradeConfirmButton(uint8_t index, bool selected) {
  const int x = kUpgradeDialogX + kUpgradeDialogPad +
                static_cast<int>(index) * (kUpgradeButtonW + kUpgradeButtonGap);
  const uint16_t background = selected ? kPanel : kBg;
  const uint16_t border = selected ? kSelected : kLine;
  const uint16_t labelColor =
      selected ? kSelected : (index == kUpgradeProceed ? kAccent : kText);

  tft_.fillRoundRect(x, kUpgradeButtonY, kUpgradeButtonW, kUpgradeButtonH, 6,
                     background);
  tft_.drawRoundRect(x, kUpgradeButtonY, kUpgradeButtonW, kUpgradeButtonH, 6,
                     border);

  tft_.setTextDatum(MC_DATUM);
  tft_.setTextColor(labelColor, background);
  tft_.drawString(kUpgradeButtonLabels[index], x + kUpgradeButtonW / 2,
                  kUpgradeButtonY + kUpgradeButtonH / 2, 2);
  tft_.setTextDatum(TL_DATUM);
}

void TftDashboard::drawUpgradeProgressFrame() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kServiceHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("UPGRADE CHECK", 8, 5, 2);

  tft_.setTextDatum(TR_DATUM);
  tft_.setTextColor(kMuted, kBg);
  tft_.drawString(ellipsize(tft_, serviceServerName_, 1, 120), kScreenW - 8, 8, 1);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kText, kPanel);
  tft_.drawString("Running apt update...", 10, 72, 2);
  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("This can take a minute or two.", 10, 104, 1);
  tft_.drawString("No packages will be upgraded.", 10, 120, 1);
}

void TftDashboard::renderUpgradeProgress(uint32_t now) {
  const uint32_t elapsed = now - upgradeProgressStartedMs_;
  String text = "Working";
  const uint8_t dots = static_cast<uint8_t>((elapsed / 400) % 4);
  for (uint8_t i = 0; i < dots; ++i) text += ".";
  text += "  " + String(static_cast<unsigned long>(elapsed / 1000)) + " s";

  tft_.fillRect(0, 158, kScreenW, 16, kPanel);
  tft_.setTextDatum(MC_DATUM);
  tft_.setTextColor(kAccent, kPanel);
  tft_.drawString(text, kScreenW / 2, 166, 1);
  tft_.setTextDatum(TL_DATUM);
}

void TftDashboard::drawUpgradeResult() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kServiceHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("UPGRADE CHECK", 8, 5, 2);

  tft_.setTextDatum(TR_DATUM);
  tft_.setTextColor(kMuted, kBg);
  tft_.drawString(ellipsize(tft_, serviceServerName_, 1, 120), kScreenW - 8, 8, 1);

  tft_.setTextDatum(TL_DATUM);

  if (upgradeResult_.status != UpgradeCheckResult::Status::Ok) {
    tft_.setTextColor(kErr, kPanel);
    tft_.drawString("Check failed", 10, 54, 2);

    const String message = upgradeResult_.error.length() > 0
                               ? upgradeResult_.error
                               : String("Unknown error");
    drawWrapped(tft_, message, 10, 82, kScreenW - 10, 10, kErr, kPanel);
  } else if (upgradeResult_.packageCount == 0) {
    tft_.setTextColor(kOk, kPanel);
    tft_.drawString("Everything is up to date", 10, 64, 2);
    tft_.setTextColor(kMuted, kPanel);
    tft_.drawString("No packages waiting for an upgrade.", 10, 96, 1);
    tft_.drawString("No packages were upgraded.", 10, 112, 1);
  } else {
    const bool one = upgradeResult_.packageCount == 1;
    tft_.setTextColor(kText, kPanel);
    tft_.drawString(String(static_cast<unsigned long>(upgradeResult_.packageCount)) +
                        (one ? " package can" : " packages can"),
                    10, 52, 2);
    tft_.drawString("be upgraded.", 10, 72, 2);

    tft_.setTextColor(upgradeResult_.linuxImage ? kWarn : kMuted, kPanel);
    tft_.drawString(upgradeResult_.linuxImage ? "Linux image: YES"
                                              : "Linux image: no",
                    10, 106, 2);

    tft_.setTextColor(kMuted, kPanel);
    tft_.drawString("No packages were upgraded.", 10, 140, 1);
  }

  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("B: back", 10, kServiceFooterY, 1);
}

void TftDashboard::closeUpgradeResult() {
  view_ = View::ServiceMenu;
  // The result screen overwrote the menu, so repaint it in full.
  serviceFrameDrawn_ = false;
  upgradeResultDrawn_ = false;
  Serial.println(F("Service: result closed"));
}

void TftDashboard::drawFactoryResetConfirm() {
  // A small offset shadow lifts the dialog off the menu underneath.
  tft_.fillRoundRect(kResetDialogX + 4, kResetDialogY + 4, kResetDialogW,
                     kResetDialogH, 10, kBg);
  tft_.fillRoundRect(kResetDialogX, kResetDialogY, kResetDialogW, kResetDialogH,
                     10, kPanel2);
  tft_.drawRoundRect(kResetDialogX, kResetDialogY, kResetDialogW, kResetDialogH,
                     10, kErr);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kErr, kPanel2);
  tft_.drawString("FACTORY RESET", kResetDialogX + kResetDialogPad,
                  kResetTitleY, 2);

  tft_.setTextColor(kText, kPanel2);
  const int textX = kResetDialogX + kResetDialogPad;
  tft_.drawString("Server list will be cleared,", textX, kResetWarningY, 2);
  tft_.drawString("WiFi connection settings", textX,
                  kResetWarningY + kResetWarningStep, 2);
  tft_.drawString("will be reset", textX,
                  kResetWarningY + 2 * kResetWarningStep, 2);

  for (uint8_t i = 0; i < kResetButtonCount; ++i) {
    drawFactoryResetButton(i, i == factoryResetSelection_);
  }
}

void TftDashboard::drawFactoryResetButton(uint8_t index, bool selected) {
  const int x = kResetDialogX + kResetDialogPad +
                static_cast<int>(index) * (kResetButtonW + kResetButtonGap);
  const uint16_t background = selected ? kPanel : kBg;
  const uint16_t border = selected ? kSelected : kLine;
  const uint16_t labelColor =
      selected ? kSelected : (index == kResetConfirm ? kErr : kText);

  tft_.fillRoundRect(x, kResetButtonY, kResetButtonW, kResetButtonH, 6,
                     background);
  tft_.drawRoundRect(x, kResetButtonY, kResetButtonW, kResetButtonH, 6, border);

  tft_.setTextDatum(MC_DATUM);
  tft_.setTextColor(labelColor, background);
  tft_.drawString(kResetButtonLabels[index], x + kResetButtonW / 2,
                  kResetButtonY + kResetButtonH / 2, 2);
}

void TftDashboard::drawSystemMenu() {
  tft_.fillScreen(kPanel);
  tft_.fillRect(0, 0, kScreenW, kMenuHeaderH, kBg);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kAccent, kBg);
  tft_.drawString("SYSTEM MENU", 8, 5, 2);

  for (uint8_t i = 0; i < kMenuItemCount; ++i) drawSystemMenuRow(i);

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(kMuted, kPanel);
  tft_.drawString("A/C: move   B: select", kMenuX, kMenuFooterY, 1);
}

void TftDashboard::drawSystemMenuRow(uint8_t index) {
  const int y = kMenuFirstY + static_cast<int>(index) * (kMenuRowH + kMenuGap);
  const bool selected = index == menuSelection_;
  const uint16_t background = selected ? kPanel2 : kPanel;

  // Repainting the row rectangle covers the old fill, border and selection
  // marker, so switching the highlight never touches the rest of the menu.
  tft_.fillRoundRect(kMenuX, y, kMenuW, kMenuRowH, 6, background);
  tft_.drawRoundRect(kMenuX, y, kMenuW, kMenuRowH, 6, selected ? kSelected : kLine);

  if (selected) {
    tft_.fillRect(kMenuX + 6, y + 8, 4, kMenuRowH - 16, kSelected);
  }

  tft_.setTextDatum(TL_DATUM);
  tft_.setTextColor(selected ? kSelected : kText, background);
  tft_.drawString(kMenuLabels[index], kMenuX + 16, y + 6, 2);
}

#else  // !VPSPANEL_HAS_DISPLAY

TftDashboard::TftDashboard(MonitorService& monitor, ServerRegistry& registry,
                           UpgradeCheckService& upgradeService)
    : monitor_(monitor), registry_(registry), upgradeService_(upgradeService) {}

void TftDashboard::begin(const String& wifiSsid, const String& wifiPassword) {
  (void)wifiSsid;
  (void)wifiPassword;
}

void TftDashboard::update() {}

void TftDashboard::finishBoot() {}

void TftDashboard::openSetupForBoot() {}

#endif

bool TftDashboard::isSetupOpen() const { return setupDialog_.isOpen(); }

bool TftDashboard::takeWifiCredentials(String& ssid, String& password) {
  return setupDialog_.takeAcceptedCredentials(ssid, password);
}
