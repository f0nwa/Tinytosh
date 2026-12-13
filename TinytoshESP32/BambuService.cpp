#include "BambuService.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <WiFiClient.h>

#include "ConfigManager.h"

BambuService* BambuService::instance = nullptr;

BambuService::BambuService()
    : config(nullptr),
      data(nullptr),
      lastReconnectAttempt(0),
      lastMessageTime(0),
      mqttBufferAllocated(false),
      consecutiveConnectFails(0),
      pendingIpSave(false),
      isScanning(false),
      stopScanRequested(false),
      hasScannedIp(false) {
    scannedIp[0] = '\0';
    scanSkipIp[0] = '\0';
    instance = this;
}

void BambuService::onConfigChanged() {
    stopScanRequested.store(true);
    hasScannedIp.store(false);
    pendingIpSave = false;
    consecutiveConnectFails = 0;
    if (!isScanning.load()) {
        scanSkipIp[0] = '\0';
    }
    lastReconnectAttempt = 0;
    if (client.connected()) {
        client.disconnect();
    }
}

void BambuService::begin(Config* conf, BambuData* bData) {
    config = conf;
    data = bData;
    mqttBufferAllocated = false;
    
    espClient.setInsecure(); 
    espClient.setHandshakeTimeout(BAMBU_TLS_TIMEOUT_SEC); 
    
    client.setClient(espClient);
    client.setCallback(BambuService::mqttCallbackStatic);
}

void BambuService::loop() {
    if (!config->show_bambu || config->bambu_sn == "") {
        if (client.connected()) {
            client.disconnect();
            Serial.println("BambuService: Disconnected (Module disabled or missing credentials)");
        }
        if (mqttBufferAllocated && client.setBufferSize(BAMBU_IDLE_BUFFER_SIZE)) {
            mqttBufferAllocated = false;
        }
        return;
    }

    if (hasScannedIp.exchange(false)) {
        config->bambu_ip = String(scannedIp);
        pendingIpSave = true;
        consecutiveConnectFails = 0;
        lastReconnectAttempt = millis() - BAMBU_RECONNECT_INTERVAL_MS + BAMBU_SCAN_COOLDOWN_MS;
    }

    if (pendingIpSave && data->status != "SYNCING" && data->status.length() > 0) {
        pendingIpSave = false;
        extern ConfigManager configManager;
        configManager.saveConfig(*config);
        Serial.println("BambuService: Verified printer telemetry; saved discovered IP to NVS.");
    }

    if (client.connected() && data->status == "SYNCING" && lastMessageTime > 0 &&
        (millis() - lastMessageTime > BAMBU_SYNCING_TIMEOUT_MS)) {
        Serial.println("BambuService: No initial telemetry received in SYNCING state; reconnecting...");
        client.disconnect();
        lastMessageTime = 0;
    }

    if (data->status != "SYNCING" && lastMessageTime > 0 && (millis() - lastMessageTime > BAMBU_DATA_TIMEOUT_MS)) {
        Serial.println("BambuService: Connection timed out. Resetting to SYNCING");
        
        data->status = "SYNCING";
        data->progress = 0;
        data->time_left = 0;
        data->nozzle_temp = 0.0;
        data->nozzle_target = 0.0;
        data->bed_temp = 0.0;
        data->bed_target = 0.0;
        data->layer = 0;
        data->total_layers = 0;
        data->file_name = "None";
        data->fan_part = 0;
        data->fan_aux = 0;

        if (client.connected()) {
            client.disconnect();
        }
    }

    if (client.connected()) {
        client.loop();
        return;
    }

    if (millis() - lastReconnectAttempt > BAMBU_RECONNECT_INTERVAL_MS || lastReconnectAttempt == 0) {
        lastReconnectAttempt = millis();

        if (isScanning.load()) return; 

        if (config->bambu_ip != "") {
            WiFiClient probeClient;
            if (!probeClient.connect(config->bambu_ip.c_str(), BAMBU_MQTT_PORT, BAMBU_PROBE_KNOWN_IP_MS)) {
                Serial.println("BambuService: Printer offline at saved IP (" + config->bambu_ip + ").");
                startScannerSafely();
                return;
            }
            probeClient.stop(); 

            if (!mqttBufferAllocated) {
                if (!client.setBufferSize(BAMBU_BUFFER_SIZE)) {
                    Serial.println("BambuService: Failed to allocate MQTT buffer.");
                    return;
                }
                mqttBufferAllocated = true;
            }

            Serial.println("BambuService: Printer answered at " + config->bambu_ip + "! Negotiating TLS...");
            client.setServer(config->bambu_ip.c_str(), BAMBU_MQTT_PORT);

            String clientId = "Tinytosh-" + (config->device_id.length() > 0 ? config->device_id : String((uint32_t)ESP.getEfuseMac(), HEX));
            if (client.connect(clientId.c_str(), "bblp", config->bambu_code.c_str())) {
                Serial.println("BambuService: Connected!");
                consecutiveConnectFails = 0;
                lastMessageTime = millis(); 

                String topic = "device/" + config->bambu_sn + "/report";
                client.subscribe(topic.c_str());

                String reqTopic = "device/" + config->bambu_sn + "/request";
                String payload = "{\"pushing\": {\"sequence_id\": \"1\", \"command\": \"pushall\"}}";
                client.publish(reqTopic.c_str(), payload.c_str());
                
            } else {
                consecutiveConnectFails++;
                Serial.print("BambuService: TLS Connect failed, rc=");
                Serial.println(client.state());
                if (consecutiveConnectFails >= BAMBU_MAX_CONNECT_FAILS) {
                    Serial.println("BambuService: Repeated MQTT failures on saved IP; scanning subnet for another host...");
                    strncpy(scanSkipIp, config->bambu_ip.c_str(), sizeof(scanSkipIp) - 1);
                    scanSkipIp[sizeof(scanSkipIp) - 1] = '\0';
                    consecutiveConnectFails = 0;
                    pendingIpSave = false;
                    startScannerSafely();
                }
            }
        } else {
            Serial.println("BambuService: No saved IP.");
            startScannerSafely();
        }
    }
}

