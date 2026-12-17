#include "WebServerService.h"

#include <algorithm>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "ConfigImport.h"
#include "ConfigManager.h"
#include "BambuService.h"
#include "BackgroundNetwork.h"
#include "DataSyncService.h"
#include "DisplayI18n.h"
#include "DisplayService.h"
#include "HardwareService.h"
#include "FlightService.h"
#include "IssService.h"
#include "JsonSerializer.h"
#include "OtaVersion.h"
#include "PanelInput.h"
#include "PanelSocket.h"
#include "PcMonitorService.h"
#include "RuntimeStats.h"
#include "TimeService.h"
#include "WeatherService.h"
#if defined(__has_include) && __has_include("WebAssetsGz.h")
#define TINYTOSH_HAS_GZIP_ASSETS 1
#include "WebAssetsGz.h"
#else
#define TINYTOSH_HAS_GZIP_ASSETS 0
#include "WebStyle.h"
#include "WebI18n.h"
#include "WebAppJs.h"
#define WEB_STYLE_CSS_VER TINYTOSH_FW_VERSION
#define WEB_I18N_JS_VER TINYTOSH_FW_VERSION
#define WEB_APP_JS_VER TINYTOSH_FW_VERSION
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

namespace {
const char* panelText(const char* s) { return s; }
const char* panelText(const String& s) { return s.c_str(); }

void recordTransfer(const PanelTransfer& tx, bool root) {
  const uint32_t elapsed = millis() - tx.started;
  if (root) {
    runtimeStats.sampleRoot(millis(), ESP.getFreeHeap());
    runtimeStats.sendingRoot = false;
    runtimeStats.lastRootMs = elapsed;
    runtimeStats.lastRootBytes = tx.bytes;
    runtimeStats.root.record(elapsed);
  }
  if (tx.failure == PanelTransfer::None) return;
  ++runtimeStats.aborted;
  runtimeStats.lastAbortMs = millis();
  switch (tx.failure) {
    case PanelTransfer::Stalled: runtimeStats.lastError = "stalled"; break;
    case PanelTransfer::Deadline: runtimeStats.lastError = "deadline"; break;
    case PanelTransfer::Disconnected: runtimeStats.lastError = "disconnected"; break;
    case PanelTransfer::NoMemory: runtimeStats.lastError = "no_memory"; break;
    default: break;
  }
  Serial.printf("Panel: %s after %lu ms, %lu bytes, heap=%lu\n", runtimeStats.lastError,
                (unsigned long)elapsed, (unsigned long)tx.bytes, (unsigned long)ESP.getFreeHeap());
}
}

// Сохраняем парсер, ограничения и маршрутизацию WebServer. Подменяем только
// поток чтения для GET, где ожидание неполной строки иначе задерживает OLED.
void PanelServer::handleClient() {
  if (_chain || _currentStatus == HC_WAIT_CLOSE) {
    WebServer::handleClient();
    return;
  }
  if (_currentStatus == HC_NONE) {
    _currentClient = _server.accept();
    if (!_currentClient) {
      if (_nullDelay) delay(1);
      return;
    }
    _currentStatus = HC_WAIT_READ;
    _statusChange = millis();
  }
  if (_currentClient.connected()) {
    if (!_currentClient.available()) {
      if (millis() - _statusChange <= HTTP_MAX_DATA_WAIT) {
        yield();
        return;
      }
    } else if (_currentClient.peek() != 'G') {
      // POST, в том числе потоковая загрузка OTA, остаётся в исходном обработчике.
      WebServer::handleClient();
      return;
    } else {
      const uint32_t start = millis();
      runtimeStats.phase("get_headers", start);
      _currentClient.setTimeout(HTTP_MAX_SEND_WAIT);
      PanelInput<NetworkClient> input(_currentClient, []() -> uint32_t { return millis(); }, serviceUi);
      const bool parsed = _parseRequest(input);
      runtimeStats.headers.record(millis() - start);
      runtimeStats.phase("http", millis());
      if (parsed) {
        _contentLength = CONTENT_LENGTH_NOT_SET;
        _responseCode = 0;
        _clearResponseHeaders();
        _handleRequest();
      }
    }
  }
  _currentClient = NetworkClient();
  _currentStatus = HC_NONE;
  _currentUpload.reset();
  _currentRaw.reset();
}

