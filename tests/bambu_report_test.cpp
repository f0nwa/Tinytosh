#include <cassert>
#include <cstdio>
#include <string>
#include <ArduinoJson.h>
#include "BambuReport.h"

using std::string;

static void feed(BambuReport& report, const string& text) {
    report.reset();
    for (char c : text) report.push(c);
}

int main() {
    BambuReport report;
    static_assert(sizeof(report) <= 1200, "keep the receiver small");
    StaticJsonDocument<JSON_OBJECT_SIZE(12)> doc;
    const string full = R"({"other":{"print":{"mc_percent":98}},"print":{"ams":[{"mc_percent":77,"dummy":")" +
        string(30000,'z') + R"("}],"gcode_state":"RUNNING","mc_percent":37,"mc_remaining_time":28,"nozzle_temper":210.5,"nozzle_target_temper":220,"bed_temper":59.5,"bed_target_temper":60,"layer_num":11,"total_layer_num":100,"subtask_name":"Кот \"A\", {x} \\ test","cooling_fan_speed":"15","big_fan1_speed":0,"nested":{"extra":[true,1,null]}},"mc_percent":99})";
    feed(report, full);
    assert(report.complete() && report.hasPrint());
    assert(!deserializeJson(doc,report.data()));
    assert(doc.size()==12 && doc["mc_percent"]==37 && doc["layer_num"]==11);
    assert(doc["nozzle_temper"]==210.5 && doc["cooling_fan_speed"].as<int>()==15);
    assert(doc["subtask_name"]==R"(Кот "A", {x} \ test)");
    feed(report, " \n{\"print\" : { \"mc_percent\" : 0, \"layer_num\": null, \"foo\":\"print\" } }\r\n");
    assert(report.complete() && report.hasPrint());
    assert(!deserializeJson(doc, report.data()) && doc.size()==2 && doc["mc_percent"]==0);
    assert(!doc.containsKey("gcode_state"));
    feed(report, R"({"info":{"print":{"mc_percent":50}}})");
    assert(report.complete() && !report.hasPrint());
    feed(report, R"({"print":{}})");
    assert(report.complete() && report.hasPrint() && string(report.data())=="{}");
    for (const string& bad : {string(),string("{"),string("{\"print\":{\"mc_percent\":20}"),
            string("{\"print\":{,}}"),string("{\"print\":{\"mc_percent\":}}"),string("{}{}"),
            string("{\"print\":{\"subtask_name\":\"")+string(2000,'a')+"\"}}",
            string("{\"print\":")+string(100,'[')+string(100,']')+"}"}) {
        feed(report,bad);
        assert(!report.complete());
    }
    feed(report, R"({"print":{"gcode_state":"FINISH"}})");
    assert(report.complete() && !deserializeJson(doc,report.data()) && doc["gcode_state"]=="FINISH");
    printf("bambu_report_test: %zu input bytes, %zu receiver bytes, passed\n",full.size(),sizeof(report));
}
