#include "CurrencyService.h"

#include <ArduinoJson.h>

#include "HttpFetch.h"

bool CurrencyService::fetchRate(const String& base, const String& target, CurrencyData &data) {
    String safeBase = base;
    safeBase.toLowerCase();
    safeBase.trim();
    
    String safeTarget = target;
    safeTarget.toLowerCase();
    safeTarget.trim();

    if (safeBase.length() == 0 || safeTarget.length() == 0) {
        return false;
    }

    for (int i = 0; i < 2; i++) {
        String url = String(CURRENCY_API_URLS[i]) + safeBase + ".min.json";
        Serial.println("CurrencyService: Fetching currency from API (Attempt " + String(i + 1) + ") -> " + url);

        String payload;
        int httpCode = HttpFetch::getText(url, payload, 16384);

        if (httpCode == 200) {
            StaticJsonDocument<256> filter;
            filter["date"] = true;
            filter[safeBase.c_str()][safeTarget.c_str()] = true; 

            DynamicJsonDocument doc(1024);
            DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));

            if (!error && doc.containsKey("date") && doc.containsKey(safeBase) &&
                !doc[safeBase][safeTarget].isNull()) {
                data.base = safeBase;
                data.base.toUpperCase();
                data.target = safeTarget;
                data.target.toUpperCase();
                
                data.date = doc["date"].as<String>();
                data.rate = doc[safeBase][safeTarget].as<float>();
                data.updated = true;
                
                Serial.printf("CurrencyService: Success! %s -> %s = %.6f (Date: %s)\n", 
                              data.base.c_str(), data.target.c_str(), data.rate, data.date.c_str());
                return true; 
            } else {
                Serial.printf("CurrencyService: JSON parse failed (%s, len=%u, base=%s, target=%s)\n",
                              error.c_str(), static_cast<unsigned>(payload.length()), safeBase.c_str(), safeTarget.c_str());
            }
        } else {
            Serial.printf("CurrencyService: API failed, HTTP Code: %d\n", httpCode);
        }

        if (i == 0) {
            Serial.println("CurrencyService: Primary API failed. Switching to fallback...");
        }
    }

    Serial.println("CurrencyService: All endpoints failed.");
    return false;
}