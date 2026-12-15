#include "CalendarService.h"

#include <ArduinoJson.h>
#include <time.h>

#include "HttpFetch.h"

CalendarService::CalendarService() {}

void CalendarService::fetchHolidays(const String& countryCode, CalendarData& data) {
    if (countryCode == "") {
        Serial.println("CalendarService: No country code set. Skipping fetch.");
        return;
    }

    time_t now = time(nullptr);
    struct tm timeinfo;
    if (!localtime_r(&now, &timeinfo) || timeinfo.tm_year < 120) { 
        Serial.println("CalendarService: Time not synced yet. Cannot determine year.");
        return;
    }
    int currentYear = timeinfo.tm_year + 1900;

    String url = String(API_BASE_URL) + String(currentYear) + "/" + countryCode;
    Serial.println("CalendarService: Fetching holidays from Nager.Date -> " + url);
    
    String payload;
    int httpCode = HttpFetch::getText(url, payload, 16384);

    if (httpCode == 204 || httpCode == HTTP_CODE_NOT_FOUND) {
        data.count = 0;
        data.last_fetch_year = currentYear;
        Serial.printf("CalendarService: No holidays available for %s (HTTP %d); cached for year %d.\n", countryCode.c_str(), httpCode, currentYear);
    } else if (httpCode != HTTP_CODE_OK) {
        Serial.printf("CalendarService: HTTP GET failed, code: %d\n", httpCode);
    }

    if (httpCode == HTTP_CODE_OK && payload.length() > 0) {
        StaticJsonDocument<192> filter;
        filter[0]["date"] = true;
        filter[0]["name"] = true;
        filter[0]["localName"] = true;

        DynamicJsonDocument doc(4096);
        DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));

        if (!error) {
            JsonArray arr = doc.as<JsonArray>();
            data.count = 0;
            
            for (JsonObject v : arr) {
                if (data.count >= 30) break;
                
                data.items[data.count].date = v["date"].as<String>();
                data.items[data.count].name = v["name"].as<String>();
                data.items[data.count].local_name = v["localName"] | "";
                data.count++;
            }
            
            data.last_fetch_year = currentYear;
            Serial.printf("CalendarService: Successfully loaded %d holidays.\n", data.count);
        } else {
            Serial.print("CalendarService: JSON parsing failed: ");
            Serial.println(error.c_str());
        }
    }
}