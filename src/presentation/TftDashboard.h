#pragma once

#include <Arduino.h>

#include <map>
#include <vector>

#include "config/display_config.h"
#include "domain/MonitorService.h"
#include "domain/ServerRegistry.h"
#include "domain/UpgradeCheck.h"
#include "domain/UpgradeCheckService.h"
#include "presentation/WifiSetupDialog.h"

#if VPSPANEL_HAS_DISPLAY
#include <TFT_eSPI.h>

#include "infra/ButtonInput.h"
#endif

// Presentation adapter: renders the same monitor snapshots as the web
// dashboard on an ILI9341 TFT. Runs from its own FreeRTOS task, so SPI drawing
// never delays HTTP responses or SSH polling.
//
// Rendering is incremental: every widget remembers what it last drew and only
// fields whose value or colour changed are written to the panel. The dashboard
// is never cleared and repainted as a whole, which is what caused the visible
// flicker when the screen was refreshed every couple of seconds.
//
// Three buttons drive the screen. The physical B and C roles are swapped
// (VPSPANEL_SWAP_B_C): the B button enters Selection mode, A and C move the
// highlighted card, and B opens the details and returns to the dashboard.
// Selection mode is left automatically after 30 s without a button press.
// On the boot splash, A opens the Wi-Fi setup dialog instead.
class TftDashboard {
 public:
  TftDashboard(MonitorService& monitor, ServerRegistry& registry,
               UpgradeCheckService& upgradeService);

  // Initialise the panel and show the splash screen. Called from setup()
  // before the Wi-Fi connection is attempted, so the display is never blank
  // while the station associates. The credentials are the ones currently in
  // use, prefilled when the setup dialog opens.
  void begin(const String& wifiSsid, const String& wifiPassword);
  void update();  // cheap poll + incremental redraw; call frequently

  // Leaves the boot splash screen. Called once the Wi-Fi association attempt
  // has finished; from then on update() renders the dashboard.
  void finishBoot();

  // True while the Wi-Fi setup dialog is open. The rest of the firmware
  // suspends Wi-Fi/polling while this is set.
  bool isSetupOpen() const;

  // Copies credentials confirmed in the setup dialog, once. Returns false if
  // the user cancelled and nothing new was submitted.
  bool takeWifiCredentials(String& ssid, String& password);

  // Opens the Wi-Fi setup dialog without a button press. Used at boot when no
  // credentials are configured.
  void openSetupForBoot();

  // Called after the user confirms the factory-reset dialog. The firmware is
  // responsible for clearing the stores and rebooting.
  using FactoryResetHandler = void (*)();
  void setFactoryResetHandler(FactoryResetHandler handler) {
    factoryResetHandler_ = handler;
  }

  // Supplies the cumulative number of successful Wi-Fi connection
  // establishments since boot (the initial association counts as 1) for the
  // system info screen. The firmware owns the counter; the display reads it.
  using WifiConnectionCountProvider = uint32_t (*)();
  void setWifiConnectionCountProvider(WifiConnectionCountProvider provider) {
    wifiConnectionCountProvider_ = provider;
  }

 private:
#if VPSPANEL_HAS_DISPLAY
  static constexpr size_t kServersPerPage = 6;
  static constexpr size_t kSystemInfoRows = 11;

  enum class View : uint8_t {
    Splash,
    Setup,
    Dashboard,
    Detail,
    Log,
    ServiceMenu,
    UpgradeConfirm,
    UpgradeChecking,
    UpgradeResult,
    SystemMenu,
    SystemInfo,
    Settings,
    FactoryResetConfirm,
  };

  // Which set of widgets occupies the lower half of a card. When it changes,
  // that area is cleared once before the new widgets are drawn. Metrics is also
  // used for the first failed polls; the gauges are then drawn dimmed.
  enum class CardLayout : uint8_t { None, Waiting, Error, Metrics };

  // Remembers what is currently visible so an unchanged value never touches
  // the SPI bus. The colour is part of the identity: the disk usage turns red
  // without its digits changing.
  //
  // Every call site always draws a given field with the same font, so a font
  // change never has to be handled here.
  struct TextField {
    String text;
    uint16_t color = 0;
    bool valid = false;
  };

  // One CPU/memory/disk gauge on a dashboard card.
  struct GaugeCache {
    int percent = -1;   // last rounded percentage, -1 when the metric has no data
    bool dim = false;   // painted in the suspect (warning) colour scheme
    bool valid = false; // false until this gauge has been painted
  };

  // Last painted header Wi-Fi icon state, so unchanged levels never touch SPI.
  struct SignalCache {
    uint8_t level = 0;
    bool online = false;
    bool valid = false;
  };

