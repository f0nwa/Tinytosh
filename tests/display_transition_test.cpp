#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "DisplayTransition.h"

int main() {
    uint8_t previous[1024], next[1024], pixels[1024];
    for (int i = 0; i < 1024; ++i) {
        previous[i] = uint8_t(i * 7 + i / 128);
        next[i] = uint8_t(i * 31 + (i / 128) * 11);
    }
    DisplayTransition transition;
    constexpr int frames[] = {0, 17, 9, 8, 17, 9};
    for (int effect = ANIM_NONE; effect <= ANIM_BLINDS; ++effect) {
        uint32_t now = 0xffffff90u;
        transition.begin(effect, now);
        int sent = 0;
        while (transition.active()) {
            assert(sent < frames[effect]);
            assert(transition.render(now, previous, next, pixels));
            ++sent;
            now += 26;  // имитация одной передачи OLED
            transition.sent(now);
            if (sent == 1 && effect != ANIM_DISSOLVE)
                assert(!memcmp(previous, pixels, sizeof pixels));
            int pause = effect == ANIM_BLINDS && sent > 1 ? 5 :
                        (effect == ANIM_SLIDE_VERTICAL || effect == ANIM_DISSOLVE) ? 10 : 0;
            if (pause) assert(!transition.render(now + pause - 1, previous, next, pixels));
            now += pause;
        }
        assert(sent == frames[effect]);
        if (sent) assert(!memcmp(next, pixels, sizeof pixels));
        assert(!transition.render(now, previous, next, pixels));
    }

    transition.begin(ANIM_CURTAIN, 0);
    assert(transition.render(0, previous, next, pixels));
    transition.sent(25);
    transition.begin(ANIM_SLIDE_HORIZONTAL, 30);
    assert(transition.render(30, previous, next, pixels));
    assert(!memcmp(previous, pixels, sizeof pixels));
    transition.cancel();
    assert(!transition.active() && !transition.render(100, previous, next, pixels));
    puts("display_transition_test: passed");
}
