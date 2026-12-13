#include <cassert>
#include <cstdio>

#include "OtaTransfer.h"
#include "OtaVersion.h"

int main() {
    constexpr size_t capacity = 0x1f0000;
    assert(OtaTransfer::parseSize("1818144", capacity) == 1818144);
    assert(OtaTransfer::parseSize("2031616", capacity) == capacity);
    assert(OtaTransfer::parseSize("2031617", capacity) == 0);
    assert(OtaTransfer::parseSize("999999999999999999999999", capacity) == 0);
    assert(OtaTransfer::parseSize("-512", capacity) == 0);
    assert(OtaTransfer::parseSize("512junk", capacity) == 0);

    OtaTransfer transfer;
    assert(!transfer.ready());
    assert(!transfer.finishInput());
    transfer = {};
    assert(!transfer.begin(15, capacity));

    transfer = {};
    assert(transfer.begin(512, capacity));
    assert(transfer.accept(128));
    assert(!transfer.finishInput());
    assert(!transfer.ready());

    transfer = {};
    assert(transfer.begin(512, capacity));
    assert(transfer.accept(128));
    assert(transfer.accept(384));
    assert(!transfer.ready());
    assert(transfer.finishInput());
    assert(transfer.ready());
    transfer.cancel();
    assert(!transfer.ready());

    transfer = {};
    assert(transfer.begin(512, capacity));
    assert(!transfer.accept(513));
    assert(!transfer.finishInput());

    transfer = {};
    assert(transfer.begin(512, capacity));
    assert(transfer.accept(512));
    assert(transfer.finishInput());
    assert(!transfer.begin(512, capacity));
    assert(!transfer.ready());

    transfer = {};
    assert(transfer.begin(0, capacity));
    assert(!transfer.finishInput());
    transfer = {};
    assert(transfer.begin(0, capacity));
    assert(transfer.accept(23));
    assert(!transfer.finishInput());
    transfer = {};
    assert(transfer.begin(0, capacity));
    assert(!transfer.accept(capacity + 1));
    assert(!transfer.finishInput());
    transfer = {};
    assert(transfer.begin(0, capacity));
    assert(transfer.accept(512));
    assert(transfer.finishInput());
    assert(transfer.ready());
    assert(!transfer.hasKnownSize());

    OtaVersion installed;
    OtaVersion published;
    assert(installed.parse("1.1.5-ru.5"));
    assert(published.parse("1.1.5-ru.4"));
    assert(!(published > installed));
    assert(published.parse("1.1.5-ru.5"));
    assert(!(published > installed));
    assert(published.parse("1.1.5-ru.10"));
    assert(published > installed);
    assert(published.parse("1.2.0"));
    assert(published > installed);
    assert(!published.parse("1.1.5-ru.-1"));
    assert(!published.parse("1.1.5-ru.123456789000000"));
    assert(!published.parse("1.1.5-ru.6extra"));

    std::puts("OTA transfer tests passed");
}
