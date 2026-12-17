#include "FlightService.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <math.h>

#include "RadarGeometry.h"
#include "AircraftResponse.h"
#include "HttpFetch.h"

namespace {
// У HTTPClient::begin(url) собственный TLS-клиент с отдельным тайм-аутом
// handshake. Для api.adsb.lol (istio-envoy) требуется HTTP/1.1 — HTTP/1.0
// отклоняется с 426 Upgrade Required; при этом adsb.lol отдаёт Content-Length.
// Для adsb.fi (Cloudflare) оставляем HTTP/1.0, чтобы избежать chunked-потока.
bool beginFlightRequest(HTTPClient& http, WiFiClientSecure& client, const String& url, bool useHttp10 = true) {
    client.setInsecure();
    client.setHandshakeTimeout(5); // секунды
    http.setReuse(false);
    http.useHTTP10(useHttp10);
    if (!http.begin(client, url)) return false;
    http.setAcceptEncoding("identity");
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    return true;
}
}

bool FlightService::fetchFlights(const Config& config, FlightData& data) {
    timing.begin(millis());
    const bool ok = updateFlights(config, data);
    timing.end(millis(), ok);
    return ok;
}

bool FlightService::updateFlights(const Config& config, FlightData& data) {
    if (config.flight_mode == "closest") {
        FlightAircraft nearest[1];
        int count = 0;
        int totalCount = 0;
        if (!fetchNearbyAircraft(config, nearest, 1, count, totalCount)) return false;

        if (count == 0) {
            Serial.println("FlightService: No airborne aircraft found nearby.");
            data.closest = FlightAircraft();
            data.nearby_aircraft_count = totalCount;
            data.origin_city = "";
            data.destination_city = "";
            data.aircraft_manufacturer = "";
            data.aircraft_type = "";
            return true;
        }

        String originCity, destCity;
        FlightAircraft closest = nearest[0];
        if (timing.allowExtra(millis())) {
            timing.enter(FlightTiming::Routes, millis());
            fetchRoutes(&closest, 1, &originCity, &destCity);
        }

        bool isNewAircraft = (data.closest.icao24 != closest.icao24);
        String manufacturer = isNewAircraft ? "" : data.aircraft_manufacturer;
        String type = isNewAircraft ? "" : data.aircraft_type;
        if (timing.allowExtra(millis()) && closest.icao24.length() &&
            (isNewAircraft || (manufacturer.length() == 0 && type.length() == 0))) {
            timing.enter(FlightTiming::Details, millis());
            fetchAircraftDetails(closest.icao24, manufacturer, type);
        }

        data.closest = closest;
        data.origin_city = originCity;
        data.destination_city = destCity;
        data.aircraft_manufacturer = manufacturer;
        data.aircraft_type = type;
        data.nearby_aircraft_count = totalCount;

        return true;
    }

    FlightAircraft buffer[MAX_RADAR_AIRCRAFT];
    int count = 0;
    int totalCount = 0;
    if (!fetchNearbyAircraft(config, buffer, MAX_RADAR_AIRCRAFT, count, totalCount, true)) return false;

    if ((config.flight_primary_info == "route" || config.flight_secondary_info == "route") &&
        count > 0 && timing.allowExtra(millis())) {
        timing.enter(FlightTiming::Routes, millis());
        fetchRoutes(buffer, count, nullptr, nullptr);
    }

    for (int i = 0; i < count; i++) data.aircraft[i] = buffer[i];
    data.radar_aircraft_count = count;

    return true;
}

