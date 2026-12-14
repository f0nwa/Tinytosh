#include <atomic>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <WiFi.h>
#include <WiFiManager.h>

#include "AirQualityService.h"
#include "BambuService.h"
#include "CalendarService.h"
#include "ConfigManager.h"
#include "CryptoService.h"
#include "CurrencyService.h"
#include "DataSyncService.h"
#include "DaylightService.h"
#include "DisplayI18n.h"
#include "DisplayService.h"
#include "FlightService.h"
#include "HardwareService.h"
#include "images.h"
#include "IntervalLimits.h"
#include "IssService.h"
#include "MoonService.h"
#include "NightModeService.h"
#include "PcMonitorService.h"
#include "PopulationService.h"
#include "StockService.h"
#include "structs.h"
#include "TimeService.h"
#include "WeatherService.h"
#include "WebServerService.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

// Global Constants
const char* AP_SSID = "Tinytosh";
const char* AP_PASS = "Tinytosh";
const char* PREF_NAMESPACE = "tinytosh_config";
constexpr unsigned long OTA_CONFIRM_UPTIME_MS = 5000;
std::atomic<bool> wifiGotIpPending{false};
bool otaImageConfirmed = false;
unsigned long loopStartMs = 0;

static const char WM_RU_HEAD[] PROGMEM = R"rawliteral(<script>
document.addEventListener('DOMContentLoaded',function(){
  var m={
    'Configure WiFi':'Настроить Wi-Fi',
    'Configure WiFi (No scan)':'Настроить Wi-Fi (без сканирования)',
    'Info':'Информация',
    'Setup':'Настройки',
    'Close':'Закрыть',
    'Restart':'Перезагрузить',
    'Exit':'Выход',
    'Erase':'Сбросить',
    'Update':'Обновить прошивку (.bin)',
    'Update Firmware':'Обновить прошивку',
    'Save':'Сохранить',
    'Refresh':'Обновить список',
    'Erase WiFi config':'Сбросить настройки Wi-Fi',
    'Back':'Назад',
    'SSID':'Имя сети (SSID)',
    'Password':'Пароль',
    'Show Password':'Показать пароль',
    'Saving Credentials':'Сохранение данных…',
    'Trying to connect ESP to network.':'Подключение Tinytosh к сети Wi-Fi.',
    'If it fails reconnect to AP to try again':'Если не получится, снова подключитесь к сети Tinytosh.',
    'Saved':'Сохранено',
    'No AP set':'Сеть Wi-Fi не настроена',
    'Connected':'Подключено',
    'Not connected':'Не подключено',
    'Authentication failure':'Неверный пароль',
    'AP not found':'Сеть не найдена',
    'Could not connect':'Не удалось подключиться',
    'No networks found. Refresh to scan again.':'Сети не найдены. Нажмите «Обновить список».'
  };
  var w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT,null),n;
  while((n=w.nextNode())){
    var t=n.nodeValue.trim();
    if(m[t]) n.nodeValue=n.nodeValue.replace(t,m[t]);
    else if(n.nodeValue.indexOf(' to ')===0) n.nodeValue=n.nodeValue.replace(' to ',' к ');
    else if(t.indexOf('with IP ')===0) n.nodeValue=n.nodeValue.replace('with IP ','IP: ');
  }
});
</script>)rawliteral";

// Global Data Structure
AppState appState;

// Forward declarations of callbacks
void updateAllDataCallback();
void handleSingleClick();
void handleDoubleClick();
void handleLongPress();

// Service Instances
ConfigManager configManager(PREF_NAMESPACE);
DisplayService displayService(128, 64, -1);
WebServerService webServerService(80, updateAllDataCallback);
WiFiManager wifiManager;
HardwareService hardwareService(handleSingleClick, handleDoubleClick, handleLongPress);
TimeService timeService;
CalendarService calendarService;
WeatherService weatherService;
AirQualityService airQualityService;
DaylightService daylightService;
MoonService moonService;
IssService issService;
FlightService flightService;
PopulationService populationService;
CryptoService cryptoService;
CurrencyService currencyService;
StockService stockService;
PcMonitorService pcMonitorService;
BambuService bambuService;
DataSyncService dataSyncService;
NightModeService nightModeService;

constexpr unsigned long LONG_PRESS_BANNER_MS = 1000UL;
unsigned long lastScreenSwitch = 0;
bool statusOverlayActive = false;
unsigned long statusOverlayStartedAt = 0;
bool wifiPortalActive = false;
bool recoveryPortalMode = false;
bool portalOverlayActive = false;
bool webServerStarted = false;
bool wifiEventRegistered = false;
bool wifiModemSleepEnabled = false;

