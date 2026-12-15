#pragma once
#include <stdint.h>

// Только задача принтера. Частичные сообщения без gcode_state не продлевают
// бесконечно ожидание начального состояния.
class BambuSession {
public:
    enum class Result { Sent, SubscribeFailed, PublishFailed };

    template<class Client>
    Result start(Client& client, const char* report, const char* request,
                 uint32_t now, bool retry = false) {
        if (!retry) {
            started = now;
            waiting = true;
        }
        retried = retry;
        if (!client.subscribe(report)) return Result::SubscribeFailed;
        if (!client.publish(request, R"({"pushing":{"sequence_id":"1","command":"pushall"}})"))
            return Result::PublishFailed;
        return Result::Sent;
    }
    void received() { waiting = false; }
    bool retryDue(uint32_t now) const { return waiting && !retried && now - started >= 5000; }
    bool timedOut(uint32_t now) const { return waiting && now - started >= 30000; }
private:
    uint32_t started = 0;
    bool waiting = false, retried = false;
};
