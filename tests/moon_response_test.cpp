#include <cassert>
#include <cstring>
#include <iostream>

#include "MoonResponse.h"

static void assertRejected(const char* payload) {
  MoonResponse previous = {"Full Moon", 100, 600, 960};
  assert(!readMoonResponse(payload, previous));
  assert(std::strcmp(previous.phase, "Full Moon") == 0);
  assert(previous.illumination == 100);
  assert(previous.riseMinutes == 600);
  assert(previous.setMinutes == 960);
}

int main() {
  const char* moscow = R"({"date":"2026-12-10","tzid":"Europe/Moscow","utc_offset":"+03:00",
    "solar_position":{"sunrise_azimuth":132.11},"moon_phase":"New Moon","moon_illumination":1.72,
    "moonrise":"2026-12-10T10:41:44+03:00","moonset":"2026-12-10T16:19:15+03:00"})";
  MoonResponse moon;
  assert(readMoonResponse(moscow, moon));
  assert(std::strcmp(moon.phase, "New Moon") == 0);
  assert(moon.illumination == 2);
  assert(moon.riseMinutes == 10 * 60 + 41);
  assert(moon.setMinutes == 16 * 60 + 19);

  assert(readMoonResponse(R"({"moon_phase":"New Moon","moon_illumination":1.72,
    "moonrise":null,"moonset":"2026-12-10T16:19:15+03:00"})", moon));
  assert(moon.riseMinutes == -1 && moon.setMinutes == 16 * 60 + 19);

  assert(readMoonResponse(R"({"moon_phase":"New Moon","moon_illumination":1.72,
    "moonrise":"2026-12-10T10:41:44+03:00","moonset":null})", moon));
  assert(moon.riseMinutes == 10 * 60 + 41 && moon.setMinutes == -1);

  assert(readMoonResponse(R"({"moon_phase":"New Moon","moon_illumination":0,"moonrise":null,"moonset":null})", moon));
  assert(moon.riseMinutes == -1 && moon.setMinutes == -1 && moon.illumination == 0);

  assert(readMoonResponse(R"({"moon_phase":"New Moon","moon_illumination":1.72,
    "moonrise":"2026-12-10T13:26:44+05:45","moonset":"2026-12-10T19:04:15+05:45"})", moon));
  assert(moon.riseMinutes == 13 * 60 + 26 && moon.setMinutes == 19 * 60 + 4);

  // Dates near midnight must use the API's local time without another TZ conversion.
  assert(readMoonResponse(R"({"moon_phase":"First Quarter","moon_illumination":50,
    "moonrise":null,"moonset":"2026-12-17T00:46:38+07:00"})", moon));
  assert(moon.setMinutes == 46);

  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":1.72,"moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":1.72,"moonrise":"10:41","moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":1.72,"moonrise":1796888504,"moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":1.72,"moonrise":"2026-12-10T24:00:00+03:00","moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":"1.72","moonrise":null,"moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":100.01,"moonrise":null,"moonset":null})");
  assertRejected(R"({"moon_phase":"Unknown","moon_illumination":1.72,"moonrise":null,"moonset":null})");
  assertRejected(R"({"moon_phase":"New Moon","moon_illumination":1.72,"moonrise":null,)");

  std::cout << "Moon response tests passed\n";
}