// Core Application Logic

void handleScreenNavigation(bool goToPrevious) {
  statusOverlayActive = false;
  if (portalOverlayActive) {
    portalOverlayActive = false;
    displayService.jumpToFirstEnabledScreen(appState);
    lastScreenSwitch = millis();
    nightModeService.recordInteraction();
    return;
  }
  int activeAction = TimeService::getActiveNightAction(appState.config);
  bool wasScreenOff = nightModeService.wasScreenOff(activeAction);

  if (wasScreenOff) {
    Serial.println("🌙 Night Mode: Waking display temporarily on Primary Screen.");
    displayService.jumpToFirstEnabledScreen(appState);
    displayService.setContrast(true);
  } else {
    if (nightModeService.isLatched()) {
      displayService.setContrast(activeAction != 0);
    }
    if (goToPrevious) {
      Serial.println("👆👆 Double Click: Switching to Previous Screen");
      displayService.switchToPreviousScreen(appState);
    } else {
      Serial.println("👆 Single Click: Switching to Next Screen");
      displayService.switchToNextScreen(appState);
    }
  }

  lastScreenSwitch = millis();
  nightModeService.recordInteraction();
}

void handleSingleClick() {
  handleScreenNavigation(false);
}

void handleDoubleClick() {
  handleScreenNavigation(true);
}

void handleLongPress() {
  appState.config.screen_auto_cycle = !appState.config.screen_auto_cycle;
  bool ru = DisplayI18n::isRussian(appState.config.display_lang.c_str());

  if (appState.config.screen_auto_cycle) {
    Serial.println("🔄 Auto Cycle: ENABLED");
    displayService.drawInfoScreen(icon_unlock, DisplayI18n::text(DisplayI18n::TextKey::AutoCycleOn, ru));
    displayService.flushDisplay(true);
  } else {
    Serial.println("🔒 Auto Cycle: DISABLED (Screen Locked)");
    displayService.drawInfoScreen(icon_lock, DisplayI18n::text(DisplayI18n::TextKey::AutoCycleOff, ru));
    displayService.flushDisplay(true);
  }
  
  configManager.saveConfig(appState.config);

  unsigned long now = millis();
  statusOverlayActive = true;
  statusOverlayStartedAt = now;
  lastScreenSwitch = now;
  nightModeService.recordInteraction();
}

// Full Data Sync (Cold Boot)
void updateAllData() {
  dataSyncService.bumpConfigGeneration();
  bambuService.onConfigChanged();
  nightModeService.reset();
  dataSyncService.runFullSync(appState);
  displayService.jumpToFirstEnabledScreen(appState);
  lastScreenSwitch = millis();
}

// Non-blocking Resync (Config Save via Web UI / USB)
void scheduleBackgroundResync() {
  bambuService.onConfigChanged();
  nightModeService.reset();
  displayService.jumpToFirstEnabledScreen(appState);
  lastScreenSwitch = millis();
  dataSyncService.requestImmediateBackgroundSync(true);
}

// Global function wrapper for the class method
void updateAllDataCallback() {
  scheduleBackgroundResync();
}

void initDeviceIdFromMac() {
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  if (mac.length() >= 12) {
    String uniqueName = "tinytosh-" + mac.substring(8);
    uniqueName.toLowerCase();
    appState.config.device_id = uniqueName;
  }
}

void startStaNetworking(bool runInitialSync) {
  bool ru = DisplayI18n::isRussian(appState.config.display_lang.c_str());

  // Shut down SoftAP left over from captive portal so lwIP routes DNS/HTTP cleanly via STA
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  wifiModemSleepEnabled = false;
  if (!wifiEventRegistered) {
    wifiEventRegistered = true;
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
      if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
        wifiGotIpPending.store(true);
      }
    });
  }
  delay(300);

  initDeviceIdFromMac();
  String ipAddress = WiFi.localIP().toString();
  appState.config.ip_address = ipAddress;

  Serial.println("WiFi Connected!");
  Serial.print("IP Address: ");
  Serial.println(ipAddress);

  if (!webServerStarted) {
    webServerService.setAppState(&appState);
    webServerService.begin();
    webServerStarted = true;
  }

  if (runInitialSync) {
    displayService.showOLEDStatus({
        DisplayI18n::text(DisplayI18n::TextKey::ConnectedToWifi, ru),
        "",
        "IP: " + ipAddress,
        String(DisplayI18n::text(DisplayI18n::TextKey::NamePrefix, ru)) + appState.config.device_id,
        "",
        DisplayI18n::text(DisplayI18n::TextKey::Loading, ru)
    }, true);
    delay(3000);
    updateAllData();
  } else {
    scheduleBackgroundResync();
  }
}

