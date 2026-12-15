#ifndef CONFIG_IMPORT_H
#define CONFIG_IMPORT_H

#include <ArduinoJson.h>
#include <stddef.h>

namespace ConfigImport {

static constexpr size_t MIN_BODY_BYTES = 2;
static constexpr size_t MAX_BODY_BYTES = 8192;
// Zero-copy deserialization stores pointers into the mutable request buffer,
// so the JSON document only needs space for DOM nodes (no string copies).
static constexpr size_t IMPORT_DOC_CAPACITY = 5120;

enum class ExtractStatus {
    Ok,
    InvalidSize,
    InvalidJson,
    NoKnownSection,
};

inline bool isValidBodySize(size_t length) {
    return length >= MIN_BODY_BYTES && length <= MAX_BODY_BYTES;
}

inline const char* const* knownConfigSections(size_t& count) {
    static const char* const kSections[] = {
        "hardware", "general", "theme", "night", "screens", "calendar",
        "weather", "aqi", "daylight", "moon", "iss", "flight",
        "population", "stocks", "crypto", "currency", "printer"
    };
    count = sizeof(kSections) / sizeof(kSections[0]);
    return kSections;
}

inline bool hasKnownConfigSection(JsonObjectConst cfgObj) {
    size_t count = 0;
    const char* const* sections = knownConfigSections(count);
    for (size_t i = 0; i < count; i++) {
        if (cfgObj.containsKey(sections[i]) && cfgObj[sections[i]].is<JsonObjectConst>()) {
            return true;
        }
    }
    return false;
}

inline ExtractStatus extractConfigObject(
    char* mutableJson,
    size_t length,
    DynamicJsonDocument& doc,
    JsonObject& outConfig
) {
    outConfig = JsonObject();
    if (!mutableJson || !isValidBodySize(length)) {
        return ExtractStatus::InvalidSize;
    }

    // Filter out non-config top-level keys (such as "status" in /update dumps)
    // so wrapped backups do not inflate the JSON DOM in RAM.
    StaticJsonDocument<768> filter;
    filter["config"] = true;
    size_t count = 0;
    const char* const* sections = knownConfigSections(count);
    for (size_t i = 0; i < count; i++) {
        filter[sections[i]] = true;
    }

    DeserializationError err =
        deserializeJson(doc, mutableJson, length, DeserializationOption::Filter(filter));
    if (err || !doc.is<JsonObject>()) {
        return ExtractStatus::InvalidJson;
    }

    JsonObject cfgObj = doc.as<JsonObject>();
    if (doc.containsKey("config") && doc["config"].is<JsonObject>()) {
        cfgObj = doc["config"].as<JsonObject>();
    }

    if (!hasKnownConfigSection(cfgObj)) {
        return ExtractStatus::NoKnownSection;
    }

    outConfig = cfgObj;
    return ExtractStatus::Ok;
}

}  // namespace ConfigImport

#endif
