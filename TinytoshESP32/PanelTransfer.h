#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// Один бюджет на заголовок, HTML и обрамление всех частей ответа.
// Транспорт возвращает 0 при временной занятости, -1 при обрыве.
class PanelTransfer {
public:
    enum Failure : uint8_t { None, Stalled, Deadline, Disconnected, NoMemory };
    static constexpr uint32_t idleLimitMs = 2000;
    static constexpr uint32_t totalLimitMs = 8000;
    static constexpr uint32_t uiPeriodMs = 20;

    explicit PanelTransfer(uint32_t start) : started(start), lastProgress(start), lastUi(start) {}

    const uint32_t started;
    uint32_t bytes = 0;
    Failure failure = None;

    template<class Transport>
    bool abort(Transport& io, Failure reason) {
        if (failure == None) {
            failure = reason;
            io.disconnect();
        }
        return false;
    }

    template<class Transport>
    bool write(Transport& io, const char* data, size_t remaining) {
        if (failure != None) return false;
        while (remaining) {
            uint32_t now = io.now();
            if (now - lastUi >= uiPeriodMs) {
                lastUi = now;
                io.serviceUi();
                now = io.now();
            }
            if (now - started >= totalLimitMs) return abort(io, Deadline);
            if (now - lastProgress >= idleLimitMs) return abort(io, Stalled);

            const size_t length = remaining > 1460 ? 1460 : remaining;
            const int sent = io.writeSome(data, length);
            if (sent < 0) return abort(io, Disconnected);
            if (sent == 0) {
                io.idle();
                continue;
            }
            lastProgress = io.now();
            bytes += sent;
            remaining -= sent;
            data += sent;
        }
        return true;
    }

private:
    uint32_t lastProgress;
    uint32_t lastUi;
};

// Буфер живёт в стеке обработчика главной страницы. Для HTTP/1.1 длина,
// данные и CRLF помещаются в одну запись длиной до 1460 байт.
class PanelBody {
public:
    explicit PanelBody(bool chunked) : framed(chunked) {}
    uint32_t maxWriteMs = 0;

    template<class Transport>
    bool append(PanelTransfer& tx, Transport& io, const char* data, size_t size) {
        if (tx.failure != PanelTransfer::None) return false;
        while (size) {
            const size_t n = size < capacity - used ? size : capacity - used;
            memcpy(buffer + prefix + used, data, n);
            used += n;
            size -= n;
            data += n;
            if (used == capacity && !flush(tx, io)) return false;
        }
        return true;
    }

    template<class Transport>
    bool finish(PanelTransfer& tx, Transport& io) {
        if (tx.failure != PanelTransfer::None || (used && !flush(tx, io))) return false;
        return !framed || send(tx, io, "0\r\n\r\n", 5);
    }

private:
    static constexpr size_t prefix = 5, capacity = 1460 - prefix - 2;
    char buffer[1460];
    size_t used = 0;
    const bool framed;

    template<class Transport>
    bool flush(PanelTransfer& tx, Transport& io) {
        size_t offset = prefix;
        size_t length = used;
        if (framed) {
            constexpr char hex[] = "0123456789abcdef";
            buffer[--offset] = '\n';
            buffer[--offset] = '\r';
            for (size_t n = used; n; n >>= 4) buffer[--offset] = hex[n & 15];
            buffer[prefix + used] = '\r';
            buffer[prefix + used + 1] = '\n';
            length += prefix - offset + 2;
        }
        used = 0;
        return send(tx, io, buffer + offset, length);
    }

    template<class Transport>
    bool send(PanelTransfer& tx, Transport& io, const char* data, size_t length) {
        const uint32_t start = io.now();
        const bool ok = tx.write(io, data, length);
        const uint32_t ms = io.now() - start;
        if (ms > maxWriteMs) maxWriteMs = ms;
        return ok;
    }
};
