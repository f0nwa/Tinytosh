#include "MoonService.h"

#include <HTTPClient.h>
#include <time.h>

#include "MoonResponse.h"

MoonService::MoonService() {}

bool MoonService::fetchMoon(const Config& config, MoonData& data) {
  const time_t now = time(nullptr);
  struct tm timeinfo;
  if (!localtime_r(&now, &timeinfo)) return false;

  char dateBuf[16];
  strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &timeinfo);

  String timezone = config.timezone.isEmpty() ? String("Etc/UTC") : config.timezone;
  timezone.replace("+", "%2B");  // IANA names such as Etc/GMT+5 contain a plus sign.
  const String url = String(MOON_API_BASE) + "?date=" + dateBuf +
      "&lat=" + String(config.latitude, 4) + "&lng=" + String(config.longitude, 4) +
      "&tz=" + timezone;

  Serial.println("MoonService: Fetching moon data from Sunrise-Sunset.org -> " + url);

  HTTPClient http;
  http.setReuse(false);
  if (!http.begin(url)) {
    Serial.println("MoonService: Could not initialize HTTP client.");
    return false;
  }
  http.setConnectTimeout(5000);
  http.setTimeout(5000);

  const int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    Serial.printf("MoonService: HTTP GET failed, code: %d\n", httpCode);
    http.end();
    return false;
  }

  const String payload = http.getString();
  http.end();

  MoonResponse moon;
  if (!readMoonResponse(payload.c_str(), moon)) {
    Serial.println("MoonService: Invalid Sunrise-Sunset.org response.");
    return false;
  }

  data.curphase = moon.phase;
  data.fracillum = moon.illumination;
  data.rise_mins = moon.riseMinutes;
  data.set_mins = moon.setMinutes;
  data.last_fetch_yday = timeinfo.tm_yday;

  Serial.printf("MoonService: Success! Phase: %s, Illum: %d%%, Rise: %d m, Set: %d m\n", data.curphase.c_str(), data.fracillum, data.rise_mins, data.set_mins);
  return true;
}