bool FlightService::fetchNearbyAircraft(const Config& config, FlightAircraft* out, int maxOut, int& outCount, int& outTotalCount, bool radarViewOnly) {
    outCount = 0;
    outTotalCount = 0;

    const float radarHalfHeightKm = (config.flight_radius_nm * KM_PER_NAUTICAL_MILE) / sqrt(5.0f);
    const float radarHalfWidthKm = radarHalfHeightKm * 2.0f;
    float cosLat = cos(radians(config.latitude));
    if (fabs(cosLat) < 0.01) cosLat = 0.01;

    const char* providers[] = { ADSBLOL_BASE_URL, ADSBFI_BASE_URL };
    const char* providerNames[] = { "ADSB.lol", "adsb.fi" };
    const bool providerHttp10[] = { false, true };
    bool anyOk = false;

    for (int p = 0; p < 2; p++) {
        outCount = 0;
        outTotalCount = 0;

        String url = String(providers[p]) + "/lat/" + String(config.latitude, 4) +
                     "/lon/" + String(config.longitude, 4) + "/dist/" + String(config.flight_radius_nm);

        Serial.println("FlightService: Fetching nearby aircraft from " + String(providerNames[p]) +
                       " (radius " + String(config.flight_radius_nm) + "nm) -> " + url);

        WiFiClientSecure client;
        HTTPClient http;
        if (!beginFlightRequest(http, client, url, providerHttp10[p])) {
            HttpFetch::setLastCode(-1);
            continue;
        }
        http.setUserAgent(USER_AGENT);
        int httpCode = http.GET();
        HttpFetch::setLastCode(httpCode);

        if (httpCode != HTTP_CODE_OK) {
            Serial.printf("FlightService: %s request failed, code: %d\n", providerNames[p], httpCode);
            http.end();
            continue;
        }

        const bool ok = AircraftResponse::read(http.getStream(), [&](JsonObject state) {
            if (state["lat"].isNull() || state["lon"].isNull()) return;

            float altitude = parseAltitudeFt(state["alt_baro"]);
            if (!isnan(altitude) && altitude <= 0) return;

            String callsign = state["flight"].isNull() ? "" : state["flight"].as<String>();
            callsign.trim();
            if (callsign.length() == 0) return;

            outTotalCount++;

            float lat = state["lat"].as<float>();
            float lon = state["lon"].as<float>();
            float distance = haversineKm(config.latitude, config.longitude, lat, lon);

            if (radarViewOnly) {
                float northKm = 0.0f;
                float eastKm = 0.0f;
                RadarGeometry::computeRadarOffsetKm(
                    config.latitude, config.longitude, lat, lon, cosLat, KM_PER_DEGREE, northKm, eastKm);
                if (!RadarGeometry::isInsideRadarView(northKm, eastKm, radarHalfHeightKm, radarHalfWidthKm)) return;
            }

            int insertAt = outCount;
            while (insertAt > 0 && out[insertAt - 1].distance_km > distance) insertAt--;
            if (insertAt >= maxOut) return;

            int last = (outCount < maxOut) ? outCount : maxOut - 1;
            for (int i = last; i > insertAt; i--) out[i] = out[i - 1];

            FlightAircraft& slot = out[insertAt];
            slot.callsign = callsign;
            slot.icao24 = state["hex"].isNull() ? "" : state["hex"].as<String>();
            slot.lat = lat;
            slot.lon = lon;
            slot.altitude_ft = altitude;
            slot.velocity_kt = state["gs"].isNull() ? NAN : state["gs"].as<float>();
            slot.track_deg = state["track"].isNull() ? NAN : state["track"].as<float>();
            slot.distance_km = distance;
            slot.registration = state["r"].isNull() ? "" : state["r"].as<String>();
            slot.type_designator = state["t"].isNull() ? "" : state["t"].as<String>();
            slot.squawk = state["squawk"].isNull() ? "" : state["squawk"].as<String>();
            slot.origin_code = "";
            slot.destination_code = "";
            slot.origin_country = "";
            slot.destination_country = "";
            slot.has_route = false;

            if (outCount < maxOut) outCount++;
        });
        http.end();
        if (!ok) {
            Serial.printf("FlightService: %s returned incomplete or invalid aircraft response.\n", providerNames[p]);
            continue;
        }
        anyOk = true;
        if (outCount > 0) break;
        Serial.printf("FlightService: %s returned 0 airborne aircraft, checking fallback...\n", providerNames[p]);
    }

    if (!anyOk) {
        return false;
    }

    Serial.printf("FlightService: Success! %d aircraft kept after distance ranking%s.\n", outCount, radarViewOnly ? " (inside radar view)" : "");
    return true;
}

