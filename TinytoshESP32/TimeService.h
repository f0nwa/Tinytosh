#ifndef TIME_SERVICE_H
#define TIME_SERVICE_H

#include <Arduino.h>
#include <time.h>

#include "structs.h"

class TimeService {
public:
    TimeService();
    void syncNTP(const String& ianaTimezone);
    bool fetchLocationData(Config& config);
    static bool tryGetLocalTime(struct tm& timeinfo);
    static String getCurrentTimeShort(String format);
    static String getCurrentTime(String format);
    static String getFullDate(const String& lang = "en");
    static String formatMinsFromMidnight(int mins, String format, bool show_ampm = true);
    static String formatDurationMins(int mins);
    static int parseTimeToMinsFromMidnight(String apiTime, String format = "12");
    static int parseDurationToMins(String apiDuration);
    static String lookupPosixTimezone(const String& ianaTimezone);
    static int getActiveNightAction(const Config& config);

private:
    // Location is fetched before NTP on boot. Keep the existing HTTP transport
    // so the first lookup does not depend on a clock needed to validate TLS.
    static constexpr const char* LOCATION_API_URL = "http://ipwho.is/";
    static constexpr const char* NTP_SERVER = "ru.pool.ntp.org";
    static constexpr const char* NTP_SERVER_2 = "pool.ntp.org";
    static constexpr const char* NTP_SERVER_3 = "time.cloudflare.com";
    const long  gmtOffset_sec = 0;
    const int   daylightOffset_sec = 0;

    static bool isTimeInWindow(int currentMins, const String& startStr, const String& endStr);
};

#endif
