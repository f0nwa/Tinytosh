#ifndef PC_MONITOR_SERVICE_H
#define PC_MONITOR_SERVICE_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "structs.h"

class PcMonitorService {
public:
    void begin();
    bool handleSerial(AppState &state);
    static void requestUsbReconnect();
    static void tickUsbReconnect();
    static void reconnectUsb();

private:
    static const unsigned long DATA_TIMEOUT_MS = 3000;
    static const unsigned long WIFI_DATA_TIMEOUT_MS = 10000;
    static const unsigned long USB_RECONNECT_DETACH_MS = 500;
    static const int USB_RX_BUFFER_SIZE = 2048;
    static const int USB_TX_BUFFER_SIZE = 8192;
    static const int MAX_LINE_BYTES = 4096;
    static const int MAX_BYTES_PER_TICK = 1024;

    char serialBuffer[MAX_LINE_BYTES];
    int bufferIndex = 0;
    bool lineOverflow = false;

    static void parseJson(const char* jsonString, AppState &state);
    bool processLine(const char* line, AppState &state);
};

#endif
