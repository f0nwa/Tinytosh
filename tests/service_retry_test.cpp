#include <cassert>
#include <cstdio>

#include "ServiceRetry.h"

namespace {

void testPeriodicNormalAndNight() {
    ServiceRetry::Slot slot;
    const uint32_t dayInt = 15UL * 60UL * 1000UL;          // 15 min
    const uint32_t nightInt = dayInt * ServiceRetry::NIGHT_MULTIPLIER;  // 150 min

    // First attempt is immediately due even at now == 0
    assert(slot.isPeriodicDue(0, dayInt, false));

    slot.markSuccess(1000);
    assert(!slot.isPeriodicDue(1000 + dayInt - 1, dayInt, false));
    assert(slot.isPeriodicDue(1000 + dayInt, dayInt, false));

    // In night mode, the same slot waits 10x longer
    assert(!slot.isPeriodicDue(1000 + dayInt, nightInt, true));
    assert(!slot.isPeriodicDue(1000 + nightInt - 1, nightInt, true));
    assert(slot.isPeriodicDue(1000 + nightInt, nightInt, true));
}

void testBackoffDayAndNight() {
    ServiceRetry::Slot slot;
    const uint32_t dayInt = 15UL * 60UL * 1000UL;          // 900 s
    const uint32_t nightInt = dayInt * ServiceRetry::NIGHT_MULTIPLIER;  // 9000 s

    // Daytime exponential backoff: 30s -> 60s -> 120s -> 240s -> 300s (cap)
    const uint32_t expectedDay[] = {30000, 60000, 120000, 240000, 300000, 300000};
    uint32_t now = 10000;
    for (uint32_t exp : expectedDay) {
        slot.markFailure(now);
        assert(slot.retryDelayMs(dayInt, false) == exp);
        assert(!slot.isPeriodicDue(now + exp - 1, dayInt, false));
        assert(slot.isPeriodicDue(now + exp, dayInt, false));
        now += exp;
    }

    // Night mode slows retries by 10x (capped at 3000s <= 9000s)
    assert(slot.retryDelayMs(nightInt, true) == 3000000UL);
    assert(!slot.isPeriodicDue(now + 300000UL, nightInt, true));
    assert(slot.isPeriodicDue(now + 3000000UL, nightInt, true));

    // Success resets failure streak
    slot.markSuccess(now + 3000000UL);
    assert(slot.consecutiveFailures == 0);
    assert(!slot.isPeriodicDue(now + 3000000UL + 30000UL, dayInt, false));
    assert(slot.isPeriodicDue(now + 3000000UL + dayInt, dayInt, false));
}

void testBackoffCappedByFastNormalInterval() {
    ServiceRetry::Slot slot;
    const uint32_t fastInt = 60UL * 1000UL;  // 1 min custom interval (e.g. ISS/Flight)

    slot.markFailure(5000);
    assert(slot.retryDelayMs(fastInt, false) == 30000UL);

    slot.markFailure(35000);
    assert(slot.retryDelayMs(fastInt, false) == 60000UL);

    slot.markFailure(95000);
    // Must not exceed the normal 60 s interval
    assert(slot.retryDelayMs(fastInt, false) == 60000UL);

    // In night mode (10 min normal interval), 3rd failure (120s * 10 = 1200s) caps at 600s
    assert(slot.retryDelayMs(fastInt * 10UL, true) == 600000UL);
}

void testIndependentMultiEntries() {
    ServiceRetry::Slot items[5];
    const uint32_t intervalMs = 15UL * 60UL * 1000UL;

    // 4 items succeed, item #3 fails
    for (int i = 0; i < 5; i++) {
        if (i == 3) items[i].markFailure(1000);
        else items[i].markSuccess(1000);
    }

    // After 30s, ONLY item #3 is due for retry
    for (int i = 0; i < 5; i++) {
        bool due = items[i].isPeriodicDue(31000, intervalMs, false);
        assert(due == (i == 3));
    }

    // Item #3 succeeds on retry -> now none are due until their own normal interval
    items[3].markSuccess(31000);
    for (int i = 0; i < 5; i++) {
        assert(!items[i].isPeriodicDue(61000, intervalMs, false));
    }
    // At 1000 + 15m, items 0,1,2,4 are due, item 3 is not yet due (still 30s left)
    for (int i = 0; i < 5; i++) {
        bool due = items[i].isPeriodicDue(1000 + intervalMs, intervalMs, false);
        assert(due == (i != 3));
    }
}

void testDailyServiceRetries() {
    ServiceRetry::Slot daily;
    const uint32_t fallbackInt = 15UL * 60UL * 1000UL;

    // Not fetched for today yet -> due immediately
    assert(daily.isDailyDue(1000, false, fallbackInt, false));

    // Fails -> backs off 30s
    daily.markFailure(1000);
    assert(!daily.isDailyDue(20000, false, fallbackInt, false));
    assert(daily.isDailyDue(31000, false, fallbackInt, false));

    // Succeeds -> not due for the rest of the day
    daily.markSuccess(31000);
    assert(!daily.isDailyDue(31000 + fallbackInt * 4, true, fallbackInt, false));

    // Next day rolls over (alreadyFetchedForPeriod == false) -> immediately due
    assert(daily.isDailyDue(31000 + fallbackInt * 4, false, fallbackInt, false));
}

void testWrapAroundAndAgeSec() {
    ServiceRetry::Slot slot;
    const uint32_t intervalMs = 60000UL;

    slot.markSuccess(0xFFFFF000UL);
    assert(!slot.isPeriodicDue(0x00001000UL, intervalMs, false));  // 8192 ms elapsed
    assert(slot.isPeriodicDue(0x0000F000UL, intervalMs, false));   // 65536 ms elapsed

    assert(ServiceRetry::ageSec(0x00001000UL, 0xFFFFF000UL) == 8UL);
    assert(ServiceRetry::ageSec(105000UL, 100000UL) == 5UL);
}

}  // namespace

int main() {
    testPeriodicNormalAndNight();
    testBackoffDayAndNight();
    testBackoffCappedByFastNormalInterval();
    testIndependentMultiEntries();
    testDailyServiceRetries();
    testWrapAroundAndAgeSec();
    std::printf("service_retry_test: OK\n");
    return 0;
}
