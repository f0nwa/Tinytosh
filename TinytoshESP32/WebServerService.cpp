#include "WebServerService.h"

#include <algorithm>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "ConfigManager.h"
#include "DataSyncService.h"
#include "DisplayI18n.h"
#include "DisplayService.h"
#include "HardwareService.h"
#include "IssService.h"
#include "JsonSerializer.h"
#include "OtaVersion.h"
#include "PcMonitorService.h"
#include "TimeService.h"
#include "WeatherService.h"
#if defined(__has_include) && __has_include("WebAssetsGz.h")
#define TINYTOSH_HAS_GZIP_ASSETS 1
#include "WebAssetsGz.h"
#else
#define TINYTOSH_HAS_GZIP_ASSETS 0
#include "WebStyle.h"
#include "WebI18n.h"
#define WEB_STYLE_CSS_VER TINYTOSH_FW_VERSION
#define WEB_I18N_JS_VER TINYTOSH_FW_VERSION
#endif
#include "zones.h"

namespace {
constexpr char otaVersionUrl[] = "https://f0nwa.github.io/Tinytosh/version.json";
constexpr char otaEnglishUrl[] = "https://f0nwa.github.io/Tinytosh/app-en.bin";
constexpr char otaRussianUrl[] = "https://f0nwa.github.io/Tinytosh/app-ru.bin";
constexpr unsigned long otaTransferTimeoutMs = 180000;

bool isAllowedOrigin(WebServer& server) {
  String origin = server.header("Origin");
  if (origin.length() == 0) return true;  // Non-browser clients (PC Bridge, curl)
  String host = server.header("Host");
  if (host.length() == 0) return false;
  int schemeEnd = origin.indexOf("://");
  String originHost = (schemeEnd >= 0) ? origin.substring(schemeEnd + 3) : origin;
  int slashIdx = originHost.indexOf('/');
  if (slashIdx >= 0) originHost = originHost.substring(0, slashIdx);
  return originHost.equalsIgnoreCase(host);
}

bool isSystemClockSynced() {
  struct tm now;
  return TimeService::tryGetLocalTime(now);
}

const esp_partition_t* findRollbackPartition() {
  const esp_partition_t* other = esp_ota_get_next_update_partition(NULL);
  if (!other) return nullptr;
  esp_app_desc_t desc;
  if (esp_ota_get_partition_description(other, &desc) != ESP_OK) {
    return nullptr;
  }
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  if (esp_ota_get_state_partition(other, &st) == ESP_OK) {
    if (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED) {
      return nullptr;
    }
  }
  return other;
}

String escapeHtml(const String& input) {
  String out;
  out.reserve(input.length() + 8);
  for (size_t i = 0; i < input.length(); i++) {
    char c = input[i];
    switch (c) {
      case '&': out += F("&amp;"); break;
      case '<': out += F("&lt;"); break;
      case '>': out += F("&gt;"); break;
      case '"': out += F("&quot;"); break;
      case '\'': out += F("&#39;"); break;
      default: out += c; break;
    }
  }
  return out;
}

size_t otaPartitionCapacity() {
  const esp_partition_t* partition = esp_ota_get_next_update_partition(nullptr);
  const esp_partition_t* running = esp_ota_get_running_partition();
  return partition && running && partition->address != running->address ? partition->size : 0;
}

bool beginOtaHttp(HTTPClient& http, WiFiClientSecure& client, const String& url, uint16_t timeoutMs) {
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(15);
  http.setReuse(false);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(3);
  http.setUserAgent("Tinytosh-OTA");
  http.setConnectTimeout(10000);
  http.setTimeout(timeoutMs);
  if (!http.begin(client, url)) return false;
  http.setAcceptEncoding("identity");
  const char* headers[] = {"Content-Encoding", "Transfer-Encoding"};
  http.collectHeaders(headers, 2);
  return true;
}

String otaHttpError(int code, WiFiClientSecure& client) {
  String message = "HTTP " + String(code);
  if (code < 0) {
    message += " (" + HTTPClient::errorToString(code) + ")";
    char detail[128] = {};
    if (client.lastError(detail, sizeof(detail)) != 0 && detail[0] != '\0') {
      message += ": ";
      message += detail;
    }
  }
  return message;
}

template <typename Consume>
const char* readOtaBody(HTTPClient& http, size_t length, unsigned long idleTimeoutMs, Consume consume) {
  if ((http.hasHeader("Content-Encoding") && !http.header("Content-Encoding").equalsIgnoreCase("identity")) ||
      (http.hasHeader("Transfer-Encoding") && !http.header("Transfer-Encoding").equalsIgnoreCase("identity"))) {
    return "Unsupported response encoding";
  }
  NetworkClient* stream = http.getStreamPtr();
  if (!stream) return "No response body";

  uint8_t buffer[1436];
  const unsigned long start = millis();
  unsigned long lastData = start;
  size_t received = 0;
  while (received < length) {
    const unsigned long now = millis();
    if (now - lastData >= idleTimeoutMs || now - start >= otaTransferTimeoutMs) {
      return "Timed out receiving response";
    }
    const int available = stream->available();
    if (available <= 0) {
      if (!http.connected()) return "Incomplete response";
      delay(2);
      continue;
    }
    const size_t count = std::min(std::min(static_cast<size_t>(available), sizeof(buffer)), length - received);
    const int bytes = stream->read(buffer, count);
    if (bytes <= 0) {
      delay(2);
      continue;
    }
    if (!consume(buffer, received, static_cast<size_t>(bytes))) return Update.errorString();
    received += bytes;
    lastData = millis();
    yield();
  }
  return nullptr;
}
}

WebServerService::WebServerService(int port, ConfigSaveCallback callback) : 
  server(port), saveCallback(callback) {}

void WebServerService::setAppState(AppState* appState) {
  state = appState;
}

void WebServerService::begin() {
  server.on("/", HTTP_GET, [this](){ this->handleRoot(); }); 
  server.on("/style.css", HTTP_GET, [this](){ this->handleStyleCss(); });
  server.on("/i18n.js", HTTP_GET, [this](){ this->handleI18nScript(); });
  server.on("/lang", HTTP_POST, [this](){ this->handleLang(); });
  server.on("/ota/check", HTTP_GET, [this](){ this->handleOtaCheck(); });
  server.on("/ota/github", HTTP_POST, [this](){ this->handleOtaGithub(); });
  server.on("/ota/upload", HTTP_POST, [this](){ this->handleOtaUploadDone(); }, [this](){ this->handleOtaUploadChunk(); });
  server.on("/ota/rollback", HTTP_POST, [this](){ this->handleOtaRollback(); });
  server.on("/config/export", HTTP_GET, [this](){ this->handleConfigExport(); });
  server.on("/config/import", HTTP_POST, [this](){ this->handleConfigImport(); });
  server.on("/save", HTTP_POST, [this](){ this->handleSave(); });
  server.on("/update", HTTP_GET, [this](){ this->handleUpdate(); }); 
  server.on("/pc-stats", HTTP_POST, [this](){ this->handlePcStats(); });
  server.on("/usb-reconnect", HTTP_POST, [this](){ this->handleUsbReconnect(); });
  
  const char* requestHeaders[] = {"Content-Type", "Origin", "Host"};
  server.collectHeaders(requestHeaders, 3);
  server.begin();
  Serial.println("WebServerService: HTTP Server started."); 
  
  String uniqueName = state->config.device_id;

  if (MDNS.begin(uniqueName.c_str())) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("WebServerService: mDNS Responder Started: http://%s.local\n", uniqueName.c_str());
  }
}

void WebServerService::handleClient() {
  server.handleClient();
  // Parse failures can bypass the completion handler, including after a file's final bytes.
  if (otaUpload.receiving() || otaUpload.ready()) {
    if (Update.isRunning()) Update.abort();
    extern DataSyncService dataSyncService;
    dataSyncService.setOtaActive(false);
  }
  otaUpload = {};
  otaUploadError = nullptr;
  otaErrorSent = false;
}