void BambuService::startScannerSafely() {
    if (isScanning.load()) return;

    if (WiFi.status() == WL_CONNECTED) {
        String localIp = WiFi.localIP().toString();
        if (localIp != "0.0.0.0" && localIp != "(IP unset)") {
            int lastDot = localIp.lastIndexOf('.');
            if (lastDot > 0) {
                scanBaseIp = localIp.substring(0, lastDot + 1);
                stopScanRequested.store(false);
                isScanning.store(true);
                Serial.println("BambuService: Starting background scanner on subnet " + scanBaseIp + "x");
                
                BaseType_t created = xTaskCreate(
                    BambuService::scanNetworkTask, 
                    "BambuScanner", 
                    4096, 
                    this, 
                    1, 
                    nullptr
                );
                if (created != pdPASS) {
                    isScanning.store(false);
                    Serial.println("BambuService: Failed to start background scanner task.");
                }
                return;
            }
        }
    }
    Serial.println("BambuService: Cannot scan right now. Waiting for stable WiFi IP.");
}

void BambuService::scanNetworkTask(void* parameter) {
    BambuService* service = (BambuService*)parameter;
    String baseIp = service->scanBaseIp;
    String skipIp = String(service->scanSkipIp);
    bool found = false;

    for (int i = 1; i <= 254; i++) {
        if (service->stopScanRequested.load()) break;

        String testIp = baseIp + String(i);
        if (skipIp.length() > 0 && testIp == skipIp) {
            continue;
        }
        if (i % 50 == 0) Serial.println("BambuService: Scanning network... (" + testIp + ")");

        WiFiClient probeClient;
        if (probeClient.connect(testIp.c_str(), BAMBU_MQTT_PORT, BAMBU_PROBE_SCAN_MS)) {
            probeClient.stop();
            if (service->stopScanRequested.load()) break;
            Serial.println("BambuService: 🎉 Candidate port 8883 found at " + testIp);
            strncpy(service->scannedIp, testIp.c_str(), sizeof(service->scannedIp) - 1);
            service->scannedIp[sizeof(service->scannedIp) - 1] = '\0';
            service->hasScannedIp.store(true);
            found = true;
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(BAMBU_SCAN_YIELD_MS)); 
    }

    if (!found && !service->stopScanRequested.load()) {
        Serial.println("BambuService: Scan complete. Printer not found on network.");
    }
    
    service->isScanning.store(false);
    vTaskDelete(NULL);
}

