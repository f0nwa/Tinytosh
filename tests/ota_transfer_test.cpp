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

    // Legacy -ru.N vs base release and unified SemVer 1.3.0
    OtaVersion baseVer;
    OtaVersion ruVer;
    OtaVersion unifiedVer;
    assert(baseVer.parse("1.1.5"));
    assert(ruVer.parse("1.1.5-ru.8"));
    assert(unifiedVer.parse("1.3.0"));
    assert(ruVer > baseVer);
    assert(!(baseVer > ruVer));
    assert(unifiedVer > ruVer);
    assert(!(ruVer > unifiedVer));

    // Standard SemVer pre-release ordering: alpha < alpha.1 < beta < beta.2 < beta.10 < rc.1 < release
    OtaVersion vAlpha, vAlpha1, vBeta, vBeta2, vBeta10, vRc1, vRel, vBuild;
    assert(vAlpha.parse("1.3.0-alpha"));
    assert(vAlpha1.parse("1.3.0-alpha.1"));
    assert(vBeta.parse("1.3.0-beta"));
    assert(vBeta2.parse("1.3.0-beta.2"));
    assert(vBeta10.parse("1.3.0-beta.10"));
    assert(vRc1.parse("1.3.0-rc.1"));
    assert(vRel.parse("1.3.0"));
    assert(vBuild.parse("1.3.0+20261214.abc"));

    assert(vAlpha1 > vAlpha);
    assert(vBeta > vAlpha1);
    assert(vBeta2 > vBeta);
    assert(vBeta10 > vBeta2);
    assert(vRc1 > vBeta10);
    assert(vRel > vRc1);
    assert(!(vRc1 > vRel));
    assert(!(vBuild > vRel) && !(vRel > vBuild));

    // Numeric vs non-numeric pre-release identifiers
    OtaVersion vNumPre, vStrPre;
    assert(vNumPre.parse("1.3.0-1"));
    assert(vStrPre.parse("1.3.0-alpha"));
    assert(vStrPre > vNumPre);
    assert(!(vNumPre > vStrPre));

    // Invalid SemVer strings
    assert(!published.parse("1.3.0-"));
    assert(!published.parse("1.3.0-beta."));
    assert(!published.parse("1.3.0-beta..1"));
    assert(!published.parse("1.3.0-01"));
    assert(!published.parse("1.3.0+"));
    assert(!published.parse("1.3.0-beta!1"));
    assert(!published.parse("01.3.0"));

    std::puts("OTA transfer tests passed");
}
