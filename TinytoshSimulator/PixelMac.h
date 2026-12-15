#pragma once

#include <stdint.h>
#include <math.h>

// Один и тот же рисунок для устройства, автономного скетча Wokwi и хост-тестов.
namespace PixelMac {
enum Expression : uint8_t { Blink, Smile, Wink, Curious, Joy, Sleep, Right, Left, Wake, Yawn };

enum Effect : uint8_t {
    EffectNone = 0,
    EffectRain,
    EffectSnow,
    EffectHeat,
    EffectMusic,
    EffectHotPc,
    EffectWifiOff,
    EffectWifiOn,
    EffectPrintStart,
    EffectPrintError
};

enum BambuState : uint8_t {
    BambuUnknown = 0,
    BambuIdle,
    BambuPrepare,
    BambuRunning,
    BambuPaused,
    BambuFinish,
    BambuFailed
};

enum Event : uint8_t {
    EventNone = 0,
    EventWifiLost,
    EventWifiRestored,
    EventPrintStart,
    EventPrintFinish,
    EventPrintError
};

struct Pose {
    Expression expression;
    float amount;
    int8_t dx, dy;
    uint16_t phase; // мс от начала эпизода для искр и букв сна
    Effect effect = EffectNone;
    uint16_t effectPhase = 0;
};

struct Signals {
    bool wifiConnected = true;
    bool hasValidTime = false;
    int8_t localHour = -1; // 0..23, -1 если время ещё не синхронизировано

    bool weatherFresh = false;
    int16_t weatherCode = -1;
    float tempC = 0.0f;

    bool pcFresh = false;
    uint8_t cpuPercent = 0;
    uint8_t memPercent = 0;

    bool mediaPlaying = false;

    uint32_t printerEpoch = 0;
    bool bambuConfigured = false;
    BambuState bambuState = BambuUnknown;
};

constexpr uint16_t cycleMs = 24150;
constexpr uint16_t frameMs = 67; // не более 15 кадров/с
constexpr uint16_t reactionMs = 4000;
constexpr uint16_t wifiDebounceMs = 3000;
constexpr uint16_t highPcHoldMs = 10000;

// Смещение на ширину OLED даёт округление как в Math.round даже при отрицательном сдвиге.
inline int rounded(float v) { return int(v + 128.5f) - 128; }
inline float ease(float t) { return t*t*(3-2*t); }

struct Gesture {
    uint16_t start, rise, hold, fall;
    Expression expression;
};

inline Pose pose(uint16_t ms, uint16_t* wait = nullptr) {
    // Время от начала полного цикла. Движение, удержание и возврат в мс.
    static constexpr Gesture gestures[] = {
        {550,220,560,280,Right}, {1860,90,75,135,Blink}, {2420,180,700,260,Left},
        {4580,180,680,290,Wink}, {6630,480,1600,520,Curious},
        {9870,85,82,120,Blink}, {10310,80,65,130,Blink},
        {11390,300,1980,390,Joy},
        {15100,220,560,280,Right}, {16410,90,75,135,Blink}, {16970,180,700,260,Left},
        {19150,820,2950,780,Sleep}
    };
    Pose p{Smile,1,0,0,0,EffectNone,0};
    uint16_t interval = cycleMs - ms + gestures[0].start;
    for (const auto& g : gestures) {
        int t = int(ms) - g.start;
        if (t < 0) { interval = -t; break; }
        if (t >= g.rise+g.hold+g.fall) continue;

        interval = frameMs;
        p.expression = g.expression;
        if (t < g.rise) p.amount = ease(float(t)/g.rise);
        else if (t < g.rise + g.hold) {
            interval = g.rise+g.hold-t;
            if (g.expression == Joy && interval > 200) interval = 200;
            if (g.expression == Sleep && interval > 500) interval = 500;
        } else p.amount = ease(float(g.rise+g.hold+g.fall-t)/g.fall);
        if (g.expression == Joy) p.phase = t+90;
        if (g.expression == Sleep) p.phase = t+100;
        if (g.expression == Left || g.expression == Right) {
            p.dx = rounded((g.expression == Left ? -6 : 6)*p.amount);
            p.dy = -rounded(2*p.amount);
            p.expression = Smile;
        }
        break;
    }
    if (wait) *wait = interval < frameMs ? frameMs : interval;
    return p;
}

class Player {
    uint32_t last = 0;
    uint16_t elapsed = 0, wait = 0;
    bool running = false;
    Pose frame{Smile,1,0,0,0,EffectNone,0};
public:
    const Pose& current() const { return frame; }
    uint16_t position() const { return elapsed; }

