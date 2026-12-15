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

int main() {
    int count;
    std::string json=R"({"msg":"text \"ac\": [ {","metadata":{"ac":[{}]},"ac" : [ )";
    for(int i=0;i<500;++i){
        if(i) json+=" ,\n ";
        json+=R"({"flight":"TEST","extra":{"s":"} ] \"","n":[1,2]},"lat":)"+std::to_string(i)+"}";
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
    printf("aircraft_response_test: %zu bytes, 500 aircraft, passed\n",json.size());
}
