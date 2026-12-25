// Sixteen modulators, one per band: the logic behind Filterdirk Mod.
// Every channel is an LFO or an attack/decay envelope and gives a level 0..1.
#pragma once
#include "FilterBankEngine.hpp"

namespace fd {

enum class ModMode { Lfo, Envelope };
// Off: every channel runs by itself. Loop and Once: the channels play one
// after another, each for one cycle; Once stops after the last.
enum class ChainMode { Off, Loop, Once };

static const int NUM_CHAIN_MODES = 3;

// ── what the two knobs of a channel mean ──────────────────────────────────────
// Both knobs run 0..1. In LFO mode the first is the rate and the second the
// shape; in envelope mode they are attack and decay.
static const float MOD_RATE_OCTAVES = 5.f;   // an LFO runs this many octaves either side of 1 Hz
static const float MOD_ATTACK_SHORTEST = 0.001f, MOD_ATTACK_LONGEST = 10.f;   // seconds
static const float MOD_DECAY_SHORTEST = 0.005f, MOD_DECAY_LONGEST = 20.f;
static const float MOD_FM_OCTAVES = 3.f;   // how far full FM moves a channel's speed, each way

inline float modLfoHertz(float knob) { return std::pow(2.f, (2.f * clampf(knob, 0.f, 1.f) - 1.f) * MOD_RATE_OCTAVES); }
inline float modAttackSeconds(float knob) {
    return MOD_ATTACK_SHORTEST * std::pow(MOD_ATTACK_LONGEST / MOD_ATTACK_SHORTEST, clampf(knob, 0.f, 1.f));
}
inline float modDecaySeconds(float knob) {
    return MOD_DECAY_SHORTEST * std::pow(MOD_DECAY_LONGEST / MOD_DECAY_SHORTEST, clampf(knob, 0.f, 1.f));
}

// The other way round, for a value that is typed in: where the knob stands for it.
inline float modKnobForTime(float seconds, float shortest, float longest) {
    if (!(seconds > shortest)) return 0.f;
    return clampf(std::log(seconds / shortest) / std::log(longest / shortest), 0.f, 1.f);
}
inline float modLfoKnob(float hertz) {
    if (!(hertz > 0.f)) return 0.f;
    return clampf((std::log2(hertz) / MOD_RATE_OCTAVES + 1.f) * 0.5f, 0.f, 1.f);
}
inline float modAttackKnob(float seconds) { return modKnobForTime(seconds, MOD_ATTACK_SHORTEST, MOD_ATTACK_LONGEST); }
inline float modDecayKnob(float seconds) { return modKnobForTime(seconds, MOD_DECAY_SHORTEST, MOD_DECAY_LONGEST); }

// One cycle of an LFO, phase 0..1, level 0..1, starting at the bottom. `shape`
// glides from sine through triangle, saw and square to random; `randomFrom`
// and `randomTo` are the two levels the random shape moves between.
inline float modLfoLevel(float shape, float phase, float randomFrom = 0.f, float randomTo = 0.f) {
    static const int NUM_SHAPES_TO_GLIDE = 5;
    phase -= std::floor(phase);
    float position = clampf(shape, 0.f, 1.f) * (NUM_SHAPES_TO_GLIDE - 1);
    int first = position >= NUM_SHAPES_TO_GLIDE - 1 ? NUM_SHAPES_TO_GLIDE - 2 : (int)position;
    float mix = position - first;
    float levels[2];
    for (int i = 0; i < 2; i++) {
        switch (first + i) {
        case 0: levels[i] = 0.5f - 0.5f * std::cos(2.f * PI * phase); break;
        case 1: levels[i] = 1.f - std::fabs(2.f * phase - 1.f); break;
        case 2: levels[i] = phase; break;
        case 3: levels[i] = phase < 0.5f ? 1.f : 0.f; break;
        default: levels[i] = randomFrom + phase * (randomTo - randomFrom); break;
        }
    }
    return levels[0] + mix * (levels[1] - levels[0]);
}

// The decay of an envelope, 0..1 of its time: an exponential fall that really
// reaches zero at the end, so an envelope has a length.
inline float modDecayLevel(float position) {
    static const float STEEPNESS = 5.f;
    static const float FLOOR = 0.006737947f;   // exp(-STEEPNESS)
    if (!(position < 1.f)) return 0.f;
    return (std::exp(-STEEPNESS * (position < 0.f ? 0.f : position)) - FLOOR) / (1.f - FLOOR);
}

struct ModChannel {
    ModMode mode = ModMode::Lfo;
    float first = 0.5f;          // the first knob: rate or attack
    float second = 0.f;          // the second knob: shape or decay
    float speedOctaves = 0.f;    // everything this channel does runs this much faster: master rate plus its own CV
    bool fm = false;             // the channel before moves this one's speed
};

struct ModSettings {
    ModChannel channel[NUM_BANDS];
    float fmDepth = 0.5f;   // 0..1
    ChainMode chain = ChainMode::Off;
};

class BandModulator {
public:
    float level[NUM_BANDS];   // 0..1, what every channel gives right now

    BandModulator() { reset(); }

    void seed(uint32_t s) { random.seed(s); }

