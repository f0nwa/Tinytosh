#ifndef DAYLIGHT_REQUEST_H
#define DAYLIGHT_REQUEST_H

#include <cstdio>
#include <ctime>
#include <string>

namespace DaylightRequest {

inline std::string encodeTimezoneParam(const char* tz) {
  if (!tz || tz[0] == '\0') {
    return "Etc/UTC";
  }

  static const char kHex[] = "0123456789ABCDEF";
  std::string encoded;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(tz); *p != '\0'; ++p) {
    const unsigned char c = *p;
    const bool isSafe =
        (c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~' || c == '/';
    if (isSafe) {
      encoded.push_back(static_cast<char>(c));
    } else {
      encoded.push_back('%');
      encoded.push_back(kHex[(c >> 4) & 0x0F]);
      encoded.push_back(kHex[c & 0x0F]);
    }
  }
  return encoded;
}

inline std::string buildDaylightUrl(const char* baseUrl, float lat, float lng, const struct tm& localTime, const char* tz) {
  char dateBuf[16];
  std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &localTime);

  char coordBuf[64];
  std::snprintf(coordBuf, sizeof(coordBuf), "?lat=%.4f&lng=%.4f&date=%s&tzid=", lat, lng, dateBuf);

  std::string url(baseUrl ? baseUrl : "");
  url += coordBuf;
  url += encodeTimezoneParam(tz);
  return url;
}

}  // namespace DaylightRequest

#endif
