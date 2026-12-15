#pragma once

#include <atomic>
#include <stdint.h>

// Пишет фоновая задача, читает /diagnostics. Время запроса включает
// соединение, чтение ответа и его разбор.
class FlightTiming {
public:
    enum Phase { Idle, List, Routes, Details };
    std::atomic<uint32_t> listMs{0}, routeMs{0}, detailMs{0}, lastMs{0};
    std::atomic<bool> ok{false};

    void begin(uint32_t now) {
        listMs = 0;
        routeMs = 0;
        detailMs = 0;
        started = now;
        stageStarted = now;
        current = List;
    }
    void enter(Phase next, uint32_t now) {
        const uint32_t ms = now - stageStarted;
        switch (current.load()) {
            case List: listMs = ms; break;
            case Routes: routeMs = ms; break;
            case Details: detailMs = ms; break;
            default: break;
        }
        stageStarted = now;
        current = next;
    }
    void end(uint32_t now, bool success) {
        lastMs = now - started.load();
        ok = success;
        enter(Idle, now);
    }
    const char* phase() const {
        switch (current.load()) {
            case List: return "list";
            case Routes: return "routes";
            case Details: return "details";
            default: return "idle";
        }
    }
    uint32_t elapsed(uint32_t now) const {
        if (current.load() == Idle) return 0;
        const uint32_t delta = now - started.load();
        return int32_t(delta) < 0 ? 0 : delta;
    }
    // Ограничиваем запуск дополнительных запросов. Уже полученный список
    // можно показать, даже если сеть слишком медленная для маршрута.
    bool allowExtra(uint32_t now) const { return elapsed(now) < 12000; }

private:
    std::atomic<Phase> current{Idle};
    std::atomic<uint32_t> started{0};
    uint32_t stageStarted = 0;
};
