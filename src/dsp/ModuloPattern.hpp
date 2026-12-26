// A pattern over sixteen channels and time, from one line of arithmetic:
//
//     value = (slant x channel + speed x tick + shift) mod modulo
//
// A channel is open while its value is below a share of the modulo (width).
// Slant alone gives stripes across the channels, speed alone makes all of them
// pulse together, both give diagonals and weaves. Plain C++11, no dependencies.
#pragma once
#include <cstdint>
#include "FilterBankEngine.hpp"

namespace fd {

static const int PATTERN_MODULO_MIN = 2, PATTERN_MODULO_MAX = 16;
static const int PATTERN_SLANT_MAX = 15;   // slant runs 0..15
static const int PATTERN_SPEED_MAX = 8;    // speed runs -8..8: left of the middle the pattern runs the other way
static const int PATTERN_SHIFT_MAX = 15;   // shift runs 0..15 on the knob; any whole number works
static const int PATTERN_TRIM_MAX = 7;     // a channel's own modulo lies this far from the common one, either way

struct PatternSettings {
    int slant = 1;        // added per channel
    int speed = 1;        // added per tick
    int modulo = 8;       // what the count runs up to
    int shift = 0;        // moves the whole pattern
    float width = 0.25f;  // 0..1: the share of every cycle that is open
    bool each = false;    // every channel counts to its own modulo
    int trim[NUM_BANDS] = {};
};

inline int patternModulo(const PatternSettings& s, int channel) {
    int modulo = s.modulo + (s.each ? s.trim[channel] : 0);
    return modulo < PATTERN_MODULO_MIN ? PATTERN_MODULO_MIN : (modulo > PATTERN_MODULO_MAX ? PATTERN_MODULO_MAX : modulo);
}

// Where the count stands. Speed is added on every tick, so turning SPEED while
// it runs goes on from where the pattern is instead of jumping somewhere else.
struct PatternCounter {
    int64_t steps = 0;   // all the speeds added up
    int64_t ticks = 0;
    void reset() { steps = ticks = 0; }
    void advance(int speed) {
        steps += speed;
        ticks++;
    }
};

// Everything below comes in two forms: at a number of `steps` (what a
// PatternCounter holds), and at a `tick` for a speed that never changed.
inline int64_t patternCountAt(const PatternSettings& s, int channel, int64_t steps) { return (int64_t)s.slant * channel + steps + s.shift; }

// What the count leaves over for a channel: 0 .. modulo - 1.
inline int patternValueAt(const PatternSettings& s, int channel, int64_t steps) {
    int modulo = patternModulo(s, channel);
    int value = (int)(patternCountAt(s, channel, steps) % modulo);
    return value < 0 ? value + modulo : value;
}

// How many of a channel's values count as open.
inline int patternOpenCount(const PatternSettings& s, int channel) {
    return (int)std::floor(clampf(s.width, 0.f, 1.f) * patternModulo(s, channel) + 0.5f);
}

// How often the count has come round, itself going round the modulo: 0 ..
// modulo - 1. It stays the same through a round and moves on by one on the
// tick the channel opens, so a channel that opens once per round plays the
// next note every time it opens. (The value itself would be no use as a note:
// an open channel always has one of the lowest values.) Counting up, a channel
// opens where the value starts again; counting down it opens at the top of
// its open values, so there the rounds are counted from that point.
inline int patternRoundAt(const PatternSettings& s, int channel, int64_t steps) {
    int modulo = patternModulo(s, channel);
    int64_t count = patternCountAt(s, channel, steps);
    if (s.speed < 0) count += modulo - patternOpenCount(s, channel);
    int64_t rounds = count >= 0 ? count / modulo : -((-count + modulo - 1) / modulo);
    int round = (int)(rounds % modulo);
    return round < 0 ? round + modulo : round;
}

inline bool patternOpenAt(const PatternSettings& s, int channel, int64_t steps) {
    return patternValueAt(s, channel, steps) < patternOpenCount(s, channel);
}

// The value, or the round, as a level: 0..1 in steps, 0 for the first and 1 for the last.
inline float patternLevelAt(const PatternSettings& s, int channel, int64_t steps) {
    return patternValueAt(s, channel, steps) / (float)(patternModulo(s, channel) - 1);
}
inline float patternRoundLevelAt(const PatternSettings& s, int channel, int64_t steps) {
    return patternRoundAt(s, channel, steps) / (float)(patternModulo(s, channel) - 1);
}

inline int patternValue(const PatternSettings& s, int channel, int64_t tick) { return patternValueAt(s, channel, s.speed * tick); }
inline int patternRound(const PatternSettings& s, int channel, int64_t tick) { return patternRoundAt(s, channel, s.speed * tick); }
inline bool patternOpen(const PatternSettings& s, int channel, int64_t tick) { return patternOpenAt(s, channel, s.speed * tick); }
inline float patternLevel(const PatternSettings& s, int channel, int64_t tick) { return patternLevelAt(s, channel, s.speed * tick); }

// After how many ticks the whole pattern is back where it was: 1 when it stands
// still. With a modulo per channel this is where channels of different length
// meet again. The gates and values of a channel repeat after at most its
// modulo; its notes go round the modulo once more, so they take modulo x modulo.
inline int64_t patternPeriod(const PatternSettings& s, bool notes = false) {
    struct Whole {
        static int64_t divisor(int64_t a, int64_t b) { return b == 0 ? a : divisor(b, a % b); }
    };
    int64_t period = 1;
    for (int channel = 0; channel < NUM_BANDS; channel++) {
        int64_t length = patternModulo(s, channel);
        if (notes) length *= length;
        int64_t step = ((s.speed % length) + length) % length;
        int64_t own = step == 0 ? 1 : length / Whole::divisor(length, step);
        period = period / Whole::divisor(period, own) * own;
    }
    return period;
}

// A frequency as a pitch voltage, 1 V per octave with middle C at 0 V.
static const float MIDDLE_C_HZ = 261.6256f;
inline float pitchVolts(float hertz) { return hertz > 0.f ? std::log2(hertz / MIDDLE_C_HZ) : 0.f; }

}   // namespace fd
