#include "PcMonitorService.h"

#include <HardwareSerial.h>

#include "ConfigManager.h"
#include "JsonSerializer.h"
#include "soc/usb_serial_jtag_struct.h"

namespace {
bool usbReconnectActive = false;
unsigned long usbReconnectStartedAt = 0;
}

void PcMonitorService::begin() {
    Serial.setRxBufferSize(USB_RX_BUFFER_SIZE);
    Serial.setTxBufferSize(USB_TX_BUFFER_SIZE);
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
}

void PcMonitorService::requestUsbReconnect() {
    if (usbReconnectActive) return;
    Serial.println("PcMonitorService: Re-connecting USB (non-blocking soft replug)...");
    Serial.flush();
    USB_SERIAL_JTAG.conf0.pad_pull_override = 1;
    USB_SERIAL_JTAG.conf0.dp_pullup = 0;
    usbReconnectActive = true;
    usbReconnectStartedAt = millis();
}

void PcMonitorService::tickUsbReconnect() {
    if (!usbReconnectActive) return;
    if (millis() - usbReconnectStartedAt >= USB_RECONNECT_DETACH_MS) {
        USB_SERIAL_JTAG.conf0.dp_pullup = 1;
        USB_SERIAL_JTAG.conf0.pad_pull_override = 0;
        usbReconnectActive = false;
    }
}

void PcMonitorService::reconnectUsb() {
    requestUsbReconnect();
}

bool PcMonitorService::processLine(const char* line, AppState &state) {
    while (*line == ' ' || *line == '\t') line++;
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t' || line[len - 1] == '\r')) {
        len--;
    }
    if (len == 0) return false;

    if (len == 10 && strncmp(line, "GET_UPDATE", 10) == 0) {
        String json = JsonSerializer::buildAppStateJson(state);
        Serial.printf("SYS_UPDATE:%s\r\n", json.c_str());
        return false;
    }
    if (len > 9 && strncmp(line, "SAVE_CFG:", 9) == 0) {
        const char* payload = line + 9;
        // Fast path: UI language-only toggle over USB should not wipe caches or trigger resync
        if (len - 9 < 128) {
            StaticJsonDocument<192> quickDoc;
            if (!deserializeJson(quickDoc, payload) && quickDoc.is<JsonObject>()) {
                JsonObject root = quickDoc.as<JsonObject>();
                if (root.size() == 1 && root.containsKey("general") && root["general"].is<JsonObject>()) {
                    JsonObject gen = root["general"].as<JsonObject>();
                    if (gen.size() == 1 && gen.containsKey("ui_lang") && gen["ui_lang"].is<const char*>()) {
                        String lang = gen["ui_lang"].as<String>();
                        lang.toLowerCase();
                        if (lang == "ru" || lang == "en") {
                            bool saved = true;
                            if (state.config.ui_lang != lang) {
                                String prev = state.config.ui_lang;
                                state.config.ui_lang = lang;
                                extern ConfigManager configManager;
                                if (!configManager.saveConfig(state.config)) {
                                    state.config.ui_lang = prev;
                                    saved = false;
                                }
                            }
                            Serial.println(saved ? "SAVE_ACK:OK" : "SAVE_ACK:ERR");
                            return false;
                        }
                    }
                }
            }
        }
        bool parsed = JsonSerializer::parseConfig(payload, state);
        if (!parsed) {
            Serial.println("SAVE_ACK:ERR");
        }
        return parsed;
    }
    if (line[0] == '{') {
        parseJson(line, state);
    }
    return false;
}

bool PcMonitorService::handleSerial(AppState &state) {
    bool configUpdated = false;
    int bytesRead = 0;

    while (Serial.available() > 0 && bytesRead < MAX_BYTES_PER_TICK) {
        int ch = Serial.read();
        if (ch < 0) break;
        bytesRead++;

        if (ch == '\r') continue;
        if (ch == '\n') {
            if (!lineOverflow && bufferIndex > 0) {
                serialBuffer[bufferIndex] = '\0';
                if (processLine(serialBuffer, state)) {
                    configUpdated = true;
                }
            } else if (lineOverflow) {
                Serial.println("PcMonitorService: Dropped oversized USB serial line.");
            }
            bufferIndex = 0;
            lineOverflow = false;
        } else if (!lineOverflow) {
            if (bufferIndex < MAX_LINE_BYTES - 1) {
                serialBuffer[bufferIndex++] = static_cast<char>(ch);
            } else {
                lineOverflow = true;
            }
        }
    }

    unsigned long activeTimeout = state.pc.is_wifi ? WIFI_DATA_TIMEOUT_MS : DATA_TIMEOUT_MS;

    if (millis() - state.pc.last_update > activeTimeout) {
        state.pc.cpu_percent = 0;
        state.pc.net_down_kb = 0;
        state.pc.mem_percent = 0;
        state.pc.disk_percent = 0;
    }

    if (millis() - state.media.last_update > activeTimeout) {
        state.media.status = "stopped";
        state.media.name = "";
        state.media.author = "";
        state.media.album = "";
    }

    return configUpdated;
}

void PcMonitorService::parseJson(const char* jsonString, AppState &state) {
    DynamicJsonDocument doc(1024); 
    DeserializationError error = deserializeJson(doc, jsonString);

    if (!error) {
        state.pc.cpu_percent = doc["cpu_percent"] | 0.0;
        state.pc.mem_percent = doc["mem_percent"] | 0.0;
        state.pc.disk_percent = doc["disk_percent"] | 0.0;
        state.pc.net_down_kb = doc["net_down_kb"] | 0.0;
        
        state.media.status = doc["media_status"] | "stopped";
        state.media.name = doc["media_name"] | "";
        state.media.author = doc["media_author"] | "";
        state.media.album = doc["media_album"] | "";
        
        String incoming_id = doc["pc_id"] | "";
        if (incoming_id != "") {
            state.config.active_pc_id = incoming_id;
        }
        
        unsigned long current_time = millis();
        state.pc.last_update = current_time; 
        state.pc.is_wifi = false;
        state.media.last_update = current_time;
    }
}