int PanelServer::writeSome(const char* data, size_t size) {
  return PanelSocket::writeSome(client().fd(), data, size, &runtimeStats.socketError);
}

void PanelServer::disconnect() {
  extern DataSyncService dataSyncService;
  runtimeStats.abortSocketError = runtimeStats.socketError;
  runtimeStats.abortRoot = runtimeStats.sendingRoot;
  runtimeStats.abortSync = dataSyncService.isSyncRunning();
  runtimeStats.abortHeap = ESP.getFreeHeap();
  runtimeStats.abortBlock = ESP.getMaxAllocHeap();
  client().stop();
}

bool PanelServer::beginPanel(PanelTransfer& tx, const char* mime, size_t size) {
  runtimeStats.socketError = 0;
  if (!PanelSocket::prepare(client().fd())) return tx.abort(*this, PanelTransfer::Disconnected);
  setContentLength(size);
  String header;
  _prepareHeader(header, 200, mime, size);
  // WebServer пишет завершающий CRLF напрямую через блокирующий NetworkClient.
  // Сохраняем выбранный библиотекой режим HTTP/1.0 или 1.1 и завершаем ответ сами.
  panelChunked = _chunked;
  _chunked = false;
  if (!header.endsWith("\r\n\r\n")) return tx.abort(*this, PanelTransfer::NoMemory);
  return tx.write(*this, header.c_str(), header.length());
}

void PanelServer::sendPanel(const char* mime, const char* data, size_t size) {
  PanelTransfer tx(millis());
  if (beginPanel(tx, mime, size)) tx.write(*this, data, size);
  recordTransfer(tx, false);
}

WebServerService::WebServerService(int port, ConfigSaveCallback callback, void (*serviceUi)()) :
  server(port, serviceUi), saveCallback(callback) {}

void WebServerService::setAppState(AppState* appState) {
  state = appState;
}

