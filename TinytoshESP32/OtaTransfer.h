#ifndef OTA_TRANSFER_H
#define OTA_TRANSFER_H

#include <cstddef>

class OtaTransfer {
public:
    static constexpr size_t minimumImageSize = 24;

    static size_t parseSize(const char* text, size_t limit) {
        size_t size = 0;
        for (; *text; ++text) {
            if (*text < '0' || *text > '9') return 0;
            size_t digit = *text - '0';
            if (size > limit / 10 || (size == limit / 10 && digit > limit % 10)) return 0;
            size = size * 10 + digit;
        }
        return size >= minimumImageSize ? size : 0;
    }

    // An expected size of zero is reserved for legacy multipart clients.
    bool begin(size_t expected, size_t capacity) {
        if (state != State::Idle || capacity < minimumImageSize ||
            (expected != 0 && (expected < minimumImageSize || expected > capacity))) {
            cancel();
            return false;
        }
        expectedSize = expected;
        limit = expected == 0 ? capacity : expected;
        state = State::Receiving;
        return true;
    }

    bool accept(size_t bytes) {
        if (state != State::Receiving || bytes > limit - received) {
            cancel();
            return false;
        }
        received += bytes;
        return true;
    }

    bool finishInput() {
        if (state != State::Receiving || received < minimumImageSize ||
            (hasKnownSize() && received != expectedSize)) {
            cancel();
            return false;
        }
        state = State::Complete;
        return true;
    }

    bool ready() const { return state == State::Complete; }
    bool receiving() const { return state == State::Receiving; }
    bool hasKnownSize() const { return expectedSize != 0; }
    void cancel() { state = State::Failed; }

private:
    enum class State { Idle, Receiving, Complete, Failed };
    State state = State::Idle;
    size_t expectedSize = 0;
    size_t limit = 0;
    size_t received = 0;
};

#endif
