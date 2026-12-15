#include "BambuService.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <WiFiClient.h>

#include "ConfigManager.h"
#include "BackgroundNetwork.h"

BambuService::BambuService()
    : config(nullptr),
      data(nullptr),
      stateMutex(nullptr),
      workerRunning(false),
      configVersion(1),
      cfgEnabled(false),
      dataDirty(false),
      hasVerifiedIp(false),
      lastMessageTime(0),
      mqttBufferAllocated(false),
      activeIpWasDiscovered(false) {}

void BambuService::begin(Config* conf, BambuData* bData) {
    config = conf;
    data = bData;
    if (!stateMutex) {
        stateMutex = xSemaphoreCreateMutex();
    }
    mqttBufferAllocated = false;

    espClient.setInsecure();
    espClient.setHandshakeTimeout(BAMBU_TLS_TIMEOUT_SEC);

    client.setClient(espClient);
    client.setStream(report);
    client.setSocketTimeout(4);

    syncConfigSnapshot();
}

void BambuService::syncConfigSnapshot() {
    if (!config || !stateMutex) return;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        bool nextEnabled = config->show_bambu && config->bambu_sn.length() > 0;
        bool changed = (nextEnabled != cfgEnabled) ||
                       (config->bambu_ip != cfgIp) ||
                       (config->bambu_sn != cfgSn) ||
                       (config->bambu_code != cfgCode) ||
                       (config->device_id != cfgDeviceId);
        if (changed) {
            // Новый принтер не наследует телеметрию предыдущего сеанса.
            if (nextEnabled != cfgEnabled || config->bambu_sn != cfgSn) {
                ++printerEpoch;
                dataDirty = false;
                if (data) *data = BambuData{};
            }
            cfgEnabled = nextEnabled;
            cfgIp = config->bambu_ip;
            cfgSn = config->bambu_sn;
            cfgCode = config->bambu_code;
            cfgDeviceId = config->device_id;
            hasVerifiedIp = false;
            verifiedDiscoveredIp = "";
            configVersion.fetch_add(1);
        }
        xSemaphoreGive(stateMutex);
    }
}

void BambuService::onConfigChanged() {
    // syncConfigSnapshot меняет версию только при изменении параметров принтера.
    syncConfigSnapshot();
}

void BambuService::pauseTlsForSync(uint32_t maxWaitMs) {
    syncPauseRequested.store(true);
    const uint32_t start = millis();
    while (workerRunning.load() && tlsActive.load() && (millis() - start < maxWaitMs)) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void BambuService::resumeTlsAfterSync() {
    syncPauseRequested.store(false);
}

void BambuService::loop() {
    if (!config || !data || !stateMutex) return;

    syncConfigSnapshot();

    bool shouldRun = config->show_bambu && config->bambu_sn.length() > 0;
    if (shouldRun && !workerRunning.load()) {
        workerRunning.store(true);
        BaseType_t created = xTaskCreate(
            BambuService::workerTask,
            "BambuWorker",
            BAMBU_WORKER_STACK_SIZE,
            this,
            1,
            nullptr
        );
        if (created != pdPASS) {
            workerRunning.store(false);
            Serial.println("BambuService: Failed to start background worker task.");
        }
    }

    String ipToSave;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        if (dataDirty) {
            *data = sharedData;
            dataDirty = false;
        }
        if (hasVerifiedIp) {
            ipToSave = verifiedDiscoveredIp;
            hasVerifiedIp = false;
        }
        xSemaphoreGive(stateMutex);
    }

    if (ipToSave.length() > 0 && config->bambu_ip != ipToSave) {
        config->bambu_ip = ipToSave;
        extern ConfigManager configManager;
        configManager.saveConfig(*config);
        Serial.println("BambuService: Verified printer telemetry; saved discovered IP to NVS (" + ipToSave + ").");
        syncConfigSnapshot();
    }
}

void BambuService::resetWorkerData() {
    workerData.status = "SYNCING";
    workerData.last_success_ms = 0;
    workerData.progress = 0;
    workerData.time_left = 0;
    workerData.nozzle_temp = 0.0f;
    workerData.nozzle_target = 0.0f;
    workerData.bed_temp = 0.0f;
    workerData.bed_target = 0.0f;
    workerData.layer = 0;
    workerData.total_layers = 0;
    workerData.file_name = "None";
    workerData.fan_part = 0;
    workerData.fan_aux = 0;
    publishWorkerData();
}