void WebServerService::begin() {
  server.on("/", HTTP_GET, [this](){ this->handleRoot(); }); 
  server.on("/style.css", HTTP_GET, [this](){ this->handleStyleCss(); });
  server.on("/i18n.js", HTTP_GET, [this](){ this->handleI18nScript(); });
  server.on("/app.js", HTTP_GET, [this](){ this->handleAppScript(); });
  server.on("/lang", HTTP_POST, [this](){ this->handleLang(); });
  server.on("/ota/check", HTTP_GET, [this](){ this->handleOtaCheck(); });
  server.on("/ota/github", HTTP_POST, [this](){ this->handleOtaGithub(); });
  server.on("/ota/upload", HTTP_POST, [this](){ this->handleOtaUploadDone(); }, [this](){ this->handleOtaUploadChunk(); });
  server.on("/ota/rollback", HTTP_POST, [this](){ this->handleOtaRollback(); });
  server.on("/config/export", HTTP_GET, [this](){ this->handleConfigExport(); });
  server.on("/config/import", HTTP_POST, [this](){ this->handleConfigImport(); });
  server.on("/save", HTTP_POST, [this](){ this->handleSave(); });
  server.on("/update", HTTP_GET, [this](){ this->handleUpdate(); });
  server.on("/diagnostics", HTTP_GET, [this](){ this->handleDiagnostics(); });
  server.on("/status", HTTP_GET, [this](){ this->handleStatus(); });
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
  PanelTransfer tx(millis());
  runtimeStats.phase("root", tx.started);
  runtimeStats.sendingRoot = true;
  runtimeStats.rootAt = runtimeStats.rootPrevious = tx.started;
  runtimeStats.rootPolls = runtimeStats.rootPollGap = 0;
  extern DataSyncService dataSyncService;
  runtimeStats.rootSync = dataSyncService.isSyncRunning();
  runtimeStats.rootHeapStart = runtimeStats.rootHeapMin = ESP.getFreeHeap();
  runtimeStats.rootBlockStart = ESP.getMaxAllocHeap();
  if (!server.beginPanel(tx, "text/html", CONTENT_LENGTH_UNKNOWN)) {
    recordTransfer(tx, true);
    return;
  }
  PanelBody body(server.chunkedResponse());
  auto add = [&](const auto& text) {
    if (tx.failure != PanelTransfer::None) return;
    const char* data = panelText(text);
    if (!data) tx.abort(server, PanelTransfer::NoMemory);
    else body.append(tx, server, data, strlen(data));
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

  add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='autoDetect' name='auto_detect' value='1' " + String(config.auto_detect ? "checked" : "") + "> Detect Location Automatically (IP)</label><span class='sync-badge hidden' id='sync-badge-location'></span></div>");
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
      case SCREEN_PIXEL_MAC: targetId = "showPixelMac"; break;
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showCalendar' name='show_calendar' value='1' " + String(config.show_calendar ? "checked" : "") + "> Calendar Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showWeather' name='show_weather' value='1' " + String(config.show_weather ? "checked" : "") + "> Weather Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showAQI' name='show_aqi' value='1' " + String(config.show_aqi ? "checked" : "") + "> Air Quality Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showDaylight' name='show_daylight' value='1' " + String(config.show_daylight ? "checked" : "") + "> Daylight Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
            add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showMoon' name='show_moon' value='1' " + String(config.show_moon ? "checked" : "") + "> Moon Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
            add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showIss' name='show_iss' value='1' " + String(config.show_iss ? "checked" : "") + "> ISS Tracker Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showFlight' name='show_flight' value='1' " + String(config.show_flight ? "checked" : "") + "> Flight Radar Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
            add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showPopulation' name='show_population' value='1' " + String(config.show_population ? "checked" : "") + "> Population Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showStock' name='show_stock' value='1' " + String(config.show_stock ? "checked" : "") + "> Stock Tracking Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showCrypto' name='show_crypto' value='1' " + String(config.show_crypto ? "checked" : "") + "> Crypto Tracking Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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
              add("<div class='sync-header'><label class='checkbox-label mt-0'><input type='checkbox' id='showCurrency' name='show_currency' value='1' " + String(config.show_currency ? "checked" : "") + "> Currency Exchange Screen</label><span class='sync-badge hidden' id='sync-badge-" + String(screenId) + "'></span></div>");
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

          case SCREEN_PIXEL_MAC: {
              add("<div class='panel' id='panel-" + String(screenId) + "'>");
              add("<label class='checkbox-label mt-0'><input type='checkbox' id='showPixelMac' name='show_pixel_mac' value='1' " + String(config.show_pixel_mac ? "checked" : "") + "> Pixel Macintosh</label>");
              add("<div id='pixelMacContent' class='collapsible'>");
              add("<label class='checkbox-label'><input type='checkbox' id='pixelMacReactions' name='pixel_mac_reactions' value='1' " + String(config.pixel_mac_reactions ? "checked" : "") + "> Pop-up reactions (Wi-Fi &amp; printer)</label>");
              add("<p class='help-text mt-0'>Show brief 4-second reactions over other screens when Wi-Fi or Bambu printer status changes.</p>");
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
  add("<p class='help-text mt-0'>Upload app-en.bin or app-ru.bin (not Tinytosh.bin / Tinytosh-ru.bin for USB) to update over Wi-Fi.</p>");
  add("<input type='file' id='ota-file' accept='.bin' data-max-size='" + String(otaPartitionCapacity()) + "'>");
  add("<button type='button' id='ota-upload-btn'>⬆️ Upload & Flash Firmware</button>");
  add("<div id='ota-progress-wrap' class='hidden' style='margin-top:10px;background:var(--surface-active);border:1px solid var(--border-subtle);border-radius:6px;overflow:hidden;height:14px;'><div id='ota-progress-bar' style='height:100%;width:0%;background:var(--primary-main);transition:width 0.15s;'></div></div>");
  if (findRollbackPartition() != nullptr) {
    add("<hr>");
    add("<button type='button' id='ota-rollback-btn' class='btn-secondary'>↩️ Rollback to Previous Firmware</button>");
  }
  add("</div>");
  
  add("<script>window.TINYTOSH_BOOT={uiLang:'" + String(config.ui_lang == "ru" ? "ru" : "en") + "',stockOpts:`");
  for(auto s : topStocks) { add("<option value='" + String(s.ticker) + "'>" + String(s.name) + " - " + String(s.ticker) + "</option>"); }
  add("`,cryptoOpts:`");
  for(auto c : topCoins) { add("<option value='" + String(c.id) + "'>" + String(c.sym) + "</option>"); }
  add("`,currencyOpts:`");
  for(auto c : allCurrencies) {
    String codeStr = String(c.code);
    codeStr.toUpperCase();
    add("<option value='" + String(c.code) + "'>" + codeStr + "</option>");
  }
  add("`};</script>");
  add("<script src='/i18n.js?v=" WEB_I18N_JS_VER "'></script>");
  add("<script src='/app.js?v=" WEB_APP_JS_VER "'></script></div></body></html>");

  body.finish(tx, server);
  runtimeStats.rootWrite.record(body.maxWriteMs);
  recordTransfer(tx, true);
}

void WebServerService::handleStyleCss() {
  server.sendHeader("Cache-Control", "public, max-age=86400");
#if TINYTOSH_HAS_GZIP_ASSETS
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.sendPanel("text/css; charset=utf-8", reinterpret_cast<const char*>(WEB_STYLE_CSS_GZ), WEB_STYLE_CSS_GZ_LEN);
#else
  server.sendPanel("text/css; charset=utf-8", WEB_STYLE_CSS, strlen_P(WEB_STYLE_CSS));
#endif
}

void WebServerService::handleI18nScript() {
  server.sendHeader("Cache-Control", "public, max-age=86400");
#if TINYTOSH_HAS_GZIP_ASSETS
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.sendPanel("application/javascript; charset=utf-8", reinterpret_cast<const char*>(WEB_I18N_JS_GZ), WEB_I18N_JS_GZ_LEN);
#else
  server.sendPanel("application/javascript; charset=utf-8", WEB_I18N_SCRIPT, strlen_P(WEB_I18N_SCRIPT));
#endif
}

void WebServerService::handleAppScript() {
  server.sendHeader("Cache-Control", "public, max-age=86400");
#if TINYTOSH_HAS_GZIP_ASSETS
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Vary", "Accept-Encoding");
  server.sendPanel("application/javascript; charset=utf-8", reinterpret_cast<const char*>(WEB_APP_JS_GZ), WEB_APP_JS_GZ_LEN);
#else
  server.sendPanel("application/javascript; charset=utf-8", WEB_APP_JS, strlen_P(WEB_APP_JS));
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
  server.sendPanel("application/json; charset=utf-8", json);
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
  Config nextConfig = state->config;
  {
    String body = server.arg("plain");
    if (!ConfigImport::isValidBodySize(body.length())) {
      server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Invalid file size\"}");
      return;
    }

    DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
    JsonObject cfgObj;
    ConfigImport::ExtractStatus status =
        ConfigImport::extractConfigObject(&body[0], body.length(), doc, cfgObj);
    if (status == ConfigImport::ExtractStatus::InvalidJson) {
      server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON\"}");
      return;
    }
    if (status == ConfigImport::ExtractStatus::NoKnownSection) {
      server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Not a Tinytosh config file\"}");
      return;
    }
    if (status != ConfigImport::ExtractStatus::Ok ||
        !JsonSerializer::parseConfigObject(cfgObj, nextConfig)) {
      server.send(HTTP_BAD_REQUEST, "application/json", "{\"ok\":false,\"error\":\"Failed to parse config\"}");
      return;
    }
  }

  extern ConfigManager configManager;
  if (!configManager.saveConfig(nextConfig)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to save config to NVS\"}");
    return;
  }

  state->config = nextConfig;
  extern DisplayService displayService;
  bool ru = DisplayI18n::isRussian(nextConfig.display_lang.c_str());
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
  
  bool parsed = JsonSerializer::parseConfig(body.c_str(), *state);
  body = "";
  if (parsed) {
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
  if (server.hasArg("mode") && server.arg("mode") == "status") {
    handleStatus();
    return;
  }
  String jsonResponse = JsonSerializer::buildAppStateJson(*state);
  if (!jsonResponse.length()) {
    server.send(503, "application/json", "{}");
    return;
  }
  server.sendPanel("application/json", jsonResponse);
}