void WebServerService::handleRoot() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(HTTP_OK, "text/html", ""); 

  String chunk;
  chunk.reserve(4096);
  auto add = [&](const auto& text) {
    chunk.concat(text);
    if (chunk.length() > 2048) {
      server.sendContent(chunk);
      chunk.remove(0);
    }
  };

  Config& config = state->config;
  WeatherData& weather = state->weather;
  AirQualityData& aqi = state->aqi;
  DaylightData& daylight = state->daylight;
  MoonData& moon = state->moon;
  PopulationData& population = state->population;
  PcStats& pc = state->pc;
  PcMedia& media = state->media;
  
  bool weatherValid = !isnan(weather.temp);
  bool aqiValid = (aqi.aqi != -1);
  bool daylightValid = daylight.sunrise_mins != -1;
  bool moonValid = (moon.curphase != "N/A");
  bool issValid = IssService::isValid(state->iss);
  bool popValid = (population.world_pop_base != -1 || population.country_pop_base != -1);
  bool pcValid = pc.cpu_percent > 0.1;

  add("<html><head><title>Tinytosh | Web Panel</title>");
  add("<meta name='viewport' content='width=device-width, initial-scale=1'><meta charset='UTF-8'>");
  add("<link rel='stylesheet' href='/style.css?v=" WEB_STYLE_CSS_VER "'>");
  add("</head><body><div class='container'>");

  add("<div class='header-bar'><div class='app-header'>Tinytosh</div><div class='lang-switch'><button type='button' class='lang-btn' data-lang='en'>EN</button><button type='button' class='lang-btn' data-lang='ru'>RU</button></div></div>");
  add("<div class='panel header-panel'><div id='time-display'>" + TimeService::getCurrentTimeShort(config.time_format) + "</div>"); 
  add("<h2 id='location-info'>📍 --, -- (--)</h2>"); 
  add("<div id='greetings-text' class='greetings-text'></div>");
  
  String pairedPc = config.active_pc_id;
  int lastDash = pairedPc.lastIndexOf(':');
  if (lastDash > 3) pairedPc = pairedPc.substring(0, lastDash);

  bool isPcPaired = (pairedPc != "" && (millis() - pc.last_update < 5000));
  String pcStatus = isPcPaired ? ("🔒 Paired to " + pairedPc) : "";
  String ipAddress = WiFi.localIP().toString();

  add("<div class='identity-box'>");
  add("<div class='id-text'>" + escapeHtml(config.device_id) + "</div>");
  add("<div class='ip-text'>IP: " + escapeHtml(ipAddress) + "</div>");
  add("<div id='pc-link-status' class='status-badge'>" + escapeHtml(pcStatus) + "</div>");
  add("</div></div>");

  add("<form method='get' action='/save'>");
  
  add("<div class='panel'><h3 class='panel-title'>Hardware Setup</h3>");
  add("<div class='dashboard-grid mt-0'>");
  
  auto buildPinSelect = [&](String name, String label, int currentValue, bool noTopMargin = true) {
      String out = "<label" + String(noTopMargin ? " class='mt-0'" : "") + ">" + label + ":</label><select name='" + name + "' class='hw-pin'>";
      bool foundCurrent = false;
      for (int p = 0; p <= 21; p++) {
          if (!HardwareService::isSafeGpioPin(p)) continue;
          if (p == currentValue) foundCurrent = true;
          out += "<option value='" + String(p) + "'" + (p == currentValue ? " selected" : "") + ">GPIO " + String(p) + "</option>";
      }
      if (!foundCurrent) {
          out += "<option value='" + String(currentValue) + "' selected>GPIO " + String(currentValue) + "</option>";
      }
      out += "</select>";
      return out;
  };

  add("  <div>" + buildPinSelect("sda_pin", "I2C SDA Pin", config.sda_pin) + "</div>");
  add("  <div>" + buildPinSelect("scl_pin", "I2C SCL Pin", config.scl_pin) + "</div>");
  add("</div>");
  add("<label>Button Type:</label><div class='radio-group'>");
  add("<label class='radio-label'><input type='radio' name='button_type' value='touch' " + String(config.button_type == "touch" ? "checked" : "") + "> Touch Button</label>");
  add("<label class='radio-label'><input type='radio' name='button_type' value='switch' " + String(config.button_type == "switch" ? "checked" : "") + "> Switch Button</label></div>");
  add(buildPinSelect("button_pin", "Button GPIO Pin", config.button_pin, false));
  add("<p class='help-text mt-0'>Reboot Tinytosh to apply any hardware pin changes.</p>");
  add("</div>");

  add("<div class='panel'><h3 class='panel-title'>Global Settings</h3>");
  add("<label class='mt-0'>Language:</label>");
  add("<p class='help-text mt-0'>Interface language changes the Web Panel and TinytoshPC; OLED language changes text on the screen.</p>");
  add("<div class='dashboard-grid mt-0'>");
  add("  <div><label class='mt-0'>Interface Language:</label><select name='ui_lang' id='ui_lang'><option value='en'" + String(config.ui_lang != "ru" ? " selected" : "") + ">English</option><option value='ru'" + String(config.ui_lang == "ru" ? " selected" : "") + ">Русский</option></select></div>");
  add("  <div><label class='mt-0'>OLED Display Language:</label><select name='display_lang' id='display_lang'><option value='en'" + String(config.display_lang != "ru" ? " selected" : "") + ">English</option><option value='ru'" + String(config.display_lang == "ru" ? " selected" : "") + ">Русский</option></select></div>");
  add("</div><hr>");
  add("<label class='mt-0'>Color Theme:</label>");
  add("<p class='help-text mt-0'>Customize the 4 base colors to recolor the entire app interface.</p>");
  add("<div class='dashboard-grid mt-0'>");
  add("  <div><label class='mt-0'>App Background:</label><input type='color' name='theme_bg' id='theme_bg' value='" + escapeHtml(config.theme_bg) + "'></div>");
  add("  <div><label class='mt-0'>Surface / Panels:</label><input type='color' name='theme_card' id='theme_card' value='" + escapeHtml(config.theme_card) + "'></div>");
  add("  <div><label class='mt-0'>Primary Accent (Highlights):</label><input type='color' name='theme_accent' id='theme_accent' value='" + escapeHtml(config.theme_accent) + "'></div>");
  add("  <div><label class='mt-0'>Main Text:</label><input type='color' name='theme_text' id='theme_text' value='" + escapeHtml(config.theme_text) + "'></div>");
  add("</div><hr>");

  add("<label>Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' name='refresh_min' value='" + String(config.refresh_interval_min) + "'>");
  add("<label class='checkbox-label mt-0' style='margin-top: 10px !important;'><input type='checkbox' id='autoCycle' name='auto_cycle' value='1' " + String(config.screen_auto_cycle ? "checked" : "") + "> Cycle Screens Automatically</label>");
  add("<p class='help-text mt-0'>If disabled, screens will only change when you press the button.</p>");
  add("<label>Screen Cycle Interval (Secs):</label><input type='number' min='1' max='3600' id='screenIntInput' name='screen_int' value='" + String(config.screen_interval_sec) + "'>");

  add("<label class='anim-label'>Active Animations:</label>");
  add("<p class='help-text mt-0' style='margin-bottom: 10px;'>If 'None' is unchecked, select which animations to cycle through.</p>");
  add("<div class='anim-grid'>");
  
  const char* animLabels[] = {
    "🚫 None", "↔️ Slide Horizontal", "↕️ Slide Vertical", "👾 Dissolve (Noise)", "🎭 Curtain Open", "🎹 Venetian Blinds"
  };

  add("<input type='hidden' id='finalMask' name='anim_mask' value='" + String(config.anim_mask) + "'>");

  bool isNone = (config.anim_mask == 0);
  add("<label class='anim-item'>"); 
  add("<input type='checkbox' id='animNone' " + String(isNone ? "checked" : "") + ">" + String(animLabels[0]) + "</label>");

  for (int i = 1; i <= 5; i++) {
    bool isSet = (config.anim_mask & (1 << i));
    String checked = isSet ? "checked" : "";
    add("<label class='anim-item'><input type='checkbox' class='anim-chk' value='" + String(1 << i) + "' " + checked + ">" + String(animLabels[i]) + "</label>");
  }
  add("</div>");

  add("<label>Time Format:</label><div class='radio-group'>");
  add("<label class='radio-label'><input type='radio' name='time_format' value='24' " + String(config.time_format == "24" ? "checked" : "") + "> 24-Hour</label>");
  add("<label class='radio-label'><input type='radio' name='time_format' value='12' " + String(config.time_format == "12" ? "checked" : "") + "> 12-Hour</label></div>");
  add("<p class='help-text'>Format affects both the OLED display and the Web Panel.</p>");

  add("<hr>");

  add("<label class='checkbox-label mt-0'><input type='checkbox' id='autoDetect' name='auto_detect' value='1' " + String(config.auto_detect ? "checked" : "") + "> Detect Location Automatically (IP)</label>");
  add("<p class='help-text mt-0'>Uses your IP address to determine city, coordinates, and timezone.</p>");

  add("<fieldset id='manualFields' class='collapsible'>");
  add("<legend>Manual Location Entry</legend>");
  add("<label>City Name:</label><input type='text' name='city' value='" + escapeHtml(config.city) + "'>");
  
  add("<div class='dashboard-grid mt-0'>");
  add("  <div><label class='mt-0'>Latitude:</label><input type='number' step='any' name='latitude' value='" + String(config.latitude, 4) + "'></div>");
  add("  <div><label class='mt-0'>Longitude:</label><input type='number' step='any' name='longitude' value='" + String(config.longitude, 4) + "'></div>");
  add("</div>");

  add("<div class='dashboard-grid mt-0'>");
  add("  <div><label class='mt-0'>Country:</label><select name='country_code'>");
  for(auto c : allCountries) {
      add("<option value='" + String(c.code) + "'" + (String(config.country_code) == String(c.code) ? " selected" : "") + ">" + String(c.name) + "</option>");
  }
  add("  </select></div>");

  add("  <div><label class='mt-0'>Timezone:</label><select name='timezone'>");
  
  const char* tzCursor = POSIX_TIMEZONE_MAP;
  while ((tzCursor = strchr(tzCursor, '"')) != nullptr) {
      const char* keyStart = tzCursor + 1;
      const char* keyEnd = strchr(keyStart, '"');
      if (!keyEnd) break;

      const char* colon = keyEnd + 1;
      while (*colon == ' ' || *colon == '\t') colon++;
      if (*colon != ':') {
          tzCursor = keyEnd + 1;
          continue;
      }

      String key;
      key.reserve(keyEnd - keyStart);
      for (const char* p = keyStart; p < keyEnd; p++) key += *p;
      add("<option value='" + key + "'" + (key == config.timezone ? " selected" : "") + ">" + key + "</option>");

      const char* valueStart = strchr(colon, '"');
      if (!valueStart) break;
      const char* valueEnd = strchr(valueStart + 1, '"');
      if (!valueEnd) break;
      tzCursor = valueEnd + 1;
  }
  
  add("  </select></div>");
  add("</div></fieldset><hr>");
  
  add("<label class='checkbox-label mt-0'><input type='checkbox' id='nightMode' name='night_mode' value='1' " + String(config.night_mode ? "checked" : "") + "> Enable Night Mode</label>");
  add("<p class='help-text mt-0'>Set a quiet schedule to pause animations, dim the screen, or save API calls.</p>");

  add("<fieldset id='nightFields' class='collapsible'>");
  add("<legend>Night Schedule</legend>");
  add("<label class='mt-0'>Screen Action:</label><select name='night_action' id='nightActionSelect' style='margin-top: 8px;'>");
  add("<option value='0' " + String(config.night_action == 0 ? "selected" : "") + ">No Visual Change</option>");
  add("<option value='1' " + String(config.night_action == 1 ? "selected" : "") + ">Dim Display</option>");
  add("<option value='2' " + String(config.night_action == 2 ? "selected" : "") + ">Turn Display Off</option>");
  add("<option value='3' " + String(config.night_action == 3 ? "selected" : "") + ">Dim then Turn Off</option>");
  add("</select>");

  add("<div id='dimStartContainer' style='display: none;'>");
  add("  <label>Dim Start Time:</label><input type='time' name='night_dim_start' value='" + escapeHtml(config.night_dim_start) + "'>");
  add("</div>");

  add("<div class='dashboard-grid'>"); 
  add("  <div><label class='mt-0'>Start Time:</label><input type='time' name='night_start' value='" + escapeHtml(config.night_start) + "'></div>");
  add("  <div><label class='mt-0'>End Time:</label><input type='time' name='night_end' value='" + escapeHtml(config.night_end) + "'></div>");
  add("</div></fieldset></div>");

  add("<div class='panel'><h3 class='panel-title'>Screen Display Order</h3>");
  add("<p class='help-text mt-0' style='margin-bottom: 15px;'>Drag and drop to rearrange. Disabled screens are locked at the bottom.</p>");
  add("<ul id='sortable-list' class='sortable-list'>");
  
  for (int i = 0; i < NUM_SCREENS; i++) {
    int screenId = config.screen_order[i];
    if (screenId < 0 || screenId >= NUM_SCREENS) continue;
    String targetId = "";
    switch(screenId) {
      case SCREEN_TIME: targetId = "showTime"; break;
      case SCREEN_CALENDAR: targetId = "showCalendar"; break;
      case SCREEN_WEATHER: targetId = "showWeather"; break;
      case SCREEN_AIR_QUALITY: targetId = "showAQI"; break;
      case SCREEN_DAYLIGHT: targetId = "showDaylight"; break;
      case SCREEN_MOON: targetId = "showMoon"; break;
      case SCREEN_ISS: targetId = "showIss"; break;
      case SCREEN_FLIGHT: targetId = "showFlight"; break;
      case SCREEN_POPULATION: targetId = "showPopulation"; break;
      case SCREEN_CRYPTO: targetId = "showCrypto"; break;
      case SCREEN_CURRENCY: targetId = "showCurrency"; break;
      case SCREEN_STOCK: targetId = "showStock"; break;
      case SCREEN_PC_MONITOR: targetId = "showPc"; break;
      case SCREEN_PC_MEDIA: targetId = "showMedia"; break;
      case SCREEN_BAMBU: targetId = "showBambu"; break;
    }
    
    add("<li class='sortable-item' data-id='" + String(screenId) + "' data-target='" + targetId + "' draggable='true'>");
    add("<span class='drag-handle'>☰</span>" + String(SCREEN_NAMES[screenId]) + "</li>");
  }
  add("</ul><input type='hidden' name='screen_order' id='screenOrderInput' value=''></div>");

  add("<div id='dynamic-panels-container'>");
  for (int i = 0; i < NUM_SCREENS; i++) {
      int screenId = config.screen_order[i];

      switch (screenId) {
          case SCREEN_TIME: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showTime' name='show_time' value='1' " + String(config.show_time ? "checked" : "") + "> Time Screen</label>");
              add("<div id='timeContent' class='collapsible'>");
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>🕒</div><div class='tile-value' id='preview-time'>" + TimeService::getCurrentTimeShort(config.time_format) + "</div><div class='tile-label'>Current Time</div></div>");
              add("<div class='tile'><div class='tile-icon'>🌐</div><div class='tile-value' id='preview-tz' style='font-size:1.2rem'>" + escapeHtml(config.timezone) + "</div><div class='tile-label'>Timezone</div></div>");
              add("</div>");
              
              add("<label class='checkbox-label'><input type='checkbox' name='date_display' value='1' " + String(config.date_display ? "checked" : "") + "> Display Date Below Time</label>");
              add("</div></div>");
              break;
          }

          case SCREEN_CALENDAR: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showCalendar' name='show_calendar' value='1' " + String(config.show_calendar ? "checked" : "") + "> Calendar Screen</label>");
              add("<div id='calendarContent' class='collapsible'>");
              
              String holText = (state->calendar.count > 0) ? String(state->calendar.count) : "No holiday data";
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>📅</div><div class='tile-value date-val' id='preview-date'>" + TimeService::getFullDate(config.ui_lang) + "</div><div class='tile-label'>Current Date</div></div>");
              add("<div class='tile'><div class='tile-icon'>🎉</div><div class='tile-value' id='preview-hol' style='font-size:1.2rem'>" + holText + "</div><div class='tile-label'>Holidays Loaded</div></div>");
              add("</div>");
              
              add("<label>Start Week On:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='cal_start' value='mon' " + String(config.calendar_start_day == "mon" ? "checked" : "") + "> Monday</label>");
              add("<label class='radio-label'><input type='radio' name='cal_start' value='sun' " + String(config.calendar_start_day == "sun" ? "checked" : "") + "> Sunday</label></div>");
              
              add("<label class='checkbox-label'><input type='checkbox' name='cal_hol' value='1' " + String(config.calendar_show_holidays ? "checked" : "") + "> Show National Holidays</label>");
              add("<label class='checkbox-label'><input type='checkbox' name='cal_min' value='1' " + String(config.calendar_minimal ? "checked" : "") + "> Minimalistic Mode (Hide grid)</label>");
              add("</div></div>");
              break;
          }
          
          case SCREEN_WEATHER: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showWeather' name='show_weather' value='1' " + String(config.show_weather ? "checked" : "") + "> Weather Screen</label>");
              add("<div id='weatherContent' class='collapsible'>");
              
              if (!weatherValid) {
                  add("<div id='weather-no-data' class='no-data-tile'>☁️ Weather data will be available after sync</div><div id='weather-grid' class='hidden'>");
              } else {
                  add("<div id='weather-no-data' class='no-data-tile hidden'>☁️ Weather data will be available after sync</div><div id='weather-grid'>");
              }
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon' id='icon-temp'>" + WeatherService::getWeatherIcon(weather.weather_code) + "</div><div class='tile-value' id='value-temp'>" + String(weather.temp, 1) + " °" + config.temp_unit + "</div><div class='tile-label'>Temperature</div></div>");
              {
                  const char* weatherPreview[][3] = {{"feels", "🤒", "Feels Like"}, {"humidity", "💧", "Humidity"}, {"wind", "💨", "Wind Speed"}, {"precipitation", "🌧️", "Precipitation"}, {"pressure", "📊", "Pressure"}, {"visibility", "👁️", "Visibility"}};
                  for (int i = 0; i < 6; i++) {
                      bool selected = false;
                      for (int j = 0; j < 6; j++) if (config.weather_values[j] == weatherPreview[i][0]) selected = true;
                      if (!selected) continue;
                      String key = weatherPreview[i][0];
                      String val;
                      if (key == "feels") val = String(weather.apparent_temperature, 1) + " °" + config.temp_unit;
                      else if (key == "humidity") val = String(weather.humidity) + "%";
                      else if (key == "wind") val = String(weather.wind_speed, 1) + " km/h";
                      else if (key == "precipitation") val = String(weather.precipitation_probability, 0) + "%";
                      else if (key == "pressure") val = String(weather.pressure, 0) + " hPa";
                      else if (key == "visibility") val = String(weather.visibility / 1000.0, 1) + " km";
                      add("<div class='tile'><div class='tile-icon'>" + String(weatherPreview[i][1]) + "</div><div class='tile-value' id='value-" + key + "'>" + val + "</div><div class='tile-label'>" + String(weatherPreview[i][2]) + "</div></div>");
                  }
              }
              add("</div><div class='update-footer' id='weather-upd'>Last Update: " + weather.update_time + "</div></div>");
              
              add("<label>Temperature Unit:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='temp_unit' value='C' " + String(config.temp_unit == "C" ? "checked" : "") + "> °C</label>");
              add("<label class='radio-label'><input type='radio' name='temp_unit' value='F' " + String(config.temp_unit == "F" ? "checked" : "") + "> °F</label></div>");
              
              add("<label class='checkbox-label'><input type='checkbox' name='round_temps' value='1' " + String(config.round_temps ? "checked" : "") + "> Round Temperature Values</label>");

              add("<label>Layout:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='weather_show_header' value='1' onchange='updateValueLimits(\"weather\", 6)' " + String(config.weather_show_header ? "checked" : "") + "> With Header (Location & Time)</label>");
              add("<label class='radio-label'><input type='radio' name='weather_show_header' value='0' onchange='updateValueLimits(\"weather\", 6)' " + String(!config.weather_show_header ? "checked" : "") + "> No Header (more data)</label></div>");

              {
                  const char* weatherOptions[][2] = {{"feels", "Feels Like"}, {"humidity", "Humidity"}, {"wind", "Wind Speed"}, {"precipitation", "Precipitation Chance"}, {"pressure", "Pressure"}, {"visibility", "Visibility"}};
                  add("<label>Extra Values (" + String(config.weather_show_header ? "up to 3" : "up to 6") + "):</label><div class='radio-group' style='flex-wrap:wrap; row-gap:8px;'>");
                  for (int i = 0; i < 6; i++) {
                      bool checked = false;
                      for (int j = 0; j < 6; j++) if (config.weather_values[j] == weatherOptions[i][0]) checked = true;
                      add("<label class='checkbox-label'><input type='checkbox' class='weather-val-chk' data-key='" + String(weatherOptions[i][0]) + "' name='wv_" + String(weatherOptions[i][0]) + "' onchange='updateValueLimits(\"weather\", 6)' " + String(checked ? "checked" : "") + "> " + String(weatherOptions[i][1]) + "</label>");
                  }
                  add("</div>");
              }
              add("<hr>");
              add("<label class='checkbox-label' id='customWeatherSyncLbl'><input type='checkbox' id='customWeatherSyncChk' name='custom_weather_sync_ui' value='1' " + String(config.custom_weather_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customWeatherSyncFields' class='collapsible" + String(config.custom_weather_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customWeatherSyncInt' name='custom_weather_int_min' value='" + String(config.custom_weather_int_min > 0 ? config.custom_weather_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_AIR_QUALITY: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showAQI' name='show_aqi' value='1' " + String(config.show_aqi ? "checked" : "") + "> Air Quality Screen</label>");
              add("<div id='aqiContent' class='collapsible'>");

              if (!aqiValid) {
                  add("<div id='aqi-no-data' class='no-data-tile'>🍃 Air quality data will be available after sync</div><div id='aqi-grid' class='hidden'>");
              } else {
                  add("<div id='aqi-no-data' class='no-data-tile hidden'>🍃 Air quality data will be available after sync</div><div id='aqi-grid'>");
              }
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>🍃</div><div class='tile-value' id='value-aqi'>" + String(aqi.aqi) + "</div><div class='tile-label'>" + aqi.status + " Index</div></div>");
              {
                  const char* aqiPreview[][3] = {{"pm25", "🌫️", "PM 2.5"}, {"pm10", "🏭", "PM 10"}, {"no2", "🧪", "Nitrogen Dioxide"}, {"co", "🚗", "Carbon Monoxide"}, {"co2", "🏗️", "Carbon Dioxide"}, {"so2", "🌋", "Sulphur Dioxide"}, {"o3", "☀️", "Ozone"}, {"dust", "🏜️", "Dust"}, {"uv", "🕶️", "UV Index"}, {"ch4", "🐄", "Methane"}};
                  for (int i = 0; i < 10; i++) {
                      bool selected = false;
                      for (int j = 0; j < 6; j++) if (config.aqi_values[j] == aqiPreview[i][0]) selected = true;
                      if (!selected) continue;
                      String key = aqiPreview[i][0];
                      float rawVal;
                      String unit = " <small>µg</small>";
                      if (key == "pm25") rawVal = aqi.pm25;
                      else if (key == "pm10") rawVal = aqi.pm10;
                      else if (key == "no2") rawVal = aqi.no2;
                      else if (key == "co") rawVal = aqi.co;
                      else if (key == "co2") { rawVal = aqi.co2; unit = " <small>ppm</small>"; }
                      else if (key == "so2") rawVal = aqi.so2;
                      else if (key == "o3") rawVal = aqi.o3;
                      else if (key == "dust") rawVal = aqi.dust;
                      else if (key == "uv") { rawVal = aqi.uv; unit = ""; }
                      else { rawVal = aqi.ch4; unit = " <small>ppb</small>"; }
                      add("<div class='tile'><div class='tile-icon'>" + String(aqiPreview[i][1]) + "</div><div class='tile-value' id='value-" + key + "'>" + String(rawVal, 1) + unit + "</div><div class='tile-label'>" + String(aqiPreview[i][2]) + "</div></div>");
                  }
              }
              add("</div><div class='update-footer' id='aqi-upd'>Last Update: " + weather.update_time + "</div></div>");

              add("<label>AQI Standard:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='aqi_type' value='US' " + String(config.aqi_type == "US" ? "checked" : "") + "> US Standard</label>");
              add("<label class='radio-label'><input type='radio' name='aqi_type' value='EU' " + String(config.aqi_type == "EU" ? "checked" : "") + "> European Standard</label></div>");
              add("<p class='help-text mt-0'>EU: 0-100+ scale | US: 0-500 scale</p>");

              add("<label>Layout:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='aqi_show_header' value='1' onchange='updateValueLimits(\"aqi\", 6)' " + String(config.aqi_show_header ? "checked" : "") + "> With Header (Location & Time)</label>");
              add("<label class='radio-label'><input type='radio' name='aqi_show_header' value='0' onchange='updateValueLimits(\"aqi\", 6)' " + String(!config.aqi_show_header ? "checked" : "") + "> No Header (more data)</label></div>");

              {
                  const char* aqiOptions[][2] = {{"pm25", "PM 2.5"}, {"pm10", "PM 10"}, {"no2", "Nitrogen Dioxide"}, {"co", "Carbon Monoxide"}, {"co2", "Carbon Dioxide"}, {"so2", "Sulphur Dioxide"}, {"o3", "Ozone"}, {"dust", "Dust"}, {"uv", "UV Index"}, {"ch4", "Methane"}};
                  add("<label>Extra Values (" + String(config.aqi_show_header ? "up to 3" : "up to 6") + "):</label><div class='radio-group' style='flex-wrap:wrap; row-gap:8px;'>");
                  for (int i = 0; i < 10; i++) {
                      bool checked = false;
                      for (int j = 0; j < 6; j++) if (config.aqi_values[j] == aqiOptions[i][0]) checked = true;
                      add("<label class='checkbox-label'><input type='checkbox' class='aqi-val-chk' data-key='" + String(aqiOptions[i][0]) + "' name='av_" + String(aqiOptions[i][0]) + "' onchange='updateValueLimits(\"aqi\", 6)' " + String(checked ? "checked" : "") + "> " + String(aqiOptions[i][1]) + "</label>");
                  }
                  add("</div>");
              }
              add("<hr>");
              add("<label class='checkbox-label' id='customAqiSyncLbl'><input type='checkbox' id='customAqiSyncChk' name='custom_aqi_sync_ui' value='1' " + String(config.custom_aqi_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customAqiSyncFields' class='collapsible" + String(config.custom_aqi_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customAqiSyncInt' name='custom_aqi_int_min' value='" + String(config.custom_aqi_int_min > 0 ? config.custom_aqi_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_DAYLIGHT: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showDaylight' name='show_daylight' value='1' " + String(config.show_daylight ? "checked" : "") + "> Daylight Screen</label>");
              add("<div id='daylightContent' class='collapsible'>");

              if (!daylightValid) {
                  add("<div id='daylight-no-data' class='no-data-tile'>☀️ Daylight data will be available after sync</div><div id='daylight-grid' class='hidden'>");
              } else {
                  add("<div id='daylight-no-data' class='no-data-tile hidden'>☀️ Daylight data will be available after sync</div><div id='daylight-grid'>");
              }
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>🌅</div><div class='tile-value' id='val-sunrise'>" + TimeService::formatMinsFromMidnight(daylight.sunrise_mins, config.time_format) + "</div><div class='tile-label'>Sunrise</div></div>");
              add("<div class='tile'><div class='tile-icon'>🌇</div><div class='tile-value' id='val-sunset'>" + TimeService::formatMinsFromMidnight(daylight.sunset_mins, config.time_format) + "</div><div class='tile-label'>Sunset</div></div>");
              add("<div class='tile'><div class='tile-icon'>☀️</div><div class='tile-value' id='val-noon'>" + TimeService::formatMinsFromMidnight(daylight.noon_mins, config.time_format) + "</div><div class='tile-label'>Solar Noon</div></div>");
              add("<div class='tile'><div class='tile-icon'>⏱️</div><div class='tile-value' id='val-length'>" + TimeService::formatDurationMins(daylight.length_mins) + "</div><div class='tile-label'>Day Length</div></div>");
              add("</div></div>");
              
              add("<label class='checkbox-label'><input type='checkbox' name='daylight_min' value='1' " + String(config.daylight_minimal ? "checked" : "") + "> Minimalistic Mode (Hide timeline)</label>");
              add("</div></div>");
              break;
          }

          case SCREEN_MOON: {
            add("<div class='panel' id='panel-" + String(screenId) + "'>");
            add("<label class='checkbox-label mt-0'><input type='checkbox' id='showMoon' name='show_moon' value='1' " + String(config.show_moon ? "checked" : "") + "> Moon Screen</label>");
            add("<div id='moonContent' class='collapsible'>");
            if (!moonValid) {
              add("<div id='moon-no-data' class='no-data-tile'>  Moon data will be available after sync</div><div id='moon-grid' class='hidden'>");
            } else {
              add("<div id='moon-no-data' class='no-data-tile hidden'>  Moon data will be available after sync</div><div id='moon-grid'>");
            }
            
            add("<div class='dashboard-grid'>");
            add("<div class='tile'><div class='tile-icon'>🌙</div><div class='tile-value' id='val-moon-phase' style='font-size:1.1rem; line-height:1.2;'>" + moon.curphase + "</div><div class='tile-label'>Phase</div></div>");
            add("<div class='tile'><div class='tile-icon'>✨</div><div class='tile-value' id='val-moon-illum'>" + ((moon.fracillum != -1) ? String(moon.fracillum) + "%" : String("--%")) + "</div><div class='tile-label'>Illumination</div></div>");
            add("<div class='tile'><div class='tile-icon'>🌔</div><div class='tile-value' id='val-moon-rise'>" + TimeService::formatMinsFromMidnight(moon.rise_mins, config.time_format) + "</div><div class='tile-label'>Moonrise</div></div>");
            add("<div class='tile'><div class='tile-icon'>🌘</div><div class='tile-value' id='val-moon-set'>" + TimeService::formatMinsFromMidnight(moon.set_mins, config.time_format) + "</div><div class='tile-label'>Moonset</div></div>");
            add("</div></div>");
            add("<label class='checkbox-label'><input type='checkbox' name='moon_min' value='1' " + String(config.moon_minimal ? "checked" : "") + "> Minimalistic Mode (Moon phase only)</label>");
            add("<p class='help-text'>Sun data by <a href='https://sunrise-sunset.org/' target='_blank' rel='noopener noreferrer' style='color:var(--text-main)'>Sunrise-Sunset.org</a></p>");
            add("</div></div>");
            break;
          }

          case SCREEN_ISS: {
            add("<div class='panel' id='panel-" + String(screenId) + "'>");
            add("<label class='checkbox-label mt-0'><input type='checkbox' id='showIss' name='show_iss' value='1' " + String(config.show_iss ? "checked" : "") + "> ISS Tracker Screen</label>");
            add("<div id='issContent' class='collapsible'>");
            if (!issValid) {
              add("<div id='iss-no-data' class='no-data-tile'>🛰️ ISS data will be available after sync</div><div id='iss-grid' class='hidden'>");
            } else {
              add("<div id='iss-no-data' class='no-data-tile hidden'>🛰️ ISS data will be available after sync</div><div id='iss-grid'>");
            }

            add("<div class='dashboard-grid'>");
            add("<div class='tile'><div class='tile-icon'>🌍</div><div class='tile-value' id='val-iss-over' style='font-size:1.1rem; line-height:1.2;'>--</div><div class='tile-label'>Currently Over</div></div>");
            add("<div class='tile'><div class='tile-icon'>🚀</div><div class='tile-value' id='val-iss-alt'>--</div><div class='tile-label'>Altitude</div></div>");
            add("<div class='tile'><div class='tile-icon'>⚡</div><div class='tile-value' id='val-iss-speed'>--</div><div class='tile-label'>Speed</div></div>");
            add("<div class='tile'><div class='tile-icon'>📏</div><div class='tile-value' id='val-iss-dist'>--</div><div class='tile-label'>Distance From You</div></div>");
            add("</div></div>");

            add("<label>Display Mode:</label><div class='radio-group'>");
            add("<label class='radio-label'><input type='radio' name='iss_mode' value='map' " + String(config.iss_mode != "text" ? "checked" : "") + "> Map (world map with orbit)</label>");
            add("<label class='radio-label'><input type='radio' name='iss_mode' value='text' " + String(config.iss_mode == "text" ? "checked" : "") + "> Text (minimalistic)</label></div>");

            add("<label>Display Units:</label><div class='radio-group'>");
            add("<label class='radio-label'><input type='radio' name='iss_units' value='kilometers' " + String(config.iss_units != "miles" ? "checked" : "") + "> Kilometers (km, km/h)</label>");
            add("<label class='radio-label'><input type='radio' name='iss_units' value='miles' " + String(config.iss_units == "miles" ? "checked" : "") + "> Miles (mi, mph)</label></div>");
            add("<p class='help-text mt-0'>The position keeps moving along the predicted orbit between syncs.</p>");
            add("<hr>");
            add("<label class='checkbox-label' id='customIssSyncLbl'><input type='checkbox' id='customIssSyncChk' name='custom_iss_sync_ui' value='1' " + String(config.custom_iss_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
            add("<div id='customIssSyncFields' class='collapsible" + String(config.custom_iss_int_min > 0 ? "" : " hidden") + "'>");
            add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customIssSyncInt' name='custom_iss_int_min' value='" + String(config.custom_iss_int_min > 0 ? config.custom_iss_int_min : config.refresh_interval_min) + "'>");
            add("</div>");
            add("</div></div>");
            break;
          }

          case SCREEN_FLIGHT: {
              FlightData& flight = state->flight;
              const bool closestMode = config.flight_mode == "closest";
              const bool flightValid = flight.hasAircraft(closestMode);

              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showFlight' name='show_flight' value='1' " + String(config.show_flight ? "checked" : "") + "> Flight Radar Screen</label>");
              add("<div id='flightContent' class='collapsible'>");

              if (!flightValid) {
                  add("<div id='flight-no-data' class='no-data-tile'>🛩️ Flight data will be available after sync</div><div id='flight-grid' class='hidden'>");
              } else {
                  add("<div id='flight-no-data' class='no-data-tile hidden'>🛩️ Flight data will be available after sync</div><div id='flight-grid'>");
              }

              add("<div class='dashboard-grid'>");
              {
                  const FlightAircraft& c = closestMode ? flight.closest : flight.aircraft[0];

                  String closestVal = (flightValid && c.callsign.length() > 0) ? escapeHtml(c.callsign) : "--";
                  if (flightValid && closestMode) {
                      String routeVal = c.has_route ? (escapeHtml(c.origin_code) + " &rarr; " + escapeHtml(c.destination_code)) : "N/A";
                      closestVal += "<br><span style='font-size:0.8rem'>" + routeVal + "</span>";
                  }

                  add("<div class='tile'><div class='tile-icon'>🛩️</div><div class='tile-value' id='flight-count'>" + (flightValid ? String(flight.aircraftCount(closestMode)) : String("--")) + "</div><div class='tile-label'>Aircraft Nearby</div></div>");
                  add("<div class='tile'><div class='tile-icon'>✈️</div><div class='tile-value' id='flight-closest' style='font-size:1.2rem'>" + closestVal + "</div><div class='tile-label'>Closest Aircraft</div></div>");
              }
              add("</div></div>");

              add("<label>Radar Mode:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='flight_mode' id='flightModeClosest' value='closest' " + String(config.flight_mode == "closest" ? "checked" : "") + "> Closest Aircraft</label>");
              add("<label class='radio-label'><input type='radio' name='flight_mode' id='flightModeRadar' value='radar' " + String(config.flight_mode == "radar" ? "checked" : "") + "> Radar (multiple aircraft)</label></div>");

              add("<label>Search Radius (nm):</label><input type='number' min='1' name='flight_radius_nm' value='" + String(config.flight_radius_nm) + "'>");

              add("<label>Display Units:</label><div class='radio-group'>");
              add("<label class='radio-label'><input type='radio' name='flight_units' value='aviation' " + String(config.flight_units == "aviation" ? "checked" : "") + "> Aviation (kt / ft)</label>");
              add("<label class='radio-label'><input type='radio' name='flight_units' value='metric' " + String(config.flight_units == "metric" ? "checked" : "") + "> Metric (km/h / m)</label></div>");

              add("<div id='flightPrimaryGroup' class='collapsible" + String(config.flight_mode == "radar" ? "" : " hidden") + "'>");
              add("<label>Primary Info (shown right under the radar icon):</label><div class='radio-group' style='flex-wrap:wrap; row-gap:8px;'>");
              const char* primaryOptions[][2] = {{"callsign", "Callsign"}, {"altitude", "Altitude"}, {"velocity", "Velocity"}, {"distance", "Distance"}, {"track", "Track (°)"}, {"type", "Type"}, {"route", "Route"}};
              for (int i = 0; i < 7; i++) {
                  add("<label class='radio-label'><input type='radio' name='flight_primary_info' value='" + String(primaryOptions[i][0]) + "' " + String(config.flight_primary_info == primaryOptions[i][0] ? "checked" : "") + "> " + String(primaryOptions[i][1]) + "</label>");
              }
              add("</div></div>");

              add("<div id='flightSecondaryGroup' class='collapsible" + String(config.flight_mode == "radar" ? "" : " hidden") + "'>");
              add("<label>Secondary Info (shown below the primary line):</label><div class='radio-group' style='flex-wrap:wrap; row-gap:8px;'>");
              const char* secondaryOptions[][2] = {{"none", "None"}, {"altitude", "Altitude"}, {"velocity", "Velocity"}, {"distance", "Distance"}, {"track", "Track (°)"}, {"type", "Type"}, {"route", "Route"}};
              for (int i = 0; i < 7; i++) {
                  add("<label class='radio-label'><input type='radio' name='flight_secondary_info' value='" + String(secondaryOptions[i][0]) + "' " + String(config.flight_secondary_info == secondaryOptions[i][0] ? "checked" : "") + "> " + String(secondaryOptions[i][1]) + "</label>");
              }
              add("</div></div>");

              add("<label class='checkbox-label'><input type='checkbox' name='hide_empty_flight' value='1' " + String(config.hide_empty_flight ? "checked" : "") + "> Hide empty screen</label>");
              add("<p class='help-text mt-0'>Screen is excluded from rotation when no aircraft are found nearby.</p>");
              add("<hr>");
              add("<label class='checkbox-label' id='customFlightSyncLbl'><input type='checkbox' id='customFlightSyncChk' name='custom_flight_sync_ui' value='1' " + String(config.custom_flight_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customFlightSyncFields' class='collapsible" + String(config.custom_flight_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customFlightSyncInt' name='custom_flight_int_min' value='" + String(config.custom_flight_int_min > 0 ? config.custom_flight_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_POPULATION: {
            add("<div class='panel' id='panel-" + String(screenId) + "'>");
            add("<label class='checkbox-label mt-0'><input type='checkbox' id='showPopulation' name='show_population' value='1' " + String(config.show_population ? "checked" : "") + "> Population Screen</label>");
            add("<div id='popContent' class='collapsible'>");
            
            if (!popValid) {
              add("<div id='pop-no-data' class='no-data-tile'>🌍 Population data will be available after sync</div><div id='pop-grid' class='hidden'>");
            } else {
              add("<div id='pop-no-data' class='no-data-tile hidden'>🌍 Population data will be available after sync</div><div id='pop-grid'>");
            }
            
            add("<div class='dashboard-grid'>");
            add("<div class='tile pop-wld-tile'><div class='tile-icon'>🌍</div><div class='tile-value' id='val-pop-wld' style='font-size:1.4rem'>--</div><div class='tile-label' id='lbl-pop-wld'>World Population</div></div>");
            add("<div class='tile pop-wld-tile'><div class='tile-icon'>📈</div><div class='tile-value' id='val-pop-wld-gr' style='font-size:1.4rem'>--</div><div class='tile-label'>World Growth</div></div>");
            
            String ctrStr = config.country_code != "" ? config.country_code : "CTR";
            ctrStr.toUpperCase();
            add("<div class='tile pop-ctr-tile'><div class='tile-icon'>📍</div><div class='tile-value' id='val-pop-ctr' style='font-size:1.4rem'>--</div><div class='tile-label' id='lbl-pop-ctr'>" + ctrStr + " Population</div></div>");
            add("<div class='tile pop-ctr-tile'><div class='tile-icon'>📈</div><div class='tile-value' id='val-pop-ctr-gr' style='font-size:1.4rem'>--</div><div class='tile-label' id='lbl-pop-ctr-gr'>" + ctrStr + " Growth</div></div>");
            add("</div></div>");
            
            add("<label class='checkbox-label'><input type='checkbox' id='popWldChk' name='pop_show_world' value='1' " + String(config.pop_show_world ? "checked" : "") + "> Track World Population</label>");
            add("<label class='checkbox-label'><input type='checkbox' id='popCtrChk' name='pop_show_country' value='1' " + String(config.pop_show_country ? "checked" : "") + "> Track Country Population</label>");
            add("</div></div>");
            break;
          }

          case SCREEN_STOCK: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showStock' name='show_stock' value='1' " + String(config.show_stock ? "checked" : "") + "> Stock Tracking Screen</label>");
              add("<div id='stockContent' class='collapsible'>");
              
              add("<div id='stock-no-data' class='no-data-tile'>📈 Stock data will be available after sync</div><div id='stock-grid' class='hidden'>");
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>📊</div><div class='tile-value' id='stock-price' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>PRICES</div></div>");
              add("<div class='tile'><div class='tile-icon'>📈</div><div class='tile-value' id='stock-change' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>24H CHANGE</div></div>");
              add("</div><div class='update-footer' id='stock-upd'>Last Update: --</div></div>");

              add("<div id='stock-list-container'></div>");
              add("<button type='button' class='btn-blue' onclick='addStockRow()'>+ Add Stock / ETF</button>");
              add("<label class='checkbox-label'><input type='checkbox' name='stock_fn' value='1' " + String(config.stock_fn ? "checked" : "") + "> Display Full Company Name</label>");
              add("<hr>");
              add("<label class='checkbox-label' id='customStockSyncLbl'><input type='checkbox' id='customStockSyncChk' name='custom_stock_sync_ui' value='1' " + String(config.custom_stock_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customStockSyncFields' class='collapsible" + String(config.custom_stock_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customStockSyncInt' name='custom_stock_int_min' value='" + String(config.custom_stock_int_min > 0 ? config.custom_stock_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_CRYPTO: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showCrypto' name='show_crypto' value='1' " + String(config.show_crypto ? "checked" : "") + "> Crypto Tracking Screen</label>");
              add("<div id='cryptoContent' class='collapsible'>");
              
              add("<div id='crypto-no-data' class='no-data-tile'>💰 Crypto data will be available after sync</div><div id='crypto-grid' class='hidden'>");
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>₿</div><div class='tile-value' id='crypto-price' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>PRICES</div></div>");
              add("<div class='tile'><div class='tile-icon'>📈</div><div class='tile-value' id='crypto-change' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>24H CHANGE</div></div>");
              add("</div><div class='update-footer' id='crypto-upd'>Last Update: --</div></div>");
              
              add("<div id='crypto-list-container'></div>");
              add("<button type='button' class='btn-blue' onclick='addCryptoRow()'>+ Add Cryptocurrency</button>");
              add("<label class='checkbox-label'><input type='checkbox' name='crypto_fn' value='1' " + String(config.crypto_fn ? "checked" : "") + "> Display Full Coin Name</label>");
              add("<hr>");
              add("<label class='checkbox-label' id='customCryptoSyncLbl'><input type='checkbox' id='customCryptoSyncChk' name='custom_crypto_sync_ui' value='1' " + String(config.custom_crypto_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customCryptoSyncFields' class='collapsible" + String(config.custom_crypto_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customCryptoSyncInt' name='custom_crypto_int_min' value='" + String(config.custom_crypto_int_min > 0 ? config.custom_crypto_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_CURRENCY: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showCurrency' name='show_currency' value='1' " + String(config.show_currency ? "checked" : "") + "> Currency Exchange Screen</label>");
              add("<div id='currencyContent' class='collapsible'>");
              
              add("<div id='currency-no-data' class='no-data-tile'>💱 Currency data will be available after sync</div><div id='currency-grid' class='hidden'>");
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>💵</div><div class='tile-value' id='currency-base-val' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>BASE</div></div>");
              add("<div class='tile'><div class='tile-icon'>💱</div><div class='tile-value' id='currency-target-val' style='font-size:1.0rem; line-height:1.5;'>--</div><div class='tile-label'>EXCHANGE RATE</div></div>");
              add("</div><div class='update-footer' id='currency-upd'>Last Update: --</div></div>");

              add("<div id='currency-list-container'></div>");
              add("<button type='button' class='btn-blue' onclick='addCurrencyRow()'>+ Add Currency Pair</button>");
              add("<label class='checkbox-label'><input type='checkbox' name='currency_fn' value='1' " + String(config.currency_fn ? "checked" : "") + "> Display Full Currency Name</label>");
              add("<hr>");
              add("<label class='checkbox-label' id='customCurrencySyncLbl'><input type='checkbox' id='customCurrencySyncChk' name='custom_currency_sync_ui' value='1' " + String(config.custom_currency_int_min > 0 ? "checked" : "") + "> Custom Data Sync</label>");
              add("<div id='customCurrencySyncFields' class='collapsible" + String(config.custom_currency_int_min > 0 ? "" : " hidden") + "'>");
              add("<label class='mt-0'>Custom Data Sync Interval (Mins):</label><input type='number' min='1' max='1440' id='customCurrencySyncInt' name='custom_currency_int_min' value='" + String(config.custom_currency_int_min > 0 ? config.custom_currency_int_min : config.refresh_interval_min) + "'>");
              add("</div>");
              add("</div></div>");
              break;
          }

          case SCREEN_PC_MONITOR: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showPc' name='show_pc' value='1' " + String(config.show_pc ? "checked" : "") + "> PC Monitoring Screen</label>");
              add("<div id='pcContent' class='collapsible'>");
              
              if (!pcValid) {
                  add("<div id='pc-no-data' class='no-data-tile'>🖥️ PC data will be available after sync</div><div id='pc-grid' class='hidden'>");
              } else {
                  add("<div id='pc-no-data' class='no-data-tile hidden'>🖥️ PC data will be available after sync</div><div id='pc-grid'>");
              }
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>📊</div><div class='tile-value' id='pc-cpu'>" + String((int)round(pc.cpu_percent)) + "%</div><div class='tile-label'>CPU Usage</div></div>");
              add("<div class='tile'><div class='tile-icon'>🧠</div><div class='tile-value' id='pc-ram'>" + String((int)round(pc.mem_percent)) + "%</div><div class='tile-label'>RAM Usage</div></div>");
              add("<div class='tile'><div class='tile-icon'>💽</div><div class='tile-value' id='pc-disk'>" + String((int)round(pc.disk_percent)) + "%</div><div class='tile-label'>Disk Usage</div></div>");
              add("<div class='tile'><div class='tile-icon'>⬇️</div><div class='tile-value' id='pc-net'>" + String((int)round(pc.net_down_kb)) + " KB/s</div><div class='tile-label'>Download</div></div>");      
              add("</div></div>");
              add("<label class='checkbox-label'><input type='checkbox' name='hide_empty_pc' value='1' " + String(config.hide_empty_pc ? "checked" : "") + "> Hide empty screen</label>");
              add("<p class='help-text mt-0'>Screen is excluded from rotation when there is no data.</p>");
              add("</div></div>");
              break;
          }

          case SCREEN_PC_MEDIA: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showMedia' name='show_media' value='1' " + String(config.show_media ? "checked" : "") + "> PC Media Screen</label>");
              add("<div id='mediaContent' class='collapsible'>");

              bool isMediaValid = (media.name.length() > 0 && media.author.length() > 0);
              if (!isMediaValid) {
                  add("<div id='media-no-data' class='no-data-tile'>🎵 Media data will be available after sync and/or when media is played</div><div id='media-grid' class='hidden'>");
              } else {
                  add("<div id='media-no-data' class='no-data-tile hidden'>🎵 Media data will be available after sync and/or when media is played</div><div id='media-grid'>");
              }

              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>🎵</div><div class='tile-value' id='web-media-status' style='font-size:1.2rem'>" + escapeHtml(media.status) + "</div><div class='tile-label'>Status</div></div>");
              add("<div class='tile'><div class='tile-icon'>🎧</div><div class='tile-value' id='web-media-name' style='font-size:1.2rem'>" + escapeHtml(media.name) + "</div><div class='tile-label'>Track</div></div>");
              add("<div class='tile'><div class='tile-icon'>👤</div><div class='tile-value' id='web-media-author' style='font-size:1.2rem'>" + escapeHtml(media.author) + "</div><div class='tile-label'>Author</div></div>");
              add("<div class='tile'><div class='tile-icon'>💿</div><div class='tile-value' id='web-media-album' style='font-size:1.2rem'>" + escapeHtml(media.album) + "</div><div class='tile-label'>Album</div></div>");
              add("</div></div>");
              add("<label class='checkbox-label'><input type='checkbox' name='hide_empty_media' value='1' " + String(config.hide_empty_media ? "checked" : "") + "> Hide empty screen</label>");
              add("<p class='help-text mt-0'>Screen is excluded from rotation when there is no data.</p>");
              add("</div></div>");
              break;
          }

          case SCREEN_BAMBU: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showBambu' name='show_bambu' value='1' " + String(config.show_bambu ? "checked" : "") + "> Bambu 3D Printer Screen</label>");
              add("<div id='bambuContent' class='collapsible'>");
              
              bool isBambuKnown = (state->bambu.status != "SYNCING");
              if (!isBambuKnown) {
                  add("<div id='bambu-no-data' class='no-data-tile'>🖨️ Printer data will be available after connection is established</div><div id='bambu-grid' class='hidden'>");
              } else {
                  add("<div id='bambu-no-data' class='no-data-tile hidden'>🖨️ Printer data will be available after connection is established</div><div id='bambu-grid'>");
              }
              
              add("<div class='dashboard-grid'>");
              add("<div class='tile'><div class='tile-icon'>🖨️</div><div class='tile-value' id='bambu-status' style='font-size:1.2rem'>" + escapeHtml(state->bambu.status) + "</div><div class='tile-label'>Status</div></div>");
              add("<div class='tile'><div class='tile-icon'>⏳</div><div class='tile-value' id='bambu-prog' style='font-size:1.1rem'>" + String(state->bambu.progress) + "% | " + String(state->bambu.time_left) + "m<br><span style='font-size:0.9rem'>Layer: " + String(state->bambu.layer) + "/" + String(state->bambu.total_layers) + "</span></div><div class='tile-label'>Progress</div></div>");
              add("<div class='tile'><div class='tile-icon'>🌡️</div><div class='tile-value' id='bambu-temps' style='font-size:1.1rem'>Nozzle: " + String(state->bambu.nozzle_temp, 1) + "/" + String(state->bambu.nozzle_target, 1) + "<br>Bed: " + String(state->bambu.bed_temp, 1) + "/" + String(state->bambu.bed_target, 1) + "</div><div class='tile-label'>Temperatures</div></div>");
              add("<div class='tile'><div class='tile-icon'>💨</div><div class='tile-value' id='bambu-fans' style='font-size:1.2rem'>Part: " + String(state->bambu.fan_part) + " | Aux: " + String(state->bambu.fan_aux) + "</div><div class='tile-label'>Fans</div></div>");
              add("</div></div>");

              add("<label class='checkbox-label'><input type='checkbox' name='hide_empty_bambu' value='1' " + String(config.hide_empty_bambu ? "checked" : "") + "> Hide empty screen</label>");
              add("<p class='help-text mt-0'>Screen is excluded from rotation when printer is offline.</p>");

              add("<label>Printer IP Address:</label><input type='text' name='bambu_ip' placeholder='e.g. 192.168.0.100' value='" + escapeHtml(config.bambu_ip) + "'>");
              add("<label>Printer Serial Number:</label><input type='text' name='bambu_sn' placeholder='e.g. 00M...' value='" + escapeHtml(config.bambu_sn) + "'>");
              add("<label>Printer Access Code:</label><input type='text' name='bambu_code' placeholder='e.g. 1234abcd' value='" + escapeHtml(config.bambu_code) + "'>");
              add("</div></div>");
              break;
          }
      }
  }

  add("</div>");
  add("<button type='submit'>💾 Save & Apply All Settings</button></form>");

  add("<div class='panel mt-25'><h3 class='panel-title'>Backup &amp; Restore Settings</h3>");
  add("<p class='help-text mt-0'>Save all Tinytosh settings to a JSON file on your computer or restore them after a clean USB flash.</p>");
  add("<button type='button' id='cfg-export-btn'>⬇️ Export Settings (JSON)</button>");
  add("<hr>");
  add("<label class='mt-0'>Restore from Backup (.json file):</label>");
  add("<input type='file' id='cfg-import-file' accept='.json,application/json'>");
  add("<button type='button' id='cfg-import-btn'>⬆️ Import Settings &amp; Reboot</button>");
  add("<div id='cfg-backup-status' class='help-text' style='margin-top:10px;'></div>");
  add("</div>");

  add("<div class='panel mt-25'><h3 class='panel-title'>Firmware Update (OTA)</h3>");
  add("<p class='help-text mt-0'>Current Version: <strong>v" + String(TINYTOSH_FW_VERSION) + "</strong></p>");
  add("<div class='dashboard-grid mt-0'>");
  add("  <button type='button' id='ota-check-btn'>🔍 Check GitHub Updates</button>");
  add("  <button type='button' id='ota-github-btn' class='hidden'>⬇️ Install Update via Wi-Fi</button>");
  add("</div>");
  add("<div id='ota-status' class='help-text' style='margin-top:10px;'></div>");
  add("<hr>");
  add("<label class='mt-0'>Manual Update (.bin file):</label>");
  add("<p class='help-text mt-0'>Upload app-en.bin or app-ru.bin (not factory .bin) to update over Wi-Fi.</p>");
  add("<input type='file' id='ota-file' accept='.bin' data-max-size='" + String(otaPartitionCapacity()) + "'>");
  add("<button type='button' id='ota-upload-btn'>⬆️ Upload & Flash Firmware</button>");
  add("<div id='ota-progress-wrap' class='hidden' style='margin-top:10px;background:var(--surface-active);border:1px solid var(--border-subtle);border-radius:6px;overflow:hidden;height:14px;'><div id='ota-progress-bar' style='height:100%;width:0%;background:var(--primary-main);transition:width 0.15s;'></div></div>");
  if (findRollbackPartition() != nullptr) {
    add("<hr>");
    add("<button type='button' id='ota-rollback-btn' class='btn-secondary'>↩️ Rollback to Previous Firmware</button>");
  }
  add("</div>");
  
  add("<script src='/i18n.js?v=" WEB_I18N_JS_VER "'></script><script>");
  add("let formDirty = false;");
  add("let initialListsHydrated = false;");

  add("function updateVisibility(){");
  add("  var pairs = [['autoDetect','manualFields',true], ['nightMode','nightFields',false], ['showTime', 'timeContent',false], ['showCalendar', 'calendarContent',false], ['showWeather','weatherContent',false], ['showDaylight','daylightContent',false], ['showMoon','moonContent',false], ['showIss','issContent',false], ['showFlight','flightContent',false], ['showPopulation','popContent',false], ['showPc','pcContent',false], ['showCrypto','cryptoContent',false], ['showCurrency','currencyContent',false], ['showStock','stockContent',false], ['showAQI','aqiContent',false], ['showMedia','mediaContent',false], ['showBambu','bambuContent',false], ['customWeatherSyncChk','customWeatherSyncFields',false], ['customAqiSyncChk','customAqiSyncFields',false], ['customStockSyncChk','customStockSyncFields',false], ['customCryptoSyncChk','customCryptoSyncFields',false], ['customCurrencySyncChk','customCurrencySyncFields',false], ['customIssSyncChk','customIssSyncFields',false], ['customFlightSyncChk','customFlightSyncFields',false]];");
  add("  pairs.forEach(p => {");
  add("    var ch = document.getElementById(p[0]); if(!ch) return;");
  add("    var target = document.getElementById(p[1]);");
  add("    var shouldHide = p[2] ? ch.checked : !ch.checked;");
  add("    target.className = shouldHide ? 'collapsible hidden' : 'collapsible';");
  add("    target.querySelectorAll('input, select').forEach(el => el.disabled = shouldHide);");
  add("  });");
  add("  var ac = document.getElementById('autoCycle');");
  add("  var si = document.getElementById('screenIntInput');");
  add("  if(ac && si) si.disabled = !ac.checked;");
  add("  updateFlightSecondaryVisibility();");
  add("  updateValueLimits('weather', 6);");
  add("  updateValueLimits('aqi', 6);");
  add("}");

  add("function updateFlightSecondaryVisibility(){");
  add("  var radarChk = document.getElementById('flightModeRadar');");
  add("  if(!radarChk) return;");
  add("  var shouldHide = !radarChk.checked;");
  add("  ['flightPrimaryGroup', 'flightSecondaryGroup'].forEach(id => {");
  add("    var group = document.getElementById(id);");
  add("    if(!group) return;");
  add("    group.className = shouldHide ? 'collapsible hidden' : 'collapsible';");
  add("    group.querySelectorAll('input').forEach(el => el.disabled = shouldHide);");
  add("  });");
  add("}");

  add("function updatePinSelects() {");
  add("  const selects = document.querySelectorAll('.hw-pin');");
  add("  const vals = Array.from(selects).map(s => s.value);");
  add("  selects.forEach(sel => {");
  add("    Array.from(sel.options).forEach(opt => {");
  add("      opt.disabled = vals.includes(opt.value) && opt.value !== sel.value;");
  add("    });");
  add("  });");
  add("}");
  add("document.querySelectorAll('.hw-pin').forEach(s => s.addEventListener('change', updatePinSelects));");
  add("updatePinSelects();");

  add("function updateValueLimits(prefix, maxNoHeader) {");
  add("  const headerRadio = document.querySelector('[name=\"'+prefix+'_show_header\"]:checked');");
  add("  const max = (headerRadio && headerRadio.value === '1') ? 3 : maxNoHeader;");
  add("  const boxes = document.querySelectorAll('.'+prefix+'-val-chk');");
  add("  const checked = Array.from(boxes).filter(cb => cb.checked);");
  add("  if (checked.length > max) checked.slice(max).forEach(cb => cb.checked = false);");
  add("  const checkedCount = Array.from(boxes).filter(cb => cb.checked).length;");
  add("  boxes.forEach(cb => { cb.disabled = !cb.checked && checkedCount >= max; });");
  add("}");

  add("function updateNightAction() {");
  add("  var action = document.getElementById('nightActionSelect').value;");
  add("  var dimCont = document.getElementById('dimStartContainer');");
  add("  if (action === '3') { dimCont.style.display = 'block'; } else { dimCont.style.display = 'none'; }");
  add("}");
  add("document.getElementById('nightActionSelect').addEventListener('change', updateNightAction);");
  add("updateNightAction();");

  add("window.updateRowControls = function(containerId, maxLimit) { const container = document.getElementById(containerId); if(!container) return; const rows = container.children; const addBtn = container.nextElementSibling; if(addBtn && addBtn.tagName === 'BUTTON') { addBtn.style.display = rows.length >= maxLimit ? 'none' : 'block'; } const removeBtns = container.querySelectorAll('.btn-remove'); removeBtns.forEach(btn => { btn.style.display = rows.length <= 1 ? 'none' : 'flex'; }); };");
  add("window.removeRow = function(btn, containerId) { btn.parentElement.remove(); formDirty = true; updateRowControls(containerId, 5); };");

  add("window.addStockRow = function(val = null) { const container = document.getElementById('stock-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; let opts = ''; ");
  for(auto s : topStocks) { add("opts += `<option value='" + String(s.ticker) + "'>" + String(s.name) + " - " + String(s.ticker) + "</option>`;"); }
  add("div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Track Stock:</label><select name='stock_symbols[]'>${opts}</select></div><button type='button' class='btn-remove' onclick=\"removeRow(this, 'stock-list-container')\">-</button>`; container.appendChild(div); if (val) div.querySelector('select').value = val; formDirty = true; updateRowControls('stock-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };");

  add("window.addCryptoRow = function(val = null) { const container = document.getElementById('crypto-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; let opts = ''; ");
  for(auto c : topCoins) { add("opts += `<option value='" + String(c.id) + "'>" + String(c.sym) + "</option>`;"); }
  add("div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Track Crypto:</label><select name='crypto_ids[]'>${opts}</select></div><button type='button' class='btn-remove' onclick=\"removeRow(this, 'crypto-list-container')\">-</button>`; container.appendChild(div); if (val) div.querySelector('select').value = val; formDirty = true; updateRowControls('crypto-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };");

  add("window.addCurrencyRow = function(bVal = null, tVal = null, mVal = null) { const container = document.getElementById('currency-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; let cOpts = ''; ");
  for(auto c : allCurrencies) {
    String codeStr = String(c.code);
    codeStr.toUpperCase();
    add("cOpts += `<option value='" + String(c.code) + "'>" + codeStr + "</option>`;");
  }
  add("div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Base:</label><select name='currency_bases[]'>${cOpts}</select></div><div class='input-wrapper'><label class='mt-0'>Target:</label><select name='currency_targets[]'>${cOpts}</select></div><div class='input-wrapper'><label class='mt-0'>Mult:</label><select name='currency_multipliers[]'><option value='1'>1</option><option value='10'>10</option><option value='100'>100</option><option value='1000'>1000</option></select></div><button type='button' class='btn-remove' onclick=\"removeRow(this, 'currency-list-container')\">-</button>`; container.appendChild(div); if (bVal) div.querySelector(\"select[name='currency_bases[]']\").value = bVal; if (tVal) div.querySelector(\"select[name='currency_targets[]']\").value = tVal; if (mVal) div.querySelector(\"select[name='currency_multipliers[]']\").value = mVal; formDirty = true; updateRowControls('currency-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };");

  add("['autoDetect', 'nightMode', 'showTime', 'showCalendar', 'showWeather', 'showDaylight', 'showMoon', 'showIss', 'showFlight', 'showPopulation', 'showPc', 'showCrypto', 'showCurrency', 'showStock', 'showAQI', 'showMedia', 'showBambu', 'autoCycle', 'customWeatherSyncChk', 'customAqiSyncChk', 'customStockSyncChk', 'customCryptoSyncChk', 'customCurrencySyncChk', 'customIssSyncChk', 'customFlightSyncChk', 'flightModeRadar', 'flightModeClosest'].forEach(id => { var el=document.getElementById(id); if(el) el.addEventListener('change', updateVisibility); });");
  add("updateVisibility();");

  add("const countryGreetings = {");
  add("  'BY': 'Жыве Беларусь ⚪🔴⚪', 'UA': 'Слава Україні 🇺🇦', 'RU': 'Россия Будет Свободной ⚪🔵⚪',");
  add("  'GB': 'Cheers, Britain 🇬🇧', 'US': 'Howdy, America 🇺🇸', 'PL': 'Dzień dobry, Polsko 🇵🇱',");
  add("  'CA': 'Hello, Canada 🇨🇦', 'AU': 'G\\'day, Australia 🇦🇺', 'FR': 'Bonjour, France 🇫🇷',");
  add("  'DE': 'Hallo, Deutschland 🇩🇪', 'IT': 'Viva l\\'Italia 🇮🇹', 'ES': 'Viva España 🇪🇸',");
  add("  'JP': 'Konnichiwa, Japan 🇯🇵', 'BR': 'Olá, Brasil 🇧🇷', 'IN': 'Namaste, India 🇮🇳',");
  add("  'MX': 'Viva México 🇲🇽', 'ZA': 'Sawubona, South Africa 🇿🇦', 'NZ': 'Kia Ora, New Zealand 🇳🇿',");
  add("  'IE': 'Dia dhuit, Ireland 🇮🇪', 'CH': 'Grüezi, Switzerland 🇨🇭', 'NL': 'Hallo, Nederland 🇳🇱',");
  add("  'KR': 'Annyeonghaseyo, Korea 🇰🇷', 'GR': 'Yassou, Greece 🇬🇷'");
  add("};");

  add("function updateLiveHeader() {");
  add("  const cInput = document.querySelector('input[name=\"city\"]');");
  add("  const cSel = document.querySelector('select[name=\"country_code\"]');");
  add("  const tSel = document.querySelector('select[name=\"timezone\"]');");
  add("  const city = (cInput && cInput.value) ? cInput.value : '--';");
  add("  const cName = (cSel && cSel.selectedIndex >= 0) ? cSel.options[cSel.selectedIndex].text : '--';");
  add("  const cCode = cSel ? cSel.value : null;");
  add("  const tz = (tSel && tSel.value) ? tSel.value : '--';");
  add("  const locInfo = document.getElementById('location-info');");
  add("  if (locInfo && city !== '--') locInfo.innerText = '📍 ' + city + ', ' + cName + ' (' + tz + ')';");
  add("  const greetingElement = document.getElementById('greetings-text');");
  add("  if (greetingElement) {");
  add("    if (cCode && countryGreetings[cCode]) { greetingElement.innerText = countryGreetings[cCode]; greetingElement.style.display = 'block'; }");
  add("    else { greetingElement.style.display = 'none'; }");
  add("  }");
  add("}");
  
  add("document.querySelector('input[name=\"city\"]').addEventListener('input', updateLiveHeader);");
  add("document.querySelector('select[name=\"country_code\"]').addEventListener('change', updateLiveHeader);");
  add("document.querySelector('select[name=\"timezone\"]').addEventListener('change', updateLiveHeader);");

  add("function toggleNone() {");
  add("  const noneBox = document.getElementById('animNone');");
  add("  const others = document.querySelectorAll('.anim-chk');");
  add("  others.forEach(cb => {");
  add("    cb.disabled = noneBox.checked;");
  add("    if(noneBox.checked) cb.checked = false;");
  add("    cb.parentElement.style.opacity = noneBox.checked ? '0.5' : '1';");
  add("  });");
  add("}");

  add("function checkPopSafetyNet() {");
   add("  const wld = document.getElementById('popWldChk');");
   add("  const ctr = document.getElementById('popCtrChk');");
   add("  if (wld && ctr && !wld.checked && !ctr.checked) wld.checked = true;");
   add("  if (wld) document.querySelectorAll('.pop-wld-tile').forEach(el => el.classList.toggle('hidden', !wld.checked));");
   add("  if (ctr) document.querySelectorAll('.pop-ctr-tile').forEach(el => el.classList.toggle('hidden', !ctr.checked));");
   add("}");
   add("const wldCb = document.getElementById('popWldChk');");
   add("const ctrCb = document.getElementById('popCtrChk');");
   add("if(wldCb) wldCb.addEventListener('change', checkPopSafetyNet);");
   add("if(ctrCb) ctrCb.addEventListener('change', checkPopSafetyNet);");
   add("checkPopSafetyNet();");

  add("function checkSafetyNet() {");
  add("  if(!document.getElementById('animNone').checked) {");
  add("    let count = 0;");
  add("    document.querySelectorAll('.anim-chk').forEach(cb => { if(cb.checked) count++; });");
  add("    if(count === 0) {");
  add("      document.getElementById('animNone').checked = true;");
  add("      toggleNone();");
  add("    }");
  add("  }");
  add("}");

  add("const nb = document.getElementById('animNone');");
  add("if(nb) nb.addEventListener('change', toggleNone);");
  add("document.querySelectorAll('.anim-chk').forEach(cb => { cb.addEventListener('change', checkSafetyNet); });");
  add("toggleNone();");

  add("const list = document.getElementById('sortable-list');");
  add("const orderInput = document.getElementById('screenOrderInput');");

  add("function applyLiveTheme() { const root = document.documentElement; root.style.setProperty('--base-bg', document.getElementById('theme_bg').value); root.style.setProperty('--base-surface', document.getElementById('theme_card').value); root.style.setProperty('--base-primary', document.getElementById('theme_accent').value); root.style.setProperty('--base-text', document.getElementById('theme_text').value); }");
  add("['theme_bg', 'theme_card', 'theme_accent', 'theme_text'].forEach(id => { const el = document.getElementById(id); if (el) el.addEventListener('input', applyLiveTheme); });");

  add("function syncScreenOrder() {");
  add("  const items = [...list.querySelectorAll('.sortable-item')];");
  add("  let enabled = [], disabled = [];");
  add("  items.forEach(item => {");
  add("    const targetId = item.getAttribute('data-target');");
  add("    const cb = document.getElementById(targetId);");
  add("    if (cb && cb.checked) { item.classList.remove('disabled'); item.setAttribute('draggable', 'true'); enabled.push(item); }");
  add("    else { item.classList.add('disabled'); item.removeAttribute('draggable'); disabled.push(item); }");
  add("  });");
  add("  list.innerHTML = '';");
  add("  enabled.forEach(el => list.appendChild(el)); disabled.forEach(el => list.appendChild(el));");
  add("  updateOrderValue();");
  add("}");

  add("function reorderPhysicalPanels(orderCsv) {");
  add("  const container = document.getElementById('dynamic-panels-container');");
  add("  if (!container || !orderCsv) return;");
  add("  const orderArr = orderCsv.split(',');");
  add("  orderArr.forEach(id => { const panel = document.getElementById('panel-' + id); if (panel) container.appendChild(panel); });");
  add("}");

  add("function updateOrderValue() {");
  add("  const items = [...list.querySelectorAll('.sortable-item')];");
  add("  orderInput.value = items.map(item => item.getAttribute('data-id')).join(',');");
  add("  reorderPhysicalPanels(orderInput.value);");
  add("}");

  add("const panelCheckboxes = ['showTime', 'showCalendar', 'showWeather', 'showAQI', 'showDaylight', 'showMoon', 'showIss', 'showFlight', 'showPopulation', 'showCrypto', 'showCurrency', 'showStock', 'showPc', 'showMedia', 'showBambu'];");
  add("panelCheckboxes.forEach(id => { const el = document.getElementById(id); if (el) el.addEventListener('change', syncScreenOrder); });");

  add("function getDragAfterEl(y) {");
  add("  return [...list.querySelectorAll('.sortable-item:not(.dragging):not(.disabled)')].reduce((closest, child) => {");
  add("    const box = child.getBoundingClientRect();");
  add("    const offset = y - box.top - box.height / 2;");
  add("    if (offset < 0 && offset > closest.offset) return { offset: offset, element: child };");
  add("    else return closest;");
  add("  }, { offset: Number.NEGATIVE_INFINITY }).element;");
  add("}");

  add("function moveItem(y) {");
  add("  const draggable = document.querySelector('.dragging');");
  add("  if (!draggable) return;");
  add("  const afterEl = getDragAfterEl(y);");
  add("  if (afterEl == null) {");
  add("    const firstDis = list.querySelector('.disabled');");
  add("    if (firstDis) list.insertBefore(draggable, firstDis);");
  add("    else list.appendChild(draggable);");
  add("  } else { list.insertBefore(draggable, afterEl); }");
  add("}");

  add("list.addEventListener('dragstart', e => { if (e.target.classList.contains('disabled')) { e.preventDefault(); return; } e.target.classList.add('dragging'); });");
  add("list.addEventListener('dragend', e => { e.target.classList.remove('dragging'); updateOrderValue(); formDirty = true; });");
  add("list.addEventListener('dragover', e => { e.preventDefault(); moveItem(e.clientY); });");

  add("list.addEventListener('touchstart', e => {");
  add("  const item = e.target.closest('.sortable-item');");
  add("  if (!item || item.classList.contains('disabled')) return;");
  add("  item.classList.add('dragging');");
  add("}, {passive: false});");

  add("list.addEventListener('touchmove', e => {");
  add("  if (!document.querySelector('.dragging')) return;");
  add("  e.preventDefault(); moveItem(e.touches[0].clientY);");
  add("}, {passive: false});");

  add("list.addEventListener('touchend', e => {");
  add("  const dragging = document.querySelector('.dragging');");
  add("  if (dragging) { dragging.classList.remove('dragging'); updateOrderValue(); formDirty = true; }");
  add("});");

  add("syncScreenOrder();");
  
  add("const CONFIG_FIELD_MAP = {");
  add("  sda_pin: ['hardware','sda_pin'], scl_pin: ['hardware','scl_pin'], button_pin: ['hardware','button_pin'], button_type: ['hardware','button_type'],");
  add("  refresh_min: ['general','refresh_min'], time_format: ['general','time_format'], auto_detect: ['general','auto_detect'], ui_lang: ['general','ui_lang'], display_lang: ['general','display_lang'],");
  add("  latitude: ['general','latitude'], longitude: ['general','longitude'], country: ['general','country'], country_code: ['general','country_code'],");
  add("  city: ['general','city'], timezone: ['general','timezone'], date_display: ['general','date_display'],");
  add("  theme_bg: ['theme','bg'], theme_card: ['theme','card'], theme_accent: ['theme','accent'], theme_text: ['theme','text'],");
  add("  night_mode: ['night','mode'], night_start: ['night','start'], night_end: ['night','end'], night_action: ['night','action'], night_dim_start: ['night','dim_start'],");
  add("  auto_cycle: ['screens','auto_cycle'], screen_int: ['screens','interval_sec'], anim_mask: ['screens','anim_mask'], screen_order: ['screens','order'],");
  add("  show_time: ['screens','show_time'], show_calendar: ['screens','show_calendar'], show_weather: ['screens','show_weather'], show_aqi: ['screens','show_aqi'],");
  add("  show_daylight: ['screens','show_daylight'], show_moon: ['screens','show_moon'], show_iss: ['screens','show_iss'], show_flight: ['screens','show_flight'], show_population: ['screens','show_population'], show_pc: ['screens','show_pc'],");
  add("  show_media: ['screens','show_media'], show_stock: ['screens','show_stock'], show_crypto: ['screens','show_crypto'], show_currency: ['screens','show_currency'],");
  add("  show_bambu: ['screens','show_bambu'],");
  add("  hide_empty_pc: ['screens','hide_empty_pc'], hide_empty_media: ['screens','hide_empty_media'], hide_empty_bambu: ['screens','hide_empty_bambu'], hide_empty_flight: ['screens','hide_empty_flight'],");
  add("  cal_start: ['calendar','start_day'], cal_hol: ['calendar','show_holidays'], cal_min: ['calendar','minimal'],");
  add("  temp_unit: ['weather','temp_unit'], round_temps: ['weather','round_temps'], weather_show_header: ['weather','show_header'], custom_weather_int_min: ['weather','custom_sync_min'], weather_values: ['weather','values'],");
  add("  aqi_type: ['aqi','type'], aqi_show_header: ['aqi','show_header'], custom_aqi_int_min: ['aqi','custom_sync_min'], aqi_values: ['aqi','values'],");
  add("  daylight_min: ['daylight','minimal'],");
  add("  moon_min: ['moon','minimal'],");
  add("  iss_mode: ['iss','mode'], iss_units: ['iss','units'], custom_iss_int_min: ['iss','custom_sync_min'],");
  add("  flight_mode: ['flight','mode'], flight_radius_nm: ['flight','radius_nm'], flight_units: ['flight','units'], flight_primary_info: ['flight','primary_info'], flight_secondary_info: ['flight','secondary_info'], custom_flight_int_min: ['flight','custom_sync_min'],");
  add("  pop_show_world: ['population','show_world'], pop_show_country: ['population','show_country'],");
  add("  stock_fn: ['stocks','fn'], custom_stock_int_min: ['stocks','custom_sync_min'], stock_symbols: ['stocks','symbols'],");
  add("  crypto_fn: ['crypto','fn'], custom_crypto_int_min: ['crypto','custom_sync_min'], crypto_ids: ['crypto','ids'],");
  add("  currency_fn: ['currency','fn'], custom_currency_int_min: ['currency','custom_sync_min'], currency_bases: ['currency','bases'], currency_targets: ['currency','targets'], currency_multipliers: ['currency','multipliers'],");
  add("  bambu_ip: ['printer','ip'], bambu_sn: ['printer','sn'], bambu_code: ['printer','code'],");
  add("};");

  add("document.querySelector('form').addEventListener('submit', function(e) {");
  add("  e.preventDefault();");
  add("  let mask = 0; document.querySelectorAll('.anim-chk').forEach(cb => { if(cb.checked) mask += parseInt(cb.value); });");
  add("  const formData = new FormData(e.target);");
  add("  const jsonObj = {};");
  add("  const NUMERIC_FIELDS = new Set(['sda_pin','scl_pin','button_pin','refresh_min','screen_int','night_action','flight_radius_nm','latitude','longitude','anim_mask','weather_show_header','aqi_show_header','custom_weather_int_min','custom_aqi_int_min','custom_stock_int_min','custom_crypto_int_min','custom_currency_int_min','custom_iss_int_min','custom_flight_int_min']);");
  add("  formData.forEach((value, key) => {");
  add("    if (value === 'on') jsonObj[key] = 1;");
  add("    else if (NUMERIC_FIELDS.has(key) && value.trim() !== '' && !isNaN(value)) jsonObj[key] = Number(value);");
  add("    else jsonObj[key] = value;");
  add("  });");

  add("  e.target.querySelectorAll('input[type=\"checkbox\"]').forEach(cb => { jsonObj[cb.name] = cb.checked ? 1 : 0; });");
  add("  const stockRows = Array.from(e.target.querySelectorAll('select[name=\"stock_symbols[]\"]')).map(s => s.value);");
  add("  const cryptoRows = Array.from(e.target.querySelectorAll('select[name=\"crypto_ids[]\"]')).map(s => Number(s.value));");
  add("  const currBases = Array.from(e.target.querySelectorAll('select[name=\"currency_bases[]\"]')).map(s => s.value);");
  add("  const currTargets = Array.from(e.target.querySelectorAll('select[name=\"currency_targets[]\"]')).map(s => s.value);");
  add("  const currMults = Array.from(e.target.querySelectorAll('select[name=\"currency_multipliers[]\"]')).map(s => Number(s.value));");
  add("  if (initialListsHydrated || stockRows.length > 0) jsonObj['stock_symbols'] = stockRows;");
  add("  if (initialListsHydrated || cryptoRows.length > 0) jsonObj['crypto_ids'] = cryptoRows;");
  add("  if (initialListsHydrated || currBases.length > 0) { jsonObj['currency_bases'] = currBases; jsonObj['currency_targets'] = currTargets; jsonObj['currency_multipliers'] = currMults; }");
  add("  jsonObj['weather_values'] = Array.from(e.target.querySelectorAll('.weather-val-chk:checked')).map(cb => cb.dataset.key);");
  add("  jsonObj['aqi_values'] = Array.from(e.target.querySelectorAll('.aqi-val-chk:checked')).map(cb => cb.dataset.key);");
  add("  const customSyncPairs = [['customWeatherSyncChk','customWeatherSyncInt','custom_weather_int_min'], ['customAqiSyncChk','customAqiSyncInt','custom_aqi_int_min'], ['customStockSyncChk','customStockSyncInt','custom_stock_int_min'], ['customCryptoSyncChk','customCryptoSyncInt','custom_crypto_int_min'], ['customCurrencySyncChk','customCurrencySyncInt','custom_currency_int_min'], ['customIssSyncChk','customIssSyncInt','custom_iss_int_min'], ['customFlightSyncChk','customFlightSyncInt','custom_flight_int_min']];");
  add("  customSyncPairs.forEach(([chkId, intId, key]) => { const chk = document.getElementById(chkId); const intEl = document.getElementById(intId); jsonObj[key] = (chk && chk.checked && intEl) ? Number(intEl.value) : -1; });");
  add("  jsonObj['anim_mask'] = mask;");
  add("  jsonObj['screen_order'] = document.getElementById('screenOrderInput').value;");

  add("  if (typeof jsonObj['city'] === 'string') {");
  add("    jsonObj['city'] = jsonObj['city'].trim();");
  add("  }");

  add("  const btn = document.querySelector('button[type=\"submit\"]');");
  add("  const trBtn = (s) => window.t ? window.t(s) : s;");
  add("  btn.innerText = trBtn('⏳ Saving...');");
  add("  btn.style.opacity = '0.7';");
  add("  btn.disabled = true;");
  
  add("  const grouped = {};");
  add("  Object.keys(jsonObj).forEach(k => { const m = CONFIG_FIELD_MAP[k]; if (m) { if (!grouped[m[0]]) grouped[m[0]] = {}; grouped[m[0]][m[1]] = jsonObj[k]; } });");

  add("  fetch('/save', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(grouped) })");
  add("    .then(r => {");
  add("      if (r.ok) {");
  add("        btn.innerText = trBtn('✅ Saved Successfully!');");
  add("        btn.style.backgroundColor = 'var(--text-main)';");
  add("        formDirty = false;");
  add("        setTimeout(updateData, 1000);");
  add("      } else { throw new Error('Backend Error'); }");
  add("    })");
  add("    .catch(e => {");
  add("      btn.innerText = trBtn('❌ Failed to Save');");
  add("      btn.style.backgroundColor = 'var(--text-main)';");
  add("    })");
  add("    .finally(() => {");
  add("      setTimeout(() => {");
  add("        btn.innerText = '💾 Save & Apply All Settings';");
  add("        if (window.applyUiLanguage) { const ul = document.getElementById('ui_lang'); window.applyUiLanguage(ul ? ul.value : 'en'); }");
  add("        btn.style.backgroundColor = 'var(--primary-main)';");
  add("        btn.style.opacity = '1';");
  add("        btn.disabled = false;");
  add("      }, 3000);");
  add("    });");
  add("});");
  
  add("formDirty = false;");
  add("document.querySelector('form').addEventListener('input', () => formDirty = true);");
  add("document.querySelector('form').addEventListener('change', () => formDirty = true);");

  add("let otaBusy = false;");
  add("function updateData() { if (otaBusy) return; fetch('/update').then(r => r.json()).then(d => {");
  add("  const escHtml = (v) => String(v === undefined || v === null ? '' : v).replace(/[&<>\"']/g, m => ({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[m]));");
  add("  const set = (id, val, html=false) => { const el = document.getElementById(id); if(el) { if(html) el.innerHTML = val; else el.innerText = val; return true; } return false; };");
  add("  const hide = (id, state) => { const el = document.getElementById(id); if(el) el.classList.toggle('hidden', state); };");

  add("  const setVal = (name, val) => { const el = document.querySelector('[name=\"'+name+'\"]'); if(el && document.activeElement !== el) el.value = val; };");
  add("  const setCb = (id, val, byName=false) => { const el = byName ? document.querySelector('[name=\"'+id+'\"]') : document.getElementById(id); if(el) el.checked = (val === 1 || val === true || val === '1'); };");
  add("  const setRadio = (name, val) => { const el = document.querySelector('[name=\"'+name+'\"][value=\"'+val+'\"]'); if(el) el.checked = true; };");

  add("  if (d.config !== undefined && !initialListsHydrated) {");
  add("    const prevDirty = formDirty;");
  add("    const c = d.config;");
  add("    const stCont = document.getElementById('stock-list-container'); if (stCont && stCont.children.length === 0) { (c.stocks.symbols && c.stocks.symbols.length > 0 ? c.stocks.symbols : ['AAPL']).forEach(s => window.addStockRow(s)); }");
  add("    const crCont = document.getElementById('crypto-list-container'); if (crCont && crCont.children.length === 0) { (c.crypto.ids && c.crypto.ids.length > 0 ? c.crypto.ids : [90]).forEach(cId => window.addCryptoRow(cId)); }");
  add("    const cuCont = document.getElementById('currency-list-container'); if (cuCont && cuCont.children.length === 0) { if (c.currency.bases && c.currency.bases.length > 0) { for(let i=0; i<c.currency.bases.length; i++) window.addCurrencyRow(c.currency.bases[i], c.currency.targets[i], c.currency.multipliers[i]); } else { window.addCurrencyRow('usd', 'eur', 1); } }");
  add("    formDirty = prevDirty;");
  add("    initialListsHydrated = true;");
  add("  }");
  add("  if (d.config !== undefined && !formDirty) {");
  add("    const c = d.config;");
  add("    setVal('theme_bg', c.theme.bg || '#000000'); setVal('theme_card', c.theme.card || '#111111'); setVal('theme_accent', c.theme.accent || '#ffffff'); setVal('theme_text', c.theme.text || '#ffffff'); applyLiveTheme();");
  add("    setVal('sda_pin', c.hardware.sda_pin);");
  add("    setVal('scl_pin', c.hardware.scl_pin);");
  add("    setVal('button_pin', c.hardware.button_pin);");
  add("    setRadio('button_type', c.hardware.button_type);");
  add("    updatePinSelects();");

  add("    setVal('refresh_min', c.general.refresh_min);");
  add("    setVal('ui_lang', c.general.ui_lang || 'en');");
  add("    setVal('display_lang', c.general.display_lang || 'en');");
  add("    if (window.applyUiLanguage) window.applyUiLanguage(c.general.ui_lang || 'en');");
  add("    setCb('autoCycle', c.screens.auto_cycle);");
  add("    setVal('screen_int', c.screens.interval_sec);");
  add("    setRadio('time_format', c.general.time_format);");

  add("    setCb('autoDetect', c.general.auto_detect);");
  add("    setVal('latitude', c.general.latitude);");
  add("    setVal('longitude', c.general.longitude);");
  add("    setVal('country', c.general.country);");
  add("    setVal('country_code', c.general.country_code);");
  add("    setVal('city', c.general.city);");
  add("    setVal('timezone', c.general.timezone);");

  add("    setCb('nightMode', c.night.mode);");
  add("    setVal('night_start', c.night.start);");
  add("    setVal('night_end', c.night.end);");
  add("    setVal('night_action', c.night.action);");
  add("    setVal('night_dim_start', c.night.dim_start);");
  add("    updateNightAction();");

  add("    setCb('showTime', c.screens.show_time);");
  add("    setCb('date_display', c.general.date_display, true);");

  add("    setCb('showCalendar', c.screens.show_calendar);");
  add("    setRadio('cal_start', c.calendar.start_day);");
  add("    setCb('cal_hol', c.calendar.show_holidays, true);");
  add("    setCb('cal_min', c.calendar.minimal, true);");

  add("    setCb('showWeather', c.screens.show_weather);");
  add("    setRadio('temp_unit', c.weather.temp_unit);");
  add("    setCb('round_temps', c.weather.round_temps, true);");
  add("    setRadio('weather_show_header', c.weather.show_header ? 1 : 0);");
  add("    document.querySelectorAll('.weather-val-chk').forEach(cb => { cb.checked = (c.weather.values || []).includes(cb.dataset.key); });");
  add("    updateValueLimits('weather', 6);");
  add("    setCb('customWeatherSyncChk', c.weather.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_weather_int_min', c.weather.custom_sync_min > 0 ? c.weather.custom_sync_min : c.general.refresh_min);");

  add("    setCb('showAQI', c.screens.show_aqi);");
  add("    setRadio('aqi_type', c.aqi.type);");
  add("    setRadio('aqi_show_header', c.aqi.show_header ? 1 : 0);");
  add("    document.querySelectorAll('.aqi-val-chk').forEach(cb => { cb.checked = (c.aqi.values || []).includes(cb.dataset.key); });");
  add("    updateValueLimits('aqi', 6);");
  add("    setCb('customAqiSyncChk', c.aqi.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_aqi_int_min', c.aqi.custom_sync_min > 0 ? c.aqi.custom_sync_min : c.general.refresh_min);");

  add("    setCb('showDaylight', c.screens.show_daylight);");
  add("    setCb('daylight_min', c.daylight.minimal, true);");

  add("    setCb('showMoon', c.screens.show_moon);");
  add("    setCb('moon_min', c.moon.minimal, true);");

  add("    setCb('showIss', c.screens.show_iss);");
  add("    setRadio('iss_mode', c.iss.mode);");
  add("    setRadio('iss_units', c.iss.units);");
  add("    setCb('customIssSyncChk', c.iss.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_iss_int_min', c.iss.custom_sync_min > 0 ? c.iss.custom_sync_min : c.general.refresh_min);");

  add("    setCb('showFlight', c.screens.show_flight);");
  add("    setRadio('flight_mode', c.flight.mode);");
  add("    setVal('flight_radius_nm', c.flight.radius_nm);");
  add("    setRadio('flight_units', c.flight.units);");
  add("    setRadio('flight_primary_info', c.flight.primary_info);");
  add("    setRadio('flight_secondary_info', c.flight.secondary_info);");
  add("    setCb('customFlightSyncChk', c.flight.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_flight_int_min', c.flight.custom_sync_min > 0 ? c.flight.custom_sync_min : c.general.refresh_min);");

  add("    setCb('showPopulation', c.screens.show_population);");
  add("    setCb('pop_show_world', c.population.show_world, true);");
  add("    setCb('pop_show_country', c.population.show_country, true);");

  add("    setCb('showPc', c.screens.show_pc);");

  add("    setCb('showStock', c.screens.show_stock); setCb('stock_fn', c.stocks.fn, true);");
  add("    setCb('customStockSyncChk', c.stocks.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_stock_int_min', c.stocks.custom_sync_min > 0 ? c.stocks.custom_sync_min : c.general.refresh_min);");
  add("    const stCont = document.getElementById('stock-list-container'); if (stCont) { stCont.innerHTML = ''; (c.stocks.symbols && c.stocks.symbols.length > 0 ? c.stocks.symbols : ['AAPL']).forEach(s => window.addStockRow(s)); }");
  add("    setCb('showCrypto', c.screens.show_crypto); setCb('crypto_fn', c.crypto.fn, true);");
  add("    setCb('customCryptoSyncChk', c.crypto.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_crypto_int_min', c.crypto.custom_sync_min > 0 ? c.crypto.custom_sync_min : c.general.refresh_min);");
  add("    const crCont = document.getElementById('crypto-list-container'); if (crCont) { crCont.innerHTML = ''; (c.crypto.ids && c.crypto.ids.length > 0 ? c.crypto.ids : [90]).forEach(cId => window.addCryptoRow(cId)); }");
  add("    setCb('showCurrency', c.screens.show_currency); setCb('currency_fn', c.currency.fn, true);");
  add("    setCb('customCurrencySyncChk', c.currency.custom_sync_min > 0 ? 1 : 0);");
  add("    setVal('custom_currency_int_min', c.currency.custom_sync_min > 0 ? c.currency.custom_sync_min : c.general.refresh_min);");
  add("    const cuCont = document.getElementById('currency-list-container'); if (cuCont) { cuCont.innerHTML = ''; if (c.currency.bases && c.currency.bases.length > 0) { for(let i=0; i<c.currency.bases.length; i++) window.addCurrencyRow(c.currency.bases[i], c.currency.targets[i], c.currency.multipliers[i]); } else { window.addCurrencyRow('usd', 'eur', 1); } }");

  add("    setCb('showMedia', c.screens.show_media);");

  add("    setCb('showBambu', c.screens.show_bambu);");
  add("    setVal('bambu_ip', c.printer.ip);");
  add("    setVal('bambu_sn', c.printer.sn);");
  add("    setVal('bambu_code', c.printer.code);");

  add("    setCb('hide_empty_pc', c.screens.hide_empty_pc, true);");
  add("    setCb('hide_empty_media', c.screens.hide_empty_media, true);");
  add("    setCb('hide_empty_bambu', c.screens.hide_empty_bambu, true);");
  add("    setCb('hide_empty_flight', c.screens.hide_empty_flight, true);");

  add("    const mask = c.screens.anim_mask;");
  add("    document.querySelectorAll('.anim-chk').forEach(cb => { cb.checked = (mask & parseInt(cb.value)) !== 0; });");
  add("    const noneBox = document.getElementById('animNone');");
  add("    if (noneBox) { noneBox.checked = (mask === 0); toggleNone(); }");

  add("    if (c.screens.order && !document.querySelector('.dragging')) {");
  add("      const orderArr = c.screens.order.split(',');");
  add("      const list = document.getElementById('sortable-list');");
  add("      if (list) {");
  add("        const items = [...list.querySelectorAll('.sortable-item')];");
  add("        orderArr.forEach(id => { const item = items.find(el => el.getAttribute('data-id') === id); if(item) list.appendChild(item); });");
  add("        updateOrderValue();");
  add("      }");
  add("    }");

  add("    updateVisibility();");
  add("    syncScreenOrder();");
  add("    formDirty = false;");
  add("  }");

  add("  const st = d.status || {};");
  add("  set('time-display', st.general && st.general.time);");
  add("  set('preview-time', st.general && st.general.time);");
  add("  set('preview-date', st.general && st.general.date);");

  add("  set('preview-tz', d.config && d.config.general.timezone);");
  add("  if (st.calendar && st.calendar.count !== undefined) { const trCal = (s) => window.t ? window.t(s) : s; set('preview-hol', st.calendar.count > 0 ? st.calendar.count : trCal('No holiday data')); }");

  add("  updateLiveHeader();");

  add("  const weatherFieldMap = { feels: 'apparent_temperature', humidity: 'humidity', wind: 'wind_speed', precipitation: 'precipitation_probability', pressure: 'pressure', visibility: 'visibility' };");
  add("  if (st.weather && st.weather.temp !== undefined && st.weather.temp !== 'nan') {");
  add("    const tempUnit = d.config ? d.config.weather.temp_unit : 'C';");
  add("    if (!set('value-temp', st.weather.temp + ' °' + tempUnit)) { location.reload(); return; }");
  add("    hide('weather-no-data', true); hide('weather-grid', false);");
  add("    const tr = (s) => window.t ? window.t(s) : s;");
  add("    const weatherUnitMap = { feels: ' °'+tempUnit, humidity: '%', wind: tr(' km/h'), precipitation: '%', pressure: tr(' hPa'), visibility: tr(' km') };");
  add("    Object.keys(weatherFieldMap).forEach(k => { const raw = st.weather[weatherFieldMap[k]]; if (raw !== undefined && raw !== 'nan') set('value-'+k, raw + weatherUnitMap[k]); });");
  add("    set('weather-upd', tr('Last Update: ' + st.weather.update_time));");
  add("  } else { hide('weather-no-data', false); hide('weather-grid', true); }");

  add("  const tr = (s) => window.t ? window.t(s) : s;");
  add("  const aqiUnitMap = { pm25: ' <small>µg</small>', pm10: ' <small>µg</small>', no2: ' <small>µg</small>', co: ' <small>µg</small>', co2: ' <small>ppm</small>', so2: ' <small>µg</small>', o3: ' <small>µg</small>', dust: ' <small>µg</small>', uv: '', ch4: ' <small>ppb</small>' };");
  add("  if (st.aqi && st.aqi.index !== undefined && st.aqi.index !== 'nan') {");
  add("    if (!set('value-aqi', st.aqi.index)) { location.reload(); return; }");
  add("    hide('aqi-no-data', true); hide('aqi-grid', false);");
  add("    const aqiLabel = document.querySelector('#value-aqi + .tile-label'); if(aqiLabel) aqiLabel.innerText = tr(st.aqi.status) + ' ' + tr('Index');");
  add("    Object.keys(aqiUnitMap).forEach(k => { const raw = st.aqi[k]; if (raw !== undefined && raw !== 'nan') set('value-'+k, raw + aqiUnitMap[k], true); });");
  add("    set('aqi-upd', tr('Last Update: ' + st.weather.update_time));");
  add("  } else { hide('aqi-no-data', false); hide('aqi-grid', true); }");

  add("  if (st.daylight && st.daylight.sunrise !== undefined) {");
  add("    hide('daylight-no-data', true); hide('daylight-grid', false);");
  add("    set('val-sunrise', st.daylight.sunrise);");
  add("    set('val-sunset', st.daylight.sunset);");
  add("    set('val-noon', st.daylight.solar_noon);");
  add("    set('val-length', tr(st.daylight.day_length));");
  add("  } else { hide('daylight-no-data', false); hide('daylight-grid', true); }");

  add("  if (st.moon && st.moon.phase !== undefined) {");
  add("    hide('moon-no-data', true); hide('moon-grid', false);");
  add("    set('val-moon-phase', tr(st.moon.phase));");
  add("    set('val-moon-illum', st.moon.illum + '%');");
  add("    set('val-moon-rise', st.moon.rise);");
  add("    set('val-moon-set', st.moon.set);");
  add("  } else { hide('moon-no-data', false); hide('moon-grid', true); }");

  add("  if (st.iss && st.iss.over !== undefined) {");
  add("    hide('iss-no-data', true); hide('iss-grid', false);");
  add("    set('val-iss-over', st.iss.over || '--');");
  add("    set('val-iss-alt', tr(st.iss.altitude));");
  add("    set('val-iss-speed', tr(st.iss.velocity));");
  add("    set('val-iss-dist', tr(st.iss.distance));");
  add("  } else { hide('iss-no-data', false); hide('iss-grid', true); }");

  add("  if (st.population && (st.population.world_live !== undefined || st.population.country_live !== undefined)) {");
  add("    hide('pop-no-data', true); hide('pop-grid', false);");
  add("    const formatNum = (str) => { return str.replace(/\\B(?=(\\d{3})+(?!\\d))/g, ','); };");
  add("    if (st.population.world_live !== undefined) {");
  add("      set('val-pop-wld', formatNum(st.population.world_live));");
  add("      set('val-pop-wld-gr', (parseFloat(st.population.world_growth) > 0 ? '+' : '') + st.population.world_growth + '%');");
  add("      set('lbl-pop-wld', tr('World Population'));");
  add("    }");
  add("    if (st.population.country_live !== undefined) {");
  add("      set('val-pop-ctr', formatNum(st.population.country_live));");
  add("      set('val-pop-ctr-gr', (parseFloat(st.population.country_growth) > 0 ? '+' : '') + st.population.country_growth + '%');");
  add("      const cCode = (d.config && d.config.general.country_code) ? d.config.general.country_code.toUpperCase() : 'CTR';");
  add("      set('lbl-pop-ctr', cCode + ' ' + tr('Population'));");
  add("      set('lbl-pop-ctr-gr', cCode + ' ' + tr('Growth'));");
  add("    }");
  add("  } else { hide('pop-no-data', false); hide('pop-grid', true); }");

  add("  if (st.stocks && st.stocks.data && st.stocks.data.length > 0) {");
  add("    hide('stock-no-data', true); hide('stock-grid', false); let p='', c='';");
  add("    st.stocks.data.forEach(s => { p += escHtml(s.symbol) + ': $' + escHtml(s.price) + '<br>'; c += (parseFloat(s.change) >= 0 ? '+' : '') + escHtml(s.change) + '%<br>'; });");
  add("    set('stock-price', p, true); set('stock-change', c, true); set('stock-upd', tr('Last Update: ' + st.weather.update_time));");
  add("  } else { hide('stock-no-data', false); hide('stock-grid', true); }");

  add("  if (st.crypto && st.crypto.data && st.crypto.data.length > 0) {");
  add("    hide('crypto-no-data', true); hide('crypto-grid', false); let p='', c='';");
  add("    st.crypto.data.forEach(s => { p += escHtml(s.symbol) + ': $' + escHtml(s.price) + '<br>'; c += (parseFloat(s.change) >= 0 ? '+' : '') + escHtml(s.change) + '%<br>'; });");
  add("    set('crypto-price', p, true); set('crypto-change', c, true); set('crypto-upd', tr('Last Update: ' + st.weather.update_time));");
  add("  } else { hide('crypto-no-data', false); hide('crypto-grid', true); }");

  add("  if (st.currency && st.currency.data && st.currency.data.length > 0) {");
  add("    hide('currency-no-data', true); hide('currency-grid', false); let b='', t='';");
  add("    st.currency.data.forEach(s => { b += escHtml(s.base_text) + '<br>'; t += escHtml(s.target_text) + '<br>'; });");
  add("    set('currency-base-val', b, true); set('currency-target-val', t, true); set('currency-upd', tr('Last Update: ' + st.weather.update_time));");
  add("  } else { hide('currency-no-data', false); hide('currency-grid', true); }");

  add("  if (st.pc && st.pc.cpu !== undefined && st.pc.cpu !== '0.00' && st.pc.cpu !== '0') {");
  add("    if (!set('pc-cpu', Math.round(parseFloat(st.pc.cpu)) + '%')) { location.reload(); return; }");
  add("    hide('pc-no-data', true); hide('pc-grid', false);");
  add("    set('pc-net', Math.round(parseFloat(st.pc.net)) + tr(' KB/s'));");
  add("    set('pc-ram', Math.round(parseFloat(st.pc.ram)) + '%');");
  add("    set('pc-disk', Math.round(parseFloat(st.pc.disk)) + '%');");
  add("  } else { hide('pc-no-data', false); hide('pc-grid', true); }");

  add("  if (st.media && st.media.name && st.media.name !== '' && st.media.author && st.media.author !== '') {");
  add("    hide('media-no-data', true); hide('media-grid', false);");
  add("    let s = st.media.status || 'stopped';");
  add("    set('web-media-status', tr(s.charAt(0).toUpperCase() + s.slice(1)));");
  add("    set('web-media-name', st.media.name);");
  add("    set('web-media-author', st.media.author);");
  add("    set('web-media-album', st.media.album || tr('Unknown'));");
  add("  } else { hide('media-no-data', false); hide('media-grid', true); }");

  add("  if (st.printer !== undefined) {");
  add("    hide('bambu-no-data', true); hide('bambu-grid', false);");
  add("    set('bambu-status', tr(st.printer.status));");
  add("    set('bambu-prog', st.printer.progress + '% | ' + st.printer.time + tr('m') + '<br><span style=\"font-size:0.9rem\">' + tr('Layer:') + ' ' + st.printer.layer + '/' + st.printer.total_layers + '</span>', true);");
  add("    set('bambu-temps', tr('Nozzle:') + ' ' + parseFloat(st.printer.nozzle).toFixed(1) + '/' + parseFloat(st.printer.nozzle_target).toFixed(1) + '<br>' + tr('Bed:') + ' ' + parseFloat(st.printer.bed).toFixed(1) + '/' + parseFloat(st.printer.bed_target).toFixed(1), true);");
  add("    set('bambu-fans', tr('Part:') + ' ' + st.printer.fan_part + ' | ' + tr('Aux:') + ' ' + st.printer.fan_aux);");
  add("  } else { hide('bambu-no-data', false); hide('bambu-grid', true); }");

  add("  if (st.flight !== undefined) {");
  add("    hide('flight-no-data', true); hide('flight-grid', false);");
  add("    set('flight-count', st.flight.count);");
  add("    var flClosest = st.flight.callsign ? escHtml(st.flight.callsign) : '--';");
  add("    if (st.flight.route !== undefined) { flClosest += \"<br><span style='font-size:0.8rem'>\" + escHtml(st.flight.route) + '</span>'; }");
  add("    set('flight-closest', flClosest, true);");
  add("  } else { hide('flight-no-data', false); hide('flight-grid', true); }");

  add("  if (st.pc && st.pc.status !== undefined) set('pc-link-status', window.t ? window.t(st.pc.status) : st.pc.status);");
  add("}).catch(e => console.log('Sync error:', e)); }");
  add("document.querySelectorAll('.lang-btn').forEach(btn => btn.addEventListener('click', () => { const lang = btn.dataset.lang; if (window.applyUiLanguage) window.applyUiLanguage(lang); fetch('/lang', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({ ui_lang: lang }) }).then(() => updateData()).catch(()=>{}); }));");
  add("const uiLangSel = document.getElementById('ui_lang'); if (uiLangSel) uiLangSel.addEventListener('change', () => { if (window.applyUiLanguage) window.applyUiLanguage(uiLangSel.value); });");
  static const char otaScript[] PROGMEM = R"ota(
let otaGithubUrl = '';
const otaCheckBtn = document.getElementById('ota-check-btn');
const otaGhBtn = document.getElementById('ota-github-btn');
const otaUpBtn = document.getElementById('ota-upload-btn');
const otaStatus = document.getElementById('ota-status');
const otaFile = document.getElementById('ota-file');
const otaProgress = document.getElementById('ota-progress-bar');
const otaProgressWrap = document.getElementById('ota-progress-wrap');
const otaText = text => window.t ? window.t(text) : text;
function setOtaBusy(busy) {
  otaBusy = busy;
  for (const control of [
    otaCheckBtn, otaGhBtn, otaUpBtn, otaFile,
    document.getElementById('ota-rollback-btn'),
    document.getElementById('cfg-import-btn'),
    document.getElementById('cfg-export-btn'),
    document.getElementById('cfg-import-file'),
    document.querySelector('form button[type="submit"]')
  ]) {
    if (control) control.disabled = busy;
  }
  document.querySelectorAll('.lang-btn').forEach(b => { b.disabled = busy; });
}
async function fetchOta(path, options, timeoutMs) {
  const signal = typeof AbortSignal !== 'undefined' && typeof AbortSignal.timeout === 'function'
    ? AbortSignal.timeout(timeoutMs) : undefined;
  const response = await fetch(path, { ...options, signal, cache: 'no-store' });
  const data = await response.json();
  if (!response.ok || data.error) throw new Error(data.error || ('HTTP ' + response.status));
  return data;
}
function otaRebooting() {
  otaStatus.textContent = otaText('Update complete! Rebooting...');
  setTimeout(() => location.reload(), 6000);
}
otaCheckBtn.addEventListener('click', async () => {
  if (otaBusy) return;
  setOtaBusy(true);
  otaGithubUrl = '';
  otaGhBtn.classList.add('hidden');
  otaStatus.textContent = otaText('Checking for updates...');
  try {
    const info = await fetchOta('/ota/check', {}, 70000);
    if (info.update_available) {
      otaGithubUrl = document.getElementById('display_lang').value === 'ru' ? info.ru_url : info.en_url;
    }
    otaGhBtn.classList.toggle('hidden', !otaGithubUrl);
    otaStatus.textContent = info.update_available
      ? otaText('New version available: ') + 'v' + info.latest
      : otaText('Up to date: ') + 'v' + info.current + ' (' + otaText('latest') + ': v' + info.latest + ')';
  } catch (error) {
    otaStatus.textContent = otaText('Check failed: ') + error.message;
  } finally {
    setOtaBusy(false);
  }
});
otaGhBtn.addEventListener('click', async () => {
  if (otaBusy || !otaGithubUrl) return;
  setOtaBusy(true);
  otaStatus.textContent = otaText('Downloading & flashing via Wi-Fi... Do not unplug!');
  try {
    await fetchOta('/ota/github', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ url: otaGithubUrl })
    }, 240000);
    otaRebooting();
  } catch (error) {
    otaStatus.textContent = otaText('Update failed: ') + error.message;
    setOtaBusy(false);
  }
});
otaUpBtn.addEventListener('click', () => {
  if (otaBusy) return;
  const file = otaFile.files[0];
  if (!file || !file.size) {
    otaStatus.textContent = otaText('Please select a .bin file first.');
    return;
  }
  if (file.size > Number(otaFile.dataset.maxSize)) {
    otaStatus.textContent = otaText('The firmware file does not fit in the OTA partition.');
    return;
  }
  setOtaBusy(true);
  otaProgressWrap.classList.remove('hidden');
  otaProgress.style.width = '0%';
  otaStatus.textContent = otaText('Uploading firmware...');
  const xhr = new XMLHttpRequest();
  const failed = detail => {
    otaStatus.textContent = otaText('Update failed: ') + detail;
    setOtaBusy(false);
  };
  xhr.timeout = 240000;
  xhr.upload.onprogress = event => {
    if (event.lengthComputable) {
      otaProgress.style.width = Math.round(event.loaded / event.total * 100) + '%';
    }
  };
  xhr.onload = () => {
    try {
      const result = JSON.parse(xhr.responseText);
      if (xhr.status === 200 && result.ok) {
        otaProgress.style.width = '100%';
        otaRebooting();
        return;
      }
      failed(result.error || xhr.status);
    } catch (_) {
      failed(xhr.status);
    }
  };
  xhr.onerror = xhr.ontimeout = xhr.onabort = () => {
    otaStatus.textContent = otaText('Update failed: network error');
    setOtaBusy(false);
  };
  xhr.open('POST', '/ota/upload');
  xhr.setRequestHeader('Content-Type', 'application/octet-stream');
  xhr.send(file);
});
const otaRollbackBtn = document.getElementById('ota-rollback-btn');
if (otaRollbackBtn) {
  otaRollbackBtn.addEventListener('click', async () => {
    if (otaBusy) return;
    if (!confirm(otaText('Switch back to the previous firmware slot and reboot?'))) return;
    setOtaBusy(true);
    otaStatus.textContent = otaText('Switching firmware slot...');
    try {
      await fetchOta('/ota/rollback', { method: 'POST' }, 15000);
      otaRebooting();
    } catch (error) {
      otaStatus.textContent = otaText('Rollback failed: ') + error.message;
      setOtaBusy(false);
    }
  });
}
)ota";
  if (chunk.length() != 0) {
    server.sendContent(chunk);
    chunk.remove(0);
  }
  server.sendContent_P(otaScript);
  add("const cfgExpBtn = document.getElementById('cfg-export-btn'); const cfgImpBtn = document.getElementById('cfg-import-btn'); const cfgSt = document.getElementById('cfg-backup-status');");
  add("if (cfgExpBtn) cfgExpBtn.addEventListener('click', () => { const tr = s => window.t ? window.t(s) : s; window.location.href = '/config/export'; if (cfgSt) cfgSt.innerText = tr('Backup downloaded.'); });");
  add("if (cfgImpBtn) cfgImpBtn.addEventListener('click', () => { const tr = s => window.t ? window.t(s) : s; const inp = document.getElementById('cfg-import-file'); if (!inp || !inp.files || !inp.files[0]) { cfgSt.innerText = tr('Please select a .json file first.'); return; } cfgImpBtn.disabled = true; cfgSt.innerText = tr('Importing settings...'); inp.files[0].text().then(txt => { try { JSON.parse(txt); } catch (_) { throw new Error(tr('Invalid JSON file.')); } return fetch('/config/import', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: txt }); }).then(r => r.json().catch(() => ({ ok: false, error: 'HTTP ' + r.status })).then(d => ({ ok: r.ok && d.ok, error: d.error || ('HTTP ' + r.status) }))).then(res => { if (res.ok) { formDirty = false; cfgSt.innerText = tr('Settings imported! Rebooting...'); setTimeout(() => location.reload(), 5000); } else { cfgSt.innerText = tr('Import failed: ') + res.error; cfgImpBtn.disabled = false; } }).catch(e => { cfgSt.innerText = tr('Import failed: ') + (e.message || e); cfgImpBtn.disabled = false; }); });");
  add("if (window.applyUiLanguage) window.applyUiLanguage('" + String(config.ui_lang == "ru" ? "ru" : "en") + "');");
  add("setInterval(updateData, 15000); updateData();");
  add("</script></div></body></html>");

  if (chunk.length() > 0) {
    server.sendContent(chunk);
  }
  server.sendContent(""); 
}

void WebServerService::handleStyleCss() {
  server.sendHeader("Cache-Control", "public, max-age=86400");
#if TINYTOSH_HAS_GZIP_ASSETS
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.send_P(HTTP_OK, "text/css; charset=utf-8", reinterpret_cast<const char*>(WEB_STYLE_CSS_GZ), WEB_STYLE_CSS_GZ_LEN);
#else
  server.send_P(HTTP_OK, "text/css; charset=utf-8", WEB_STYLE_CSS);
#endif
}

void WebServerService::handleI18nScript() {
  server.sendHeader("Cache-Control", "public, max-age=86400");
#if TINYTOSH_HAS_GZIP_ASSETS
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.send_P(HTTP_OK, "application/javascript; charset=utf-8", reinterpret_cast<const char*>(WEB_I18N_JS_GZ), WEB_I18N_JS_GZ_LEN);
#else
  server.send_P(HTTP_OK, "application/javascript; charset=utf-8", WEB_I18N_SCRIPT);
#endif
}

void WebServerService::handleLang() {
  if (!isAllowedOrigin(server)) {
    server.send(HTTP_FORBIDDEN, "text/plain", "Forbidden origin");
    return;
  }
  if (!server.hasArg("plain")) {
    server.send(HTTP_BAD_REQUEST, "text/plain", "Body not received");
    return;
  }
  StaticJsonDocument<128> doc;
  if (deserializeJson(doc, server.arg("plain"))) {
    server.send(HTTP_BAD_REQUEST, "text/plain", "Invalid JSON");
    return;
  }
  if (doc.containsKey("ui_lang")) {
    String prevLang = state->config.ui_lang;
    String lang = doc["ui_lang"].as<String>();
    state->config.ui_lang = (lang == "ru") ? "ru" : "en";
    extern ConfigManager configManager;
    if (!configManager.saveConfig(state->config)) {
      state->config.ui_lang = prevLang;
      server.send(500, "text/plain", "Failed to save config");
      return;
    }
  }
  server.send(HTTP_OK, "text/plain", "Saved");
}

void WebServerService::sendOtaError(int status, const String& error, bool includeVersion) {
  otaErrorSent = true;
  StaticJsonDocument<384> response;
  response["ok"] = false;
  response["error"] = error;
  if (includeVersion) response["current"] = TINYTOSH_FW_VERSION;
  String body;
  serializeJson(response, body);
  server.send(status, "application/json", body);
}

void WebServerService::handleOtaCheck() {
  if (!isSystemClockSynced()) {
    sendOtaError(HTTP_OK, "System clock not synced (NTP required for HTTPS OTA)", true);
    return;
  }
  extern DataSyncService dataSyncService;
  if (dataSyncService.isSyncRunning()) {
    sendOtaError(503, "Background sync in progress, try again shortly", true);
    return;
  }
  struct OtaScopeGuard {
    DataSyncService& svc;
    explicit OtaScopeGuard(DataSyncService& s) : svc(s) { svc.setOtaActive(true); }
    ~OtaScopeGuard() { svc.setOtaActive(false); }
  } otaGuard(dataSyncService);

  WiFiClientSecure client;
  HTTPClient http;
  if (!beginOtaHttp(http, client, otaVersionUrl, 15000)) {
    sendOtaError(HTTP_OK, "HTTP init failed", true);
    return;
  }

  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    sendOtaError(HTTP_OK, otaHttpError(code, client), true);
    return;
  }

  uint8_t manifest[1024];
  const int length = http.getSize();
  if (length <= 0 || static_cast<size_t>(length) > sizeof(manifest)) {
    sendOtaError(HTTP_OK, "Invalid manifest size", true);
    return;
  }
  const char* error = readOtaBody(http, length, 15000, [&](uint8_t* chunk, size_t offset, size_t bytes) {
    memcpy(manifest + offset, chunk, bytes);
    return true;
  });
  http.end();

  StaticJsonDocument<1024> manifestJson;
  if (error || deserializeJson(manifestJson, manifest, length)) {
    sendOtaError(HTTP_OK, error ? error : "Invalid version.json", true);
    return;
  }

  const char* latest = manifestJson["version"] | "";
  const char* enUrl = manifestJson["en_url"] | "";
  const char* ruUrl = manifestJson["ru_url"] | "";
  OtaVersion currentVersion;
  OtaVersion publishedVersion;
  if (!currentVersion.parse(TINYTOSH_FW_VERSION) || !publishedVersion.parse(latest) ||
      strcmp(enUrl, otaEnglishUrl) != 0 || strcmp(ruUrl, otaRussianUrl) != 0) {
    sendOtaError(HTTP_OK, "Invalid update manifest", true);
    return;
  }

  StaticJsonDocument<384> response;
  response["current"] = TINYTOSH_FW_VERSION;
  response["latest"] = latest;
  response["update_available"] = publishedVersion > currentVersion;
  response["en_url"] = enUrl;
  response["ru_url"] = ruUrl;
  String body;
  serializeJson(response, body);
  server.send(HTTP_OK, "application/json", body);
}

void WebServerService::handleOtaGithub() {
  if (!isAllowedOrigin(server)) {
    sendOtaError(HTTP_FORBIDDEN, "Forbidden origin");
    return;
  }
  if (!isSystemClockSynced()) {
    sendOtaError(503, "System clock not synced (NTP required for HTTPS OTA)");
    return;
  }
  extern DataSyncService dataSyncService;
  if (dataSyncService.isSyncRunning()) {
    sendOtaError(503, "Background sync in progress, try again shortly");
    return;
  }
  struct OtaScopeGuard {
    DataSyncService& svc;
    explicit OtaScopeGuard(DataSyncService& s) : svc(s) { svc.setOtaActive(true); }
    ~OtaScopeGuard() { svc.setOtaActive(false); }
  } otaGuard(dataSyncService);

  StaticJsonDocument<384> request;
  if (!server.hasArg("plain") || deserializeJson(request, server.arg("plain"))) {
    sendOtaError(HTTP_BAD_REQUEST, "Invalid request body");
    return;
  }
  const String url = request["url"] | "";
  if (url != otaEnglishUrl && url != otaRussianUrl) {
    sendOtaError(HTTP_FORBIDDEN, "Untrusted URL");
    return;
  }

  WiFiClientSecure client;
  HTTPClient http;
  if (!beginOtaHttp(http, client, url, 30000)) {
    sendOtaError(500, "HTTP init failed");
    return;
  }
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    sendOtaError(500, otaHttpError(code, client));
    return;
  }

  const int length = http.getSize();
  if (length < static_cast<int>(OtaTransfer::minimumImageSize) ||
      static_cast<size_t>(length) > otaPartitionCapacity()) {
    sendOtaError(500, "Invalid firmware size");
    return;
  }
  if (!Update.begin(length, U_FLASH)) {
    sendOtaError(500, Update.errorString());
    return;
  }

  extern DisplayService displayService;
  const bool ru = DisplayI18n::isRussian(state->config.display_lang.c_str());
  displayService.showOLEDStatus({"\n", ru ? "Обновление OTA..." : "OTA Updating...", "\n", ru ? "Не отключайте" : "Do not unplug"}, true);

  const char* error = readOtaBody(http, length, 30000, [](uint8_t* buffer, size_t, size_t bytes) {
    return Update.write(buffer, bytes) == bytes;
  });
  http.end();
  if (error) {
    if (Update.isRunning()) Update.abort();
    sendOtaError(500, error);
    return;
  }
  if (!Update.end()) {
    const char* error = Update.errorString();
    if (Update.isRunning()) Update.abort();
    sendOtaError(500, error);
    return;
  }
  finishOtaAndReboot();
}

void WebServerService::startOtaUpload(size_t expectedSize, bool allowUnknownSize) {
  extern DataSyncService dataSyncService;
  if (dataSyncService.isSyncRunning()) {
    failOtaUpload("Background sync in progress, try again shortly");
    return;
  }
  dataSyncService.setOtaActive(true);
  if ((!allowUnknownSize && expectedSize == 0) || !otaUpload.begin(expectedSize, otaPartitionCapacity())) {
    failOtaUpload("Invalid firmware size or multiple files");
    return;
  }
  if (!Update.begin(otaUpload.hasKnownSize() ? expectedSize : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
    failOtaUpload(Update.errorString());
    return;
  }

  otaUploadStarted = millis();
  extern DisplayService displayService;
  const bool ru = DisplayI18n::isRussian(state->config.display_lang.c_str());
  displayService.showOLEDStatus({"\n", ru ? "Обновление OTA..." : "OTA Updating...", "\n", ru ? "Не отключайте" : "Do not unplug"}, true);
}

void WebServerService::writeOtaUpload(uint8_t* data, size_t bytes) {
  if (!otaUpload.receiving()) return;
  if (millis() - otaUploadStarted >= otaTransferTimeoutMs) {
    failOtaUpload("Timed out receiving firmware");
    sendOtaError(HTTP_BAD_REQUEST, otaUploadError);
    server.client().flush();
    server.client().stop();
    return;
  }
  if (!otaUpload.accept(bytes)) {
    failOtaUpload("Firmware exceeds expected size");
    sendOtaError(HTTP_BAD_REQUEST, otaUploadError);
    server.client().flush();
    server.client().stop();
    return;
  }
  if (Update.write(data, bytes) != bytes) {
    failOtaUpload(Update.errorString());
    sendOtaError(HTTP_BAD_REQUEST, otaUploadError);
    server.client().flush();
    server.client().stop();
  }
  yield();
}

void WebServerService::finishOtaUploadInput() {
  if (otaUpload.receiving() && !otaUpload.finishInput()) failOtaUpload("Incomplete firmware");
}

void WebServerService::failOtaUpload(const char* error) {
  extern DataSyncService dataSyncService;
  dataSyncService.setOtaActive(false);
  otaUpload.cancel();
  if (!otaUploadError) otaUploadError = error;
  if (Update.isRunning()) Update.abort();
}

void WebServerService::handleOtaUploadChunk() {
  if (server.hasRaw()) {
    HTTPRaw& raw = server.raw();
    switch (raw.status) {
      case RAW_START: {
        const int length = server.clientContentLength();
        if (!isAllowedOrigin(server)) {
          failOtaUpload("Forbidden origin");
          sendOtaError(HTTP_FORBIDDEN, otaUploadError);
          server.client().flush();
          if (length > 0) server.client().stop();
        } else if (length < 0 || static_cast<size_t>(length) > otaPartitionCapacity()) {
          failOtaUpload("Invalid firmware size");
          sendOtaError(HTTP_BAD_REQUEST, otaUploadError);
          server.client().flush();
          server.client().stop();
        } else if (server.header("Content-Type") != "application/octet-stream") {
          failOtaUpload("Expected application/octet-stream");
          sendOtaError(HTTP_BAD_REQUEST, otaUploadError);
          server.client().flush();
          if (length > 0) server.client().stop();
        } else {
          startOtaUpload(length, false);
          if (!otaUpload.receiving()) {
            sendOtaError(HTTP_BAD_REQUEST, otaUploadError ? otaUploadError : "Invalid firmware upload");
            server.client().flush();
            if (length > 0) server.client().stop();
          }
        }
        break;
      }
      case RAW_WRITE: writeOtaUpload(raw.buf, raw.currentSize); break;
      case RAW_END: finishOtaUploadInput(); break;
      case RAW_ABORTED: failOtaUpload("Upload interrupted"); break;
    }
    return;
  }
  if (!server.hasUpload()) return;

  HTTPUpload& upload = server.upload();
  switch (upload.status) {
    case UPLOAD_FILE_START: {
      if (!isAllowedOrigin(server)) {
        failOtaUpload("Forbidden origin");
        sendOtaError(HTTP_FORBIDDEN, otaUploadError);
        server.client().flush();
        server.client().stop();
        break;
      }
      const bool hasSize = server.hasArg("size");
      const size_t expectedSize = hasSize
        ? OtaTransfer::parseSize(server.arg("size").c_str(), otaPartitionCapacity()) : 0;
      startOtaUpload(expectedSize, !hasSize);
      if (!otaUpload.receiving()) {
        sendOtaError(HTTP_BAD_REQUEST, otaUploadError ? otaUploadError : "Invalid firmware upload");
        server.client().flush();
        server.client().stop();
      }
      break;
    }
    case UPLOAD_FILE_WRITE: writeOtaUpload(upload.buf, upload.currentSize); break;
    case UPLOAD_FILE_END: finishOtaUploadInput(); break;
    case UPLOAD_FILE_ABORTED: failOtaUpload("Upload interrupted"); break;
  }
}

void WebServerService::handleOtaUploadDone() {
  extern DataSyncService dataSyncService;
  if (otaErrorSent) {
    dataSyncService.setOtaActive(false);
    return;
  }
  if (!otaUpload.ready()) {
    dataSyncService.setOtaActive(false);
    sendOtaError(HTTP_BAD_REQUEST, otaUploadError ? otaUploadError : "Firmware file required");
    return;
  }
  if (!Update.end(!otaUpload.hasKnownSize())) {
    dataSyncService.setOtaActive(false);
    sendOtaError(500, Update.errorString());
    return;
  }
  finishOtaAndReboot();
}

void WebServerService::finishOtaAndReboot() {
  extern DisplayService displayService;
  const bool ru = DisplayI18n::isRussian(state->config.display_lang.c_str());
  displayService.showOLEDStatus({"\n", ru ? "Обновлено!" : "Updated!", "\n", ru ? "Перезагрузка..." : "Rebooting..."}, true);
  server.send(HTTP_OK, "application/json", "{\"ok\":true}");
  delay(600);
  ESP.restart();
}

void WebServerService::handleOtaRollback() {
  if (!isAllowedOrigin(server)) {
    sendOtaError(HTTP_FORBIDDEN, "Forbidden origin");
    return;
  }
  extern DataSyncService dataSyncService;
  if (otaUpload.receiving() || dataSyncService.isSyncRunning()) {
    sendOtaError(503, "Device busy (OTA or background sync in progress)");
    return;
  }
  const esp_partition_t* target = findRollbackPartition();
  if (!target) {
    sendOtaError(HTTP_BAD_REQUEST, "No valid previous firmware slot available");
    return;
  }
  esp_err_t err = esp_ota_set_boot_partition(target);
  if (err != ESP_OK) {
    sendOtaError(500, "Failed to switch boot partition");
    return;
  }
  extern DisplayService displayService;
  bool ru = DisplayI18n::isRussian(state->config.display_lang.c_str());
  displayService.showOLEDStatus({
      "\n",
      ru ? "Откат прошивки..." : "Rolling back...",
      "\n",
      ru ? "Перезагрузка..." : "Rebooting..."
  }, true);
  server.send(HTTP_OK, "application/json", "{\"ok\":true}");
  delay(500);
  ESP.restart();
}

void WebServerService::handleConfigExport() {
  String safeId = "";
  for (size_t i = 0; i < state->config.device_id.length(); i++) {
    char c = state->config.device_id[i];
    if (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') safeId += c;
  }
  String filename = (safeId.length() > 0 ? safeId : String("tinytosh")) + "-config.json";
  String json = JsonSerializer::buildConfigJson(state->config);
  if (json.length() == 0) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to serialize config\"}");
    return;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=\"" + filename + "\"");
  server.sendHeader("Cache-Control", "no-store");
  server.send(HTTP_OK, "application/json; charset=utf-8", json);
}

void WebServerService::handleConfigImport() {
  if (!isAllowedOrigin(server)) {
    server.send(HTTP_FORBIDDEN, "application/json", "{\"ok\":false,\"error\":\"Forbidden origin\"}");
    return;
  }
  extern DataSyncService dataSyncService;
  if (otaUpload.receiving() || dataSyncService.isSyncRunning()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"Device busy (OTA or background sync in progress)\"}");
    return;
  }
  if (!server.hasArg("plain")) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Body not received\"}");
    return;
  }
  String body = server.arg("plain");
  if (body.length() < 2 || body.length() > 8192) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Invalid file size\"}");
    return;
  }

  DynamicJsonDocument doc(8192);
  DeserializationError err = deserializeJson(doc, body);
  if (err || !doc.is<JsonObject>()) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON\"}");
    return;
  }

  JsonObject cfgObj = doc.as<JsonObject>();
  if (doc.containsKey("config") && doc["config"].is<JsonObject>()) {
    cfgObj = doc["config"].as<JsonObject>();
  }

  static const char* kSections[] = {
    "hardware", "general", "theme", "night", "screens", "calendar",
    "weather", "aqi", "daylight", "moon", "iss", "flight",
    "population", "stocks", "crypto", "currency", "printer"
  };
  bool hasKnownSection = false;
  for (const char* sec : kSections) {
    if (cfgObj.containsKey(sec) && cfgObj[sec].is<JsonObject>()) {
      hasKnownSection = true;
      break;
    }
  }
  if (!hasKnownSection) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Not a Tinytosh config file\"}");
    return;
  }

  Config prevConfig = state->config;
  if (!JsonSerializer::parseConfigObject(cfgObj, *state)) {
    state->config = prevConfig;
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Failed to parse config\"}");
    return;
  }

  extern ConfigManager configManager;
  if (!configManager.saveConfig(state->config)) {
    state->config = prevConfig;
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to save config to NVS\"}");
    return;
  }

  extern DisplayService displayService;
  bool ru = DisplayI18n::isRussian(state->config.display_lang.c_str());
  displayService.showOLEDStatus({"\n", ru ? "Настройки" : "Settings", ru ? "загружены!" : "imported!", "\n", ru ? "Перезагрузка..." : "Rebooting..."}, true);

  server.send(HTTP_OK, "application/json", "{\"ok\":true}");
  delay(600);
  ESP.restart();
}

