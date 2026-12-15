#ifndef BAMBU_SERVICE_H
#define BAMBU_SERVICE_H

#include <atomic>
#include <memory>
#include "BambuReport.h"
#include "BambuSession.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>

#include "structs.h"

class BambuService {
public:
    BambuService();
    void begin(Config* config, BambuData* data);
    void loop();
    void onConfigChanged();
    void pauseTlsForSync(uint32_t maxWaitMs = 4000);
    void resumeTlsAfterSync();
    uint32_t printerGeneration() const { return printerEpoch; }

    std::atomic<uint32_t> reports{0}, reportErrors{0}, maxPayload{0};
    std::atomic<const char*> phase{"off"}, lastError{"none"};
    std::atomic<uint32_t> attempts{0}, connectMs{0}, lastReportAt{0};
    std::atomic<int> mqttResult{0};
private:
    BambuSession session;
    bool requestReport(const String& sn, bool retry);
    struct ReportStream final : Stream {
        std::unique_ptr<BambuReport> input;
        uint32_t bytes = 0;

        size_t write(uint8_t value) override {
            if (!input) return 0;
            if (!bytes) input->reset();
            ++bytes;
            input->push(static_cast<char>(value));
            return 1;
        }
        int available() override { return 0; }
        int read() override { return -1; }
        int peek() override { return -1; }
        void flush() override {}
    } report;

    static const int BAMBU_MQTT_PORT = 8883;
    // В буфере остаются служебные пакеты и начало PUBLISH. Всё тело
    // поступает в ReportStream, включая байты за пределами этого буфера.
    static const uint16_t BAMBU_BUFFER_SIZE = 512;
    static const uint16_t BAMBU_IDLE_BUFFER_SIZE = 256;
    static const int BAMBU_TLS_TIMEOUT_SEC = 5;
    static const unsigned long BAMBU_BASE_RECONNECT_MS = 30000;
    static const unsigned long BAMBU_MAX_RECONNECT_MS = 120000;
    static const unsigned long BAMBU_DATA_TIMEOUT_MS = 60000;
    static const int BAMBU_PROBE_SCAN_MS = 250;
    static const int BAMBU_SCAN_YIELD_MS = 10;
    static const int BAMBU_MAX_CONNECT_FAILS = 3;
    static const uint32_t BAMBU_WORKER_STACK_SIZE = 8192;

    // При ожидании CONNACK PubSubClient 2.8 опрашивает available() без паузы.
    struct PrinterClient final : WiFiClientSecure {
        int available() override {
            const int count = WiFiClientSecure::available();
            if (count <= 0) vTaskDelay(1);
            return count;
        }
    } espClient;
    PubSubClient client;
    Config* config;
    BambuData* data;

    SemaphoreHandle_t stateMutex;
    std::atomic<bool> workerRunning;
    std::atomic<bool> syncPauseRequested{false};
    std::atomic<bool> tlsActive{false};
    std::atomic<uint32_t> configVersion;

    // Обновляется и читается только в основном цикле.
    uint32_t printerEpoch = 0;

    // Config snapshot shared with worker (protected by stateMutex)
    bool cfgEnabled;
    String cfgIp;
    String cfgSn;
    String cfgCode;
    String cfgDeviceId;

    // Telemetry snapshot produced by worker (protected by stateMutex)
    BambuData sharedData;
    bool dataDirty;
    String verifiedDiscoveredIp;
    bool hasVerifiedIp;

    // Worker-only state (accessed exclusively by workerTask)
    uint32_t workerVersion = 0;
    unsigned long lastMessageTime;
    bool mqttBufferAllocated;
    bool activeIpWasDiscovered;
    String activeIp;
    BambuData workerData;

    static void workerTask(void* parameter);

    void syncConfigSnapshot();
    void consumeReport();
    void publishWorkerData();
    void resetWorkerData();
    bool scanSubnet(const String& skipIp, uint32_t expectedVersion, String& foundIp);
};

#endif
