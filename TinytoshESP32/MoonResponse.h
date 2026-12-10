#ifndef MOON_RESPONSE_H
#define MOON_RESPONSE_H

#include <ArduinoJson.h>
#include <cstring>

struct MoonResponse {
  const char* phase;
  int illumination;
  int riseMinutes;
  int setMinutes;
};

inline bool readMoonEventMinutes(JsonVariantConst event, int& minutes) {
  if (event.isNull()) {
    minutes = -1;
    return true;
  }
  // The API already expresses the event in the time zone requested by the device.
  const char* timestamp = event.as<const char*>();
  constexpr char digits[] = "0123456789";
  if (!timestamp || std::strlen(timestamp) < 19 || timestamp[10] != 'T' ||
      timestamp[13] != ':' || timestamp[16] != ':' ||
      std::strspn(timestamp + 11, digits) != 2 || std::strspn(timestamp + 14, digits) != 2) {
    return false;
  }

  const int hour = (timestamp[11] - '0') * 10 + (timestamp[12] - '0');
  const int minute = (timestamp[14] - '0') * 10 + (timestamp[15] - '0');
  if (hour > 23 || minute > 59) return false;

  minutes = hour * 60 + minute;
  return true;
}

inline bool readMoonResponse(const char* payload, MoonResponse& result) {
  StaticJsonDocument<128> filter;
  filter["moon_phase"] = true;
  filter["moon_illumination"] = true;
  filter["moonrise"] = true;
  filter["moonset"] = true;
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, payload, DeserializationOption::Filter(filter))) return false;

  const JsonObjectConst response = doc.as<JsonObjectConst>();
  const char* phase = response["moon_phase"].as<const char*>();
  const JsonVariantConst illumination = response["moon_illumination"];
  if (!phase || !illumination.is<float>() ||
      !response.containsKey("moonrise") || !response.containsKey("moonset")) {
    return false;
  }

  const float percent = illumination.as<float>();
  if (!(percent >= 0.0f && percent <= 100.0f)) return false;

  // The display uses these names to choose the illuminated side of the Moon.
  static constexpr const char* phases[] = {
    "New Moon", "Waxing Crescent", "First Quarter", "Waxing Gibbous",
    "Full Moon", "Waning Gibbous", "Last Quarter", "Waning Crescent"
  };
  for (const char* name : phases) {
    if (std::strcmp(name, phase) != 0) continue;

    int riseMinutes;
    int setMinutes;
    if (!readMoonEventMinutes(response["moonrise"], riseMinutes) ||
        !readMoonEventMinutes(response["moonset"], setMinutes)) {
      return false;
    }

    result = {name, static_cast<int>(percent + 0.5f), riseMinutes, setMinutes};
    return true;
  }
  return false;
}

#endif