    // Back to the start: free-running LFOs form one wave across the channels,
    // envelopes are at rest, and a chain starts again at the first channel.
    void reset() {
        for (int b = 0; b < NUM_BANDS; b++) {
            phase[b] = b / (double)NUM_BANDS;
            stage[b] = Stage::Rest;
            envelope[b] = 0.f;
            decayPosition[b] = 0.f;
            randomFrom[b] = unipolar();
            randomTo[b] = unipolar();
            level[b] = 0.f;
        }
        chainAt = 0;
        chainRunning = true;
        chainStarted = false;
    }

    // Starts the envelope of a channel. An LFO ignores it, and so does a
    // channel in a chain, which is started by the one before it.
    void trigger(int b) {
        if (b < 0 || b >= NUM_BANDS || chained) return;
        stage[b] = Stage::Attack;   // from wherever the envelope is, so a retrigger does not click
    }

    // Call when a control changes, and often enough for FM to follow (every
    // few samples is plenty).
    void set(const ModSettings& settings) {
        bool nowChained = settings.chain != ChainMode::Off;
        if (nowChained != chained) {
            chained = nowChained;
            reset();
        }
        loop = settings.chain == ChainMode::Loop;
        float fmDepth = clampf(settings.fmDepth, 0.f, 1.f);
        for (int b = 0; b < NUM_BANDS; b++) {
            const ModChannel& c = settings.channel[b];
            if (c.mode != mode[b]) {
                mode[b] = c.mode;
                stage[b] = Stage::Rest;
                envelope[b] = 0.f;
                // The channel a chain is playing starts again in its new mode;
                // left at rest it would never finish and the chain would stand still.
                if (chained && chainRunning && chainStarted && b == chainAt) start(b);
            }
            int before = (b + NUM_BANDS - 1) % NUM_BANDS;
            float octaves = clampf(c.speedOctaves, -MAX_SPEED_OCTAVES, MAX_SPEED_OCTAVES);
            if (c.fm) octaves += fmDepth * MOD_FM_OCTAVES * (2.f * level[before] - 1.f);
            float speed = std::pow(2.f, octaves);
            lfoRate[b] = modLfoHertz(c.first) * speed;
            attackRate[b] = speed / modAttackSeconds(c.first);
            decayRate[b] = speed / modDecaySeconds(c.second);
            shape[b] = clampf(c.second, 0.f, 1.f);
        }
    }

    // Moves time on by `seconds`.
    void process(float seconds) {
        if (!(seconds > 0.f)) return;   // not a number, or no time at all
        if (chained)
            processChain(seconds);
        else
            for (int b = 0; b < NUM_BANDS; b++) advance(b, seconds);
    }

    // Which channel a chain is playing, or -1.
    int chainPosition() const { return chained && chainRunning ? chainAt : -1; }

    static constexpr float MAX_SPEED_OCTAVES = 8.f;

private:
    enum class Stage { Rest, Attack, Decay };

    ModMode mode[NUM_BANDS] = {};
    Stage stage[NUM_BANDS];
    // Double precision, or channels at the same rate drift apart within minutes.
    double phase[NUM_BANDS];
    float envelope[NUM_BANDS], decayPosition[NUM_BANDS];
    float randomFrom[NUM_BANDS], randomTo[NUM_BANDS];
    float lfoRate[NUM_BANDS] = {}, attackRate[NUM_BANDS] = {}, decayRate[NUM_BANDS] = {}, shape[NUM_BANDS] = {};
    bool chained = false, loop = false;
    int chainAt = 0;
    bool chainRunning = true, chainStarted = false;
    Xorshift32 random;

    float unipolar() { return 0.5f + 0.5f * random.bipolar(); }

    // One step of a channel. Returns true when it finished a cycle: an LFO
    // came round, or an envelope came to rest.
    bool advance(int b, float seconds) {
        bool finished = false;
        if (mode[b] == ModMode::Lfo) {
            phase[b] += (double)lfoRate[b] * seconds;
            if (phase[b] >= 1.) {
                phase[b] -= std::floor(phase[b]);
                randomFrom[b] = randomTo[b];
                randomTo[b] = unipolar();
                finished = true;
            }
            // Just under one cycle rounds to exactly one as a float, which would read as the start.
            static const float LAST_PHASE = 0.99999994f;
            float position = (float)phase[b];
            level[b] = modLfoLevel(shape[b], position < 1.f ? position : LAST_PHASE, randomFrom[b], randomTo[b]);
            return finished;
        }
        if (stage[b] == Stage::Attack) {
            envelope[b] += attackRate[b] * seconds;
            if (envelope[b] >= 1.f) {
                envelope[b] = 1.f;
                stage[b] = Stage::Decay;
                decayPosition[b] = 0.f;
            }
        } else if (stage[b] == Stage::Decay) {
            decayPosition[b] += decayRate[b] * seconds;
            envelope[b] = modDecayLevel(decayPosition[b]);
            if (decayPosition[b] >= 1.f) {
                stage[b] = Stage::Rest;
                finished = true;
            }
        }
        level[b] = envelope[b];
        return finished;
    }

    void start(int b) {
        phase[b] = 0.;
        envelope[b] = 0.f;
        stage[b] = Stage::Attack;
    }

    // Only one channel moves; the others wait at zero.
    void processChain(float seconds) {
        if (!chainRunning) return;
        if (!chainStarted) {
            start(chainAt);
            chainStarted = true;
        }
        if (!advance(chainAt, seconds)) return;
        level[chainAt] = 0.f;
        if (++chainAt >= NUM_BANDS) {
            chainAt = 0;
            if (!loop) {
                chainRunning = false;
                return;
            }
        }
        start(chainAt);
    }
};

}   // namespace fd
