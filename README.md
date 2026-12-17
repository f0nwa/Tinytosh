🌐 Language: **English** | [Русский](README.ru.md)

# 🖥️ Tinytosh

![Tinytosh Showcase](img/showcase_1.jpg)

> **The open-source, retro-styled desktop companion.** > Part smart display, part hardware monitor, 100% hackable.

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![Version](https://img.shields.io/badge/version-1.4.3-purple.svg)
![Platform](https://img.shields.io/badge/platform-ESP32--C3-green.svg)
![App](https://img.shields.io/badge/desktop_bridge-Rust_%7C_Tauri-orange.svg)

> ℹ️ **Enhanced Fork Notice:** This repository (`f0nwa/Tinytosh`, **v1.4.3**) is an actively maintained fork of the original [Tinytosh](https://github.com/VladimirGitsarev/Tinytosh) project by **Uladzimir Hitsarau (`VladimirGitsarev`)**, branched from upstream firmware `v1.1.5` ([`0541236`](https://github.com/VladimirGitsarev/Tinytosh/commit/0541236e28a88302a4ba1bb4ab0535c27aba4aa7)). It keeps full hardware and case compatibility while adding the Pixel Macintosh companion screen, EN/RU localization with Cyrillic OLED, dual-slot Wi-Fi OTA with rollback and emergency AP recovery, JSON config backup/restore, non-blocking TLS/HTTP reliability fixes, Flash/RAM optimizations, and automated CI builds. See the full [Fork Changelog](docs/CHANGELOG.md).

---

## ✨ What's New in This Fork (`v1.4.3`)

- **🖥️ Pixel Macintosh Companion Screen:** Animated retro Mac face enabled by default first in the cycle (before the clock, including on upgrade from older versions), featuring 9 mood expressions, weather/music/PC/day-night background effects, manual wink, 4-second reactions for Wi-Fi and Bambu print events, pause lock, and full support in the Web Panel, `TinytoshPC`, and Wokwi simulator.
- **🌐 Full EN / RU Localization:** Separate language settings for the Web Panel / `TinytoshPC` (including system tray and Wi-Fi setup portal, plus translated `/update` firmware upload page) and the OLED display (Cyrillic rendering via `U8g2_for_Adafruit_GFX`), dedicated EN and RU default firmware builds, bilingual Web Installer (`index.html` + `site-ru.json` + translated `esp-web-tools` dialog), and EN/RU Wokwi simulator.
- **🔄 Dual-Slot Wi-Fi OTA, Rollback & Recovery AP:** Custom [`partitions_ota.csv`](TinytoshESP32/partitions_ota.csv) (two 1.94 MB OTA slots), one-click GitHub Pages updates (TLS verification + SemVer check) and chunked manual `.bin` uploads from both the Web Panel and `TinytoshPC`. New firmware auto-validates after 5s (automatic rollback on boot failure), plus a manual **Rollback** button in the Web Panel and a **boot-time button recovery gesture** (hold after the `hello` splash) that opens an offline `Tinytosh` AP (password: `Tinytosh`, `http://192.168.4.1`) for Wi-Fi reconfiguration or `.bin` upload from a phone.
- **💾 JSON Config Backup & Restore:** Export and import your full device configuration as `.json` from the Web Panel or `TinytoshPC` (with USB fallback). Config loading uses a lightweight `Config` struct (instead of full `AppState`), and imports use zero-copy filtered JSON parsing (`ConfigImport.h`) freeing request buffers before NVS writes.
- **🌍 Reliable Network Sources & Time:** Switched IP geolocation to `ipwho.is` (with retry) and Moon Info to `Sunrise-Sunset.org v2`, added 3 redundant NTP servers (`ru.pool.ntp.org`, `pool.ntp.org`, `time.cloudflare.com`), fixed POSIX timezones in `zones.cpp`, and added `INPUT_PULLDOWN` for TTP223 touch buttons.
- **🛡️ Non-Blocking Architecture, TLS Stability & Diagnostics:** Cooperative TLS pause between `BambuWorker` and `BgUpdateTask`, safe streaming `HttpFetch::getText()` across all HTTPS services (eliminating `HTTPClient::getString()` hangs on ESP32-C3), independent per-service and per-item retry backoff with night-mode scaling and `age_sec` freshness across all services (`ServiceRetry.h`), compact `StockService` query (`?range=1d&interval=1d`), frame-stepped `DisplayTransition`, non-blocking `PanelServer` with `/diagnostics` telemetry, non-blocking `WiFiManager`, NVS `cfg_prev` auto-recovery, `6144` B USB buffer with `SAVE_ACK`, smart `WiFi.setSleep`, and single-instance protection in `TinytoshPC`.
- **⚡ Flash & RAM Optimizations:** Build-time gzip compression for all Web Panel static assets (`style.css`, `i18n.js`, `app.js`), OLED unchanged-frame skipping (`flushDisplay`), streaming aircraft & route JSON parsers (`AircraftResponse::read` / `readRoutes`, saving ~7.5 KB peak heap during TLS), lightweight `GET /status` polling, Web Serial stale-port reset on the Web Installer, and `-D CORE_DEBUG_LEVEL=0` (`firmware.bin` fits at **85.5%** of an OTA slot).
- **🧪 Automated Testing & Unified `1.4.3` Releases:** 16 C++ host tests (`tests/`), Rust unit tests (`cargo test --locked`), unified SemVer `1.4.3` across firmware, `TinytoshPC`, and manifests, plus GitHub Actions workflows for EN/RU binaries, desktop releases, and GitHub Pages.

---

## 🚀 Get Started (The Easy Way)

**You do not need to compile code to use Tinytosh.** This repository hosts a **Web Installer** and a complete **Interactive Setup Guide**. You can flash your device directly from your browser in under 2 minutes.

[👉 **Launch Setup Guide & Web Flasher**](https://f0nwa.github.io/Tinytosh/)  
*(Click above to view the assembly guide, wiring diagrams, and configure your device)*

**🕹️ Not ready to build one yet?** Try Tinytosh right in your browser with Wokwi — no wiring, no printing, no assembly required: [▶️ **Launch Simulator (EN)**](https://wokwi.com/projects/483533982032159745) · [▶️ **Launch Simulator (RU)**](https://wokwi.com/projects/483534302256849921) (or see [`TinytoshSimulator/README.md`](TinytoshSimulator/README.md) to run it locally in VS Code).

> ⚠️ **The simulator is a preview, not firmware for your device.** Everything it shows is mock data: there's no Wi-Fi, no location detection, no live APIs, no settings panel, and no PC connection. Don't flash the simulator build onto a real Tinytosh — use the [Web Installer](https://f0nwa.github.io/Tinytosh/) or build `TinytoshESP32/` to get the complete firmware.

---

## 🧐 What is this?

**Tinytosh** is a DIY project that fits a smart dashboard inside a tiny, 3D-printed Macintosh-style case. It connects to your WiFi to display useful information or hooks up to your PC via USB or Wi-Fi to show real-time hardware stats.

### Available Screens & Services
* 🕒 **Internet Clock:** Auto-syncs time and date based on your location.
* 📅 **Calendar & Holidays:** Displays the current date, a full monthly grid, and tracks national public holidays based on your country.
* 🌤️ **Weather Station:** Live Temperature, Humidity, and Forecasts (via Open-Meteo). Choose a "With Header" or "No Header" layout, each with its own set of up to 3 or 6 selectable extra values (Feels Like, Humidity, Wind, Precipitation, Pressure, Visibility).
* 🍃 **Air Quality:** Monitor local AQI levels (US & EU Standards), with the same "With/No Header" layout choice and up to 3 or 6 selectable pollutant readings (PM2.5, PM10, NO2, CO, CO2, SO2, Ozone, Dust, UV Index, Methane).
* ☀️ **Daylight Info:** Tracks sunrise, sunset, solar noon, and day length.
* 🌑 **Moon Info:** Tracks the current lunar phase, illumination percentage, and precise moonrise/moonset times with dynamically rendered graphics.
* 🛰️ **ISS Tracker:** Follow the International Space Station live on a world map with its orbit path, the country (or ocean) it's currently over, altitude, speed, and distance from you, in kilometers or miles.
* 🛩️ **Flight Radar:** Track nearby aircraft by callsign, altitude, speed, distance, track, type, or route. Switch between a live multi-aircraft **Radar** view or a dedicated **Closest Aircraft** dashboard, in Aviation (kt/ft) or Metric (km/h/m) units.
* 🌍 **Population Info:** Live dashboard displaying a second-by-second calculated world and country population ticker with annual growth rates.
* 📊 **Stock Tracker:** Track market data for **up to 5** global assets, ETFs, and Mega-Cap Tech at once with daily trend indicators.
* 📈 **Crypto Tracker:** Watch **up to 5** of your favorite coins (from top 75 global cryptos) with price and trend indicators.
* 💱 **Currency Tracker:** Track exchange rates for **up to 5** fiat currency pairs with custom scaling multipliers.
* 🖥️ **PC Hardware Monitor:** Connects via **USB** or **Wirelessly** to your Windows/Mac/Linux computer to show CPU Load, RAM Usage, and Network Speeds in real-time!
* 🎧 **PC Media:** Displays currently playing track, artist, album, and playback status streamed directly from your connected computer.
* 🖨️ **Bambu 3D Printer:** Local network telemetry for your Bambu Lab printer (progress, temperatures, fans, and print status) featuring smart layouts for IDLE and PRINTING modes.
* 🖥️ **Pixel Macintosh:** Animated retro Mac face enabled by default first in the cycle (before the clock) on both fresh installs and upgrades from older versions without this screen. Features 9 expressions, ambient effects (weather, music, PC load, day/night), manual wink, and sleep mode at night when the OLED stays on. Hold the button to pause screen rotation while the face keeps moving.
  * Wi-Fi loss or recovery and Bambu print starts, completions and errors trigger a four-second reaction. The interrupted screen then returns for its remaining time. If the face is already visible, rotation waits for the reaction to finish. You can disable pop-ups in the Pixel Macintosh settings.

### ✨ Key Features
* **🧩 Modular Dashboard:** The heart of Tinytosh. Enable or disable any of the screens above to build exactly the device you want — a full 14-screen rotation, a dedicated crypto ticker, or anything in between. Toggle screens on/off instantly via the Web Panel or PC App, no reflashing required.
* **🎛️ Per-Screen Configuration:** It's not just *which* screens you show — it's *how* they look. Every screen has its own dedicated settings (units, minimal vs. full layouts, with/without header modes, full names vs. compact tickers, and more), so each one behaves exactly the way you prefer.
* **🎨 OLED Theme Engine:** Procedural design system. Pick 4 base colors, and the engine automatically calculates all hover states, UI borders, and muted text tones for both the Web Panel and PC app!
* **🔌 Hardware Setup:** Customize your I2C pinout, and choose whether your button is a Touch Sensor or a physical Switch (plus its GPIO pin), directly from the Web Panel without touching the code.
* **⚡ Instant Live Sync:** Change a setting on the Web Panel or PC App and watch it apply on the OLED right away — no reboots, no waiting, no manual refresh.
* **📍 Smart Location:** Auto-detect your location via IP or manually set your exact coordinates, country, and native timezone. *(Tip: for the most accurate Flight Radar results, enter your precise coordinates manually instead of relying on auto-detect.)*
* **🔀 Drag & Drop Reordering:** Fully customize your display sequence. Grab and drag screens to change their order. The configuration UI dynamically rearranges itself to match your custom layout perfectly.
* **👆 Button Controls:** Supports an optional TTP223 touch sensor *or* a physical momentary switch — just pick which one you wired in Hardware Setup. **Single Tap** to advance to the next screen (or wake the display), **Double Tap** to jump back to the previous one, **Long Press** to lock/unlock auto-rotation to keep your favorite screen visible indefinitely, and **Boot Recovery** to reopen Wi-Fi setup or upload firmware without USB:
  * **Entering Recovery Mode & Updating from a Phone:**
    1. **Download the OTA firmware file to your phone in advance** (while online): [`app-en.bin`](https://f0nwa.github.io/Tinytosh/app-en.bin) (English default) or [`app-ru.bin`](https://f0nwa.github.io/Tinytosh/app-ru.bin) (Russian default). *(Also attached to [GitHub Releases](https://github.com/f0nwa/Tinytosh/releases). Do **not** use `Tinytosh.bin` / `Tinytosh-ru.bin` — those are full factory images for USB flashing only.)*
    2. Power on Tinytosh and wait until the **`hello`** splash screen appears *(do not touch a TTP223 sensor before plugging in power — it auto-calibrates on startup)*. Touch and hold the sensor/button while `hello` is displayed; when **`Recovery Mode / Hold 2s then release`** appears, keep holding for ~2 seconds and release within 4 seconds.
    3. Connect your phone to the offline **`Tinytosh`** Wi-Fi network (password **`Tinytosh`**).
    4. Open **`http://192.168.4.1`** in a **regular browser** (Safari / Chrome) rather than the pop-up captive portal window — file upload often fails inside captive portals.
    5. Tap **Update**, choose the downloaded `app-en.bin` or `app-ru.bin`, and wait for Tinytosh to reboot. *(You can also configure Wi-Fi, view Info, or Restart from the same portal.)*
* **👻 Smart Auto-Hide:** PC Monitor and PC Media screens can intelligently hide themselves and skip rotation when your PC is off, disconnected, or no media is playing.
* **⏱️ Custom Data Sync Intervals:** Override the global refresh rate on a per-screen basis. Set Weather, Air Quality, Stocks, Crypto, or Currency to sync more (or less) often than the rest of your dashboard.
* **🌙 Night Mode & Power Saving:** Set a quiet schedule to minimize sleep distractions. Choose between *Dim Display*, *Turn Display Off*, or *Dim then Turn Off* (featuring an extra time picker for gradual dimming). Features "Smart Latching" (waits for the primary screen before sleeping), 10x slower background API fetching to save power, and a temporary 30-second wake feature via the physical button.
* **🆓 Zero Config APIs:** Uses free public APIs. No API keys required.
* **🔒 Privacy First:** No accounts, no cloud tracking. Everything runs locally on the ESP32.

![Interface Demo](img/web_panel_demo.gif)

---

## 🛠️ The Software Stack

For developers, makers, and the curious, here is how the magic happens. The project consists of three distinct software parts:

### 1. Firmware (ESP32-C3)
*Written in C++ using the Arduino Framework.*

* **🧱 Service-Oriented Architecture:** Firmware logic is split into focused, single-responsibility services (`DisplayService`, `TimeService`, `DataSyncService`, `HardwareService`, `NightModeService`, and more) instead of one monolithic sketch — keeping the codebase easy to read, extend, and hack on.
* FreeRTOS tasks fetch service data and maintain the Bambu connection. While sending the settings page, the firmware continues polling the button and refreshing the OLED.
* Open `/diagnostics` on the device to check peak loop, button and HTTP delays, available memory and transfer errors since startup. Panel responses have a two-second idle timeout and an eight-second total budget per response. OTA uses separate timeouts.
* **⏱️ Granular Data Scheduling:** A dedicated `DataSyncService` tracks fetch timing independently per screen, so Weather, AQI, Stocks, Crypto, and Currency can each sync on their own custom interval instead of a single global timer.
* **🔄 Universal Config Sync:** The device uses a unified JSON configuration payload, allowing it to instantly accept and apply settings over the local Web Server or via the PC Serial/USB connection.
* **🌐 mDNS Support:** Easily access the device's Web Panel without memorizing IPs using its unique local domain (e.g., `http://tinytosh-ab12.local`).
* **🔐 Hardware Pairing Lock:** Telemetry streams are protected. Tinytosh securely pairs to the active PC to ensure multiple computers on the same network don't fight over the display.
* **🖼️ Dynamic Rendering:** The `DisplayService` handles the OLED. It supports "partial screen buffering," allowing for complex transition effects (like dissolving pixels or sliding curtains) without needing a massive frame buffer.

#### 🏗️ Build & Compile Guide

**Web Installer: No Coding Required**

This is the fastest way to get started. You do not need to install VS Code, Arduino, or any drivers.
1.  Connect your ESP32-C3 to your computer via USB.
2.  Open the **[Tinytosh Web Installer](https://f0nwa.github.io/Tinytosh/)** in a Chromium-based browser (Chrome, Edge, Opera, Brave).
3.  Click **"Connect"** and select your device from the list.
4.  Click **"Install Tinytosh"** to flash the latest firmware automatically.

You can build this project using **PlatformIO** (VS Code) or the **Arduino IDE**.

**Option A: PlatformIO** This is the "Gold Standard" as it manages dependencies and board settings automatically. The firmware folder already ships with a ready-to-use [`platformio.ini`](TinytoshESP32/platformio.ini) — simply open `TinytoshESP32/` in VS Code and hit **Build** (requires PlatformIO Core 6.2.0 or newer). For reference, it looks like this:

```ini
[platformio]
src_dir = .

[env:esp32-c3-supermini]
; pioarduino platform: Arduino core 3.3.12 (official espressif32 platform is stuck on core 2.x)
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.312-1/platform-espressif32.zip
board = esp32-c3-devkitm-1
framework = arduino
monitor_speed = 115200
board_build.partitions = partitions_ota.csv
extra_scripts = pre:scripts/compress_web_assets.py
build_src_filter = +<*> -<build/> -<.pio/> -<scripts/> -<web/>
build_flags =
    -D ARDUINO_USB_MODE=1
    -D ARDUINO_USB_CDC_ON_BOOT=1
    -D CORE_DEBUG_LEVEL=0
lib_deps =
    https://github.com/tzapu/WiFiManager.git
    bblanchon/ArduinoJson @ ^6.21.0
    adafruit/Adafruit SSD1306 @ ^2.5.7
    adafruit/Adafruit GFX Library @ ^1.11.5
    adafruit/Adafruit BusIO @ ^1.14.1
    olikraus/U8g2_for_Adafruit_GFX @ ^1.8.0
    mathertel/OneButton @ ^2.5.0
    knolleary/PubSubClient @ ^2.8

[env:esp32-c3-supermini-ru]
extends = env:esp32-c3-supermini
build_flags =
    ${env:esp32-c3-supermini.build_flags}
    -D TINYTOSH_DEFAULT_LANG=\"ru\"
```

**Option B: Arduino IDE** If you prefer the Arduino IDE, you must install the external libraries manually via the Library Manager (`Sketch` -> `Include Library` -> `Manage Libraries...`).:

| Library Name | Author | Purpose |
| :--- | :--- | :--- |
| **WiFiManager** | *tzapu* | Captive portal for WiFi setup |
| **ArduinoJson** | *Benoit Blanchon* | Parsing API data and settings |
| **Adafruit SSD1306** | *Adafruit* | Driver for the OLED screen |
| **Adafruit GFX Library** | *Adafruit* | Core graphics and text support |
| **U8g2_for_Adafruit_GFX** | *olikraus* | Cyrillic font rendering on the OLED |
| **OneButton** | *Matthias Hertel* | Touch button handling and long presses |
| **PubSubClient** | *Nick O'Leary* | MQTT client for Bambu Lab printer telemetry |

> ⚠️ **Important:** When installing `Adafruit SSD1306`, the IDE may ask if you want to install dependencies like **"Adafruit BusIO"**. Click **"Install All"** to ensure the screen works correctly.

**Board Settings:** Install the latest **esp32** board package by *Espressif Systems* (v3.3.12 or newer) via the Boards Manager, then set these options under the `Tools` menu before compiling:

| Setting | Value | Why |
| :--- | :--- | :--- |
| **Board** | `ESP32C3 Dev Module` | Matches the ESP32-C3 SuperMini |
| **USB CDC On Boot** | `Enabled` | Logs and the PC app's USB connection go through the native USB port. The firmware won't compile with it disabled. |
| **Partition Scheme** | `Huge APP (3MB No OTA/1MB SPIFFS)` | Required in Arduino IDE (OTA disabled). For dual-slot OTA (`partitions_ota.csv`), build with PlatformIO |

> 💡 PlatformIO users can skip this: the included `platformio.ini` already sets all of the above.

**Note on Built-in Libraries:** The following libraries are required but **do not** need to be installed separately. They are included in the ESP32 Board Package:
* `WiFi.h` & `WiFiServer.h`
* `WiFiClientSecure.h`
* `HTTPClient.h`
* `Preferences.h`
* `Wire.h` (I2C)
* `time.h`
* `ESPmDNS.h`

### 2. PC Bridge App (Desktop)
*Written in Rust 🦀 & Tauri.*

To display PC statistics (CPU/RAM/Net) and manage device settings, the ESP32 uses a lightweight helper app running on the computer.
* **Cross-Platform:** Runs on Windows, macOS, and Linux from a single codebase.
* **Dynamic UI Rendering:** The PC app dashboard physically mirrors your device! Configuration panels automatically reorder themselves in real-time to match the exact screen sequence you set on your Tinytosh.
* **Wireless Telemetry (mDNS):** The PC app automatically discovers Tinytosh devices on your local network. You can broadcast your PC's hardware stats completely wirelessly!
* **Smart Connection Fallback:** The app constantly monitors your hardware and instantly prioritizes a wired USB connection for maximum stability. Yank the USB cable? The app instantly and silently falls back to Wi-Fi to keep the data flowing with zero hesitation.
* **Native Telemetry:** Fetches system stats directly from the OS kernel—no third-party bloatware (like AIDA64) required.

**Build it yourself:**
```bash
cd TinytoshPC
npm install
npm run tauri build
```

### 3. Browser Simulator (Wokwi)
*A standalone, hardware-free build of the display logic.*

The [`TinytoshSimulator`](TinytoshSimulator/) folder is a simplified [Wokwi](https://wokwi.com/) simulation — no WiFi, no API calls, no settings panel, just realistic mock data driving the exact same `Config` struct and screen-drawing code as the real firmware. It's the fastest way to see every screen, layout option, and button gesture in action without owning any hardware.

[**🕹️ Run the EN/RU Simulator locally**](TinytoshSimulator/README.md) with Wokwi for VS Code and PlatformIO.

> ⚠️ **The simulator is a preview, not firmware for your device.** Everything it shows is mock data: there's no Wi-Fi, no location detection, no live APIs, no settings panel, and no PC connection. Don't flash the simulator build onto a real Tinytosh — use the [Web Installer](https://f0nwa.github.io/Tinytosh/) or build `TinytoshESP32/` to get the complete firmware.

---

## 🖨️ Hardware & 3D Files

The case is designed to be **screwless**—everything snaps together. 

* **Microcontroller:** ESP32-C3 SuperMini
* **Display:** 0.96" OLED (I2C)
* **Optional:** TTP223 Touch Sensor *or* a physical momentary Switch (for manual screen switching)

You can download the STL/3MF files and view the full bill of materials on MakerWorld:

[**📥 Download 3D Models on MakerWorld**](https://makerworld.com/en/models/2270326-tinytosh-mini-retro-pc-smart-wifi-display-esp32#profileId-2474693)

---

## 🤝 Contributing

Got a cool idea? Did you design a better case? Wrote a module to track your YouTube subs?

**We love pull requests!**
1.  Fork the repo.
2.  Create your feature branch (`git checkout -b feature/AmazingFeature`).
3.  Commit your changes.
4.  Open a Pull Request.

If you encounter bugs or have feature suggestions, please [Open an Issue](https://github.com/f0nwa/Tinytosh/issues).

---

## 📄 License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

* IP geolocation by [ipwho.is](https://ipwho.is/).
* Public Holidays data provided by [Nager.Date](https://date.nager.at/).
* Weather and AQI data provided by [Open-Meteo](https://open-meteo.com/).
* Daylight and moon data provided by [Sunrise-Sunset.org](https://sunrise-sunset.org/).
* ISS position data provided by [Where the ISS at?](https://wheretheiss.at/).
* Flight data provided by [adsb.lol](https://adsb.lol/), aircraft details by [adsbdb](https://www.adsbdb.com/).
* Population data provided by [The World Bank](https://data.worldbank.org/).
* Stock data provided by [Yahoo Finance](https://finance.yahoo.com/).
* Crypto data provided by [CoinLore](https://www.coinlore.com/cryptocurrency-data-api).
* Fiat Currency data provided by [fawazahmed0/currency-api](https://github.com/fawazahmed0/exchange-api).

---

## 📅 Changelog

Full detailed history of fork changes: [docs/CHANGELOG.md](docs/CHANGELOG.md) (Russian).

### Fork releases (`f0nwa/Tinytosh`)

| Version | Date | Key Changes |
| :--- | :--- | :--- |
| **v1.4.3** | *Dec 2026* | 🟢 Added per-screen API Status Badges (EN/RU) in the Web Panel and `TinytoshPC` on top of `ServiceRetry.h`/`HttpFetch.h`; switched Flight Radar to `opendata.adsb.fi/api/v3` with automatic `api.adsb.lol/v2` fallback; added weather temperature auto-fit font scaling on OLED (+ Wokwi simulator); added color connection status badge & EN/RU tooltip to the `TinytoshPC` tray icon; added Live API Status widget (`api-monitor.js`), tri-state light/system/dark theme switcher, and full Russian ESP Web Tools dialog translation to the Web Installer. |
| **v1.4.2** | *Dec 2026* | ⚡ Lowered RAM usage on config load/import (`ConfigImport.h`) and radar route parsing (`AircraftResponse::readRoutes`, −7.5 KB peak heap); added independent exponential retry backoff & `age_sec` freshness across all services (`ServiceRetry.h`); locked OLED on the Wi-Fi setup portal screen (ignoring touch until connected, then showing the assigned IP for 3s while USB/OTA confirm stay active); added Pixel Macintosh card, Web Serial stale-port reset, and live Wokwi EN/RU simulator links to the Web Installer. |
| **v1.4.1** | *Dec 2026* | 🔒 Added cross-platform single-instance protection to `TinytoshPC` (OS per-user file lock + loopback window activation) to prevent duplicate processes/tray icons and COM/Wi-Fi conflicts on Windows, macOS, and Linux. |
| **v1.4.0** | *Dec 2026* | 🖥️ Added **Pixel Macintosh** companion screen (enabled first before the clock by default on fresh installs and upgrades; 9 expressions, ambient effects, manual wink, 4s Wi-Fi/Bambu reactions, pause lock; synced across Firmware, `TinytoshPC`, and Wokwi simulator). 🛡️ Fixed ESP32-C3 TLS/HTTPS hangs via cooperative `BambuWorker` TLS pause, unified streaming `HttpFetch::getText()` across all HTTPS services (0 `HTTPClient::getString()` calls), and compact `StockService` query (`?range=1d&interval=1d`) — verified 5/5 clean reboots on hardware. ⚡ Added non-blocking `PanelServer`, frame-stepped `DisplayTransition`, `/diagnostics` endpoint, Russian `/update` portal translation, and expanded host tests to 14 C++ suites. |
| **v1.3.0** | *Dec 2026* | 🏷️ Unified SemVer **`1.3.0`** across firmware, `TinytoshPC`, and Web Installer with CI version checks. 🌐 Consolidated Web Installer into a single `index.html` + `site-ru.json` (no page reload on EN/RU switch), removed legacy root `Tinytosh.bin`, pointed simulator links to local `TinytoshSimulator`, enabled `WiFi.setSleep(true)` in Night Mode, added SemVer prerelease support in `OtaVersion.h`, and fixed `RU → EN` dynamic strings in `TinytoshPC`. Confirmed online OTA to `1.3.0` and rollback on hardware. |
| **v1.1.5-ru.8** *(PC `1.2.10`)* | *Dec 2026* | ⚡ Flash & performance pass (~98 KB saved): skipped unchanged OLED frames (`flushDisplay`), split lightweight `GET /status` from full `/update`, gzip-compressed `WebAppJs.h`, and set `-D CORE_DEBUG_LEVEL=0`. |
| **v1.1.5-ru.7** | *Dec 2026* | 🛠️ Added boot-time button recovery gesture + offline `Tinytosh` AP OTA (`192.168.4.1`), manual **Rollback** (`POST /ota/rollback`) in the Web Panel, and JSON backup/restore + OTA controls in `TinytoshPC`. Fixed GitHub Pages root serving and Wi-Fi portal OLED overlay. |
| **v1.1.5-ru.6** *(PC `1.2.9`)* | *Dec 2026* | 🛡️ Non-blocking `WiFiManager` startup (works without a router), USB `SAVE_ACK` confirmation, dedicated `BambuWorker` background task, and data freshness tracking (`age_sec` + stale flight auto-hide). |
| **v1.1.5-ru.5** *(PC `1.2.8`)* | *Dec 2026* | 🔒 Chunked OTA with TLS verification & 5s auto-confirm/rollback, build-time gzip for CSS/i18n, isolated FreeRTOS sync (`PendingBgJob`), NVS `cfg_prev` recovery, 7 C++ host tests, and fixes for all audit bugs (`F1`–`F28`, `P1`–`P4`, `R1`–`R3`). |
| **v1.1.5-ru.1 – ru.4** *(PC `1.2.6`–`1.2.7`)* | *Dec 2026* | 🌐 Full EN/RU localization (Web Panel, Cyrillic OLED, Wi-Fi portal, `TinytoshPC`, Wokwi simulator), dual-slot `partitions_ota.csv` + Wi-Fi OTA, JSON config backup/restore, `ipwho.is` geolocation, Sunrise-Sunset.org v2 Moon Info, 3 NTP servers, `INPUT_PULLDOWN` for TTP223, and automated GitHub Actions builds. |

### Upstream releases (`VladimirGitsarev/Tinytosh`)

| Version | Date | Key Changes |
| :--- | :--- | :--- |
| **v1.1.5** | *Oct 2026* | 🛰️ Added **ISS Tracker** screen with live Map and minimalistic Text modes. 🔌 Improved PC app connectivity (smarter USB/Wi-Fi switching and recovery). 🐛 Small fixes and improvements. |
| **v1.1.4** | *Oct 2026* | 🛩️ Added **Flight Radar** screen: live multi-aircraft radar view or a dedicated Closest Aircraft dashboard, with configurable search radius, Aviation/Metric units, and per-badge Primary/Secondary info. 🌤️🍃 **Weather & Air Quality Overhaul:** replaced the single "Hide Top Bar" toggle with a "With/No Header" layout choice and up to 3 or 6 selectable extra readings. 🔘 Added a **Switch Button** hardware option alongside the Touch Sensor. 🕹️ Added the **Tinytosh Simulator** — a browser-based Wokwi build you can try with zero hardware. |
| **v1.1.3** | *Sep 2026* | ⏱️ Added **Custom Data Sync Intervals** for Weather, AQI, Stocks, Crypto, and Currency — override the global refresh rate independently per screen. 👆👆 Added **Double-Click Navigation**: single tap moves to the next screen, double tap now jumps back to the previous one. ⚙️ Internal firmware refactor for cleaner, more maintainable code. |
| **v1.1.2** | *Sep 2026* | 🌍 Added **Population Info** screen featuring a live calculated, second-by-second world and country population ticker. |
| **v1.1.1** | *Aug 2026* | 🌑 Added **Moon Info** screen with dynamically rendered moon phases, illumination %, and rise/set times. |
| **v1.1.0** | *Jun 2026* | 🌟 The Architecture & UI/UX Update (Major Release): ☀️ Added **Daylight Info** screen to track solar positioning. 🎨 Introduced **OLED Theme Engine** for procedural 4-color UI generation on Web and PC. 🔌 Added custom hardware pin assignment in Web Panel. 📈 Expanded Stocks, Crypto, and Currency trackers to support up to 5 rotating items. ⚙️ **Firmware Overhaul:** Unified JSON configuration architecture for instant 2-way sync, plus completely rebuilt background data fetching for stutter-free UX. 🖥️ **PC App Upgrade:** New port connection engine, integrated live USB device logs terminal, and fixed other issues. |
| **v1.0.7** | *May 2026* | 📅 Added **Calendar & Holidays** screen (monthly grid, national public holidays, minimalist layout toggle). 🌍 Overhauled manual location entry with precise country/timezone selection. |
| **v1.0.6** | *May 2026* | 🖨️ Added **Bambu 3D Printer** screen (auto-discovery, MQTT telemetry, smart Idle/Active layouts). 🌙 Enhanced **Night Mode** with "Dim then Turn Off" scheduling. |
| **v1.0.5** | *Apr 2026* | 🎧 Added **PC Media** screen (Track, Artist, Album, Status). 👆 Added **Touch Button Controls** (Long press to lock/unlock auto-rotation). 👻 Added **Auto-hide** toggles to completely skip empty PC Monitor and Media screens. 🌐 Added local mDNS domain access (e.g., `tinytosh-XXXX.local`). |
| **v1.0.4** | *Mar 2026* | 🖥️ **PC App Upgrade:** Added **Wireless Telemetry via Wi-Fi (mDNS)**, **Dynamic UI Rendering** that mirrors Web Panel functionality (update device settings and monitor current API data), and **Smart Connection Fallback** (instant USB-to-WiFi switching). <br>⚙️ **Firmware:** Added Universal Config Sync (saving settings via PC app), Smart IP Reporting via Serial, and Hardware Pairing Locks. |
| **v1.0.3** | *Mar 2026* | 🌙 Added **Night Mode** with smart latching, screen dimming/off scheduling, and 10x background API power saving. 🔄 Introduced **Drag & Drop Reordering** for dynamic screen sequencing directly in the Web Panel. |
| **v1.0.2** | *Mar 2026* | 📈 Added **Stock Tracker** module (~100 global assets, ETFs, Mega-Cap Tech, ADRs). Added customizable "Full Name" layout toggles for Crypto, Currency, and Stock screens. Fixed an animation bug for single-screen setups. |
| **v1.0.1** | *Feb 2026* | 💱 Added **Currency Tracker** module (150+ fiat pairs), introduced dynamic multipliers for large conversion gaps, and optimized logging. Expanded Crypto list to top 75. |
| **v1.0.0** | *Initial* | 🚀 Initial release: Time, Weather, AQI, Crypto, and PC Monitor modules. Web Panel, firmware flasher, and 3D printable case released. |

<p align="center">
  <sub>Built with ❤️ and too much coffee.</sub>
</p>