void BambuService::publishWorkerData() {
    if (!stateMutex) return;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (workerVersion != configVersion.load()) {
            xSemaphoreGive(stateMutex);
            return;
        }
        sharedData = workerData;
        dataDirty = true;
        if (activeIpWasDiscovered && workerData.status != "SYNCING" && workerData.status.length() > 0 && activeIp.length() > 0) {
            verifiedDiscoveredIp = activeIp;
            hasVerifiedIp = true;
            activeIpWasDiscovered = false;
        }
        xSemaphoreGive(stateMutex);
    }
}

bool BambuService::scanSubnet(const String& skipIp, uint32_t expectedVersion, String& foundIp) {
    if (WiFi.status() != WL_CONNECTED) return false;
    String localIp = WiFi.localIP().toString();
    if (localIp == "0.0.0.0" || localIp == "(IP unset)") return false;
    int lastDot = localIp.lastIndexOf('.');
    if (lastDot <= 0) return false;

    String baseIp = localIp.substring(0, lastDot + 1);
    Serial.println("BambuService: Scanning subnet " + baseIp + "x for port 8883...");

    for (int i = 1; i <= 254; i++) {
        if (configVersion.load() != expectedVersion || WiFi.status() != WL_CONNECTED) {
            return false;
        }

        String testIp = baseIp + String(i);
        if (skipIp.length() > 0 && testIp == skipIp) {
            continue;
        }

        WiFiClient probeClient;
        if (probeClient.connect(testIp.c_str(), BAMBU_MQTT_PORT, BAMBU_PROBE_SCAN_MS)) {
            probeClient.stop();
            foundIp = testIp;
            Serial.println("BambuService: Candidate port 8883 found at " + testIp);
            return true;
        }

        vTaskDelay(pdMS_TO_TICKS(BAMBU_SCAN_YIELD_MS));
    }

    Serial.println("BambuService: Subnet scan complete. Printer not found.");
    return false;
}

bool BambuService::requestReport(const String& sn, bool retry) {
    const String base = "device/" + sn;
    const String topic = base + "/report";
    const String request = base + "/request";
    const auto result = session.start(client, topic.c_str(), request.c_str(), millis(), retry);
    if (result != BambuSession::Result::Sent) {
        lastError = result == BambuSession::Result::SubscribeFailed ? "subscribe" : "publish";
        phase = "retry";
        client.disconnect();
        return false;
    }
    phase = retry ? "request_again" : "wait_report";
    return true;
}

