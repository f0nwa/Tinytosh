#include <cassert>
#include <initializer_list>
#include <cstdint>
#include <cstring>
#include "../TinytoshESP32/PixelMac.h"

struct Surface {
    uint8_t pixels[64][128];
    void clearDisplay() { memset(pixels, 0, sizeof pixels); }
    void fillRect(int x, int y, int w, int h, int color) {
        assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x+w <= 128 && y+h <= 64);
        for (int j=y; j<y+h; ++j) memset(&pixels[j][x], color, w);
    }
    uint32_t hash() const {
        uint32_t h = 2166136261u;
        for (const auto& row : pixels) for (uint8_t px : row) h = (h ^ px) * 16777619u;
        return h;
    }
};

static_assert(sizeof(PixelMac::Companion) <= 256, "Companion static RAM budget exceeded");

int main() {
    using namespace PixelMac;
    Surface display;
    // FNV-1a по пикселям шести утверждённых PNG 128×64, слева направо.
    const uint32_t expected[] = {1444067662u, 283915646u, 2201182809u, 1949293298u, 800862710u, 2692652715u};
    for (int i=0; i<6; ++i) {
        draw(display, {static_cast<Expression>(i), 1, 0, 0, 0});
        assert(display.hash() == expected[i]);
    }

    // 1. Детерминированный Player (v04)
    Player player;
    assert(player.tick(0xfffffff0u, true));
    assert(!player.tick(10, true));
    assert(player.tick(600, true));
    assert(player.position() == 616);
    assert(!player.tick(605, false));
    assert(!player.tick(16000, false));
    assert(player.tick(17000, true));
    assert(player.position() == 616);
    assert(!player.tick(17066, true));
    assert(player.tick(17067, true));
    assert(player.tick(17000+cycleMs, true));
    assert(player.position() == 616);
    assert(!player.tick(17001+cycleMs, true));

    Player loop;
    int frames=0, last=-1000;
    bool seen[6]={};
    bool left=false, right=false;
    int changes=0;
    uint32_t previous=0;
    for(int ms=0; ms<cycleMs; ++ms) {
        if(!loop.tick(ms,true)) continue;
        assert(ms-last >= 67);
        last=ms;
        ++frames;
        auto p=loop.current();
        left |= p.dx<0;
        right |= p.dx>0;
        draw(display,p);
        const uint32_t hash=display.hash();
        if(hash!=previous) ++changes;
        previous=hash;
        assert(p.expression<=Sleep);
        if(p.amount==1) seen[p.expression]=true;
    }
    for(bool shown:seen) assert(shown);
    assert(left && right);
    assert(frames < 180 && changes < frames);

    // 2. Все 9 процедурных эффектов: в границах 128×64 и отличимы от чистого Smile
    draw(display, {Smile, 1, 0, 0, 0, EffectNone, 0});
    const uint32_t plainSmileHash = display.hash();
    for (int e = EffectRain; e <= EffectPrintError; ++e) {
        bool changedFromPlain = false;
        for (uint16_t phase = 0; phase < 1200; phase += 250) {
            draw(display, {Smile, 1, 0, 0, 0, static_cast<Effect>(e), phase});
            if (display.hash() != plainSmileHash) changedFromPlain = true;
        }
        assert(changedFromPlain);
    }

    // 3. Companion: антидребезг Wi-Fi, одно событие на переход
    Companion comp;
    comp.seed(12345u);
    Signals sig;
    sig.wifiConnected = true;
    assert(comp.observe(1000, sig) == EventNone); // baseline
    sig.wifiConnected = false;
    assert(comp.observe(2000, sig) == EventNone); // start drop timer
    assert(comp.observe(4500, sig) == EventNone); // < 3000 ms
    sig.wifiConnected = true;
    assert(comp.observe(4600, sig) == EventNone); // recovered before debounce -> no event
    sig.wifiConnected = false;
    assert(comp.observe(5000, sig) == EventNone);
    assert(comp.observe(7999, sig) == EventNone);
    assert(comp.observe(8000, sig) == EventWifiLost); // >= 3000 ms -> fires once
    assert(comp.observe(9000, sig) == EventNone);     // stays disconnected -> no repeat
    sig.wifiConnected = true;
    assert(comp.observe(9500, sig) == EventWifiRestored); // restored -> fires once
    assert(comp.observe(10000, sig) == EventNone);

    // 4. Companion: Bambu baseline и переходы без ложного старта
    sig.bambuConfigured = true;
    sig.bambuState = BambuFinish;
    assert(comp.observe(11000, sig) == EventNone); // initial Finish is baseline, not event
    sig.bambuState = BambuRunning;
    assert(comp.observe(12000, sig) == EventPrintStart);
    assert(comp.observe(13000, sig) == EventNone);
    sig.bambuState = BambuFinish;
    assert(comp.observe(14000, sig) == EventPrintFinish);
    sig.bambuState = BambuRunning;
    assert(comp.observe(15000, sig) == EventPrintStart);
    sig.bambuState = BambuFailed;
    assert(comp.observe(16000, sig) == EventPrintError);
    sig.bambuConfigured = false;
    sig.bambuState = BambuRunning;
    assert(comp.observe(17000, sig) == EventNone);

    // 5. Companion: приоритет одного фонового эффекта (ПК > Музыка > Погода) и удержание 10 с для ПК
    Signals amb;
    amb.weatherFresh = true;
    amb.weatherCode = 61; // rain
    amb.tempC = 32.0f;
    comp.observe(20000, amb);
    assert(comp.currentAmbientEffect() == EffectRain);

    amb.weatherCode = 73; // snow
    comp.observe(20100, amb);
    assert(comp.currentAmbientEffect() == EffectSnow);

    amb.weatherCode = 0; // clear hot
    comp.observe(20200, amb);
    assert(comp.currentAmbientEffect() == EffectHeat);

    amb.mediaPlaying = true;
    comp.observe(20300, amb);
    assert(comp.currentAmbientEffect() == EffectMusic); // music overrides weather

    amb.pcFresh = true;
    amb.cpuPercent = 92;
    comp.observe(21000, amb);
    assert(comp.currentAmbientEffect() == EffectMusic); // < 10 s hold
    comp.observe(30999, amb);
    assert(comp.currentAmbientEffect() == EffectMusic);
    comp.observe(31000, amb);
    assert(comp.currentAmbientEffect() == EffectHotPc); // >= 10 s -> overrides music

    amb.cpuPercent = 50;
    amb.memPercent = 40;
    comp.observe(32000, amb);
    assert(comp.currentAmbientEffect() == EffectMusic); // dropped below hysteresis

    // 6. Companion: внеочередной оверлей на 4 секунды, лимит 15 кадров/с и отмена
    comp.triggerEvent(40000, EventPrintFinish, true);
    assert(comp.isOverlayActive());
    int overlayFrames = 0;
    uint32_t lastOverlayTick = 0;
    for (uint32_t t = 40000; t < 44000; ++t) {
        if (comp.tick(t, false)) {
            if (overlayFrames > 0) assert(t - lastOverlayTick >= frameMs);
            lastOverlayTick = t;
            ++overlayFrames;
            draw(display, comp.current());
        }
    }
    assert(overlayFrames > 5 && overlayFrames <= 65);
    assert(comp.isOverlayActive());
    assert(!comp.tick(44000, false)); // 4000 ms elapsed -> overlay ends
    assert(!comp.isOverlayActive());
    assert(comp.currentEvent() == EventNone);

    // Отмена оверлея кнопкой
    comp.triggerEvent(50000, EventWifiLost, true);
    assert(comp.isOverlayActive());
    comp.cancelOverlay();
    assert(!comp.isOverlayActive());
    assert(comp.currentEvent() == EventNone);

    // Ручное подмигивание на собственном экране
    comp.triggerManualWink(60000);
    assert(comp.tick(60000, true));
    assert(comp.current().expression == Wink);

    // 7. Спокойная мимика на собственном экране соблюдает <= 15 кадров/с и паузу при скрытии
    Companion calm;
    calm.seed(999u);
    int calmFrames = 0;
    uint32_t lastCalm = 0;
    for (uint32_t t = 0; t < 60000; ++t) {
        if (calm.tick(t, true)) {
            if (calmFrames > 0) assert(t - lastCalm >= frameMs);
            lastCalm = t;
            ++calmFrames;
            draw(display, calm.current());
        }
    }
    assert(calmFrames > 10 && calmFrames < 250); // спокойный ритм без лишних перерисовок
    assert(!calm.tick(61000, false));

    // Порог должен держаться непрерывно. Гистерезис действует только после включения.
    Companion load;
    Signals pc;
    pc.pcFresh = true;
    pc.cpuPercent = 90;
    load.observe(0, pc);
    pc.cpuPercent = 80;
    load.observe(1000, pc);
    pc.cpuPercent = 90;
    load.observe(11000, pc);
    assert(load.currentAmbientEffect() == EffectNone);
    load.observe(21000, pc);
    assert(load.currentAmbientEffect() == EffectHotPc);
    pc.cpuPercent = 80;
    load.observe(22000, pc);
    assert(load.currentAmbientEffect() == EffectHotPc);
    pc.pcFresh = false;
    load.observe(23000, pc);
    assert(load.currentAmbientEffect() == EffectNone);

    Companion printer;
    Signals b;
    b.bambuConfigured = true;
    b.bambuState = BambuRunning;
    printer.observe(0, b);
    b.bambuState = BambuUnknown;
    printer.observe(100, b);
    b.bambuState = BambuFinish;
    assert(printer.observe(200, b) == EventNone);

    b.bambuState = BambuRunning;
    assert(printer.observe(300, b) == EventPrintStart);
    ++b.printerEpoch;
    b.bambuState = BambuFinish;
    assert(printer.observe(400, b) == EventNone);

    // Фоновый сигнал не должен отменять ограничение частоты кадров.
    Companion fast;
    Signals music;
    uint32_t previousFrame = 0;
    for (uint32_t t = 0; t < 5000; ++t) {
        music.mediaPlaying = (t / 50) % 2;
        fast.observe(t, music);
        if (fast.tick(t, true)) {
            if (t) assert(t - previousFrame >= frameMs);
            previousFrame = t;
        }
    }

    // Пауза между посещениями сохраняет даже неполную секунду ожидания.
    Companion brief;
    bool moved = false;
    for (uint32_t t = 0; t < 10000; ++t) {
        if (brief.tick(t, t % 2000 < 1000)) {
            draw(display, brief.current());
            moved |= display.hash() != plainSmileHash;
        }
    }
    assert(moved);

    Companion priority;
    priority.triggerEvent(0, EventWifiLost, true);
    priority.triggerEvent(500, EventPrintError, true);
    priority.triggerEvent(3500, EventWifiRestored, true);
    assert(priority.currentEvent() == EventPrintError);
    assert(!priority.tick(4000, false));
    assert(!priority.isOverlayActive());

    // Реакция на собственном экране завершается даже на границе 15 с.
    for (uint32_t start = 14900; start <= 15000; start += 100) {
        Companion own;
        Signals s;
        s.bambuConfigured = true;
        s.bambuState = BambuIdle;
        own.schedule(0, s, true, false, true);
        s.bambuState = BambuRunning;
        for (uint32_t t = start; t <= start + reactionMs; ++t) {
            const auto step = own.schedule(t, s, true, false, true);
            assert(!own.isOverlayActive() && !step.restore && !step.pausedMs);
            assert(step.switchDue(t, 0, 15000) == (t == start + reactionMs));
            own.tick(t, true);
        }
    }

    // Прерванный экран досматривается с сохранением остатка, в том числе при переполнении millis().
    for (uint32_t base : {0u, 0xffffd000u}) {
        Companion other;
        Signals s;
        s.bambuConfigured = true;
        s.bambuState = BambuIdle;
        other.schedule(base, s, false, false, true);
        s.bambuState = BambuRunning;
        uint32_t lastSwitch = base;
        for (uint32_t t = 10000; t <= 19000; ++t) {
            const auto step = other.schedule(base + t, s, false, false, true);
            lastSwitch += step.pausedMs;
            assert(other.isOverlayActive() == (t < 14000));
            assert(step.restore == (t == 14000));
            assert(step.switchDue(base + t, lastSwitch, 15000) == (t == 19000));
            other.tick(base + t, false);
        }
    }

    // Показ поверх закреплённого экрана не зависит от автоцикла. Блокировка снимает его сразу.
    Companion pinned;
    Signals link;
    pinned.schedule(0, link, false, false, true);
    link.wifiConnected = false;
    pinned.schedule(100, link, false, false, true);
    assert(pinned.schedule(3100, link, false, false, true).hold);
    auto interrupted = pinned.schedule(3300, link, false, true, true);
    assert(interrupted.restore && interrupted.pausedMs == 200 && !pinned.isOverlayActive());
    link.wifiConnected = true;
    assert(!pinned.schedule(3400, link, false, false, false).hold);
    assert(!pinned.schedule(3500, link, false, false, true).hold);
    link.bambuConfigured = true;
    link.bambuState = BambuIdle;
    pinned.schedule(3600, link, false, false, true);
    link.bambuState = BambuRunning;
    assert(!pinned.schedule(3700, link, false, true, true).hold);
    assert(!pinned.schedule(3800, link, false, false, true).hold);

    // Для этого зерна первый жест двойной, а следующий случайный выбор — взгляд.
    Companion blinking;
    blinking.seed(17);
    bool closed = false;
    int blinks = 0;
    for (uint32_t t = 0; t < 3000; ++t) {
        if (!blinking.tick(t, true)) continue;
        const bool blink = blinking.current().expression == Blink;
        if (blink && !closed) ++blinks;
        closed = blink;
    }
    assert(blinks == 2);

    // Пробуждение один раз за утро, вечером возможна зевота.
    Companion morning;
    Signals local;
    local.hasValidTime = true;
    local.localHour = 8;
    int wakeCount = 0;
    bool waking = false, yawned = false;
    for (uint32_t t = 0; t < 240000; t += 10) {
        if (t == 60000) local.localHour = 23;
        morning.observe(t, local);
        if (!morning.tick(t, true)) continue;
        const auto& face = morning.current();
        draw(display, face);
        if (face.expression == Wake && !waking) ++wakeCount;
        waking = face.expression == Wake;
        yawned |= face.expression == Yawn;
    }
    assert(wakeCount == 1 && yawned);
    for (int i = 0; i <= 100; ++i) {
        draw(display, {Yawn, i / 100.f, 0, 0, 0});
        draw(display, {Wake, i / 100.f, 0, 0, 0});
    }

    return 0;
}
