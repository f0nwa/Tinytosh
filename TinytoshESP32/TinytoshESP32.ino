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
    'Update':'Обновить',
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
    else if(t.indexOf(' to ')===0) n.nodeValue=n.nodeValue.replace(' to ',' к ');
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

unsigned long lastScreenSwitch = 0;

// Core Application Logic

void handleScreenNavigation(bool goToPrevious) {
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
    displayService.display.display();
  } else {
    Serial.println("🔒 Auto Cycle: DISABLED (Screen Locked)");
    displayService.drawInfoScreen(icon_lock, DisplayI18n::text(DisplayI18n::TextKey::AutoCycleOff, ru));
    displayService.display.display();
  }
  
  configManager.saveConfig(appState.config);

  delay(1000);

  lastScreenSwitch = millis();
  nightModeService.recordInteraction();
}

// Full Data Sync
void updateAllData() {
  nightModeService.reset();
  dataSyncService.runFullSync(appState);
  displayService.jumpToFirstEnabledScreen(appState);
  lastScreenSwitch = millis();
}

// Global function wrapper for the class method
void updateAllDataCallback() {
  updateAllData();
}

void setup() {
  pcMonitorService.begin();
  delay(100);

  configManager.loadConfig(appState.config);
  hardwareService.begin(appState.config);

  displayService.begin(appState.config.sda_pin, appState.config.scl_pin);
  displayService.setDisplayLanguage(appState.config.display_lang);
  delay(3000);

  bool ru = DisplayI18n::isRussian(appState.config.display_lang.c_str());
  displayService.showOLEDStatus({"\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::Starting, ru), "\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::ConfigLoaded, ru)}, true);
  bambuService.begin(&appState.config, &appState.bambu);

  WiFiManager wm;
  wm.setTitle("Tinytosh Wi-Fi");
  if (appState.config.ui_lang == "ru") {
    wm.setCustomHeadElement(WM_RU_HEAD);
  }
  wm.setConnectTimeout(15);
  wm.setConnectRetries(3);

  wm.setAPCallback([](WiFiManager* m) {
    bool ruAp = DisplayI18n::isRussian(appState.config.display_lang.c_str());
    displayService.showOLEDStatus({"\n", DisplayI18n::text(DisplayI18n::TextKey::WifiNotConnected, ruAp), "\n", DisplayI18n::text(DisplayI18n::TextKey::ConnectToWifi, ruAp), AP_SSID, "\n", DisplayI18n::text(DisplayI18n::TextKey::Password, ruAp), AP_PASS}, true);
  });

  displayService.showOLEDStatus({"\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::Connecting, ru), "\n", "\n", DisplayI18n::text(DisplayI18n::TextKey::SearchingWifi, ru)}, true);

  if (wm.autoConnect(AP_SSID, AP_PASS)) {
    // Shut down SoftAP left over from captive portal so lwIP routes DNS/HTTP cleanly via STA
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    delay(300);

    String ipAddress = WiFi.localIP().toString();
    String mac = WiFi.macAddress();
    mac.replace(":", "");
    String uniqueName = "tinytosh-" + mac.substring(8);
    uniqueName.toLowerCase();

    Serial.println("WiFi Connected!"); 
    Serial.print("IP Address: "); 
    Serial.println(ipAddress);

    appState.config.device_id = uniqueName;
    appState.config.ip_address = ipAddress;
    displayService.showOLEDStatus({
        DisplayI18n::text(DisplayI18n::TextKey::ConnectedToWifi, ru), 
        "", 
        "IP: " + ipAddress, 
        String(DisplayI18n::text(DisplayI18n::TextKey::NamePrefix, ru)) + uniqueName, 
        "", 
        DisplayI18n::text(DisplayI18n::TextKey::Loading, ru)
    }, true);

    delay(3000); 

    // 4. Initial Data Fetch (Synchronous)
    updateAllData();

  } else {
    Serial.println("Failed to connect and timed out. Staying in AP Mode.");
    displayService.showOLEDStatus({"\n", DisplayI18n::text(DisplayI18n::TextKey::ConnectFailed, ru), "\n", DisplayI18n::text(DisplayI18n::TextKey::UseWebPanelWifi, ru)}, true);
  }

  // 5. Initialize Web Server
  webServerService.setAppState(&appState);
  webServerService.begin();
}

void loop() {
  webServerService.handleClient();
  bambuService.loop();
  hardwareService.tick();

  if (pcMonitorService.handleSerial(appState)) {
    Serial.println("Config updated via USB! Saving and applying...");
    configManager.saveConfig(appState.config);
    updateAllData();
  }

  // 1. Night Latch Logic
  int activeAction = TimeService::getActiveNightAction(appState.config);
  bool justExitedNightMode = nightModeService.update(activeAction, displayService.isOnFirstEnabledScreen(appState));

  if (justExitedNightMode) {
    // If we are exiting mode 2 or 3 (display was off), reset to the main screen
    if (appState.config.night_action >= 2) {
      displayService.jumpToFirstEnabledScreen(appState);
    }
    lastScreenSwitch = millis();
  }

  // 2. Scheduled Data Refresh (Non-Blocking via FreeRTOS Task)
  dataSyncService.maybeStartBackgroundSync(appState, nightModeService.isLatched());

  // 3. Auto Screen Switching Logic
  if (appState.config.screen_auto_cycle && !nightModeService.isLatched()) {
    unsigned long intervalMs = appState.config.screen_interval_sec * 1000;

    if (millis() - lastScreenSwitch >= intervalMs) {
      displayService.switchToNextScreen(appState);
      lastScreenSwitch = millis();
    }
  }

  // 4. Screen Redraw & Visual Action Logic
  static bool screenClearedForNight = false;

  bool isTemporarilyAwake = nightModeService.isTemporarilyAwake(activeAction);
  bool shouldDrawScreen = !nightModeService.isScreenOffAction(activeAction) || isTemporarilyAwake;

  if (!shouldDrawScreen) {
    if (!screenClearedForNight) {
      displayService.display.clearDisplay();
      displayService.display.display();
      screenClearedForNight = true;
      Serial.println("💤 Night Mode: Display turned OFF to save power. Waiting for interaction or morning.");
    }
  } else {
    if (screenClearedForNight) {
      screenClearedForNight = false;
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
      displayService.display.display();
      nightModeService.markRedrawn();
    }
  }
}