void BambuService::workerTask(void* parameter) {
    BambuService* svc = static_cast<BambuService*>(parameter);
    uint32_t& appliedVersion = svc->workerVersion;
    appliedVersion = 0;
    bool localEnabled = false;
    String localSn;
    String localCode;
    String localDeviceId;
    String skipIp;
    int consecutiveFails = 0;
    unsigned long backoffMs = BAMBU_BASE_RECONNECT_MS;
    unsigned long nextAttemptAt = 0;

    while (true) {
        uint32_t curVersion = svc->configVersion.load();
        if (curVersion != appliedVersion) {
            if (xSemaphoreTake(svc->stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                localEnabled = svc->cfgEnabled;
                svc->activeIp = svc->cfgIp;
                svc->activeIpWasDiscovered = false;
                if (localSn != svc->cfgSn || !localEnabled) svc->workerData = BambuData{};
                localSn = svc->cfgSn;
                localCode = svc->cfgCode;
                localDeviceId = svc->cfgDeviceId;
                appliedVersion = curVersion;
                xSemaphoreGive(svc->stateMutex);
            }
            if (svc->client.connected()) {
                svc->client.disconnect();
            }
            svc->espClient.stop();
            svc->tlsActive.store(false);
            skipIp = "";
            consecutiveFails = 0;
            backoffMs = BAMBU_BASE_RECONNECT_MS;
            nextAttemptAt = 0;
            svc->lastMessageTime = 0;

            if (!localEnabled) {
                if (svc->mqttBufferAllocated && svc->client.setBufferSize(BAMBU_IDLE_BUFFER_SIZE)) {
                    svc->mqttBufferAllocated = false;
                }
                break;
            }
        }

        if (svc->syncPauseRequested.load()) {
            if (svc->tlsActive.load() || svc->client.connected()) {
                if (svc->client.connected()) {
                    svc->client.disconnect();
                }
                svc->espClient.stop();
                svc->tlsActive.store(false);
            }
            svc->phase = "sync_pause";
            nextAttemptAt = 0;
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        if (WiFi.status() != WL_CONNECTED) {
            svc->phase = "wifi";
            if (svc->client.connected()) {
                svc->client.disconnect();
            }
            svc->espClient.stop();
            svc->tlsActive.store(false);
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }

        if (svc->client.connected()) {
            // PubSubClient 2.8 обрабатывает максимум один пакет за loop().
            // Подписка QoS 0. Тело берём из Stream, callback получил бы обрезок.
            svc->report.bytes = 0;
            if (svc->client.loop() && svc->report.bytes) {
                svc->consumeReport();
                BackgroundNetwork::sampleStack(BackgroundNetwork::bambuStack);
            }

            if (svc->session.retryDue(millis()) && !svc->requestReport(localSn, true)) {
                svc->espClient.stop();
                svc->tlsActive.store(false);
                nextAttemptAt = millis() + 3000;
                continue;
            }
            if (svc->session.timedOut(millis())) {
                svc->phase = "retry";
                svc->lastError = "no_status";
                svc->resetWorkerData();
                svc->client.disconnect();
                svc->espClient.stop();
                svc->tlsActive.store(false);
                svc->lastMessageTime = 0;
                nextAttemptAt = millis() + 3000;
            } else if (svc->workerData.status != "SYNCING" && svc->lastMessageTime > 0 &&
                       (millis() - svc->lastMessageTime > BAMBU_DATA_TIMEOUT_MS)) {
                svc->phase = "retry";
                svc->lastError = "stale";
                svc->resetWorkerData();
                svc->client.disconnect();
                svc->espClient.stop();
                svc->tlsActive.store(false);
                svc->lastMessageTime = 0;
                nextAttemptAt = millis() + 3000;
            }

            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        if (nextAttemptAt != 0 && static_cast<long>(millis() - nextAttemptAt) < 0) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (svc->activeIp.length() == 0) {
            svc->phase = "discovery";
            String found;
            if (svc->scanSubnet(skipIp, appliedVersion, found)) {
                svc->activeIp = found;
                svc->activeIpWasDiscovered = true;
                consecutiveFails = 0;
                nextAttemptAt = millis() + 500;
            } else {
                nextAttemptAt = millis() + backoffMs;
                backoffMs = min(backoffMs * 2, BAMBU_MAX_RECONNECT_MS);
            }
            continue;
        }

        svc->phase = "buffer";
        if (!svc->report.input) {
            svc->report.input.reset(new (std::nothrow) BambuReport);
            if (!svc->report.input) {
                nextAttemptAt = millis() + backoffMs;
                continue;
            }
        }
        if (!svc->mqttBufferAllocated) {
            if (!svc->client.setBufferSize(BAMBU_BUFFER_SIZE)) {
                Serial.println("BambuService: Failed to allocate MQTT buffer.");
                nextAttemptAt = millis() + backoffMs;
                backoffMs = min(backoffMs * 2, BAMBU_MAX_RECONNECT_MS);
                continue;
            }
            svc->mqttBufferAllocated = true;
        }

        Serial.println("BambuService: Connecting TLS/MQTT to " + svc->activeIp + "...");
        svc->client.setServer(svc->activeIp.c_str(), BAMBU_MQTT_PORT);
        String clientId = "Tinytosh-" + (localDeviceId.length() > 0 ? localDeviceId : String((uint32_t)ESP.getEfuseMac(), HEX));

        bool connected = false;
        svc->phase = "wait_network";
        {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            // Пока завершался запрос к API, настройки могли измениться.
            if (svc->configVersion.load() != appliedVersion || svc->syncPauseRequested.load()) continue;
            // Подключаем TLS один раз. PubSubClient использует готовый канал.
            const uint32_t started = millis();
            ++svc->attempts;
            svc->phase = "tls";
            svc->tlsActive.store(true);
            if (svc->espClient.connect(svc->activeIp.c_str(), BAMBU_MQTT_PORT, 5000)) {
                svc->phase = "mqtt";
                connected = svc->client.connect(clientId.c_str(), "bblp", localCode.c_str());
                svc->mqttResult = svc->client.state();
                if (!connected) svc->lastError = "mqtt";
            } else {
                svc->lastError = "tls";
            }
            if (!connected) {
                svc->espClient.stop();
                svc->tlsActive.store(false);
            }
            svc->connectMs = millis() - started;
        }
        BackgroundNetwork::sampleStack(BackgroundNetwork::bambuStack);
        if (connected) {
            Serial.println("BambuService: Connected!");
            consecutiveFails = 0;
            backoffMs = BAMBU_BASE_RECONNECT_MS;
            svc->lastMessageTime = millis();

            if (!svc->requestReport(localSn, false)) {
                svc->espClient.stop();
                svc->tlsActive.store(false);
                nextAttemptAt = millis() + 3000;
            }
        } else {
            svc->espClient.stop();
            svc->tlsActive.store(false);
            svc->phase = "retry";
            consecutiveFails++;
            Serial.printf("BambuService: TLS/MQTT connect failed, rc=%d (attempt %d)\n", svc->client.state(), consecutiveFails);
            if (consecutiveFails >= BAMBU_MAX_CONNECT_FAILS) {
                skipIp = svc->activeIp;
                consecutiveFails = 0;
                String found;
                if (svc->scanSubnet(skipIp, appliedVersion, found)) {
                    svc->activeIp = found;
                    svc->activeIpWasDiscovered = true;
                    nextAttemptAt = millis() + 500;
                    continue;
                }
            }
            nextAttemptAt = millis() + backoffMs;
            backoffMs = min(backoffMs * 2, BAMBU_MAX_RECONNECT_MS);
        }
    }

    svc->espClient.stop();
    svc->tlsActive.store(false);
    svc->phase = "off";
    svc->report.input.reset();
    svc->workerRunning.store(false);
    vTaskDelete(NULL);
}

void BambuService::consumeReport() {
    if (report.bytes > maxPayload.load()) maxPayload.store(report.bytes);
    if (!report.input->complete()) {
        lastError = "report";
        ++reportErrors;
        return;
    }
    // Нулевое копирование. Строки сохраняются в workerData до следующего loop().
    StaticJsonDocument<JSON_OBJECT_SIZE(12)> doc;
    if (deserializeJson(doc, report.input->data())) {
        lastError = "report";
        ++reportErrors;
        return;
    }

    // Non-print keepalive frames only extend active sessions, not SYNCING timeout
    if (workerData.status != "SYNCING") {
        lastMessageTime = millis();
    }

    if (report.input->hasPrint()) {
        ++reports;
        lastMessageTime = millis();
        JsonObject printData = doc.as<JsonObject>();

        lastReportAt = lastMessageTime;
        workerData.last_success_ms = lastMessageTime;
        if (!printData["gcode_state"].isNull()) {
            workerData.status = printData["gcode_state"].as<String>();
            if (workerData.status.length() && workerData.status != "SYNCING") {
                session.received();
                phase = "online";
                lastError = "none";
            }
        }
        if (!printData["mc_percent"].isNull()) workerData.progress = printData["mc_percent"].as<int>();
        if (!printData["mc_remaining_time"].isNull()) workerData.time_left = printData["mc_remaining_time"].as<int>();

        if (!printData["nozzle_temper"].isNull()) workerData.nozzle_temp = printData["nozzle_temper"].as<float>();
        if (!printData["nozzle_target_temper"].isNull()) workerData.nozzle_target = printData["nozzle_target_temper"].as<float>();
        if (!printData["bed_temper"].isNull()) workerData.bed_temp = printData["bed_temper"].as<float>();
        if (!printData["bed_target_temper"].isNull()) workerData.bed_target = printData["bed_target_temper"].as<float>();

        if (!printData["layer_num"].isNull()) workerData.layer = printData["layer_num"].as<int>();
        if (!printData["total_layer_num"].isNull()) workerData.total_layers = printData["total_layer_num"].as<int>();
        if (!printData["subtask_name"].isNull()) workerData.file_name = printData["subtask_name"].as<String>();

        if (!printData["cooling_fan_speed"].isNull()) {
            workerData.fan_part = map(printData["cooling_fan_speed"].as<int>(), 0, 15, 0, 100);
        }
        if (!printData["big_fan1_speed"].isNull()) {
            workerData.fan_aux = map(printData["big_fan1_speed"].as<int>(), 0, 15, 0, 100);
        }

        publishWorkerData();
    }
}
