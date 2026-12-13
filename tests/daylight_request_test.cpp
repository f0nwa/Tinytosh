#include <cassert>
#include <cstring>
#include <iostream>

#include "DaylightRequest.h"

static void testEncodeTimezone() {
  assert(DaylightRequest::encodeTimezoneParam("Etc/GMT+5") == "Etc/GMT%2B5");
  assert(DaylightRequest::encodeTimezoneParam("Europe/Moscow") == "Europe/Moscow");
  assert(DaylightRequest::encodeTimezoneParam("America/Argentina/Buenos_Aires") ==
         "America/Argentina/Buenos_Aires");
  assert(DaylightRequest::encodeTimezoneParam("") == "Etc/UTC");
  assert(DaylightRequest::encodeTimezoneParam(nullptr) == "Etc/UTC");
  assert(DaylightRequest::encodeTimezoneParam("Etc/GMT+5&foo=bar") == "Etc/GMT%2B5%26foo%3Dbar");
}

static void testBuildDaylightUrlAndDatePinning() {
  struct tm requestTime = {};
  requestTime.tm_year = 2026 - 1900;
  requestTime.tm_mon = 11;   // December
  requestTime.tm_mday = 11;
  requestTime.tm_hour = 23;
  requestTime.tm_min = 59;
  requestTime.tm_sec = 59;
  requestTime.tm_yday = 344;

  const std::string url = DaylightRequest::buildDaylightUrl(
      "https://api.sunrise-sunset.org/json",
      55.7558f,
      37.6173f,
      requestTime,
      "Etc/GMT+5");

  assert(url ==
         "https://api.sunrise-sunset.org/json?lat=55.7558&lng=37.6173&date=2026-12-11&tzid=Etc/GMT%2B5");
}

int main() {
  testEncodeTimezone();
  testBuildDaylightUrlAndDatePinning();
  std::cout << "daylight_request_test: PASSED\n";
  return 0;
}