void WebServerService::handleSave() {
  if (!isAllowedOrigin(server)) {
    server.send(HTTP_FORBIDDEN, "text/plain", "Forbidden origin");
    return;
  }
  if (!server.hasArg("plain")) {
    server.send(HTTP_BAD_REQUEST, "text/plain", "Body not received");
    return;
  }
  
  String body = server.arg("plain");
  Config prevConfig = state->config;
  
  if (JsonSerializer::parseConfig(body.c_str(), *state)) {
    extern ConfigManager configManager;
    if (!configManager.saveConfig(state->config)) {
      state->config = prevConfig;
      server.send(500, "text/plain", "Failed to save config");
      return;
    }
    if (saveCallback) saveCallback();
    server.send(HTTP_OK, "text/plain", "Saved");
  } else {
    state->config = prevConfig;
    server.send(HTTP_BAD_REQUEST, "text/plain", "Invalid JSON");
  }
}

void WebServerService::handleUpdate() {
  String jsonResponse = JsonSerializer::buildAppStateJson(*state);
  server.send(HTTP_OK, "application/json", jsonResponse);
}

void WebServerService::handlePcStats() {
  if (!server.hasArg("plain")) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"status\":\"error\", \"message\":\"Body not received\"}");
    return;
  }
  
  String body = server.arg("plain");
  
  DynamicJsonDocument doc(1024); 
  DeserializationError error = deserializeJson(doc, body);
  
  if (error) {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"status\":\"error\", \"message\":\"Invalid JSON\"}");
    return;
  }

  String incoming_pc_id = doc["pc_id"] | "";
  if (incoming_pc_id == "") {
    server.send(HTTP_BAD_REQUEST, "application/json", "{\"status\":\"error\", \"message\":\"Missing PC ID\"}");
    return;
  }

  if (millis() - state->pc.last_update > PC_DATA_TIMEOUT_MS || state->config.active_pc_id == incoming_pc_id || state->config.active_pc_id == "") {
    
    state->config.active_pc_id = incoming_pc_id;
    
    state->pc.cpu_percent = doc["cpu_percent"] | 0.0;
    state->pc.mem_percent = doc["mem_percent"] | 0.0;
    state->pc.disk_percent = doc["disk_percent"] | 0.0;
    state->pc.net_down_kb = doc["net_down_kb"] | 0.0;
    
    state->pc.last_update = millis();
    state->pc.is_wifi = true;

    state->media.status = doc["media_status"] | "stopped";
    state->media.name = doc["media_name"] | "";
    state->media.author = doc["media_author"] | "";
    state->media.album = doc["media_album"] | "";
    state->media.last_update = millis();

    server.send(HTTP_OK, "application/json", "{\"status\":\"ok\"}");
  } else {
    server.send(HTTP_FORBIDDEN, "application/json", "{\"status\":\"error\", \"message\":\"Device is already paired to another PC\"}");
  }
}

void WebServerService::handleUsbReconnect() {
  server.send(HTTP_OK, "application/json", "{\"status\":\"ok\"}");
  PcMonitorService::reconnectUsb();
}
