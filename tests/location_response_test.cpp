#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

#include "LocationResponse.h"

static void validResponse(JsonDocument& doc) {
  doc.clear();
  doc["success"] = true;
  doc["latitude"] = 55.7520384;
  doc["longitude"] = 37.6178147;
  doc["city"] = "Moscow";
  doc["country"] = "Russian Federation";
  doc["country_code"] = "RU";
  doc["timezone"]["id"] = "Europe/Moscow";
}

static void rejectsWithoutChangingResult(JsonDocument& doc) {
  LocationResponse previous = {12.5f, -30.5f, "Etc/UTC", "Saved city", "Saved country", "GB"};
  assert(readLocationResponse(doc.as<JsonVariantConst>(), previous) != nullptr);
  assert(previous.latitude == 12.5f && previous.longitude == -30.5f);
  assert(std::strcmp(previous.city, "Saved city") == 0);
  assert(std::strcmp(previous.timezone, "Etc/UTC") == 0);
  assert(std::strcmp(previous.country, "Saved country") == 0);
  assert(std::strcmp(previous.country_code, "GB") == 0);
}

int main() {
  DynamicJsonDocument doc(2048);
  validResponse(doc);
  LocationResponse location;
  assert(readLocationResponse(doc.as<JsonVariantConst>(), location) == nullptr);
  assert(std::fabs(location.latitude - 55.7520384) < 0.0001);
  assert(std::fabs(location.longitude - 37.6178147) < 0.0001);
  assert(std::strcmp(location.timezone, "Europe/Moscow") == 0);
  assert(std::strcmp(location.country_code, "RU") == 0);

  // Zero and integer coordinates are legitimate; missing fields must not become zero.
  doc["latitude"] = 0;
  doc["longitude"] = 0;
  assert(readLocationResponse(doc.as<JsonVariantConst>(), location) == nullptr);
  doc.remove("latitude");
  rejectsWithoutChangingResult(doc);

  validResponse(doc);
  doc["longitude"] = nullptr;
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["latitude"] = "55.75";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["latitude"] = 90.1;
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["longitude"] = -180.1;
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["latitude"] = INFINITY;
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["latitude"] = NAN;
  rejectsWithoutChangingResult(doc);

  validResponse(doc);
  doc["success"] = false;
  doc["message"] = "rate limit exceeded";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["success"] = "true";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["timezone"] = "Europe/Moscow";  // Old provider's shape is not accepted.
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["timezone"]["id"] = "";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["country_code"] = "RUS";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc["city"] = "";
  rejectsWithoutChangingResult(doc);
  validResponse(doc);
  doc.remove("country");
  rejectsWithoutChangingResult(doc);

  std::cout << "Location response tests passed\n";
}
