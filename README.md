# VPS Monitor (ESP32-C3)

An ESP32-C3 dashboard that polls a configurable list of Linux servers over SSH
and shows CPU usage, load average, memory usage and root filesystem usage — on
a web page, in the serial console, and on an optional ILI9341 TFT panel. A
separate ICMP ping loop adds reachability and round trip time on its own,
independent schedule.

> Based on the original single-server sketch. Polling now runs on its own
> FreeRTOS task, configuration lives in flash (NVS), and the code is split into
> domain / infrastructure / presentation layers.

## Features

- Polls **any number of hosts** (up to 16), one SSH command per host per cycle.
- Independent **ICMP ping loop** (reachability plus round trip time) with its own
  interval: 15 s by default, while the SSH metrics poll every 60 s. Either
  interval can be changed without affecting the other.
- Web dashboard at `http://<device-ip>/` with auto-refresh (5 s) and a
  "Poll now" button. Each server is shown as a compact card with ping, SSH
  state, CPU/load, memory, disk, host uptime, CPU model/core count and active
  TCP sessions; the cards reflow to a single column on a phone.
- The server list is managed at `http://<device-ip>/servers`, and polling
  preferences plus backup/restore live on a separate `http://<device-ip>/settings`
  page. Each server has an opt-in **Check for upgrades** switch (off by default)
  that controls whether the on-device and automatic upgrade checks are allowed
  for that host. Results are shown on the TFT and web dashboard (blue `U` for an
  available Linux image upgrade, package count in the server info).
- Download a JSON **configuration backup** and restore it from the web UI. The
  backup includes the server list with SSH passwords and all polling/timezone
  settings, but not Wi-Fi credentials. Restore asks for confirmation first.
- **Firmware update** from the web Settings page: select a compiled `.bin` image,
  upload it with a progress indicator, and the device writes it to the inactive
  OTA slot and restarts automatically.
- All configuration is stored in the ESP32 **NVS flash partition**; it survives
  reboots and firmware updates.
- Wi-Fi credentials default to `src/config/wifi_credentials.h` (which is
  **git-ignored**) and can be entered on the TFT setup screen, where they are
  saved to NVS.
- Wi-Fi reconnection is automatic: if the station cannot join the network or the
  link drops, the firmware retries every 60 s in the background, logging each
  attempt to the serial console, and restores mDNS and the web listener once an
  IP address is available again.
- Serial console keeps printing poll results, so headless use still works.
- Optional **TJCTM24024-SPI (ILI9341) TFT dashboard**: six server cards per
  page, automatic paging, Wi-Fi/IP status and poll age. The display can be
  compiled out.
- Three buttons (**A/B/C**) on the TFT build: select a card, open its detail
  screen, return to the dashboard, and enter Wi-Fi credentials with an on-screen
  keyboard from the boot splash.
- **A+B** opens a system menu with Back, Info, Settings, Poll now, Reboot and
  Factory reset. A/C move the selection and B activates it.

## Setup

1. Create the credentials file:

   ```bash
   cp src/config/wifi_credentials.example.h src/config/wifi_credentials.h
   ```

2. Edit `src/config/wifi_credentials.h`:

   ```cpp
   #define WIFI_SSID "your-wifi-ssid"
   #define WIFI_PASSWORD "your-wifi-password"
   #define WIFI_HOSTNAME "vpspanel"
   ```

   These are the fallback credentials. On a TFT build you can also press **A**
   on the boot splash and enter the credentials on screen; they are then saved
   in NVS and used instead of the header values. If the saved credentials are
   empty (for example after **Factory reset**), the setup dialog opens
   automatically on boot.

3. Build and upload:

   ```bash
   pio run -t upload
   pio device monitor
   ```

4. Open the IP printed on the serial console (or `http://vpspanel.local/`),
   then go to **Servers** and add your hosts (host, port, SSH user, password).

The very first boot has an empty server list — add at least one server through
the web page. The old sketch's host (`192.168.1.100`) is not hard-coded any
more.

