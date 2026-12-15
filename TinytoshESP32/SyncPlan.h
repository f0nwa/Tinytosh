#pragma once

#include <stdint.h>
#include <optional>

// Только главный цикл. Первый проход публикует остальные данные до запроса
// радара. Принятые настройки заменяют план предыдущего поколения.
class SyncPlan {
public:
    void request(bool refreshLocationAndTime) {
        pending = Full;
        refresh = refresh || refreshLocationAndTime;
        retryAt.reset();
        serviceFailure.reset();
    }
    bool full() const { return pending == Full; }
    bool refreshTime() const { return refresh; }
    bool flightOnly() const { return pending == Flight; }

    bool ready(uint32_t now) const {
        if (retryAt && now - *retryAt < backoff) return false;
        return flightOnly() || !serviceFailure || now - *serviceFailure >= backoff;
    }
    // При отсутствии Wi-Fi или памяти сохраняем запрос, включая настройку NTP.
    void retry(uint32_t now) { retryAt = now; }
    void completed(uint32_t now, bool flightEnabled, bool failed) {
        retryAt.reset();
        if (failed) serviceFailure = now;
        else if (!flightOnly()) serviceFailure.reset();
        pending = full() && flightEnabled ? Flight : Regular;
        refresh = false;
    }

private:
    enum Kind { Regular, Full, Flight } pending = Regular;
    bool refresh = false;
    static constexpr uint32_t backoff = 30000;
    std::optional<uint32_t> retryAt, serviceFailure;
};
