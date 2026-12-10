#ifndef MOON_SERVICE_H
#define MOON_SERVICE_H

#include <Arduino.h>

#include "structs.h"

class MoonService {
public:
  MoonService();
  bool fetchMoon(const Config& config, MoonData& data);

private:
  static constexpr const char* MOON_API_BASE = "https://api.sunrise-sunset.org/v2";
};

#endif
