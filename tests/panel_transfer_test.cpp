#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "PanelTransfer.h"
#include "PanelSocket.h"
#include "PanelInput.h"
#include "RuntimeStats.h"

struct Browser {
    uint32_t clock = 0, stall = 0, lastUi = 0, maxUiGap = 0;
    size_t calls = 0, limit = 3;
    int failAfter = -1;
    unsigned ticks = 0, stops = 0, workMs = 0;
    std::string output;
    uint32_t now() const { return clock; }
    void serviceUi() {
        maxUiGap = std::max(maxUiGap, clock - lastUi);
        lastUi = clock;
        ++ticks;
    }
    void idle() { ++clock; }
    void disconnect() { ++stops; }
    int writeSome(const char* data, size_t size) {
        ++calls;
        assert(size <= 1460);
        if (failAfter == 0) return -1;
        if (stall) { --stall; return 0; }
        if (failAfter > 0) --failAfter;
        const size_t sent = std::min(size, limit);
        output.append(data, sent);
        clock += workMs;
        return static_cast<int>(sent);
    }
};

// У реального сокета MSG_DONTWAIT без O_NONBLOCK может оставить send блокирующим.
static void testSocket() {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    assert(PanelSocket::prepare(pair[0]));
    assert(fcntl(pair[0], F_GETFL, 0) & O_NONBLOCK);
    const std::string block(1460, 'x');
    size_t bytes = 0;
    int n, reason = 0;
    while ((n = PanelSocket::writeSome(pair[0], block.data(), block.size(), &reason)) > 0) {
        bytes += n;
        assert(bytes < 16 * 1024 * 1024);
    }
    assert(n == 0 && bytes > 0);
    assert(!strcmp(PanelSocket::describe(reason), "would_block") || reason == ENOBUFS);
    assert(!strcmp(PanelSocket::describe(ENOBUFS), "no_buffers"));
    assert(!strcmp(PanelSocket::describe(ENOMEM), "no_memory"));
    char readBuffer[4096];
    while (bytes) {
        const auto got = read(pair[1], readBuffer, sizeof readBuffer);
        assert(got > 0 && size_t(got) <= bytes);
        bytes -= got;
    }
    assert(PanelSocket::writeSome(pair[0], "ok", 2, &reason) == 2 && reason == 0);
    close(pair[0]);
    close(pair[1]);
    assert(!PanelSocket::prepare(-1));
    assert(PanelSocket::writeSome(-1, "x", 1) < 0);
}

struct Input {
    uint32_t* clock;
    virtual int read() { ++*clock; return *clock >= 3010 ? 'x' : -1; }
    virtual int peek() { return read(); }
};
static uint32_t mockClock;
static uint32_t mockNow() { return mockClock; }
static unsigned polls;
static void poll() { ++polls; }

static void testHeaders() {
    Input input;
    input.clock = &mockClock;
    PanelInput<Input> wrapped(input, mockNow, poll);
    Input& stream = wrapped;
    for (int i = 0; i < 3000; ++i) assert(stream.read() == -1);
    assert(polls >= 149 && polls <= 300);
    for (int i = 0; i < 9; ++i) assert(stream.peek() == -1);
    assert(stream.read() == 'x');
}

static void testBody() {
    for (bool framed : {true, false}) {
        for (size_t n : {0, 1, 15, 16, 255, 256, 1452, 1453, 1454, 2906, 73000}) {
            Browser io;
            io.limit = 1460;
            PanelTransfer tx(0);
            PanelBody body(framed);
            std::string data(n, 'a');
            for (size_t i=0; i<n; ++i) data[i] = char(i);
            for (size_t pos=0; pos<n; pos+=3500)
                assert(body.append(tx,io,data.data()+pos,std::min(size_t(3500),n-pos)));
            assert(body.finish(tx,io));
            assert(io.calls == (n+1452)/1453 + (framed ? 1 : 0));
            std::string expected;
            for (size_t pos=0; pos<n; pos+=1453) {
                const auto part = data.substr(pos,1453);
                char prefix[12];
                snprintf(prefix,sizeof prefix,"%zx\r\n",part.size());
                expected += prefix + part + "\r\n";
            }
            assert(io.output == (framed ? expected+"0\r\n\r\n" : data));
        }
    }
    Browser broken;
    broken.failAfter = 1;
    PanelTransfer tx(0);
    PanelBody body(true);
    std::string block(4096,'x');
    assert(!body.append(tx,broken,block.c_str(),block.size()));
    assert(!body.finish(tx,broken) && broken.stops==1 && broken.calls==2);
}

int main() {
    testBody();
    testHeaders();
    testSocket();
    RuntimeStats stats;
    assert(stats.loop.sample(0xfffffffeu) == 0);
    assert(stats.loop.sample(3) == 5);
    assert(stats.loop.sample(4) == 1 && stats.loop.ms == 5);
    assert(stats.button.ms == 0);
    stats.buttonPoll(500);
    stats.phase("http", 502);
    stats.phase("display", 800);
    stats.buttonPoll(825);
    stats.buttonPoll(835);
    assert(stats.button.ms == 325 && stats.buttonPeakAt == 825 && stats.buttonCauseMs == 298);
    assert(!strcmp(stats.buttonCause, "http"));
    // Фрагментированные записи, двоичные данные и завершение chunked-ответа.
    Browser io;
    PanelTransfer tx(io.now());
    PanelBody body(true);
    assert(body.append(tx, io, "abc\0def", 7));
    assert(body.finish(tx, io));
    assert(io.output == std::string("7\r\nabc\0def\r\n0\r\n\r\n", 17));
    assert(io.stops == 0 && tx.bytes == io.output.size());

    // Остановка при ошибке на CRLF. Последующие фрагменты в сокет не попадают.
    Browser broken;
    broken.failAfter = 2;
    PanelTransfer torn(0);
    PanelBody partial(true);
    assert(partial.append(torn, broken, "abc", 3));
    assert(!partial.finish(torn, broken));
    assert(!partial.finish(torn, broken));
    assert(broken.calls == 3 && broken.stops == 1 && broken.output == "3\r\nabc");
    assert(torn.failure == PanelTransfer::Disconnected);

    for (uint32_t start : {0u, 0xffffff00u}) {
        Browser slow;
        slow.lastUi = slow.clock = start;
        slow.stall = 120000;
        PanelTransfer stuck(start);
        assert(!stuck.write(slow, "abc", 3));
        assert(slow.clock - start == 2000 && slow.stops == 1);
        assert(stuck.failure == PanelTransfer::Stalled);
        assert(slow.ticks >= 99 && slow.maxUiGap <= 20);
    }

    // Срок общий для заголовка и всей страницы, даже при постоянном прогрессе.
    Browser drip;
    drip.workMs = 1;
    drip.limit = 1;
    PanelTransfer bounded(0);
    const std::string block(2048, 'x');
    PanelBody slowBody(true);
    for (int i = 0; i < 35; ++i) slowBody.append(bounded, drip, block.data(), block.size());
    assert(bounded.failure == PanelTransfer::Deadline && drip.clock == 8000);
    assert(drip.stops == 1 && drip.ticks >= 399 && drip.maxUiGap <= 20);

    Browser resumed;
    resumed.stall = 1250;
    resumed.limit = 2000;
    PanelTransfer fresh(0);
    assert(fresh.write(resumed, block.data(), block.size()));
    assert(resumed.output == block && resumed.stops == 0 && resumed.ticks > 50);
    puts("panel_transfer_test: passed");
}