    // Скрытый экран не расходует время сюжета. При задержке пропускаем кадры.
    bool tick(uint32_t now, bool visible) {
        if (!visible) { running = false; return false; }
        if (running) {
            const uint32_t delta = now-last;
            if (delta < wait) return false;
            elapsed = (elapsed + (delta % cycleMs)) % cycleMs;
        }
        running = true;
        last = now;
        frame = pose(elapsed, &wait);
        return true;
    }
};

// Общее решение для прошивки и симулятора. При возврате сохраняем остаток интервала.
struct CycleStep {
    uint32_t pausedMs;
    bool restore;
    bool hold;

    bool switchDue(uint32_t now, uint32_t lastSwitch, uint32_t interval) const {
        return !hold && now - lastSwitch >= interval;
    }
};

// Естественная мимика, фоновые реакции на собственном экране и внеочередные реакции Wi-Fi/Bambu.
class Companion {
    enum Mood : uint8_t { MoodDay = 0, MoodMorning, MoodEvening };

    uint32_t rng = 0x5A17C321u;
    uint32_t lastTick = 0;
    uint32_t visibleMs = 0;
    uint32_t gestureStart = 0;
    uint32_t nextGestureAt = 1800;
    uint32_t eventStart = 0;
    uint32_t wifiDropStart = 0;
    uint32_t pcHighStart = 0;
    uint32_t effectEpoch = 0;
    uint32_t lastPrinterEpoch = 0;

    uint16_t waitMs = 0;
    uint16_t gRise = 0, gHold = 0, gFall = 0;

    Pose frame{Smile,1,0,0,0,EffectNone,0};

    Expression activeGesture = Smile;
    Effect ambientEffect = EffectNone;
    Mood mood = MoodDay;
    BambuState lastBambu = BambuUnknown;
    Event activeEvent = EventNone;

    bool rendered = false;
    bool running = false;
    bool gestureActive = false;
    bool wakePending = false;
    bool doubleBlinkPending = false;
    bool overlayActive = false;
    bool forceRender = false;
    bool wifiInitialized = false;
    bool wifiStable = true;
    bool wifiDropTiming = false;
    bool pcHighTiming = false;
    bool pcHighActive = false;

    uint32_t nextRand() {
        uint32_t x = rng ? rng : 0x5A17C321u;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rng = x;
        return x;
    }

    uint32_t randRange(uint32_t minVal, uint32_t maxVal) {
        if (maxVal <= minVal) return minVal;
        return minVal + (nextRand() % (maxVal - minVal + 1));
    }

