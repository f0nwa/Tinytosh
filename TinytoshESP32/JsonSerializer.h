#ifndef JSON_SERIALIZER_H
#define JSON_SERIALIZER_H

#include <ArduinoJson.h>
#include "structs.h"

class JsonSerializer {
public:
    static String buildAppStateJson(const AppState& state);
    static String buildStatusJson(const AppState& state);
    static String buildConfigJson(const Config& config);
    static bool parseConfig(const char* jsonString, Config& config);
    static bool parseConfigObject(JsonObject doc, Config& config);
    static bool parseConfig(const char* jsonString, AppState& state);
    static bool parseConfigObject(JsonObject doc, AppState& state);

private:
    static bool parseConfigObjectInternal(JsonObject doc, Config& config, AppState* state);
    static void populateConfigDoc(const Config& config, JsonObject configObj);
    static void populateStatusDoc(const AppState& state, JsonObject status);
};

#endif