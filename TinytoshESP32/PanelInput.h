#pragma once

#include <stdint.h>
#include "PanelTransfer.h"

// WebServer читает строки запроса через виртуальные read() и peek().
// Копия NetworkClient использует тот же сокет и тот же входной буфер.
template<class Client>
class PanelInput final : public Client {
public:
    using Clock = uint32_t (*)();
    PanelInput(const Client& source, Clock clock, void (*service)())
        : Client(source), now(clock), pollUi(service), lastUi(clock()) {}

    using Client::read;
    int read() override { return check(Client::read()); }
    int peek() override { return check(Client::peek()); }

private:
    Clock now;
    void (*pollUi)();
    uint32_t lastUi;

    int check(int value) {
        if (value < 0) {
            const uint32_t current = now();
            if (current - lastUi >= PanelTransfer::uiPeriodMs) {
                lastUi = current;
                pollUi();
            }
        }
        return value;
    }
};
