#include "TimeService.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <time.h>

#include "DisplayI18n.h"
#include "LocationResponse.h"
#include "zones.h"

TimeService::TimeService() {}

bool TimeService::fetchLocationData(Config& config) {
  if (!config.auto_detect) {
    Serial.println("TimeService: Auto-detect is off. Skipping location API.");
    return true;
  }

  Serial.println("TimeService: Fetching location from ipwho.is -> " + String(LOCATION_API_URL));

  String payload;
  bool gotResponse = false;
  for (int attempt = 1; attempt <= 2; attempt++) {
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("TimeService: WiFi not connected; waiting before location lookup...");
      delay(1000);
    }

    HTTPClient http;
    http.setReuse(false);
    if (!http.begin(LOCATION_API_URL)) {
      Serial.println("TimeService: Could not initialize location request; keeping previous location.");
      http.end();
      return false;
    }
    http.setConnectTimeout(5000);
    http.setTimeout(8000);
    const int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      payload = http.getString();
      http.end();
      gotResponse = true;
      break;
    }

    if (httpCode < 0) {
      Serial.printf("TimeService: ipwho.is attempt %d failed: %d (%s)\n",
                    attempt, httpCode, HTTPClient::errorToString(httpCode).c_str());
    } else {
      Serial.printf("TimeService: ipwho.is attempt %d HTTP %d\n", attempt, httpCode);
    }
    http.end();
    if (attempt < 2) delay(1500);
  }

  if (!gotResponse) {
    Serial.println("TimeService: Keeping previous location after failed attempts.");
    return false;
  }

  // Keep only the fields needed by the device, regardless of the full API size.
  StaticJsonDocument<256> filter;
  filter["success"] = true;
  filter["message"] = true;
  filter["latitude"] = true;
  filter["longitude"] = true;
  filter["timezone"]["id"] = true;
  filter["city"] = true;
  filter["country"] = true;
  filter["country_code"] = true;
  DynamicJsonDocument doc(1024);
  const DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (error) {
    Serial.printf("TimeService: Location JSON parsing failed: %s; keeping previous location.\n", error.c_str());
    return false;
  }

  LocationResponse location;
  const char* validationError = readLocationResponse(doc.as<JsonVariantConst>(), location);
  if (validationError) {
    Serial.printf("TimeService: Invalid location: %s (API message: %s); keeping previous location.\n",
                  validationError, doc["message"] | "none");
    return false;
  }

  config.latitude = location.latitude;
  config.longitude = location.longitude;
  config.timezone = location.timezone;
  config.city = location.city;
  config.country = location.country;
  config.country_code = location.country_code;
  Serial.printf("TimeService: Success! Location: %s, %s (%s) - Lat: %.4f, Lon: %.4f, TZ: %s\n",
                config.city.c_str(), config.country.c_str(), config.country_code.c_str(),
                config.latitude, config.longitude, config.timezone.c_str());
  return true;
}

String TimeService::lookupPosixTimezone(const String& ianaTimezone) {
  String needle = "\"" + ianaTimezone + "\":";
  const char* match = strstr(POSIX_TIMEZONE_MAP, needle.c_str());
  if (match) {
    const char* valueStart = match + needle.length();
    while (*valueStart == ' ' || *valueStart == '\t') valueStart++;
    if (*valueStart == '"') {
      valueStart++;
      const char* valueEnd = strchr(valueStart, '"');
      if (valueEnd) {
        String timezone;
        timezone.reserve(valueEnd - valueStart);
        for (const char* p = valueStart; p < valueEnd; p++) timezone += *p;
        return timezone;
      }
    }
  }
  return "GMT0";
}

void TimeService::syncNTP(const String& ianaTimezone) {
  String posixTimezone = lookupPosixTimezone(ianaTimezone);
  
  Serial.printf("TimeService: Configuring NTP with POSIX rule: %s\n", posixTimezone.c_str()); 
  configTime(gmtOffset_sec, daylightOffset_sec, NTP_SERVER, NTP_SERVER_2, NTP_SERVER_3);
  
  setenv("TZ", posixTimezone.c_str(), 1); 
  tzset(); 
  
  Serial.println("TimeService: Waiting for NTP time sync..."); 
  time_t now = 0;
  int retryCount = 0;
  while (now < 1672531200L && retryCount < 30) { 
    delay(500);
    now = time(nullptr);
    retryCount++;
  }

  if (now > 1672531200L) { 
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    
    char timeStr[64];
    strftime(timeStr, sizeof(timeStr), "%a %b %d %H:%M:%S %Y", &timeinfo);
    
    Serial.printf("TimeService: Success! Time synced: %s\n", timeStr);
  } else {
    Serial.println("TimeService: NTP time sync failed or timed out.");
  }
}

bool TimeService::tryGetLocalTime(struct tm& timeinfo) {
  const time_t now = time(nullptr);
  return localtime_r(&now, &timeinfo) && timeinfo.tm_year > 2016 - 1900;
}

