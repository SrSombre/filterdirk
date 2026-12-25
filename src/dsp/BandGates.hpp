// Sixteen gates that tell when a band is loud: each goes high when the level of
// its band rises above a threshold. Plain C++11, no dependencies.
#pragma once
#include "FilterBankEngine.hpp"

namespace fd {

enum class GateMode { Gate, Trigger };   // high for as long as the band is loud, or a short pulse when it gets loud

// The threshold knob runs in decibels, relative to a band that is exactly open
// (level 1.0). Speech and music at a normal level sit between -20 and +6 dB.
static const float GATE_THRESHOLD_LOW_DB = -40.f;
static const float GATE_THRESHOLD_HIGH_DB = 12.f;
// A gate falls again this far below where it rose, so a level that hovers at
// the threshold does not make it chatter.
static const float GATE_FALL_FACTOR = 0.5f;   // 6 dB
static const float TRIGGER_SECONDS = 0.001f;   // what every Rack module takes as a trigger

inline float gateThresholdDb(float knob) {
    return GATE_THRESHOLD_LOW_DB + clampf(knob, 0.f, 1.f) * (GATE_THRESHOLD_HIGH_DB - GATE_THRESHOLD_LOW_DB);
}
inline float gateThresholdLevel(float knob) { return std::pow(10.f, gateThresholdDb(knob) / 20.f); }

// Where a level stands on the knob's scale, 0..1: for a meter with the threshold drawn in.
inline float gateMeterPosition(float level) {
    if (!(level > 0.f)) return 0.f;
    float db = 20.f * std::log10(level);
    return clampf((db - GATE_THRESHOLD_LOW_DB) / (GATE_THRESHOLD_HIGH_DB - GATE_THRESHOLD_LOW_DB), 0.f, 1.f);
}

class BandGates {
public:
    bool high[NUM_BANDS] = {};   // the outputs, after process()

    void reset() {
        for (int b = 0; b < NUM_BANDS; b++) {
            high[b] = loud[b] = false;
            pulseLeft[b] = 0.f;
        }
    }

    // `level` is each band's level, 1.0 = open; `threshold` a level as well.
    void process(const float level[NUM_BANDS], float threshold, GateMode mode, float seconds) {
        float fall = threshold * GATE_FALL_FACTOR;
        for (int b = 0; b < NUM_BANDS; b++) {
            // Written so that a level that is not a number counts as silence.
            bool nowLoud = loud[b] ? level[b] > fall : level[b] > threshold;
            if (nowLoud && !loud[b]) pulseLeft[b] = TRIGGER_SECONDS;
            loud[b] = nowLoud;
            if (mode == GateMode::Gate) {
                high[b] = nowLoud;
                pulseLeft[b] = 0.f;
            }
            else {
                high[b] = pulseLeft[b] > 0.f;
                if (high[b]) pulseLeft[b] -= seconds;
            }
        }
    }

private:
    bool loud[NUM_BANDS] = {};
    float pulseLeft[NUM_BANDS] = {};
};

}   // namespace fd
