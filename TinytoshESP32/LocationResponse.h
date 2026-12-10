#ifndef LOCATION_RESPONSE_H
#define LOCATION_RESPONSE_H

#include <ArduinoJson.h>
#include <cmath>
#include <cstring>

// String pointers remain valid for the lifetime of the JSON document.
struct LocationResponse {
  float latitude;
  float longitude;
  const char* timezone;
  const char* city;
  const char* country;
  const char* country_code;
};

inline const char* readLocationResponse(JsonVariantConst doc, LocationResponse& result) {
  if (!doc["success"].is<bool>() || !doc["success"].as<bool>()) {
    return "API did not report success";
  }
  if (!doc["latitude"].is<double>() || !doc["longitude"].is<double>()) {
    return "missing or non-numeric coordinates";
  }

  const double latitude = doc["latitude"].as<double>();
  const double longitude = doc["longitude"].as<double>();
  if (!std::isfinite(latitude) || !std::isfinite(longitude) ||
      latitude < -90 || latitude > 90 || longitude < -180 || longitude > 180) {
    return "coordinates out of range";
  }

  const char* timezone = doc["timezone"]["id"] | "";
  const char* city = doc["city"] | "";
  const char* country = doc["country"] | "";
  const char* countryCode = doc["country_code"] | "";
  if (!timezone[0] || !city[0] || !country[0] || std::strlen(countryCode) != 2) {
    return "incomplete city, country or timezone";
  }

  // Assign only after validating every field: a failed response must not erase
  // a location restored from NVS or entered manually.
  result = {static_cast<float>(latitude), static_cast<float>(longitude),
            timezone, city, country, countryCode};
  return nullptr;
}

#endif