If you connect the optional TFT panel, wire it as described in
[TFT display](#tft-display-tjctm24024-spi--ili9341) and the
[wiring diagram](doc/wiring.svg) before powering up.

## Web UI

| Page              | Purpose                                                              |
| ----------------- | -------------------------------------------------------------------- |
| `/`               | Live server cards: status, ping, CPU/load, memory, disk, uptime, TCP |
| `/servers`        | Add, edit, pause or delete servers                                   |
| `/settings`       | Polling preferences, timezone, backup/restore, firmware update       |
| `/config/backup`  | `GET` download a full configuration backup                           |
| `/config/restore` | `POST` replace the configuration from a backup file                  |
| `/firmware/update`| `POST` multipart firmware upload used by the Settings page           |
| `/api/metrics`    | JSON snapshot used by the dashboard                                  |
| `/api/poll`       | `POST` to request an immediate SSH and ping cycle                    |

Server entries can be **paused** instead of deleted; paused hosts keep their
last measurement and are skipped by the poller. The dashboard lists only
enabled servers; paused hosts remain on the **Servers** page so they can be
re-enabled.

Each server also has an **Allow "Check for upgrades" from the device** checkbox
on the **Servers** page. It is off by default and is saved with the rest of the
server configuration (including backups). The checkbox carries the same warning
shown by the device dialog: the check is implemented for the APT package manager
only, assumes the SSH user is a sudoer, can take some time, and never upgrades
any packages.

The dashboard uses the same failure tolerance as the TFT panel: after a
successful poll, the first two consecutive SSH or ping failures keep the `OK`
label but turn it yellow and then orange; the third failure changes it to
`Error` / `Unreachable`. If every attempt so far has failed, the status is shown
as `n/a` until the third failure. The failure count and the last error are shown
under the affected chip.

### Configuration backup and restore

The **Settings → Backup & restore** section has **Download backup** and
**Restore from file** buttons. A backup is a JSON file containing every server
entry — including its SSH password — plus the SSH/ping intervals, SSH timeout and
timezone. Wi-Fi credentials are stored in a separate NVS entry and are not
included, so restoring a backup never changes the network connection.

Restoring replaces the whole server list and settings in one flash write.
Before anything is applied, the web UI shows a warning modal with **No** and
**Yes, restore** choices. The previous configuration is overwritten; keep a
backup if you may need it later. Treat the backup file as a secret because the
SSH passwords are stored in clear text.

The same operations are available as `GET /config/backup` and
`POST /config/restore` (JSON body).

### Firmware update (OTA)

The **Settings → Firmware update** section uploads a compiled application image
(`.bin`) to the inactive OTA partition. Press **Firmware update**, choose the
image, and leave the device powered until the progress bar completes and the
device restarts. The browser reconnect check reloads the Settings page once the
new firmware is back online. The image is the normal build artifact:

```text
.pio/build/esp32-c3-devkitm-1/firmware.bin
```

The OTA layout is defined in [`partitions.csv`](partitions.csv): two 1.9 MiB
application slots plus the retained NVS configuration and coredump partitions.
There is no SPIFFS/LittleFS partition because the web assets are compiled into
the firmware.

> **First OTA-enabled flash:** a device that still runs the previous
> `huge_app.csv` layout has no second OTA slot. Flash this build **once over
> USB** (`pio run -t upload`) to install the new partition table. After that,
> subsequent updates can be installed entirely from the web Settings page.

The firmware endpoint has no authentication, like the rest of the web UI. Only
expose the device on a trusted network.

## TFT display (TJCTM24024-SPI / ILI9341)

The firmware can drive a 2.4" 240x320 ILI9341 SPI module (TJCTM24024-SPI) as a
local dashboard. It renders the same `MonitorService` snapshots as the web page:

- Header: title, the device IP and a four-bar Wi-Fi signal strength icon (weak
  to excellent), or `WiFi offline`.
- Six server cards per page: name with `host:port` in brackets, ping state and
  RTT (`OK 12ms` / `DOWN`), the rolling one hour average RTT in round brackets
  (`OK 12ms (14ms)`), state chip (`OK` / `ERROR` / `WAIT`), and
  three usage gauges for CPU, memory and disk. Each gauge fills red for the used
  part and green for the free part, with its title and percentage written on it
  in white (`CPU: 5%`).
  The title row also shows SSH **availability** since boot (successful polls
  divided by all poll attempts), right-aligned with the CPU gauge: red below
  50%, yellow from 50% to 95% and green above 95%.
  After a successful poll, a single failed SSH or ping poll keeps the `OK` label
  but turns it yellow; the second consecutive failure turns it orange; only the
  third consecutive failure switches the state to `ERROR` / `DOWN`. If no poll
  has succeeded yet, the state is `n/a` until the third failure. SSH and ping are
  counted independently. While SSH is merely suspect (below the error
  threshold), the card keeps its CPU/memory/disk gauges and only dims them; the
  last poll error replaces the gauges once the threshold is reached.
  Paused servers are omitted from the panel (they stay visible on the web
  Servers page), so they never take a card, a page slot or a selection stop.
- Footer: both poll intervals (`ssh 60s / ping 15s`), `polling...`/`pinging...`
  or the age of the last SSH cycle, `page x/y`, and a progress bar at the right
  end. The bar is the same width as the card gauges, fits the footer line
  height, and is yellow during an SSH metrics poll and blue during an automatic
  upgrade poll. It is reset to empty when that poll session finishes; ping
  cycles do not affect it.
- Header: current local time (`HH:MM:SS`) next to the IP address. The ESP32
  internal RTC is synchronised from NTP every hour; the timezone is editable on
  the web **Settings → Preferences** page and is applied to the clock
  immediately.
- With more than six servers the view rotates to the next page every 7 s;
  values refresh every second (or immediately when a new poll cycle completes).
- The panel is initialised before the Wi-Fi association and shows a splash
  screen with the SSID it is about to join, so it is never blank during boot.
- A full-screen per-server detail view. The identity block uses two compact
  lines: the name with the server uptime and the endpoint, then SSH
  availability, ping reachability/RTT and the rolling one hour average RTT in
  round brackets. Below it are the CPU (model, usage with a bar, load average
  and core count), memory and disk (used/total/percentage with a bar, like
  memory) sections. The info section uses two columns for SSH, ping (with
  consecutive failure count and last error) and the number of active TCP
  sessions reported by `ss`. A bottom action row offers **Back**, **Log** and
  **Service**; **Back** is selected by default and closes the view, **Log**
  opens the SSH poll history, and **Service** opens the per-server service menu.
  Opened from Selection mode with button C.

### Service menu and upgrade check

The **Service** action on the detail screen opens a small menu with **Back** and
**Check for upgrades**. **Back** returns to the server detail screen. **Check
for upgrades** opens a confirmation dialog; **Cancel** is selected by default
and **Proceed** starts the check.

The upgrade check must first be allowed for that server from the web
**Servers** page (**Allow "Check for upgrades" from the device**, off by
default). If it is off, selecting **Check for upgrades** on the device rejects
the command and tells the user to enable the option in the web interface.

The check is read-only and currently implemented for APT only. It runs on the
shared SSH task using the same login credentials as the metrics poller, feeds
the saved password to `sudo -S` over the SSH channel's stdin, and executes:

```sh
sudo -S -p '' sh -c '
out=$(LC_ALL=C apt-get update -qq 2>&1) || { rc=$?; printf "%s\n" "$out" | tail -n 3; exit $rc; }
list=$(LC_ALL=C apt list --upgradable 2>/dev/null) || exit $?
echo "VPSPANEL_COUNT=$(printf "%s\n" "$list" | grep -c /)"
echo "VPSPANEL_LINUX=$(printf "%s\n" "$list" | grep -Ec "^linux-(image|generic)")"
exit 0
' 2>&1
```

The device only receives the package count and a flag for an upgradable
`linux-image-*` / `linux-generic` package, not the full list. The result screen
shows the number of packages waiting for an upgrade and whether the Linux image
is among them. **No packages are installed or upgraded.** The check can take a
minute or two; the progress screen stays responsive while it runs and the
regular SSH poll is skipped until it finishes. Failures (bad sudo password,
missing APT, lock held by another package manager, network error) are shown on
the result screen.

Servers with **Allow "Check for upgrades" from the device** enabled are also
checked automatically:

- after the second SSH poll following device boot;
- once a day at midnight local time.

The latest result is kept per server. On the TFT dashboard a blue `U` appears
before the SSH status on the server card when a Linux image upgrade is
available, and the detail screen's **INFO** section shows the package count and
whether the Linux image is among them (for example `UPG: 3 pkgs (Linux)`). The
web dashboard shows the same package count and Linux image flag plus the blue
`U` badge. While an automatic upgrade poll is running, the footer progress bar
is blue instead of the yellow used by a regular SSH metrics poll.

### Poll log

The **Log** action on the detail screen shows the five most recent SSH polls
for that server, newest first. Each entry starts with a `T+HH:MM:SS` timestamp
measured since the device booted, the matching local world time in round
brackets (`(HH:MM:SS)`) once NTP has synced, and an `OK` or `ERR` marker,
followed by the raw output of the remote stats command or the error message
returned by a failed poll. Polls recorded before the first sync show no world
time. Long output is wrapped and the view
scrolls with A/C; B returns to the detail screen.

The history is bounded: at most five entries are kept per server and each
entry is truncated to 256 characters, so the worst case with the 16-server
limit is about 20 KB of text. Entries for deleted servers are dropped with the
rest of their state.

### Buttons

Three momentary buttons connect between the GPIO and GND (the internal
pull-ups are enabled). The C3 internal pull-ups are weak (about 45k) on every
input; if any button lead is long or the line is noisy, add an external 10k
pull-up from that GPIO to 3V3. This matters most for GPIO 2, which is a
strapping pin that must stay high during boot when its button is released.

| Button | ESP32-C3 | Function                                                     |
| ------ | -------- | ------------------------------------------------------------ |
| A      | GPIO 0   | Boot splash: open Wi-Fi setup; Selection mode: previous card; detail screen: previous action; setup screen: previous key; system/service menu or dialog/settings: previous item (settings edit: decrease value) |
| B      | GPIO 1   | Enter Selection mode / open details / activate the selected detail or service action / press setup key / activate menu item or dialog button / dismiss an upgrade result / select or save a setting |
| C      | GPIO 2   | Selection mode: next card; detail screen: next action; setup screen: next key; system/service menu or dialog/settings: next item (settings edit: increase value) |
| common | GND      |                                                              |

Pressing **A+B** together (within about 100 ms) on the dashboard or detail
screen opens the system menu. Its items are **Back**, **Info**, **Settings**,
**Poll now**, **Reboot** and **Factory reset**. **Back** returns to the
dashboard, **Info** opens a system information screen (free RAM, free flash,
PSRAM, chip temperature, uptime, SSID, MAC, IP address, current Wi-Fi signal in
dBm, the cumulative number of successful Wi-Fi connections since boot (the
initial association counts as 1; reconnects add one each) and the build date; B
returns to the menu), and **Settings** opens the on-device settings screen
described
below. **Poll now** closes the menu and starts an SSH poll immediately, and
**Reboot** restarts the board. **Factory reset** opens a confirmation dialog
(Cancel is selected by default). Confirming clears the server list and all
polling settings, empties the stored Wi-Fi credentials and reboots the board. On
the next boot, if no Wi-Fi credentials are configured, the Wi-Fi setup dialog
opens automatically.

The on-device settings screen lists **WiFi**, **SSH poll**, **SSH timeout**,
**Ping poll**, **Timezone** and **Back**. A/C move the selection and B activates
it. Choosing **WiFi** opens the same on-screen keyboard as the boot splash;
confirming it stores the credentials and reconnects. Choosing an interval, the
timeout or the timezone switches that row into an edit mode: A/C adjust the
value and B saves it. The intervals are limited to 5–3600 seconds and use
coarser steps for longer periods; the SSH timeout is limited to 2–60 seconds
with one-second steps near the minimum and coarser steps above it. The timezone
is edited as a fixed GMT offset in 30-minute steps. Use the web settings page for
full POSIX daylight-saving rules. Every saved change is written to NVS, and a
new timezone is applied to the clock immediately.

The B and C roles are swapped (`VPSPANEL_SWAP_B_C` in
`src/config/input_config.h`): the reliable GPIO 1 button performs the C actions,
while the unreliable GPIO 2 button only moves the selection. Set the macro to
`0` to restore the original mapping.

The boot splash shows `press A to setup WiFi`. Pressing **A** there opens the
Wi-Fi setup screen. **A/C** move the highlight across the virtual keyboard and
**B** presses the highlighted key. The keyboard has lowercase, uppercase and
symbol pages (the `abc` action cycles them) and these action keys:

| Key   | Action                                                        |
| ----- | ------------------------------------------------------------- |
| `Fld` | Switch between the SSID and password fields                   |
| `abc` | Cycle lowercase / uppercase / symbols                         |
| `Spc` | Insert a space                                                |
| `Del` | Delete the last character of the active field                 |
| `Clr` | Clear the active field                                        |
| `OK`  | Save the credentials to NVS and reconnect Wi-Fi               |
| `Esc` | Leave the screen without changing anything                    |

Both fields are prefilled with the credentials currently in use. A valid SSID
is required; a non-empty password must have at least 8 characters. The password
is shown in clear text while editing so it can be verified with three buttons.
After **OK** the credentials are stored in the ESP32 NVS partition, so they
survive reboots without reflashing. The values in
`src/config/wifi_credentials.h` are only the fallback used when NVS has no saved
credentials.

The splash stays up while the boot-time Wi-Fi association runs, and for two
seconds after leaving the setup screen.

While the setup screen is open, Wi-Fi is powered down, mDNS and the web server
listener are stopped, and no new SSH poll is started. Leaving the screen
reconnects Wi-Fi (restoring mDNS and the web server once an IP address is
available) and polling resumes on the next cycle.

Behaviour:

- A short press of **B** on the dashboard enters Selection mode. The selected
  card gets a highlighted border and automatic paging stops.
- In Selection mode **A** and **C** move the selection to the previous/next
  card. Selection wraps around and follows across page boundaries.
- **B** opens the detail screen of the selected card. **B** there returns to
  the dashboard with the card still selected.
- 30 seconds without a button press leaves Selection mode and resumes automatic
  paging. The timeout is `VPSPANEL_SELECTION_TIMEOUT_MS` in
  `src/config/input_config.h`; the pins and the active level live there too.

The module's XPT2046 touch controller is not used. The chip does answer on SPI,
but a resistive panel needs its four analog lines (`X+ X- Y+ Y-`) connected to
the controller, and on this module that connection is open: all four touch
channels read floating values and `T_IRQ` never asserts even while pressing.
Consequently `T_CS` and `T_IRQ` do not have to be wired.

### Wiring

![VPS Monitor wiring diagram](doc/wiring.svg)

The diagram also shows the recommended 100 µF capacitor between 5V and GND and
the 10 kΩ pull-ups from each button GPIO to 3V3.

| TJCTM24024-SPI | ESP32-C3 | Note                                   |
| -------------- | -------- | -------------------------------------- |
| VCC            | 3V3      |                                        |
| GND            | GND      |                                        |
| CS             | GPIO 7   |                                        |
| RESET          | GPIO 10  |                                        |
| DC             | GPIO 3   |                                        |
| MOSI           | GPIO 6   |                                        |
| SCK            | GPIO 4   |                                        |
| LED            | 3V3      | see backlight note below               |

The display is used write-only, so **MISO (GPIO 5) is not connected**. The touch
pins of the module (`T_CLK`, `T_CS`, `T_DIN`, `T_DO`, `T_IRQ`) are also left
unconnected — see the note above.

These are the defaults in `src/config/display_config.h`, mirrored by the `-DTFT_*`
flags in `platformio.ini`; change both to match your board. Avoid GPIO 2, 8 and 9
(strapping pins), GPIO 11-17 (SPI flash) and GPIO 18/19 (USB).

### Configuration

- `src/config/display_config.h` — feature flag, wiring documentation, rotation
  and backlight defaults.
  - `VPSPANEL_HAS_DISPLAY` — set to `0` to build the firmware without the
    display and buttons (no display task is started, so the TFT is not drawn
    and the buttons are not read).
  - `VPSPANEL_TFT_*` — the pin values TFT_eSPI must use,
    `VPSPANEL_TFT_ROTATION` (`1` or `3`; use `3` if the image is upside down),
    and `VPSPANEL_TFT_BL` / `VPSPANEL_TFT_BACKLIGHT_ON`.
- `src/config/input_config.h` — button pins (`VPSPANEL_BUTTON_A_PIN`,
  `VPSPANEL_BUTTON_B_PIN`, `VPSPANEL_BUTTON_C_PIN`,
  `VPSPANEL_BUTTON_ACTIVE_LOW`), the B/C role swap (`VPSPANEL_SWAP_B_C`) and
  the Selection-mode timeout.
- `src/config/time_config.h` — world clock defaults:
  - `VPSPANEL_TZ` — default POSIX timezone string, `"UTC-3"` (GMT+3; POSIX
    inverts the sign). It can be changed at runtime from the web **Servers →
    Settings** page, or on the TFT from **System menu → Settings** (fixed GMT
    offsets in 30-minute steps), and is persisted in NVS. Use a full POSIX rule
    (e.g. `"CET-1CEST,M3.5.0,M10.5.0/3"`) for daylight saving; the web page
    accepts arbitrary rules.
  - `VPSPANEL_NTP_SERVER1` / `VPSPANEL_NTP_SERVER2` — NTP servers, default
    `pool.ntp.org` and `time.google.com`.
  - `VPSPANEL_NTP_SYNC_INTERVAL_MS` — resync period, default one hour.
- `platformio.ini` — the matching `-DTFT_*` / `-DUSER_SETUP_LOADED` build flags
  that configure the **TFT_eSPI library
  itself** (driver, 240x320 size, pins, 40 MHz SPI, fonts 1/2/4).
  TFT_eSPI is compiled as a separate library and does
  not see this project's headers, so these flags are the authoritative setup for
  the driver. `static_assert`s in `TftDashboard.cpp` fail the build if they drift
  from `display_config.h`.
- `include/tft_c3_regbase_fix.h` — force-included workaround for TFT_eSPI 2.5.43
  on ESP-IDF 5.x: the library passes `SPI2_HOST` (value `1`) to
  `REG_SPI_BASE()`, while IDF 5.x expects the hardware instance (`2`). Without
  the fix every SPI register pointer becomes a bare offset and the firmware
  panics with `Store access fault` at address `0x10`. Delete it once TFT_eSPI
  fixes its C3 port.

> Pins are deliberately passed as build flags: an `include/User_Setup.h` in the
> project only affects the project's own sources, not the TFT_eSPI library
> build. Relying on it makes the library fall back to its default ESP8266 pin
> map (GPIO 12-15, the ESP32-C3 SPI-flash pins), which hangs the chip as soon as
> it touches the bus.

**Backlight:** most modules wire `LED` straight to 3V3, which is why
`VPSPANEL_TFT_BL` defaults to `-1`. Only set it to a GPIO if your module has a
backlight transistor; a bare LED pin can draw more current than a GPIO should
source. If colours are inverted (light background instead of dark), add
`-DTFT_INVERSION_ON=1` to `build_flags` in `platformio.ini`.

The panel is drawn from its own 10 KB FreeRTOS task, so a slow SPI refresh never
blocks HTTP responses or the SSH poller. A separate tiny task samples the three
buttons every 2 ms and debounces them by integrating the pin level over time:
about 20 ms of net pressed time accepts a press, and about 10 ms of net
released time accepts the release. Unlike a "must stay stable for 20 ms" rule,
a single noisy sample cannot hold a released button latched as pressed (which
used to make the next press disappear). Unlike a fixed sample count, the
window stays 20 ms even when the task is delayed by Wi-Fi or a long redraw, so
neither a busy system nor contact bounce can swallow or duplicate a tap.

## Built-in status LED

The board's built-in LED gives feedback even when the panel is absent or before
Wi-Fi is up:

- **Wi-Fi connecting / reconnecting** — 2 Hz blink.
- **Polling cycle running** — 2 Hz blink.
- **Idle** — off.

On most ESP32-C3 boards (ESP32-C3 SuperMini and similar) the built-in LED is a
plain single-colour LED on GPIO 8 wired to 3V3, so it lights when the pin is
driven LOW. That is the default. The official ESP32-C3-DevKitM-1 instead has an
addressable WS2812 RGB LED on GPIO 8; the Arduino core exposes it as
`LED_BUILTIN`. Configuration lives in `src/config/led_config.h`:

- `VPSPANEL_LED_PIN` — defaults to GPIO 8; set to `-1` on a board with no usable
  built-in LED.
- `VPSPANEL_LED_ADDRESSABLE` — `0` (default) for a plain GPIO LED, `1` for the
  WS2812/RGB LED of the official DevKitM-1 (`LED_BUILTIN` API).
- `VPSPANEL_LED_ACTIVE_HIGH` — plain LEDs only; `0` (default) for an LED wired
  to 3V3, `1` for an LED wired to GND.

The LED is serviced from the loop task (`StatusLed::update()` is non-blocking)
and also from the blocking Wi-Fi connect loop in `setup()`.

## Architecture

```
partitions.csv                   4 MB flash layout: two OTA application slots
src/
├── main.cpp                     composition root: wiring, Wi-Fi, tasks
├── config/
│   ├── display_config.h             TFT enable flag, pins, rotation
│   ├── input_config.h               button pins, active level, selection timeout
│   ├── led_config.h                 built-in status LED pin / polarity
│   ├── time_config.h                default timezone, NTP servers, sync interval
│   ├── build_info.h                 compile-time build date/time stamp
│   ├── wifi_credentials.example.h   template (committed)
│   └── wifi_credentials.h           real credentials (git-ignored)
├── domain/                      business logic, no Arduino UI/HTTP/storage code
│   ├── AppSettings.h            SSH/ping intervals, SSH timeout, timezone
│   ├── ConfigJson.{h,cpp}       JSON schema shared by NVS and web backup/restore
│   ├── ServerConfig.h           one monitored host (plain data)
│   ├── ServerMetrics.h          one SSH measurement (plain data)
│   ├── PingResult.h             one ICMP reachability measurement (plain data)
│   ├── HealthStatus.h           OK/warning/error levels and failure threshold
│   ├── WorldTime.h              internal-RTC wall clock validity and epoch access
│   ├── MetricsParser.{h,cpp}    parses "LOAD:.. RAM:.. DISK:.. CORES:.. CPU_MODEL:.. UPTIME:.. TCP:.. CPU:.."
│   ├── ServerStore.h            persistence port (interface)
│   ├── ServerRegistry.{h,cpp}   thread-safe server list + settings CRUD
│   ├── IMetricsProvider.h       SSH metrics transport port (interface)
│   ├── IPingProvider.h          ICMP ping transport port (interface)
│   ├── IUpgradeChecker.h        read-only upgrade-check transport port
│   ├── UpgradeCheck.h           upgrade-check result value type
│   ├── UpgradeCheckService.{h,cpp}  one-at-a-time upgrade-check scheduler
│   └── MonitorService.{h,cpp}   scheduling, polling, latest results
├── infra/                       concrete adapters for the outside world
│   ├── NvsServerStore.{h,cpp}   JSON config in the NVS flash partition
│   ├── NvsWifiCredentialStore.{h,cpp}  Wi-Fi credentials in NVS
│   ├── SshMetricsProvider.{h,cpp}  LibSSH-ESP32 implementation
│   ├── SshUpgradeChecker.{h,cpp}  APT check over SSH/sudo
│   ├── PingProvider.{h,cpp}     lwIP ICMP echo implementation
│   ├── ButtonInput.{h,cpp}      debounced A/B/C button presses
│   └── StatusLed.{h,cpp}        built-in LED: Wi-Fi + polling feedback
└── presentation/                output only, talks to the domain services
    ├── ConsoleView.{h,cpp}      serial output (MonitorService listener)
    ├── WebDashboard.{h,cpp}     HTTP routes, forms, JSON API
    ├── TftDashboard.{h,cpp}     ILI9341 dashboard (optional)
    ├── TftTheme.h               shared TFT palette and panel geometry
    ├── WifiSetupDialog.{h,cpp}  on-screen Wi-Fi credential keyboard
    └── WebAssets.h              HTML/CSS/JS in flash (PROGMEM)
include/
└── tft_c3_regbase_fix.h         TFT_eSPI + IDF 5.x C3 register fix
```

TFT driver configuration (TFT_eSPI) lives in `platformio.ini` build flags, not in
an `include/User_Setup.h`: library sources are compiled without the project
`include` path.

Dependency direction: `presentation`/`infra` → `domain`. The domain never
includes `WiFi.h`, `WebServer.h`, `Preferences.h` or libssh. That means the
polling rules and parsers can be unit-tested or reused without the web UI, and a
different presentation (MQTT, display, etc.) only needs to observe
`MonitorService`.

### Threading

- **Loop task** — runs the web server and Wi-Fi supervision. `SET_LOOP_TASK_STACK_SIZE`
  is set to 16 KB.
- **SSH polling task** — dedicated 40 KB stack for libssh/mbedTLS. It polls
  when `MonitorService::pollDue()` says so and also runs a requested service
  upgrade check. `libssh_begin()` is called once from `setup()` before the task
  starts.
- **Ping task** — separate 8 KB task that calls `MonitorService::pingAll()` when
  `pingDue()` says so. It never waits for SSH, so reachability and RTT keep
  updating while an SSH poll is blocked on a slow host.
- **Display task** — 10 KB stack (only when `VPSPANEL_HAS_DISPLAY = 1`). It
  redraws the TFT at its own pace and never touches the network. The panel is
  initialised from `setup()` before Wi-Fi, then handed over to this task.
- **Button task** — 2 KB stack, samples the A/B/C pins every 2 ms and debounces
  them with a time-based integrator, independently of the display, so a tap is
  not lost while the panel is being redrawn, a delayed sample does not stretch
  the debounce window, and noise cannot latch a button.
- **Status LED** — no task of its own: non-blocking `StatusLed::update()` calls
  from the loop task and the boot-time Wi-Fi connect loop drive the blink.
- Shared state (`ServerRegistry`, latest metrics) is protected by FreeRTOS
  mutexes. A slow or unreachable server delays the next poll, not the web UI.

## Where the data lives

| Data                          | Location                                             |
| ----------------------------- | ---------------------------------------------------- |
| Server list, poll settings    | NVS namespace `vpspanel`, key `config` (JSON blob)    |
| Wi-Fi SSID/password, hostname | `src/config/wifi_credentials.h` (git-ignored)         |
| Latest metrics and pings      | RAM, per server (`MonitorService`)                    |

Notes:

- Live metrics are intentionally **not written to flash on every poll**. NVS
  would receive ~5 800 writes/day per configured cycle, which is unnecessary
  flash wear. They are refreshed automatically after a reboot.
- NVS is limited to 20 KB on the `huge_app.csv` partition; the JSON config for
  16 servers is only a few KB.
- `board_build.partitions = huge_app.csv` is required because the LibSSH
  firmware (~1.5 MB) does not fit the default 1.3 MB application slot. There is
  no OTA slot with this layout.

## Security notes

This is a LAN tool, not a hardened gateway:

- SSH host keys are **not** verified (`ssh_session_is_known_server` is not used).
- SSH passwords and the whole configuration are stored **unencrypted** in NVS,
  as are the Wi-Fi credentials entered on the setup screen.
- HTTP (not HTTPS) with no authentication.

Use a dedicated low-privilege SSH account with a command-restricted key/password,
keep the device on a trusted network, and do not expose port 80 to the internet.

## Serial output

```
========================================
  VPS Monitor - ESP32 SSH dashboard
========================================
Storage: configuration loaded from flash (NVS)
Settings: SSH poll every 60 s, ping every 15 s, SSH timeout 10 s
Servers: 2 configured (max 16)
  1. vps-1  192.168.1.10:22  user=monitor  enabled
  2. vps-2  example.com:2222  user=root  paused
Wi-Fi: connected, IP 192.168.1.50
Web UI: http://192.168.1.50/
mDNS: http://vpspanel.local/
Free heap: 245000 bytes
[ping] vps-1 (192.168.1.10:22) 4 ms
[poll] checking 2 server(s)
[ ok ] vps-1 (192.168.1.10:22) cpu=12.5% load=0.15 mem=143/7951 MB disk=4123/40258 MB (10%) (812 ms)
[poll] done: 1 server(s) in 838 ms
```

## Tuning

- `kPollTaskStack` / `kPingTaskStack` in `src/main.cpp` — increase the SSH stack
  if SSH crashes with stack overflow (LibSSH's own exec example uses 51 KB).
- SSH poll interval 5–3600 s, ping interval 5–3600 s, SSH timeout 2–60 s and
  the POSIX timezone (the intervals and timeout are editable on the device and
  the web page). The two intervals are independent.
- The ping probe uses one ICMP echo with a 1 s reply timeout
  (`src/infra/PingProvider.cpp`).
- The remote command is a single line in
  `src/infra/SshMetricsProvider.cpp`; extend the parser in
  `src/domain/MetricsParser.cpp` if you add metrics.
- Display refresh (1 s), paging interval (7 s), button sampling (2 ms), the
  button debounce window (about 20 ms press / 10 ms release of net time) and
  servers per page are constants in
  `src/presentation/TftDashboard.cpp` / `src/infra/ButtonInput.h`; the
  Selection-mode timeout is in `src/config/input_config.h`, and the setup
  keyboard layout/pages are in `src/presentation/WifiSetupDialog.cpp`. The
  display task stack is set in `src/main.cpp` (10 KB).
