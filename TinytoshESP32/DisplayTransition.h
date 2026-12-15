#pragma once

#include <stdint.h>
#include <string.h>

enum AnimType {
  ANIM_NONE,
  ANIM_SLIDE_HORIZONTAL,
  ANIM_SLIDE_VERTICAL,
  ANIM_DISSOLVE,
  ANIM_CURTAIN,
  ANIM_BLINDS,
  ANIM_RANDOM
};

// Один кадр за проход основного цикла. Оба исходных буфера принадлежат DisplayService.
class DisplayTransition {
public:
    void begin(int type, uint32_t now) {
        effect = type >= ANIM_SLIDE_HORIZONTAL && type <= ANIM_BLINDS ? type : ANIM_NONE;
        frame = 0;
        due = now;
    }
    void cancel() { effect = ANIM_NONE; }
    bool active() const { return effect != ANIM_NONE; }

    bool render(uint32_t now, const uint8_t* previous, const uint8_t* next, uint8_t* out) const {
        if (!active() || int32_t(now - due) < 0) return false;
        if (effect == ANIM_DISSOLVE) {
            static constexpr uint8_t masks[] = {0x80, 0xc0, 0xe0, 0xe4, 0xf4, 0xfc, 0xfe, 0xff};
            const uint8_t mask = masks[frame];
            for (int i = 0; i < 1024; ++i) out[i] = (next[i] & mask) | (previous[i] & ~mask);
            return true;
        }
        for (int page = 0; page < 8; ++page) {
            const int base = page * 128;
            switch (effect) {
                case ANIM_SLIDE_HORIZONTAL: {
                    const int offset = frame * 8;
                    memcpy(out + base, previous + base + offset, 128 - offset);
                    memcpy(out + base + 128 - offset, next + base, offset);
                    break;
                }
                case ANIM_SLIDE_VERTICAL: {
                    const int row = page + frame;
                    memcpy(out + base, row < 8 ? previous + row * 128 : next + (row - 8) * 128, 128);
                    break;
                }
                case ANIM_CURTAIN: {
                    const int left = 64 - frame * 4;
                    memcpy(out + base, previous + base, left);
                    memcpy(out + base + left, next + base + left, 128 - 2 * left);
                    memcpy(out + base + 128 - left, previous + base + 128 - left, left);
                    break;
                }
                case ANIM_BLINDS:
                    for (int x = base; x < base + 128; x += 16) {
                        const int width = frame * 2;
                        memcpy(out + x, next + x, width);
                        memcpy(out + x + width, previous + x + width, 16 - width);
                    }
                    break;
            }
        }
        return true;
    }

    void sent(uint32_t now) {
        if (!active()) return;
        static constexpr uint8_t counts[] = {0, 17, 9, 8, 17, 9};
        static constexpr uint8_t gaps[] = {0, 0, 10, 10, 0, 5};
        // «Жалюзи» начинают движение сразу после исходного кадра.
        due = now + (effect == ANIM_BLINDS && frame == 0 ? 0 : gaps[effect]);
        if (++frame >= counts[effect]) cancel();
    }

private:
    uint32_t due = 0;
    uint8_t effect = ANIM_NONE;
    uint8_t frame = 0;
};
