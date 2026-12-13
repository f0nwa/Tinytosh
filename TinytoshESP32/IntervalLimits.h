#ifndef INTERVAL_LIMITS_H
#define INTERVAL_LIMITS_H

#include <stdint.h>

namespace IntervalLimits {

constexpr unsigned long MIN_SYNC_INTERVAL_MIN = 1UL;
constexpr unsigned long MAX_SYNC_INTERVAL_MIN = 1440UL;
constexpr int MIN_SCREEN_INTERVAL_SEC = 1;
constexpr int MAX_SCREEN_INTERVAL_SEC = 3600;
constexpr int INHERIT_SYNC_INTERVAL_MIN = -1;
constexpr unsigned long MS_PER_SEC = 1000UL;
constexpr unsigned long MS_PER_MIN = 60000UL;

inline unsigned long clampGlobalSyncMinutes(long value) {
    if (value < static_cast<long>(MIN_SYNC_INTERVAL_MIN)) {
        return MIN_SYNC_INTERVAL_MIN;
    }
    if (value > static_cast<long>(MAX_SYNC_INTERVAL_MIN)) {
        return MAX_SYNC_INTERVAL_MIN;
    }
    return static_cast<unsigned long>(value);
}

inline unsigned long clampGlobalSyncMinutesUnsigned(unsigned long value) {
    if (value < MIN_SYNC_INTERVAL_MIN) {
        return MIN_SYNC_INTERVAL_MIN;
    }
    if (value > MAX_SYNC_INTERVAL_MIN) {
        return MAX_SYNC_INTERVAL_MIN;
    }
    return value;
}

inline int clampCustomSyncMinutes(long value) {
    if (value == 0) {
        return 0;
    }
    if (value < 0) {
        return INHERIT_SYNC_INTERVAL_MIN;
    }
    if (value > static_cast<long>(MAX_SYNC_INTERVAL_MIN)) {
        return static_cast<int>(MAX_SYNC_INTERVAL_MIN);
    }
    return static_cast<int>(value);
}

inline int clampScreenIntervalSeconds(long value) {
    if (value < MIN_SCREEN_INTERVAL_SEC) {
        return MIN_SCREEN_INTERVAL_SEC;
    }
    if (value > MAX_SCREEN_INTERVAL_SEC) {
        return MAX_SCREEN_INTERVAL_SEC;
    }
    return static_cast<int>(value);
}

inline unsigned long syncIntervalToMs(unsigned long minutes, unsigned long multiplier) {
    unsigned long clampedMinutes = clampGlobalSyncMinutesUnsigned(minutes);
    unsigned long safeMultiplier = (multiplier == 0UL) ? 1UL : multiplier;
    uint64_t ms = static_cast<uint64_t>(clampedMinutes) *
                  static_cast<uint64_t>(MS_PER_MIN) *
                  static_cast<uint64_t>(safeMultiplier);
    if (ms > UINT32_MAX) {
        return UINT32_MAX;
    }
    return static_cast<unsigned long>(ms);
}

inline unsigned long screenIntervalToMs(int seconds) {
    return static_cast<unsigned long>(clampScreenIntervalSeconds(seconds)) * MS_PER_SEC;
}

}  // namespace IntervalLimits

#endif
