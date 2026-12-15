#include "StockService.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace {
String encodeUrlPathSegment(const String& value) {
    static const char hex[] = "0123456789ABCDEF";
    String out;
    out.reserve(value.length() + 6);
    for (size_t i = 0; i < value.length(); i++) {
        unsigned char c = static_cast<unsigned char>(value[i]);
        bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[(c >> 4) & 0x0F];
            out += hex[c & 0x0F];
        }
    }
    return out;
}
}  // namespace

bool StockService::fetchStock(const String& symbol, StockData &data) {
    String safeSymbol = symbol;
    safeSymbol.toUpperCase();
    safeSymbol.trim();
    if (safeSymbol.length() == 0) {
        return false;
    }
    String encodedSymbol = encodeUrlPathSegment(safeSymbol);

    WiFiClientSecure client;
    client.setInsecure(); 
    client.setHandshakeTimeout(10);
    
    for (int i = 0; i < 2; i++) {
        String url = String(STOCK_API_URLS[i]) + encodedSymbol + "?range=1d&interval=1d";
        Serial.println("StockService: Fetching stock data from Yahoo Finance (Attempt " + String(i + 1) + ") -> " + url);

        HTTPClient http;
        http.setReuse(false);
        http.useHTTP10(true);
        
        if (!http.begin(client, url)) {
            Serial.println("StockService: Failed to initialize HTTP request.");
            continue;
        }
        http.setConnectTimeout(10000); 
        http.setTimeout(10000);        
        
        int httpCode = http.GET();

        if (httpCode == 200) {
            StaticJsonDocument<256> filter;
            filter["chart"]["result"][0]["meta"]["symbol"] = true;
            filter["chart"]["result"][0]["meta"]["shortName"] = true;
            filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
            filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;

            DynamicJsonDocument doc(1024);
            DeserializationError error = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));

            if (!error) {
                JsonArray resultArray = doc["chart"]["result"];
                if (!resultArray.isNull() && resultArray.size() > 0) {
                    JsonObject meta = resultArray[0]["meta"];
                    if (!meta.isNull() && !meta["regularMarketPrice"].isNull()) {
                        data.symbol = safeSymbol;
                        data.name = (!meta["shortName"].isNull() && meta["shortName"].as<String>().length() > 0)
                            ? meta["shortName"].as<String>() : safeSymbol;
                        data.price = meta["regularMarketPrice"].as<float>();
                        data.previous_close = meta["chartPreviousClose"].isNull() ? 0.0f : meta["chartPreviousClose"].as<float>();

                        if (data.previous_close > 0) {
                            data.percent_change = ((data.price - data.previous_close) / data.previous_close) * 100.0;
                        } else {
                            data.percent_change = 0.0;
                        }
                        
                        data.updated = true;

                        Serial.printf("StockService: Success! %s (%s): $%.2f Change: %+.2f%%\n", data.symbol.c_str(), data.name.c_str(), data.price, data.percent_change);
                                      
                        http.end();
                        return true;
                    } else {
                        Serial.println("StockService: ERROR! Missing regularMarketPrice in meta.");
                    }
                } else {
                    Serial.println("StockService: ERROR! 'result' array missing or empty in JSON.");
                }
            } else {
                Serial.printf("StockService: JSON parsing failed: %s\n", error.c_str());
            }
        } else {
            Serial.printf("StockService: API failed, HTTP Code: %d\n", httpCode);
        }
        
        http.end();

        if (i == 0) {
            Serial.println("StockService: Primary API failed. Switching to fallback...");
        }
    }

    Serial.println("StockService: All endpoints failed.");
    return false;
}