  struct CardCache {
    bool drawn = false;    // card background and border are on screen
    bool blank = false;    // slot deliberately cleared to the screen background
    bool selected = false; // border currently drawn in the selection colour
    CardLayout layout = CardLayout::None;
    TextField name;
    TextField chip;
    TextField upgradeFlag;   // blue "U" before the SSH chip for a Linux image
    TextField ping;          // "OK 12ms" / "DOWN"
    TextField availability;  // "AVAIL 99%" / "AVAIL n/a"
    GaugeCache gauges[3];    // CPU, MEM, DISK
    TextField note;          // "waiting for first poll..." / "polling is paused"
    TextField error;
  };

  // Last successful CPU/memory/disk percentages per server. A failed poll
  // carries no metrics, so the card uses these to keep its gauges visible
  // (dimmed) during the first failures instead of collapsing to "n/a".
  struct GaugeValues {
    int percent[3] = {-1, -1, -1};
  };

  // Fields of the per-server detail screen. The frame (background plus static
  // labels) is drawn once per visit; the values use the same incremental
  // TextField mechanism as the dashboard.
  struct DetailCache {
    bool frameDrawn = false;
    TextField name;
    TextField chip;
    TextField endpoint;
    TextField ping;          // reachability and round trip time
    TextField availability;  // "AVAIL 99%" on the stats row
    TextField cpu;           // percentage
    TextField load;          // "LA 1.24"
    TextField cpuModel;      // CPU model name
    TextField cores;         // "8 cores"
    TextField mem;
    TextField disk;
    TextField info;      // SSH state or failure summary
    TextField pingInfo;  // PING state: RTT or failure summary
    TextField avgRtt;    // rolling one hour average RTT
    TextField uptime;    // server uptime, shown next to the server name
    TextField tcpInfo;   // established TCP sessions from ss
    TextField upgradeInfo;  // package count / Linux image upgrade state
    int cpuBarFilled = -1;
    uint16_t cpuBarColor = 0;
    int barFilled = -1;
    uint16_t barColor = 0;
    int diskBarFilled = -1;
    uint16_t diskBarColor = 0;
  };

  void drawSplash(const String& wifiSsid);
  // Snapshots of the servers that should appear on the panel. Paused servers
  // are skipped, so they never take a card, a page slot or a selection stop.
  std::vector<MonitorService::Snapshot> visibleSnapshots() const;
  void renderDashboard(const std::vector<MonitorService::Snapshot>& snapshots, size_t pages);
  void ensureChrome();
  void updateHeader();
  void updateFooter(size_t pages);
  void renderCard(const MonitorService::Snapshot& snapshot, size_t slot, bool selected);
  void rememberGoodGauges();
  void drawCardChrome(int x, int y, bool selected);
  void drawCardBorder(int x, int y, bool selected);
  void drawEmptyCard();

  void drawField(TextField& field, const String& value, int x, int y, uint8_t font,
                 uint16_t color, int clearToX);
  void drawRightField(TextField& field, const String& value, int rightX, int y,
                      int clearX, int clearW, uint8_t font, uint16_t color);
  String footerText() const;

  void handleButtons(uint32_t now);
  void openSetup();
  void closeSetup(uint32_t now, bool ok);
  void enterSelection(uint32_t now);
  void moveSelection(int delta, uint32_t now);
  void exitSelection(uint32_t now);

  void openDetail(const String& serverId);
  void closeDetail(uint32_t now);
  void resetDetail();
  void invalidateDashboard();
  void drawDetailFrame();
  void drawDetailButtons();
  void drawDetailButton(uint8_t index);
  void moveDetailButton(int delta);
  void activateDetailButton(uint32_t now);
  void renderDetail(const MonitorService::Snapshot& snapshot);

  // SSH poll log, opened from the detail screen's Log action. It is a snapshot
  // of the last few polls for that server; A/C scroll and B returns to Detail.
  void openLog();
  void closeLog();
  void drawLogFrame();
  void renderLog();
  void scrollLog(int delta);

  // Service menu, opened from the detail screen's Service action. It contains
  // Back and Check for upgrades. The latter opens a confirmation dialog,
  // starts an asynchronous read-only APT check and shows the result.
  void openServiceMenu();
  void closeServiceMenu();
  void moveServiceMenu(int delta);
  void activateServiceMenu();
  void drawServiceMenu();
  void drawServiceMenuRow(uint8_t index);

  void openUpgradeConfirm();
  void closeUpgradeConfirm();
  void moveUpgradeConfirm(int delta);
  void activateUpgradeConfirm();
  void drawUpgradeConfirm();
  void drawUpgradeConfirmButton(uint8_t index, bool selected);

  void startUpgradeCheck();
  void drawUpgradeProgressFrame();
  void renderUpgradeProgress(uint32_t now);
  void drawUpgradeResult();
  void closeUpgradeResult();

  void openSystemMenu();
  void closeSystemMenu(uint32_t now);
  void moveSystemMenu(int delta);
  void activateSystemMenu();
  void drawSystemMenu();
  void drawSystemMenuRow(uint8_t index);

  void openSystemInfo();
  void closeSystemInfo();
  void drawSystemInfoFrame();
  void renderSystemInfo();

