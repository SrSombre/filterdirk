// Plucks bands in sequence: the logic behind Filterdirk Seq, without Rack.
#pragma once
#include "FilterBankEngine.hpp"

namespace fd {

// What a band's step button says.
enum class StepMode {
    Open,   // not part of the sequence: the band plays as usual
    Play,   // silent until the sequence reaches it, then its envelope fires
    Rest    // a silent step
};
enum class Direction { Forward, Reverse, Pendulum, Random, All };

static const int NUM_STEP_MODES = 3;
static const int NUM_DIRECTIONS = 5;

// Attack-decay envelope: straight up, exponentially down.
struct PluckEnvelope {
    float level = 0.f;
    bool rising = false;

    void trigger() { rising = true; }
    void reset() {
        level = 0.f;
        rising = false;
    }
    float process(float attackStep, float decayFactor) {
        if (rising) {
            level += attackStep;
            if (level >= 1.f) {
                level = 1.f;
                rising = false;
            }
        }
        else {
            level *= decayFactor;
            if (level < 1e-4f) level = 0.f;
        }
        return level;
    }
};

// Knob positions (0..1) to times. The attack is fast enough to click at zero.
inline float pluckAttackSeconds(float knob) { return 0.0005f * std::pow(400.f, clampf(knob, 0.f, 1.f)); }   // 0.5 to 200 ms
inline float pluckDecaySeconds(float knob, float trim) {                                                    // 10 ms to 4 s,
    return 0.010f * std::pow(400.f, clampf(knob, 0.f, 1.f)) * std::pow(4.f, clampf(trim, -1.f, 1.f));       // times 1/4 to 4 per band
}
inline float attackStepFor(float seconds, float sampleRate) { return 1.f / (seconds * sampleRate); }
// The factor that brings a level down by 60 dB in `seconds`.
inline float decayFactorFor(float seconds, float sampleRate) { return std::exp(std::log(0.001f) / (seconds * sampleRate)); }

class BandSequencer {
public:
    StepMode modes[NUM_BANDS];
    int length = NUM_BANDS;   // only the first `length` bands take part
    Direction direction = Direction::Forward;
    int divide = 1;   // step on every Nth tick

    BandSequencer() {
        for (int b = 0; b < NUM_BANDS; b++) modes[b] = StepMode::Open;
    }

    // Back to before the first step.
    void reset() {
        position = current = -1;
        movingUp = true;
        ticksToSkip = 0;
    }

    // The band the sequence is on, or -1.
    int currentBand() const { return current; }

    // True when this band is silenced between plucks.
    bool gates(int band) const { return band < length && modes[band] != StepMode::Open; }

    // One clock tick. Returns one bit per band that is plucked now.
    uint32_t tick(Xorshift32& random) {
        if (ticksToSkip > 0) {
            ticksToSkip--;
            return 0;
        }
        ticksToSkip = (divide < 1 ? 1 : divide) - 1;
        return step(random);
    }

private:
    int position = -1;   // index into the list of steps in the sequence
    int current = -1;
    bool movingUp = true;   // for Pendulum
    int ticksToSkip = 0;

    uint32_t step(Xorshift32& random) {
        // Open bands are not in the sequence at all, so the pattern is as long
        // as the number of Play and Rest steps.
        int steps[NUM_BANDS], count = 0;
        int last = length < 1 ? 1 : (length > NUM_BANDS ? NUM_BANDS : length);
        for (int b = 0; b < last; b++)
            if (modes[b] != StepMode::Open) steps[count++] = b;
        if (count == 0) {
            position = current = -1;
            return 0;
        }

        if (direction == Direction::All) {
            uint32_t plucked = 0;
            for (int i = 0; i < count; i++)
                if (modes[steps[i]] == StepMode::Play) plucked |= 1u << steps[i];
            current = -1;
            return plucked;
        }

        switch (direction) {
        case Direction::Reverse: position = position <= 0 ? count - 1 : position - 1; break;
        case Direction::Pendulum:
            if (count == 1 || position < 0) {
                position = 0;
                movingUp = true;
            }
            else if (movingUp) {
                if (++position >= count) {
                    position = count - 2;
                    movingUp = false;
                }
            }
            else if (--position < 0) {
                position = 1;
                movingUp = true;
            }
            break;
        case Direction::Random: position = (int)(random.next() % (uint32_t)count); break;
        default: position = position + 1; break;
        }
        position = ((position % count) + count) % count;
        current = steps[position];
        return modes[current] == StepMode::Play ? 1u << current : 0;
    }
};

}   // namespace fd