String TimeService::getCurrentTimeShort(String format) {
    struct tm timeinfo;
    if (!tryGetLocalTime(timeinfo)) return "--:--";
    
    char time_str[12];
    if (format == "12") {
        strftime(time_str, sizeof(time_str), "%I:%M", &timeinfo);
    } else {
        strftime(time_str, sizeof(time_str), "%H:%M", &timeinfo);
    }
    return String(time_str);
}

String TimeService::getCurrentTime(String format) {
    struct tm timeinfo;
    if (!tryGetLocalTime(timeinfo)) return "N/A";
    
    char time_str[24];
    if (format == "12") {
        strftime(time_str, sizeof(time_str), "%I:%M %d %b", &timeinfo);
    } else {
        strftime(time_str, sizeof(time_str), "%H:%M %d %b", &timeinfo);
    }
    return String(time_str);
}

String TimeService::getFullDate(const String& lang) {
  bool ru = DisplayI18n::isRussian(lang.c_str());
  struct tm timeinfo;
  if (!tryGetLocalTime(timeinfo)) return DisplayI18n::text(DisplayI18n::TextKey::NoDate, ru);
  return String(DisplayI18n::formatFullDate(timeinfo, ru).c_str());
}

String TimeService::formatMinsFromMidnight(int mins, String format, bool show_ampm) {
  if (mins == -1) return "--:--";
  int h = mins / 60;
  int m = mins % 60;
  char buf[12];
  
  if (format == "24") {
    snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
  } else {
    int displayH = h % 12;
    if (displayH == 0) displayH = 12;
    
    if (show_ampm) {
      const char* ampm = (h >= 12) ? "PM" : "AM";
      snprintf(buf, sizeof(buf), "%02d:%02d %s", displayH, m, ampm);
    } else {
      snprintf(buf, sizeof(buf), "%02d:%02d", displayH, m);
    }
  }
  return String(buf);
}

String TimeService::formatDurationMins(int mins) {
  if (mins == -1) return "--";
  char buf[12];
  snprintf(buf, sizeof(buf), "%dh %dm", mins / 60, mins % 60);
  return String(buf);
}

int TimeService::parseTimeToMinsFromMidnight(String apiTime, String format) {
  if (format == "24") {
    int colonIdx = apiTime.indexOf(':');
    if (colonIdx <= 0 || colonIdx + 1 >= (int)apiTime.length()) return -1;
    int secondColon = apiTime.indexOf(':', colonIdx + 1);
    String hourStr = apiTime.substring(0, colonIdx);
    String minStr = (secondColon != -1) ? apiTime.substring(colonIdx + 1, secondColon) : apiTime.substring(colonIdx + 1);
    int hour = hourStr.toInt();
    int minute = minStr.toInt();
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return -1;
    return hour * 60 + minute;
  } else if (format == "12") {
    if (apiTime.length() < 8) return -1; 
    int spaceIdx = apiTime.indexOf(' ');
    if (spaceIdx == -1) return -1;
    String timePart = apiTime.substring(0, spaceIdx);
    String ampm = apiTime.substring(spaceIdx + 1);
    ampm.toUpperCase();
    
    int firstColon = timePart.indexOf(':');
    int secondColon = timePart.indexOf(':', firstColon + 1);
    if (firstColon == -1 || secondColon == -1) return -1;
    
    int hour = timePart.substring(0, firstColon).toInt();
    int minute = timePart.substring(firstColon + 1, secondColon).toInt();
    
    if (ampm == "PM" && hour < 12) hour += 12;
    if (ampm == "AM" && hour == 12) hour = 0;
    
    return hour * 60 + minute;
  }
  
  return -1;
}

int TimeService::parseDurationToMins(String apiDuration) {
  int firstColon = apiDuration.indexOf(':');
  int secondColon = apiDuration.indexOf(':', firstColon + 1);
  if (firstColon == -1 || secondColon == -1) return -1;

  int hour = apiDuration.substring(0, firstColon).toInt();
  int minute = apiDuration.substring(firstColon + 1, secondColon).toInt();

  return hour * 60 + minute;
}

bool TimeService::isTimeInWindow(int currentMins, const String& startStr, const String& endStr) {
  int startMins = parseTimeToMinsFromMidnight(startStr, "24");
  int endMins = parseTimeToMinsFromMidnight(endStr, "24");
  if (startMins < 0 || endMins < 0 || startMins == endMins) return false;

  if (startMins < endMins) return (currentMins >= startMins && currentMins < endMins);
  else return (currentMins >= startMins || currentMins < endMins);
}

int TimeService::getActiveNightAction(const Config& config) {
  if (!config.night_mode) return -1;

  struct tm timeinfo;
  if (!tryGetLocalTime(timeinfo)) return -1;
  int currentMins = timeinfo.tm_hour * 60 + timeinfo.tm_min;

  if (config.night_action == 3) {
    if (isTimeInWindow(currentMins, config.night_start, config.night_end)) return 2;
    if (isTimeInWindow(currentMins, config.night_dim_start, config.night_end)) return 1;
    return -1;
  }

  if (isTimeInWindow(currentMins, config.night_start, config.night_end)) {
    return config.night_action;
  }

  return -1;
}
