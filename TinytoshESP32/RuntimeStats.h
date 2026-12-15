#pragma once

#include <stdint.h>

// Только основной цикл. В метриках нет URI, параметров запросов и данных устройств.
struct RuntimeStats {
    struct Peak {
        uint32_t ms = 0;
        void record(uint32_t duration) { if (duration > ms) ms = duration; }
    };
    struct Gap : Peak {
        uint32_t previous = 0;
        bool initialized = false;
        uint32_t sample(uint32_t now) {
            const uint32_t elapsed = initialized ? now - previous : 0;
            previous = now;
            initialized = true;
            record(elapsed);
            return elapsed;
        }
    };

    // Источник наибольшего участка между двумя опросами сенсора.
    // Если между ними было несколько операций, запоминаем самую долгую.
    void phase(const char* name, uint32_t now) {
        const uint32_t elapsed = now - phaseStart;
        if (button.initialized && elapsed > longest) {
            longest = elapsed;
            slowPhase = phaseName;
        }
        phaseStart = now;
        phaseName = name;
    }

    void buttonPoll(uint32_t now) {
        phase("button", now);
        const auto peak = button.ms;
        const uint32_t elapsed = button.sample(now);
        if (elapsed > peak) {
            buttonPeakAt = now;
            buttonCause = slowPhase;
            buttonCauseMs = longest;
        }
        longest = 0;
        slowPhase = "none";
    }

    uint32_t bootId = 0;
    const char* phaseName = "start";
    const char* slowPhase = "none";
    const char* buttonCause = "none";
    uint32_t phaseStart = 0, longest = 0, buttonPeakAt = 0, buttonCauseMs = 0;
    Gap loop, button;
    Peak transitionFrame, headers;
    uint32_t rootPolls = 0, rootPollGap = 0, rootAt = 0, rootHeapMin = 0;
    bool sendingRoot = false, rootSync = false;
    uint32_t rootHeapStart = 0, rootBlockStart = 0;
    int socketError = 0, abortSocketError = 0;
    uint32_t abortHeap = 0, abortBlock = 0;
    bool abortRoot = false, abortSync = false;
    uint32_t rootPrevious = 0;

    void sampleRoot(uint32_t now, uint32_t heap) {
        if (now - rootPrevious > rootPollGap) rootPollGap = now - rootPrevious;
        rootPrevious = now;
        if (heap < rootHeapMin) rootHeapMin = heap;
    }
    Peak http, bambu, draw, flush, root, rootWrite;
    uint32_t lastRootMs = 0, lastRootBytes = 0;
    uint32_t aborted = 0, lastAbortMs = 0;
    const char* lastError = "none";
};

inline RuntimeStats runtimeStats;
