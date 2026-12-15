#pragma once
#include <ArduinoJson.h>
#include <initializer_list>

namespace AircraftResponse {

// По одному объекту из массива ac. Внешний десериализатор ArduinoJson
// видит пустой массив и продолжает проверять JSON после него.
template<class Source, class Visitor>
class ResponseReader {
public:
    ResponseReader(Source& source, Visitor& visitor) : input(source), visit(visitor) {}

    int read() {
        if (failed) return -1;
        if (endArray) {
            endArray = false;
            return ']';
        }
        const int c = next();
        if (c < 0) return -1;
        if (quoted) {
            if (!escaped && c == '"') {
                quoted = false;
                ac = match == 2;
            } else {
                if (match < 2 && c == "ac"[match]) ++match;
                else match = 3;
                escaped = !escaped && c == '\\';
            }
            return c;
        }
        if (space(c)) return c;
        if (c == '[' && depth == 1 && afterKey) {
            if (seen || !items()) {
                failed = true;
                return -1;
            }
            seen = endArray = true;
            afterKey = false;
            return '[';
        }
        afterKey = c == ':' && ac;
        ac = false;
        if (c == '"') {
            quoted = true;
            match = 0;
        } else if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        return c;
    }

private:
    Source& input;
    Visitor& visit;
    int depth = 0, match = 0;
    bool quoted = false, escaped = false, ac = false, afterKey = false;
    bool seen = false, failed = false, endArray = false;

    static bool space(int c) { return c == ' ' || c == '\r' || c == '\t' || c == '\n'; }
    int next() {
        char c;
        return input.readBytes(&c, 1) ? static_cast<unsigned char>(c) : -1;
    }
    int token() {
        int c;
        do { c = next(); } while (space(c));
        return c;
    }

    struct Record {
        ResponseReader& reader;
        bool first = true;
        int read() {
            if (!first) return reader.next();
            first = false;
            return '{';
        }
    };

    bool items() {
        int c = token();
        if (c == ']') return true;
        StaticJsonDocument<JSON_OBJECT_SIZE(10)> filter;
        for (const char* name : {"hex", "flight", "lat", "lon", "alt_baro",
                                 "gs", "track", "r", "t", "squawk"}) filter[name] = true;
        DynamicJsonDocument row(640);
        if (!row.capacity() || filter.overflowed()) return false;
        for (;;) {
            if (c != '{') return false;
            Record one{*this};
            if (deserializeJson(row, one, DeserializationOption::Filter(filter))) return false;
            visit(row.as<JsonObject>());
            c = token();
            if (c == ']') return true;
            if (c != ',') return false;
            c = token();
        }
    }
};

template<class Source, class Visitor>
bool read(Source& source, Visitor visit) {
    ResponseReader<Source,Visitor> reader(source,visit);
    StaticJsonDocument<JSON_OBJECT_SIZE(1)> filter;
    filter["ac"] = true;
    StaticJsonDocument<128> metadata;
    return !deserializeJson(metadata, reader, DeserializationOption::Filter(filter)) &&
           metadata.is<JsonObject>() && (metadata["ac"].isNull() || metadata["ac"].is<JsonArray>());
}

// Потоковый разбор массива маршрутов /api/0/routeset по одному объекту
// вместо загрузки всего массива в один крупный DynamicJsonDocument.
template<class Source, class Visitor>
bool readRoutes(Source& source, Visitor visit) {
    auto isSpace = [](int c) {
        return c == ' ' || c == '\r' || c == '\t' || c == '\n';
    };
    auto nextChar = [&]() -> int {
        char c;
        return source.readBytes(&c, 1) ? static_cast<unsigned char>(c) : -1;
    };
    auto nextToken = [&]() -> int {
        int c;
        do { c = nextChar(); } while (isSpace(c));
        return c;
    };

    int c = nextToken();
    if (c != '[') return false;
    c = nextToken();
    if (c == ']') return true;

    StaticJsonDocument<384> filter;
    filter["callsign"] = true;
    filter["airline_code"] = true;
    filter["_airports"][0]["iata"] = true;
    filter["_airports"][0]["icao"] = true;
    filter["_airports"][0]["countryiso2"] = true;
    filter["_airports"][0]["location"] = true;

    DynamicJsonDocument row(1024);
    if (!row.capacity() || filter.overflowed()) return false;

    struct RouteRecord {
        Source& src;
        bool first = true;
        int read() {
            if (first) {
                first = false;
                return '{';
            }
            char ch;
            return src.readBytes(&ch, 1) ? static_cast<unsigned char>(ch) : -1;
        }
    };

    for (;;) {
        if (c != '{') return false;
        RouteRecord one{source};
        if (deserializeJson(row, one, DeserializationOption::Filter(filter))) return false;
        if (row.is<JsonObject>()) {
            visit(row.as<JsonObject>());
        }
        c = nextToken();
        if (c == ']') return true;
        if (c != ',') return false;
        c = nextToken();
    }
}

} // namespace AircraftResponse