void setup() {
  pcMonitorService.begin();
  delay(100);

  configManager.loadConfig(appState.config);
  initDeviceIdFromMac();
  hardwareService.begin(appState.config);

  displayService.begin(appState.config.sda_pin, appState.config.scl_pin);
  displayService.setDisplayLanguage(appState.config.display_lang);
  delay(3000);

  bool ru = DisplayI18n::isRussian(appState.config.display_lang.c_str());

  // Check for manual recovery boot gesture (hold >= 1.5s then release)
  if (HardwareService::isButtonPressed(appState.config)) {
    displayService.showOLEDStatus({
        "\n",
        ru ? "Режим восст." : "Recovery Mode",
        "\n",
        ru ? "Держите 2с" : "Hold 2s",
        ru ? "и отпустите" : "then release"
    }, true);
    if (HardwareService::detectRecoveryBootGesture(appState.config)) {
      recoveryPortalMode = true;
      Serial.println("Recovery Mode triggered via boot button gesture.");
    }
  }

  displayService.showOLEDStatus({"\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::Starting, ru), "\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::ConfigLoaded, ru)}, true);
  bambuService.begin(&appState.config, &appState.bambu);

  wifiManager.setTitle("Tinytosh Wi-Fi");
  if (appState.config.ui_lang == "ru") {
    wifiManager.setCustomHeadElement(WM_RU_HEAD);
  }
  wifiManager.setConfigPortalBlocking(false);
  wifiManager.setConfigPortalTimeout(0);
  wifiManager.setConnectTimeout(15);
  wifiManager.setConnectRetries(3);
  wifiManager.setShowInfoUpdate(true);

  if (recoveryPortalMode) {
    static const char* recoveryMenu[] = {"wifi", "update", "info", "restart"};
    wifiManager.setMenu(recoveryMenu, 4);
    wifiManager.startConfigPortal(AP_SSID, AP_PASS);
    wifiPortalActive = true;
    displayService.showOLEDStatus({
        ru ? "Режим восст." : "Recovery Mode",
        "",
        String("Wi-Fi: ") + AP_SSID,
        String(ru ? "Пароль: " : "Pass: ") + AP_PASS,
        "",
        "http://192.168.4.1"
    }, true);
    Serial.println("Recovery AP started at http://192.168.4.1 (Wi-Fi setup + OTA /update).");
    return;
  }

  wifiManager.setAPCallback([](WiFiManager* m) {
    bool ruAp = DisplayI18n::isRussian(appState.config.display_lang.c_str());
    displayService.showOLEDStatus({"\n", DisplayI18n::text(DisplayI18n::TextKey::WifiNotConnected, ruAp), "\n", DisplayI18n::text(DisplayI18n::TextKey::ConnectToWifi, ruAp), AP_SSID, "\n", DisplayI18n::text(DisplayI18n::TextKey::Password, ruAp), AP_PASS}, true);
  });

  displayService.showOLEDStatus({"\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::Connecting, ru), "\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::SearchingWifi, ru)}, true);

  if (wifiManager.autoConnect(AP_SSID, AP_PASS)) {
    wifiPortalActive = false;
    portalOverlayActive = false;
    startStaNetworking(true);
  } else {
    wifiPortalActive = true;
    portalOverlayActive = true;
    Serial.println("WiFi not connected; showing Tinytosh_Setup portal on OLED while USB/button stay active.");
    lastScreenSwitch = millis();
  }
}