    static bool isRainCode(int16_t code) {
        return (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || (code >= 95 && code <= 99);
    }

    static bool isSnowCode(int16_t code) {
        return (code >= 71 && code <= 77) || (code >= 85 && code <= 86);
    }

    static uint16_t effectStepMs(Effect e) {
        switch (e) {
            case EffectRain:
            case EffectHotPc:
            case EffectWifiOff:
            case EffectWifiOn:
            case EffectPrintStart:
            case EffectPrintError:
                return 250;
            case EffectSnow:
            case EffectHeat:
            case EffectMusic:
                return 333;
            default:
                return 0;
        }
    }

    static Pose evalEnvelope(Expression expr, uint32_t t, uint16_t rise, uint16_t hold, uint16_t fall,
                             Effect eff, uint16_t effPhase, uint16_t& nextWait) {
        Pose p{Smile, 1.0f, 0, 0, 0, eff, effPhase};
        const uint32_t total = uint32_t(rise) + hold + fall;
        if (t >= total) {
            nextWait = frameMs;
            return p;
        }
        p.expression = expr;
        nextWait = frameMs;
        if (t < rise) {
            p.amount = rise > 0 ? ease(float(t) / rise) : 1.0f;
        } else if (t < uint32_t(rise) + hold) {
            p.amount = 1.0f;
            uint32_t rem = uint32_t(rise) + hold - t;
            uint16_t step = rem > 60000u ? 60000u : uint16_t(rem);
            if (expr == Joy && step > 200) step = 200;
            if (expr == Sleep && step > 500) step = 500;
            const uint16_t effStep = effectStepMs(eff);
            if (effStep > 0 && step > effStep) step = effStep;
            nextWait = step < frameMs ? frameMs : step;
        } else {
            const uint32_t tail = total - t;
            p.amount = fall > 0 ? ease(float(tail) / fall) : 0.0f;
        }
        if (expr == Joy) p.phase = uint16_t((t + 90) & 0xFFFFu);
        if (expr == Sleep) p.phase = uint16_t((t + 100) & 0xFFFFu);
        if (expr == Left || expr == Right) {
            p.dx = rounded((expr == Left ? -6 : 6) * p.amount);
            p.dy = -rounded(2 * p.amount);
            p.expression = Smile;
        }
        return p;
    }

    void startGesture(Expression expr, uint16_t rise, uint16_t hold, uint16_t fall) {
        activeGesture = expr;
        gRise = rise;
        gHold = hold;
        gFall = fall;
        gestureStart = visibleMs;
        gestureActive = true;
    }

    void scheduleNextGesture() {
        if (doubleBlinkPending) {
            nextGestureAt = visibleMs + 160;
            return;
        }
        const uint32_t gap = (mood == MoodEvening)
            ? randRange(3800, 7600)
            : randRange(3200, 6800);
        nextGestureAt = visibleMs + gap;
    }

    void pickIdleGesture() {
        if (doubleBlinkPending) {
            doubleBlinkPending = false;
            startGesture(Blink, 80, 65, 130);
            return;
        }
        if (wakePending) {
            wakePending = false;
            startGesture(Wake, 280, 280, 980);
            return;
        }
        const uint32_t r = nextRand() % 100;
        if (mood == MoodEvening && r < 12) {
            startGesture(Yawn, 540, 660, 620);
        } else if (mood == MoodEvening && r < 24) {
            startGesture(Sleep, 650, 2200, 650);
        } else if (ambientEffect == EffectMusic && r < 22) {
            startGesture(Joy, 260, 1400, 320);
        } else if (ambientEffect == EffectHotPc && r < 26) {
            startGesture(Curious, 380, 1400, 420);
        } else if (mood == MoodMorning && r < 18) {
            startGesture(Joy, 260, 1300, 320);
        } else if (r < 54) {
            startGesture(Blink, 85, 75, 130);
            doubleBlinkPending = ((nextRand() % 100) < 18);
        } else if (r < 72) {
            startGesture(Right, 210, 560, 270);
        } else if (r < 88) {
            startGesture(Left, 210, 620, 270);
        } else if (r < 95) {
            startGesture(Wink, 180, 640, 280);
        } else {
            startGesture(Curious, 420, 1400, 460);
        }
    }

    void renderEvent(uint32_t now) {
        const uint32_t t = now - eventStart;
        Expression expr = Joy;
        Effect eff = EffectNone;
        uint16_t rise = 260, hold = 3300, fall = 440;
        switch (activeEvent) {
            case EventWifiLost:
                expr = Curious;
                eff = EffectWifiOff;
                rise = 320; hold = 3240; fall = 440;
                break;
            case EventWifiRestored:
                expr = Joy;
                eff = EffectWifiOn;
                rise = 260; hold = 3300; fall = 440;
                break;
            case EventPrintStart:
                expr = Wink;
                eff = EffectPrintStart;
                rise = 220; hold = 3360; fall = 420;
                break;
            case EventPrintFinish:
                expr = Joy;
                eff = EffectNone; // Joy уже рисует искры
                rise = 280; hold = 3280; fall = 440;
                break;
            case EventPrintError:
                expr = Curious;
                eff = EffectPrintError;
                rise = 280; hold = 3280; fall = 440;
                break;
            default:
                break;
        }
        const uint16_t effPhase = uint16_t(t & 0xFFFFu);
        frame = evalEnvelope(expr, t, rise, hold, fall, eff, effPhase, waitMs);
    }

public:
    void seed(uint32_t s) { rng = s ? s : 0x5A17C321u; }
    const Pose& current() const { return frame; }
    bool isOverlayActive() const { return overlayActive; }
    Event currentEvent() const { return activeEvent; }
    Effect currentAmbientEffect() const { return ambientEffect; }

    // Наблюдает за внешними сигналами на каждом проходе loop(), даже когда показан другой экран.
    // Возвращает событие, если только что произошёл переход состояния Wi-Fi или Bambu.
    Event observe(uint32_t now, const Signals& s) {
        Event detected = EventNone;

        // 1. Wi-Fi с антидребезгом на обрыв
        if (!wifiInitialized) {
            wifiInitialized = true;
            wifiStable = s.wifiConnected;
            wifiDropTiming = false;
        } else if (wifiStable) {
            if (!s.wifiConnected) {
                if (!wifiDropTiming) {
                    wifiDropTiming = true;
                    wifiDropStart = now;
                } else if ((now - wifiDropStart) >= wifiDebounceMs) {
                    wifiStable = false;
                    wifiDropTiming = false;
                    detected = EventWifiLost;
                }
            } else {
                wifiDropTiming = false;
            }
        } else {
            if (s.wifiConnected) {
                wifiStable = true;
                wifiDropTiming = false;
                detected = EventWifiRestored;
            }
        }

        // 2. Принтер Bambu (первое полученное состояние — базовая точка без ложного события)
        // Обе посылки могут прийти между кадрами, минуя промежуточный SYNCING.
        if (s.printerEpoch != lastPrinterEpoch) {
            lastPrinterEpoch = s.printerEpoch;
            lastBambu = BambuUnknown;
        }
        if (!s.bambuConfigured || s.bambuState == BambuUnknown) {
            lastBambu = BambuUnknown;
        } else {
            if (lastBambu == BambuUnknown) {
                lastBambu = s.bambuState;
            } else if (s.bambuState != lastBambu) {
                if (s.bambuState == BambuRunning &&
                    (lastBambu == BambuIdle || lastBambu == BambuPrepare ||
                     lastBambu == BambuFinish || lastBambu == BambuFailed)) {
                    detected = EventPrintStart;
                } else if (s.bambuState == BambuFinish &&
                           (lastBambu == BambuRunning || lastBambu == BambuPaused)) {
                    detected = EventPrintFinish;
                } else if (s.bambuState == BambuFailed &&
                           (lastBambu == BambuRunning || lastBambu == BambuPrepare ||
                            lastBambu == BambuPaused)) {
                    detected = EventPrintError;
                }
                lastBambu = s.bambuState;
            }
        }

        // 3. Длительная высокая нагрузка ПК
        if (s.pcFresh && (s.cpuPercent >= 85 || s.memPercent >= 90)) {
            if (!pcHighTiming) {
                pcHighTiming = true;
                pcHighStart = now;
            } else if (!pcHighActive && (now - pcHighStart) >= highPcHoldMs) {
                pcHighActive = true;
            }
        } else {
            pcHighTiming = false;
            if (!s.pcFresh || (s.cpuPercent < 75 && s.memPercent < 85)) pcHighActive = false;
        }

        // 4. Один фоновый эффект с приоритетом: ПК > Музыка > Погода
        Effect nextAmbient = EffectNone;
        if (pcHighActive) {
            nextAmbient = EffectHotPc;
        } else if (s.mediaPlaying) {
            nextAmbient = EffectMusic;
        } else if (s.weatherFresh) {
            if (isRainCode(s.weatherCode)) nextAmbient = EffectRain;
            else if (isSnowCode(s.weatherCode)) nextAmbient = EffectSnow;
            else if (s.tempC >= 30.0f) nextAmbient = EffectHeat;
        }
        if (nextAmbient != ambientEffect) {
            ambientEffect = nextAmbient;
            effectEpoch = now;
            forceRender = true;
        }

        // 5. Настроение по времени суток
        const Mood previousMood = mood;
        if (s.hasValidTime && s.localHour >= 0 && s.localHour <= 23) {
            if (s.localHour >= 22 || s.localHour < 6) mood = MoodEvening;
            else if (s.localHour < 10) mood = MoodMorning;
            else mood = MoodDay;
        } else {
            mood = MoodDay;
        }

        if (mood != previousMood) wakePending = mood == MoodMorning;
        return detected;
    }

    // У событий Wi-Fi один приоритет, актуально последнее состояние связи.
    static uint8_t priority(Event ev) {
        switch (ev) {
            case EventPrintError: return 4;
            case EventPrintFinish: return 3;
            case EventPrintStart: return 2;
            case EventWifiLost:
            case EventWifiRestored: return 1;
            default: return 0;
        }
    }

    void triggerEvent(uint32_t now, Event ev, bool asOverlay) {
        if (ev == EventNone) return;
        if (activeEvent != EventNone && now - eventStart < reactionMs) {
            if (priority(ev) < priority(activeEvent) || ev == activeEvent) return;
            // Меняем выражение в текущем окне, не отодвигая возврат.
        } else {
            eventStart = now;
            overlayActive = asOverlay;
        }
        activeEvent = ev;
        forceRender = true;
    }

    // Вызывать до проверки автоцикла, чтобы не потерять событие на границе интервала.
    CycleStep schedule(uint32_t now, const Signals& signals, bool ownScreen,
                       bool blocked, bool allowPopups) {
        const Event ev = observe(now, signals);
        CycleStep step{0, false, false};
        if (activeEvent != EventNone &&
            (blocked || (overlayActive && !allowPopups) || now - eventStart >= reactionMs)) {
            if (overlayActive) {
                step.pausedMs = now - eventStart;
                step.restore = true;
            }
            cancelOverlay();
        }
        if (!blocked && (ownScreen || allowPopups)) triggerEvent(now, ev, !ownScreen);
        step.hold = activeEvent != EventNone;
        return step;
    }

    void triggerManualWink(uint32_t now) {
        if (activeEvent != EventNone) return;
        if (running) {
            visibleMs += now - lastTick;
            running = false;
        }
        doubleBlinkPending = false;
        startGesture(Wink, 160, 520, 240);
        forceRender = true;
    }

    void cancelOverlay() {
        if (activeEvent != EventNone) frame = {Smile, 1, 0, 0, 0};
        overlayActive = false;
        activeEvent = EventNone;
        running = false;
        forceRender = false;
    }

    bool tick(uint32_t now, bool visible) {
        if (activeEvent != EventNone && now - eventStart >= reactionMs) cancelOverlay();
        if (!visible && !overlayActive) {
            // Даже если следующий жест ещё далеко, учитываем время до скрытия.
            if (running && activeEvent == EventNone) visibleMs += now - lastTick;
            running = false;
            return false;
        }

        const uint32_t delta = now - lastTick;
        if (rendered && delta < frameMs) return false;
        if (running && !forceRender && delta < waitMs) return false;
        if (running && activeEvent == EventNone) visibleMs += delta;

        rendered = true;
        running = true;
        forceRender = false;
        lastTick = now;

        if (activeEvent != EventNone) {
            renderEvent(now);
            return true;
        }

        // Собственный экран: естественная мимика + один фоновый эффект
        if (gestureActive) {
            const uint32_t gt = visibleMs - gestureStart;
            const uint32_t total = uint32_t(gRise) + gHold + gFall;
            if (gt >= total) {
                gestureActive = false;
                scheduleNextGesture();
            }
        }
        if (!gestureActive && int32_t(visibleMs - nextGestureAt) >= 0) {
            pickIdleGesture();
        }

        const uint16_t effPhase = uint16_t((now - effectEpoch) & 0xFFFFu);
        if (gestureActive) {
            const uint32_t gt = visibleMs - gestureStart;
            frame = evalEnvelope(activeGesture, gt, gRise, gHold, gFall, ambientEffect, effPhase, waitMs);
        } else {
            frame = {Smile, 1.0f, 0, 0, 0, ambientEffect, effPhase};
            uint32_t untilNext = (int32_t(nextGestureAt - visibleMs) > 0) ? (nextGestureAt - visibleMs) : frameMs;
            uint16_t step = untilNext > 60000u ? 60000u : uint16_t(untilNext);
            const uint16_t effStep = effectStepMs(ambientEffect);
            if (effStep > 0 && step > effStep) step = effStep;
            waitMs = step < frameMs ? frameMs : step;
        }
        return true;
    }
};

template<class Display>
void draw(Display& d, const Pose& p) {
    d.clearDisplay();
    auto box = [&](int x,int y,int w,int h) {
        if (w <= 0 || h <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > 128) w = 128 - x;
        if (y + h > 64) h = 64 - y;
        if (w > 0 && h > 0) d.fillRect(x,y,w,h,1);
    };
    auto pill = [&](int cx,int y,int w,int h) {
        const int x = cx-w/2;
        const int r = h<5 ? 1 : 2;
        box(x,y+r,w,h-2*r);
        for (int i=1; i<=r; ++i) box(x+i,y+r-i,w-2*i,h-2*r+2*i);
    };
    auto amount = [&](Expression e) { return p.expression == e ? p.amount : 0.f; };
    const float blink=amount(Blink), wink=amount(Wink), curious=amount(Curious);
    const float joy=amount(Joy), yawn=amount(Yawn), wake=amount(Wake);
    const float sleep=amount(Sleep)+wake+yawn;

    static constexpr uint8_t profile[] = {
        66,65,65,64,64,64,63,63,62,62,61,61,60,60,60,59,59,58,
        58,58,57,57,57,56,56,56,56,55,55,55,55,54,54,54,54
    };
    for (int y=0; y<35; ++y) box(profile[y],y,3,1);
    box(54,33,14,3);

    for (int side=0; side<2; ++side) {
        const float close=blink+side*wink+joy+sleep;
        const int x=rounded((side ? 93 : 35)+p.dx+curious*(side ? 5 : 6)
                            +joy*(side ? 1 : -1)-sleep*(side ? 1 : 3));
        if (close < .58f) {
            const float f=ease(close/.58f);
            pill(x,rounded(13+p.dy-2*curious+8*f),7+2*rounded(3*f),rounded(15-12*f));
        } else {
            const float f=ease((close-.58f)/.42f);
            const int radius=rounded(6+f*(blink ? 2 : 4));
            const float y=21+p.dy+f*(blink ? 0 : sleep ? 6 : joy ? -7 : -5);
            for (int i=-radius; i<=radius; ++i) {
                const float bend=blink ? 0 : (sleep ? -f : f)*rounded(i*i*.055f);
                box(x+i,rounded(y+bend),1,blink ? 3 : 4);
            }
        }
        for (int k=0; k<rounded(8*(wink+joy)); ++k)
            box((side ? 104 : 12)+6*(k/4)+k%4,41-k%4,2,2);
    }
    if (curious>.2f) {
        const int y=rounded(10-5*curious);
        box(95-rounded(curious*6),y,rounded(curious*12),2);
        if (curious>.65f) { box(87,y+1,3,2); box(100,y+1,3,2); }
    }
    if (yawn > .65f) {
        const int half = rounded(3 + 5*ease((yawn-.65f)/.35f));
        pill(64,49-half,2*half-1,2*half);
    } else if (curious>.8f) {
        const int h=rounded(4+6*ease((curious-.8f)/.2f));
        pill(71,52-h/2,10,h);
    } else {
        const float narrow=ease(curious/.8f)+.65f*ease(yawn/.65f);
        const int width=rounded(36-2*joy-17*sleep-32*narrow);
        const float depth=11+4*joy-7*sleep-11*narrow;
        const float tilt=1+3*wink-joy-sleep-narrow;
        for (int i=-width; i<=width; ++i) {
            const float t=float(i)/width;
            const float y=52+2*joy-sleep-2*narrow-depth*t*t*(.65f+.35f*t*t)-tilt*t;
            box(64+rounded(7*ease(curious/.8f))+i,rounded(y),1,4);
        }
    }
    if (joy>.35f) {
        const float size=joy*(.75f+.25f*cosf(p.phase*.006f));
        for (int i=0;i<2;++i) {
            const int x=i?16:112, y=i?25:10, s=rounded((i?3:4)*size);
            box(x-s,y,2*s+1,1); box(x,y-s,1,2*s+1); box(x-1,y-1,3,3);
        }
    }
    if (wake > .15f && wake < .85f) {
        // При пробуждении брови приподнимаются, пока открываются глаза.
        const int y = rounded(7 - 3*sinf(wake*3.14159f));
        box(29,y,11,2);
        box(88,y,11,2);
    }
    if (amount(Sleep)>.35f) {
        for (int s=1;s<=2;++s) {
            if (s==2 && sleep<.75f) break;
            const int x=s==1?104:114;
            const int y=(s==1?11:2)+rounded(1.7f*sinf(p.phase*.003f*s)+5*(1-sleep));
            box(x,y,5*s,s); box(x,y+4*s,5*s,s);
            for (int k=1;k<=3;++k) box(x+(4-k)*s,y+k*s,s,s);
        }
    }

    // Дополнительные процедурные эффекты по краям кадра (не перекрывают лицо).
    const uint16_t step = p.effectPhase / 250;
    switch (p.effect) {
        case EffectNone:
            break;
        case EffectRain: {
            static constexpr uint8_t rx[6] = {5, 11, 17, 110, 116, 122};
            static constexpr uint8_t ro[6] = {0, 18, 36, 10, 28, 46};
            for (int i = 0; i < 6; ++i) {
                const int y = (ro[i] + int((step * 7) % 58)) % 58 + 2;
                box(rx[i], y, 1, 4);
                box(rx[i] - 1, y + 3, 1, 2);
            }
            break;
        }
        case EffectSnow: {
            static constexpr uint8_t sx[6] = {6, 13, 19, 109, 115, 121};
            static constexpr uint8_t so[6] = {2, 22, 42, 12, 32, 50};
            const uint16_t sstep = p.effectPhase / 333;
            for (int i = 0; i < 6; ++i) {
                const int y = (so[i] + int((sstep * 4) % 58)) % 58 + 2;
                const int sway = ((sstep + i) & 1) ? 1 : -1;
                box(sx[i] + sway, y, 2, 2);
            }
            break;
        }
        case EffectHeat: {
            const int lift = int((p.effectPhase / 333) % 3);
            for (int s = 0; s < 2; ++s) {
                const int bx = s ? 115 : 8;
                for (int k = 0; k < 4; ++k) {
                    const int ox = ((k + lift) & 1) ? 1 : 0;
                    box(bx + ox, 16 - k * 3 - lift, 2, 2);
                }
            }
            // Небольшая капля у правого виска
            const int dy = int((p.effectPhase / 333) % 2);
            box(106, 13 + dy, 1, 2);
            box(105, 15 + dy, 3, 3);
            break;
        }
        case EffectMusic: {
            const uint16_t mstep = p.effectPhase / 333;
            const int y1 = 8 + ((mstep & 1) ? 0 : 2);
            const int y2 = 34 + ((mstep & 1) ? 2 : 0);
            auto note = [&](int x, int y) {
                box(x, y + 4, 3, 2);
                box(x + 2, y, 1, 5);
                box(x + 3, y, 2, 2);
            };
            note(6, y1);
            note(114, y2);
            break;
        }
        case EffectHotPc: {
            const int bob = int(step % 2);
            // Капля пота слева и три короткие волны жара в верхнем левом углу
            box(17, 11 + bob, 1, 2);
            box(16, 13 + bob, 3, 3);
            for (int i = 0; i < 3; ++i) {
                const int ox = ((step + i) & 1) ? 1 : 0;
                box(5 + i * 3 + ox, 5 + (i & 1), 1, 5);
            }
            break;
        }
        case EffectWifiOff: {
            if ((step & 1) == 0) {
                // Значок Wi-Fi в левом верхнем углу с перечёркиванием
                box(6, 5, 9, 1);
                box(8, 8, 5, 1);
                box(10, 11, 2, 2);
                for (int k = 0; k < 10; ++k) box(5 + k, 4 + k, 2, 1);
            }
            break;
        }
        case EffectWifiOn: {
            const uint8_t bars = uint8_t((step % 3) + 1);
            box(10, 11, 2, 2);
            if (bars >= 2) box(8, 8, 6, 1);
            if (bars >= 3) box(6, 5, 10, 1);
            break;
        }
        case EffectPrintStart: {
            // Миниатюрное сопло над строкой печати в левом верхнем углу
            const int nx = 6 + int(step % 7);
            box(nx, 4, 5, 2);
            box(nx + 1, 6, 3, 2);
            box(nx + 2, 8, 1, 2);
            box(5, 11, nx - 2, 2);
            box(5, 14, 12, 1);
            break;
        }
        case EffectPrintError: {
            if ((step & 1) == 0) {
                box(9, 4, 3, 7);
                box(9, 13, 3, 3);
            }
            break;
        }
    }
}
} // namespace PixelMac
