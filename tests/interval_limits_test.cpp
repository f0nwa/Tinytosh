#include <cassert>
#include <cstdio>

#include "IntervalLimits.h"

int main() {
    // Global sync interval (minutes)
    assert(IntervalLimits::clampGlobalSyncMinutes(-100) == 1UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(0) == 1UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(1) == 1UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(15) == 15UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(1440) == 1440UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(1441) == 1440UL);
    assert(IntervalLimits::clampGlobalSyncMinutes(1000000L) == 1440UL);

    assert(IntervalLimits::clampGlobalSyncMinutesUnsigned(0UL) == 1UL);
    assert(IntervalLimits::clampGlobalSyncMinutesUnsigned(15UL) == 15UL);
    assert(IntervalLimits::clampGlobalSyncMinutesUnsigned(999999UL) == 1440UL);

    // Custom per-service sync interval (0 and negative mean inherit global)
    assert(IntervalLimits::clampCustomSyncMinutes(-50) == -1);
    assert(IntervalLimits::clampCustomSyncMinutes(-1) == -1);
    assert(IntervalLimits::clampCustomSyncMinutes(0) == 0);
    assert(IntervalLimits::clampCustomSyncMinutes(1) == 1);
    assert(IntervalLimits::clampCustomSyncMinutes(30) == 30);
    assert(IntervalLimits::clampCustomSyncMinutes(1440) == 1440);
    assert(IntervalLimits::clampCustomSyncMinutes(50000) == 1440);

    // Screen auto-cycle interval (seconds)
    assert(IntervalLimits::clampScreenIntervalSeconds(-5) == 1);
    assert(IntervalLimits::clampScreenIntervalSeconds(0) == 1);
    assert(IntervalLimits::clampScreenIntervalSeconds(1) == 1);
    assert(IntervalLimits::clampScreenIntervalSeconds(15) == 15);
    assert(IntervalLimits::clampScreenIntervalSeconds(3600) == 3600);
    assert(IntervalLimits::clampScreenIntervalSeconds(999999) == 3600);

    // Milliseconds conversions without overflow
    assert(IntervalLimits::syncIntervalToMs(0UL, 1UL) == 60000UL);
    assert(IntervalLimits::syncIntervalToMs(15UL, 1UL) == 900000UL);
    assert(IntervalLimits::syncIntervalToMs(15UL, 10UL) == 9000000UL);
    assert(IntervalLimits::syncIntervalToMs(1440UL, 10UL) == 864000000UL);
    assert(IntervalLimits::syncIntervalToMs(100000UL, 10UL) == 864000000UL);
    assert(IntervalLimits::syncIntervalToMs(15UL, 0UL) == 900000UL);

    assert(IntervalLimits::screenIntervalToMs(-10) == 1000UL);
    assert(IntervalLimits::screenIntervalToMs(0) == 1000UL);
    assert(IntervalLimits::screenIntervalToMs(15) == 15000UL);
    assert(IntervalLimits::screenIntervalToMs(3600) == 3600000UL);
    assert(IntervalLimits::screenIntervalToMs(5000000) == 3600000UL);

    std::puts("Interval limits tests passed");
    return 0;
}