void loop() {
  if (loopStartMs == 0) {
    loopStartMs = millis();
  }
  if (!otaImageConfirmed && (millis() - loopStartMs >= OTA_CONFIRM_UPTIME_MS)) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t otaState;
    if (running && esp_ota_get_state_partition(running, &otaState) == ESP_OK &&
        otaState == ESP_OTA_IMG_PENDING_VERIFY) {
      if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
        Serial.println("OTA: Running image passed startup checks and is now confirmed.");
      }
    }
    otaImageConfirmed = true;
  }

  if (wifiPortalActive) {
    wifiManager.process();
    if (WiFi.status() == WL_CONNECTED) {
      wifiManager.stopConfigPortal();
      wifiPortalActive = false;
      recoveryPortalMode = false;
      portalOverlayActive = false;
      startStaNetworking(false);
    }
  }

  if (wifiGotIpPending.exchange(false)) {
    String newIp = WiFi.localIP().toString();
    if (newIp != "0.0.0.0") {
      bool ipChanged = (newIp != appState.config.ip_address);
      appState.config.ip_address = newIp;
      Serial.println("WiFi: Reconnected with IP " + newIp + "; restarting mDNS...");
      MDNS.end();
      if (appState.config.device_id.length() > 0 && MDNS.begin(appState.config.device_id.c_str())) {
        MDNS.addService("http", "tcp", 80);
      }
      if (ipChanged) {
        dataSyncService.requestImmediateBackgroundSync(false);
      }
    }
  }

  PcMonitorService::tickUsbReconnect();
  if (webServerStarted) {
    webServerService.handleClient();
  }
  if (!wifiPortalActive) {
    bambuService.loop();
  }
  hardwareService.tick();

  if (pcMonitorService.handleSerial(appState)) {
    Serial.println("Config updated via USB! Saving and scheduling background sync...");
    if (configManager.saveConfig(appState.config)) {
      Serial.println("SAVE_ACK:OK");
      if (!wifiPortalActive) {
        scheduleBackgroundResync();
      }
    } else {
      Serial.println("SAVE_ACK:ERR");
    }
  }

  if (recoveryPortalMode || portalOverlayActive) {
    return;
  }

  // 1. Night Latch Logic
  int activeAction = TimeService::getActiveNightAction(appState.config);
  bool justExitedNightMode = nightModeService.update(
      activeAction,
      displayService.isOnFirstEnabledScreen(appState),
      !appState.config.screen_auto_cycle);

  if (justExitedNightMode) {
    // If we are exiting mode 2 or 3 (display was off), reset to the main screen
    if (appState.config.night_action >= 2) {
      displayService.jumpToFirstEnabledScreen(appState);
    }
    lastScreenSwitch = millis();
  }

  // 2. Scheduled Data Refresh (Non-Blocking via FreeRTOS Task)
  if (!wifiPortalActive) {
    dataSyncService.applyPendingBackgroundResult(appState);
    dataSyncService.maybeStartBackgroundSync(appState, nightModeService.isLatched());
  }

  if (statusOverlayActive && (millis() - statusOverlayStartedAt >= LONG_PRESS_BANNER_MS)) {
    statusOverlayActive = false;
  }

  // 3. Auto Screen Switching Logic
  if (!statusOverlayActive && appState.config.screen_auto_cycle && !nightModeService.isLatched()) {
    unsigned long intervalMs = IntervalLimits::screenIntervalToMs(appState.config.screen_interval_sec);

    if (millis() - lastScreenSwitch >= intervalMs) {
      displayService.switchToNextScreen(appState);
      lastScreenSwitch = millis();
    }
  }

  // 4. Screen Redraw & Visual Action Logic
  bool isTemporarilyAwake = nightModeService.isTemporarilyAwake(activeAction);
  bool shouldDrawScreen = !nightModeService.isScreenOffAction(activeAction) || isTemporarilyAwake;

  // Enable Wi-Fi modem-sleep during latched Night Mode (unless temporarily awake or OTA is active)
  if (!wifiPortalActive && WiFi.status() == WL_CONNECTED) {
    bool shouldEnableWifiSleep =
        nightModeService.isLatched() &&
        !isTemporarilyAwake &&
        !dataSyncService.isOtaActive();
    if (shouldEnableWifiSleep != wifiModemSleepEnabled) {
      WiFi.setSleep(shouldEnableWifiSleep);
      wifiModemSleepEnabled = shouldEnableWifiSleep;
    }
  }

  if (statusOverlayActive) {
    return;
  }

  if (!shouldDrawScreen) {
    if (!nightModeService.isDisplayCleared()) {
      displayService.display.clearDisplay();
      displayService.flushDisplay(true);
      nightModeService.setDisplayCleared(true);
      Serial.println("💤 Night Mode: Display turned OFF to save power. Waiting for interaction or morning.");
    }
  } else {
    if (nightModeService.isDisplayCleared()) {
      nightModeService.setDisplayCleared(false);
      Serial.println("💡 Night Mode: Display turned back ON.");
    }

    unsigned long refreshInterval = nightModeService.getRefreshIntervalMs(activeAction);

    if (nightModeService.isRedrawDue(refreshInterval)) {
      if (nightModeService.isLatched()) {
        if (activeAction == 1 || isTemporarilyAwake) {
          displayService.setContrast(true);
        } else if (activeAction == 0) {
          displayService.setContrast(false);
        }
      } else {
        displayService.setContrast(false);
      }

      displayService.drawCurrentScreen(appState);
      displayService.flushDisplay();
      nightModeService.markRedrawn();
    }
  }
}