#ifndef SERVICE_RETRY_H
#define SERVICE_RETRY_H

#include <stdint.h>

namespace ServiceRetry {

static constexpr uint32_t NIGHT_MULTIPLIER = 10UL;
static constexpr uint32_t BASE_RETRY_MS = 30000UL;      // 30 s
static constexpr uint32_t MAX_DAY_RETRY_MS = 300000UL;  // 5 min

struct Slot {
    uint32_t lastSuccessMs = 0;
    uint32_t lastAttemptMs = 0;
    uint8_t consecutiveFailures = 0;
    bool attempted = false;
    bool succeeded = false;

    void reset() {
        lastSuccessMs = 0;
        lastAttemptMs = 0;
        consecutiveFailures = 0;
        attempted = false;
        succeeded = false;
    }

    void markSuccess(uint32_t nowMs) {
        lastSuccessMs = nowMs;
        lastAttemptMs = nowMs;
        consecutiveFailures = 0;
        attempted = true;
        succeeded = true;
    }

    void markFailure(uint32_t nowMs) {
        lastAttemptMs = nowMs;
        attempted = true;
        if (consecutiveFailures < 8) {
            consecutiveFailures++;
        }
    }

    uint32_t retryDelayMs(uint32_t normalIntervalMs, bool nightModeLatched) const {
        if (consecutiveFailures == 0) {
            return normalIntervalMs;
        }
        uint8_t shift = (consecutiveFailures > 1) ? static_cast<uint8_t>(consecutiveFailures - 1) : 0;
        if (shift > 4) shift = 4;

        uint32_t delay = BASE_RETRY_MS << shift;
        if (delay > MAX_DAY_RETRY_MS) {
            delay = MAX_DAY_RETRY_MS;
        }
        if (nightModeLatched) {
            if (delay > UINT32_MAX / NIGHT_MULTIPLIER) {
                delay = UINT32_MAX;
            } else {
                delay *= NIGHT_MULTIPLIER;
            }
        }
        if (normalIntervalMs > 0 && delay > normalIntervalMs) {
            delay = normalIntervalMs;
        }
        return delay;
    }

    bool isPeriodicDue(uint32_t nowMs, uint32_t normalIntervalMs, bool nightModeLatched) const {
        if (!attempted) return true;
        if (consecutiveFailures > 0) {
            return (nowMs - lastAttemptMs) >= retryDelayMs(normalIntervalMs, nightModeLatched);
        }
        if (!succeeded) return true;
        return (nowMs - lastSuccessMs) >= normalIntervalMs;
    }

    bool isDailyDue(
        uint32_t nowMs,
        bool alreadyFetchedForPeriod,
        uint32_t fallbackIntervalMs,
        bool nightModeLatched
    ) const {
        if (alreadyFetchedForPeriod) return false;
        if (!attempted || consecutiveFailures == 0) return true;
        return (nowMs - lastAttemptMs) >= retryDelayMs(fallbackIntervalMs, nightModeLatched);
    }
};

inline uint32_t ageSec(uint32_t nowMs, uint32_t lastSuccessMs) {
    return (nowMs - lastSuccessMs) / 1000UL;
}

}  // namespace ServiceRetry

#endif
