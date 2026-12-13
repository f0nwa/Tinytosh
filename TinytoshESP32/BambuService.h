#ifndef BAMBU_SERVICE_H
#define BAMBU_SERVICE_H

#include <atomic>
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

private:
    static const int BAMBU_MQTT_PORT = 8883;
    static const uint16_t BAMBU_BUFFER_SIZE = 16384;
    static const uint16_t BAMBU_IDLE_BUFFER_SIZE = 256;
    static const int BAMBU_TLS_TIMEOUT_SEC = 5;
    static const unsigned long BAMBU_BASE_RECONNECT_MS = 30000;
    static const unsigned long BAMBU_MAX_RECONNECT_MS = 120000;
    static const unsigned long BAMBU_DATA_TIMEOUT_MS = 60000;
    static const unsigned long BAMBU_SYNCING_TIMEOUT_MS = 30000;
    static const int BAMBU_PROBE_KNOWN_IP_MS = 1000;
    static const int BAMBU_PROBE_SCAN_MS = 250;
    static const int BAMBU_JSON_DOC_SIZE = 1024;
    static const int BAMBU_SCAN_YIELD_MS = 10;
    static const int BAMBU_MAX_CONNECT_FAILS = 3;
    static const uint32_t BAMBU_WORKER_STACK_SIZE = 8192;

    WiFiClientSecure espClient;
    PubSubClient client;
    Config* config;
    BambuData* data;

    SemaphoreHandle_t stateMutex;
    std::atomic<bool> workerRunning;
    std::atomic<uint32_t> configVersion;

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
    unsigned long lastMessageTime;
    bool mqttBufferAllocated;
    bool activeIpWasDiscovered;
    String activeIp;
    BambuData workerData;

    static BambuService* instance;
    static void mqttCallbackStatic(char* topic, byte* payload, unsigned int length);
    static void workerTask(void* parameter);

    void syncConfigSnapshot();
    void mqttCallback(char* topic, byte* payload, unsigned int length);
    void publishWorkerData();
    void resetWorkerData();
    bool scanSubnet(const String& skipIp, uint32_t expectedVersion, String& foundIp);
};

#endif