  // Settings screen, opened from the system menu. The list holds the Wi-Fi
  // credentials, the two polling intervals, the SSH timeout and the timezone.
  // A/C move the selection and B activates it; interval, timeout and timezone
  // rows switch into an inline edit mode where A/C adjust the value and B saves
  // it.
  void openSettings();
  void closeSettings();
  void moveSettings(int delta);
  void activateSettings();
  void adjustSettings(int delta);
  void applySettings();
  void openSettingsWifi();
  void drawSettingsScreen();
  void drawSettingsRow(uint8_t index);
  void drawSettingsFooter();
  String settingsValue(uint8_t index) const;

  // Factory-reset confirmation dialog. Cancel is selected by default; Reset
  // invokes factoryResetHandler_.
  void openFactoryResetConfirm();
  void closeFactoryResetConfirm();
  void moveFactoryResetConfirm(int delta);
  void activateFactoryResetConfirm();
  void drawFactoryResetConfirm();
  void drawFactoryResetButton(uint8_t index, bool selected);

  TFT_eSPI tft_;
  ButtonInput buttons_;
  View view_ = View::Splash;
  String detailId_;
  String wifiSsid_;
  String wifiPassword_;

  bool bootFinished_ = false;
  uint32_t splashHoldUntilMs_ = 0;

  bool selecting_ = false;
  size_t selectedIndex_ = 0;            // index into MonitorService::snapshots()
  uint32_t lastSelectionActivityMs_ = 0;
  bool forceRender_ = false;

  CardCache cards_[kServersPerPage];
  std::map<String, GaugeValues> lastGauges_;
  TextField headerRight_;
  TextField headerTime_;
  SignalCache headerSignal_;
  TextField footerLeft_;
  TextField footerPage_;
  TextField emptyUrl_;
  bool chromeDrawn_ = false;
  bool emptyDrawn_ = false;
  bool emptyAllPaused_ = false;
  uint32_t lastPageMs_ = 0;

  DetailCache detail_;
  uint8_t detailButtonSelection_ = 0;  // 0 = Back, the default action

  // Poll-log screen state. The frame is drawn once per visit; the content is
  // redrawn only on scroll or when a new poll cycle completes.
  bool logFrameDrawn_ = false;
  size_t logScroll_ = 0;      // first visible line
  size_t logLineCount_ = 0;   // wrapped lines across all entries
  uint32_t logCycleSeenMs_ = 0;

  // Service menu and upgrade-check state. The check itself runs on the shared
  // poll task; the display task only starts it and polls for the result.
  uint8_t serviceSelection_ = 0;
  uint8_t serviceDrawnSelection_ = 0;
  bool serviceFrameDrawn_ = false;
  String serviceServerName_;

  uint8_t upgradeDialogSelection_ = 0;
  uint8_t upgradeDialogDrawnSelection_ = 0;
  bool upgradeDialogDrawn_ = false;

  bool upgradeProgressFrameDrawn_ = false;
  uint32_t upgradeProgressStartedMs_ = 0;
  uint32_t upgradeProgressDrawnMs_ = 0;

  bool upgradeResultDrawn_ = false;
  UpgradeCheckResult upgradeResult_;

  // System menu state. The menu is redrawn only when its selection changes.
  uint8_t menuSelection_ = 0;
  uint8_t menuDrawnSelection_ = 0;
  bool menuDrawn_ = false;

  // System info screen: the frame (labels and separators) is drawn once per
  // visit, the values are refreshed once per second.
  bool infoFrameDrawn_ = false;
  uint32_t lastInfoRefreshMs_ = 0;
  TextField infoValues_[kSystemInfoRows];

  // Settings screen. The draft is loaded from the registry when the screen
  // opens and only written back when an edited row is confirmed, so moving the
  // selection never touches the flash.
  bool settingsFrameDrawn_ = false;
  uint8_t settingsSelection_ = 0;
  uint8_t settingsDrawnSelection_ = 0;
  bool settingsEditing_ = false;
  bool settingsDrawnEditing_ = false;
  bool settingsRowDirty_ = false;
  bool settingsFooterDirty_ = false;
  AppSettings settingsDraft_;
  String settingsNotice_;

  // Which screen the Wi-Fi setup dialog returns to. The dialog is also opened
  // from the boot splash and from the settings screen.
  View setupReturnView_ = View::Splash;

  // Factory-reset dialog: 0 = Cancel (default), 1 = Reset.
  uint8_t factoryResetSelection_ = 0;
  uint8_t factoryResetDrawnSelection_ = 0;
  bool factoryResetDrawn_ = false;
#endif

  MonitorService& monitor_;
  ServerRegistry& registry_;
  UpgradeCheckService& upgradeService_;

  WifiSetupDialog setupDialog_;
  FactoryResetHandler factoryResetHandler_ = nullptr;
  WifiConnectionCountProvider wifiConnectionCountProvider_ = nullptr;

  bool initialized_ = false;
  bool hasRendered_ = false;
  uint32_t lastRenderMs_ = 0;
  uint32_t lastCycleSeenMs_ = 0;
  size_t page_ = 0;
};