void BambuService::mqttCallbackStatic(char* topic, byte* payload, unsigned int length) {
    if (instance) instance->mqttCallback(topic, payload, length);
}

void BambuService::mqttCallback(char* topic, byte* payload, unsigned int length) {
    if (!payload || length == 0) {
        return;
    }

    StaticJsonDocument<384> filter;
    JsonObject printFilter = filter.createNestedObject("print");
    printFilter["gcode_state"] = true;
    printFilter["mc_percent"] = true;
    printFilter["mc_remaining_time"] = true;
    printFilter["nozzle_temper"] = true;
    printFilter["nozzle_target_temper"] = true;
    printFilter["bed_temper"] = true;
    printFilter["bed_target_temper"] = true;
    printFilter["layer_num"] = true;
    printFilter["total_layer_num"] = true;
    printFilter["subtask_name"] = true;
    printFilter["cooling_fan_speed"] = true;
    printFilter["big_fan1_speed"] = true;

    DynamicJsonDocument doc(BAMBU_JSON_DOC_SIZE);
    DeserializationError error = deserializeJson(
        doc, reinterpret_cast<const char*>(payload), length, DeserializationOption::Filter(filter));

    if (error) {
        Serial.print("BambuService JSON Parse failed: ");
        Serial.println(error.c_str());
        return;
    }

    // Non-print keepalive frames only extend active sessions, not SYNCING timeout
    if (data->status != "SYNCING") {
        lastMessageTime = millis();
    }

    if (doc.containsKey("print")) {
        lastMessageTime = millis();
        JsonObject printData = doc["print"];
        
        if (!printData["gcode_state"].isNull()) data->status = printData["gcode_state"].as<String>();
        if (!printData["mc_percent"].isNull()) data->progress = printData["mc_percent"].as<int>();
        if (!printData["mc_remaining_time"].isNull()) data->time_left = printData["mc_remaining_time"].as<int>();
        
        if (!printData["nozzle_temper"].isNull()) data->nozzle_temp = printData["nozzle_temper"].as<float>();
        if (!printData["nozzle_target_temper"].isNull()) data->nozzle_target = printData["nozzle_target_temper"].as<float>();
        if (!printData["bed_temper"].isNull()) data->bed_temp = printData["bed_temper"].as<float>();
        if (!printData["bed_target_temper"].isNull()) data->bed_target = printData["bed_target_temper"].as<float>();
        
        if (!printData["layer_num"].isNull()) data->layer = printData["layer_num"].as<int>();
        if (!printData["total_layer_num"].isNull()) data->total_layers = printData["total_layer_num"].as<int>();
        if (!printData["subtask_name"].isNull()) data->file_name = printData["subtask_name"].as<String>();
        
        if (!printData["cooling_fan_speed"].isNull()) {
            data->fan_part = map(printData["cooling_fan_speed"].as<int>(), 0, 15, 0, 100);
        }
        if (!printData["big_fan1_speed"].isNull()) {
            data->fan_aux = map(printData["big_fan1_speed"].as<int>(), 0, 15, 0, 100);
        }

    }
}