#include "SyncPlan.h"
#include "FlightTiming.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    SyncPlan plan;
    plan.request(true);
    plan.request(false); // смена IP до завершения первой синхронизации
    assert(plan.full() && plan.refreshTime() && !plan.flightOnly());
    plan.retry(1000);
    assert(!plan.ready(1001) && plan.ready(31000) && plan.refreshTime());
    plan.completed(31005, true, true); // погода недоступна, радар всё равно запускается
    assert(plan.ready(31006) && !plan.full() && !plan.refreshTime() && plan.flightOnly());
    plan.completed(31010, true, false);
    assert(!plan.ready(31011) && plan.ready(61005) && !plan.flightOnly());
    plan.request(true);
    plan.completed(80000, false, false); // радар отключён в настройках
    assert(!plan.full() && !plan.flightOnly());
    plan.request(true);
    plan.completed(81000, true, false);
    assert(plan.flightOnly());
    plan.request(true);
    assert(!plan.flightOnly() && plan.full());
    plan.completed(0xfffffff0u, true, false);
    plan.retry(0xfffffff1u);
    assert(!plan.ready(10) && plan.ready(30000) && plan.flightOnly());
    plan.completed(30001, true, false);
    assert(!plan.flightOnly() && plan.ready(30002));

    FlightTiming timing;
    assert(!strcmp(timing.phase(),"idle"));
    timing.begin(0xfffffff0u);
    assert(timing.elapsed(0x10)==32 && timing.allowExtra(0x10));
    timing.enter(FlightTiming::Routes, 0x10);
    assert(timing.listMs==32 && !strcmp(timing.phase(),"routes"));
    timing.enter(FlightTiming::Details, 1016);
    assert(timing.routeMs==1000 && timing.allowExtra(15000) && !timing.allowExtra(18000));
    timing.end(2020,true);
    assert(timing.detailMs==1004 && timing.lastMs==2036 && timing.ok && !timing.elapsed(2050));
    timing.begin(5000);
    timing.end(10100,false);
    assert(!timing.ok && timing.listMs==5100 && timing.routeMs==0 && timing.detailMs==0);
    puts("startup_sync_test: passed");
}
