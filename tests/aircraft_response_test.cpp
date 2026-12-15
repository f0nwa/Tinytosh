#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
#include "AircraftResponse.h"

struct Source {
    std::string bytes;
    size_t offset=0;
    size_t readBytes(char* out, size_t count) {
        assert(count==1);
        if (offset==bytes.size()) return 0;
        *out=bytes[offset++];
        return 1;
    }
};

static bool parse(const std::string& json, int& count) {
    Source stream{json};
    count=0;
    return AircraftResponse::read(stream, [&](JsonObject item) {
        assert(!item.containsKey("extra"));
        assert(item["lat"].as<int>()==count);
        assert(!strcmp(item["flight"].as<const char*>(),"TEST"));
        ++count;
    });
}

static bool parseRoutes(const std::string& json, int& count, bool checkAirports = true) {
    Source stream{json};
    count=0;
    return AircraftResponse::readRoutes(stream, [&](JsonObject route) {
        assert(!route.containsKey("noise"));
        if (checkAirports) assert(route["_airports"].size() == 2);
        ++count;
    });
}

int main() {
    int count;
    std::string json=R"({"msg":"text \"ac\": [ {","metadata":{"ac":[{}]},"ac" : [ )";
    for(int i=0;i<500;++i){
        if(i) json+=" ,\n ";
        json+=R"({"hex":"424abc","flight":"TEST","lat":)"+std::to_string(i)+
              R"(,"lon":37.6173,"alt_baro":35000,"gs":450.5,"track":182.4,"r":"RA-73123","t":"A320","squawk":"1234","extra":{"s":"} ] \"","n":[1,2]}})";
    }
    json+=" ],\"total\":500}";
    assert(parse(json,count) && count==500);
    assert(parse(R"({"ac":[]})",count) && count==0);
    assert(parse(R"({"ac": null})",count) && count==0);
    assert(parse(R"({"total":0})",count) && count==0);
    assert(!parse(R"({"ac":[{"flight":"TEST","lat":0})",count));
    assert(!parse(R"({"ac":[{"flight":"TEST","lat":0},]})",count));
    assert(!parse(R"({"ac":[])",count));
    assert(!parse(R"({"ac":[null]})",count));
    assert(!parse(R"({"ac":[],"total":)",count));
    assert(!parse(R"({"ac":[],"ac":[]})",count));
    assert(!parse(R"({"ac":[{"flight":")"+std::string(2050,'x')+"\"}]}",count));

    // Streaming route array tests (replaces 8192 B full-array DynamicJsonDocument)
    std::string routesJson = "[";
    for (int i = 0; i < 12; ++i) {
        if (i) routesJson += ",";
        routesJson += R"({"callsign":"AFL)" + std::to_string(100 + i) +
                      R"(","airline_code":"AFL","noise":{"x":[1,2,3],"s":"unused"},)"
                      R"("_airports":[{"iata":"SVO","icao":"UUEE","countryiso2":"RU","location":"Moscow","lat":55.97,"lon":37.41},)"
                      R"({"iata":"LED","icao":"ULLI","countryiso2":"RU","location":"Saint Petersburg","lat":59.80,"lon":30.26}]})";
    }
    routesJson += "]";
    assert(parseRoutes(routesJson, count) && count == 12);
    assert(parseRoutes("[]", count) && count == 0);
    assert(parseRoutes(" [ ] ", count) && count == 0);
    assert(!parseRoutes("{}", count, false));
    assert(!parseRoutes("[{\"callsign\":\"A\"", count, false));
    assert(!parseRoutes("[{\"callsign\":\"A\"},]", count, false));
    assert(!parseRoutes("[null]", count, false));

    printf("aircraft_response_test: %zu bytes, 500 aircraft + 12 routes, passed\n",json.size());
}