void FlightService::fetchRoutes(FlightAircraft* aircraft, int count, String* outOriginCity, String* outDestCity) {
    String payload;
    {
        DynamicJsonDocument reqDoc(768);
        JsonArray planes = reqDoc.createNestedArray("planes");

        for (int i = 0; i < count; i++) {
            if (aircraft[i].callsign.length() == 0) continue;
            JsonObject p = planes.createNestedObject();
            p["callsign"] = aircraft[i].callsign;
            p["lat"] = aircraft[i].lat;
            p["lng"] = aircraft[i].lon;
        }

        if (planes.size() == 0) return;

        serializeJson(reqDoc, payload);

        Serial.println("FlightService: Looking up routes for " + String(planes.size()) + " aircraft -> " + String(ADSBLOL_ROUTE_URL) + " (" + payload + ")");
    }

    WiFiClientSecure client;
    HTTPClient http;
    if (!beginFlightRequest(http, client, ADSBLOL_ROUTE_URL, false)) return;
    http.setUserAgent(USER_AGENT);
    http.addHeader("Content-Type", HEADER_JSON);
    http.addHeader("Accept", HEADER_JSON);
    http.addHeader("Referer", HEADER_REFERER);
    int httpCode = http.POST(payload);
    payload = String();

    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("FlightService: Route lookup failed, code: %d\n", httpCode);
        http.end();
        return;
    }

    int received = 0;
    const bool ok = AircraftResponse::readRoutes(http.getStream(), [&](JsonObject route) {
        received++;
        String callsign = route["callsign"].isNull() ? "" : route["callsign"].as<String>();
        callsign.trim();
        callsign.toUpperCase();
        if (callsign.length() == 0) return;

        JsonArray airports = route["_airports"].as<JsonArray>();
        if (airports.isNull() || airports.size() < 2) return;

        JsonObject origin = airports[0];
        JsonObject destination = airports[airports.size() - 1];

        String originCode = !origin["iata"].isNull() ? origin["iata"].as<String>() : (!origin["icao"].isNull() ? origin["icao"].as<String>() : "");
        String destCode = !destination["iata"].isNull() ? destination["iata"].as<String>() : (!destination["icao"].isNull() ? destination["icao"].as<String>() : "");
        String originCountry = origin["countryiso2"].isNull() ? "" : origin["countryiso2"].as<String>();
        String destCountry = destination["countryiso2"].isNull() ? "" : destination["countryiso2"].as<String>();
        String airlineCode = route["airline_code"].isNull() ? "" : route["airline_code"].as<String>();

        for (int i = 0; i < count; i++) {
            String candidate = aircraft[i].callsign;
            candidate.toUpperCase();
            if (candidate != callsign) continue;

            aircraft[i].origin_code = originCode;
            aircraft[i].destination_code = destCode;
            aircraft[i].origin_country = originCountry;
            aircraft[i].destination_country = destCountry;
            aircraft[i].airline_code = airlineCode;
            aircraft[i].has_route = (originCode.length() > 0 && destCode.length() > 0);

            if (i == 0 && outOriginCity && outDestCity) {
                *outOriginCity = origin["location"].isNull() ? "" : origin["location"].as<String>();
                *outDestCity = destination["location"].isNull() ? "" : destination["location"].as<String>();
            }
            break;
        }
    });
    http.end();
    if (!ok) {
        Serial.println("FlightService: Route JSON parsing failed.");
        return;
    }

    Serial.printf("FlightService: Received %d route record(s).\n", received);

    int matched = 0;
    for (int i = 0; i < count; i++) {
        if (!aircraft[i].has_route) continue;
        matched++;
        Serial.printf("FlightService:   %s: %s -> %s (%s)\n", aircraft[i].callsign.c_str(), aircraft[i].origin_code.c_str(), aircraft[i].destination_code.c_str(), aircraft[i].airline_code.c_str());
    }
    Serial.printf("FlightService: Success! %d/%d aircraft matched a route.\n", matched, count);
}

void FlightService::fetchAircraftDetails(const String& icao24, String& outManufacturer, String& outType) {
    if (icao24.length() == 0) return;

    String url = String(ADSBDB_AIRCRAFT_URL) + icao24;
    Serial.println("FlightService: Fetching aircraft metadata from ADSBDB -> " + url);

    WiFiClientSecure client;
    HTTPClient http;
    if (!beginFlightRequest(http, client, url)) return;
    int httpCode = http.GET();

    if (httpCode == HTTP_CODE_NOT_FOUND) {
        Serial.println("FlightService: No ADSBDB aircraft info found.");
        http.end();
        return;
    }
    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("FlightService: ADSBDB request failed, code: %d\n", httpCode);
        http.end();
        return;
    }

    StaticJsonDocument<128> detailsFilter;
    detailsFilter["response"]["aircraft"]["manufacturer"] = true;
    detailsFilter["response"]["aircraft"]["type"] = true;

    DynamicJsonDocument doc(512);
    DeserializationError error = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(detailsFilter));
    http.end();
    if (error) {
        Serial.printf("FlightService: ADSBDB JSON parsing failed: %s\n", error.c_str());
        return;
    }

    JsonObject aircraft = doc["response"]["aircraft"];
    if (aircraft.isNull()) {
        Serial.println("FlightService: ADSBDB response had no aircraft info.");
        return;
    }

    outManufacturer = aircraft["manufacturer"].isNull() ? "" : aircraft["manufacturer"].as<String>();
    outType = aircraft["type"].isNull() ? "" : aircraft["type"].as<String>();

    Serial.println("FlightService: Success! Manufacturer: " + outManufacturer + " Type: " + outType);
}

float FlightService::haversineKm(float lat1, float lon1, float lat2, float lon2) {
    float lat1Rad = radians(lat1);
    float lat2Rad = radians(lat2);
    float dLat = radians(lat2 - lat1);
    float dLon = radians(RadarGeometry::normalizeDeltaLonDeg(lon1, lon2));

    float a = sin(dLat / 2) * sin(dLat / 2) + cos(lat1Rad) * cos(lat2Rad) * sin(dLon / 2) * sin(dLon / 2);
    a = constrain(a, 0.0f, 1.0f);
    float c = 2 * atan2(sqrt(a), sqrt(1 - a));

    return EARTH_RADIUS_KM * c;
}

float FlightService::parseAltitudeFt(JsonVariantConst v) {
    if (v.isNull()) return NAN;
    if (v.is<float>() || v.is<int>()) return v.as<float>();
    if (v.is<const char*>()) {
        String s = v.as<String>();
        if (s.equalsIgnoreCase("ground")) return 0.0;
        return s.toFloat();
    }
    return NAN;
}