void WebServerService::handleStatus() {
  String jsonResponse = JsonSerializer::buildStatusJson(*state);
  if (!jsonResponse.length()) {
    server.send(503, "application/json", "{}");
    return;
  }
  server.sendPanel("application/json", jsonResponse);
}

void WebServerService::handleDiagnostics() {
  const auto& stats = runtimeStats;
  extern BambuService bambuService;
  extern DataSyncService dataSyncService;
  extern FlightService flightService;
  extern unsigned long loopStartMs;
  const auto& flight = flightService.timing;
  StaticJsonDocument<JSON_OBJECT_SIZE(68)> doc;
  doc["build"] = TINYTOSH_FW_VERSION;
  doc["loop_start_ms"] = loopStartMs;
  doc["flight_enabled"] = state->config.show_flight;
  doc["flight_phase"] = flight.phase();
  doc["flight_active_ms"] = flight.elapsed(millis());
  doc["flight_last_ms"] = flight.lastMs.load();
  doc["flight_last_ok"] = flight.ok.load();
  doc["flight_list_ms"] = flight.listMs.load();
  doc["flight_route_ms"] = flight.routeMs.load();
  doc["flight_details_ms"] = flight.detailMs.load();
  doc["sync_stack_min_free"] = BackgroundNetwork::syncStack.load();
  doc["bambu_stack_min_free"] = BackgroundNetwork::bambuStack.load();
  doc["bambu_configured"] = state->config.show_bambu && state->config.bambu_sn.length() > 0;
  doc["bambu_hide_empty"] = state->config.hide_empty_bambu;
  doc["bambu_phase"] = bambuService.phase.load();
  doc["bambu_last_error"] = bambuService.lastError.load();
  doc["bambu_mqtt_rc"] = bambuService.mqttResult.load();
  doc["bambu_attempts"] = bambuService.attempts.load();
  doc["bambu_connect_ms"] = bambuService.connectMs.load();
  doc["bambu_last_report_ms"] = bambuService.lastReportAt.load();
  doc["bambu_reports"] = bambuService.reports.load();
  doc["bambu_report_errors"] = bambuService.reportErrors.load();
  doc["bambu_max_payload"] = bambuService.maxPayload.load();
  doc["sync_active"] = dataSyncService.isSyncRunning();
  doc["root_sync"] = stats.rootSync;
  doc["root_heap_start"] = stats.rootHeapStart;
  doc["root_block_start"] = stats.rootBlockStart;
  doc["abort_root"] = stats.abortRoot;
  doc["abort_sync"] = stats.abortSync;
  doc["abort_heap"] = stats.abortHeap;
  doc["abort_block"] = stats.abortBlock;
  doc["abort_socket"] = PanelSocket::describe(stats.abortSocketError);
  doc["abort_errno"] = stats.abortSocketError;
  doc["boot_id"] = stats.bootId;
  doc["uptime_ms"] = millis();
  doc["button_gap_at_ms"] = stats.buttonPeakAt;
  doc["button_gap_phase"] = stats.buttonCause;
  doc["button_phase_ms"] = stats.buttonCauseMs;
  doc["transition_frame_max_ms"] = stats.transitionFrame.ms;
  doc["get_headers_max_ms"] = stats.headers.ms;
  doc["root_last_at_ms"] = stats.rootAt;
  doc["root_ui_polls"] = stats.rootPolls;
  doc["root_ui_gap_ms"] = stats.rootPollGap;
  doc["root_heap_min"] = stats.rootHeapMin;
  doc["heap_free"] = ESP.getFreeHeap();
  doc["heap_min"] = ESP.getMinFreeHeap();
  doc["heap_largest_block"] = ESP.getMaxAllocHeap();
  doc["loop_stack_min_free"] = uxTaskGetStackHighWaterMark(nullptr);
  doc["loop_gap_max_ms"] = stats.loop.ms;
  doc["button_gap_max_ms"] = stats.button.ms;
  doc["http_max_ms"] = stats.http.ms;
  doc["bambu_loop_max_ms"] = stats.bambu.ms;
  doc["draw_max_ms"] = stats.draw.ms;
  doc["flush_max_ms"] = stats.flush.ms;
  doc["root_last_ms"] = stats.lastRootMs;
  doc["root_last_bytes"] = stats.lastRootBytes;
  doc["root_max_ms"] = stats.root.ms;
  doc["root_chunk_max_ms"] = stats.rootWrite.ms;
  doc["panel_aborts"] = stats.aborted;
  doc["last_abort_at_ms"] = stats.lastAbortMs;
  doc["last_panel_error"] = stats.lastError;
  String json;
  server.sendHeader("Cache-Control", "no-store");
  if (doc.overflowed() || !json.reserve(measureJson(doc)) || !serializeJson(doc, json)) {
    server.send(500, "application/json", "{}");
    return;
  }
  server.sendPanel("application/json", json);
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
