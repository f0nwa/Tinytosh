#include "DaylightService.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <time.h>

#include "DaylightRequest.h"
#include "TimeService.h"

DaylightService::DaylightService() {}

bool DaylightService::fetchDaylight(const Config& config, DaylightData& data) {
  struct tm requestTime = {};
  if (!TimeService::tryGetLocalTime(requestTime)) {
    Serial.println("DaylightService: Local time not available yet.");
    return false;
  }

  HTTPClient http;
  std::string urlStd = DaylightRequest::buildDaylightUrl(
      DAYLIGHT_API_BASE,
      config.latitude,
      config.longitude,
      requestTime,
      config.timezone.c_str());
  String url(urlStd.c_str());
  
  Serial.println("DaylightService: Fetching daylight data from Sunrise-Sunset -> " + url);
  
  http.setReuse(false);
  http.begin(url);
  http.setConnectTimeout(5000); 
  http.setTimeout(5000);
  int httpCode = http.GET();

  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(1024); 
    DeserializationError error = deserializeJson(doc, payload);

    if (!error && doc["status"] == "OK" && doc["results"].is<JsonObject>()) {
      JsonObject results = doc["results"];
      int sunriseMins = TimeService::parseTimeToMinsFromMidnight(results["sunrise"] | "");
      int sunsetMins = TimeService::parseTimeToMinsFromMidnight(results["sunset"] | "");
      int noonMins = TimeService::parseTimeToMinsFromMidnight(results["solar_noon"] | "");
      int lengthMins = TimeService::parseDurationToMins(results["day_length"] | "");

      if (sunriseMins >= 0 && sunsetMins >= 0) {
        data.sunrise_mins = sunriseMins;
        data.sunset_mins = sunsetMins;
        data.noon_mins = noonMins;
        data.length_mins = lengthMins;
        data.last_fetch_yday = requestTime.tm_yday;

        Serial.printf(
          "DaylightService: Success! Sunrise: %d m, Sunset: %d m, Noon: %d m, Length: %d m\n", 
          data.sunrise_mins, data.sunset_mins, data.noon_mins, data.length_mins
        );

        http.end();
        return true;
      }
    } 
  } 
  http.end();
  return false;
}