// Where each band sits in the stereo field: the logic behind Filterdirk Pan.
#pragma once
#include "FilterBankEngine.hpp"

namespace fd {

struct PanPattern {
    float position[NUM_BANDS];        // -1 left .. +1 right, the knobs
    float controlAmount[NUM_BANDS];   // -1..1, how far the control signal moves each band
    float width = 1.f;                // 0 mono .. 2 twice as wide
    float rotate = 0.f;               // 0..1, slides the pattern along the bands, wrapping round
    float scatter = 0.f;              // 0..1, how far every band drifts around its place

    PanPattern() {
        for (int b = 0; b < NUM_BANDS; b++) {
            // The picture the core makes on its own with STEREO at half.
            position[b] = (b % 2 == 0) ? -0.5f : 0.5f;
            controlAmount[b] = 0.f;
        }
    }
};

// Each band drifts on its own phase. Stepping by the golden ratio spreads the
// phases evenly however many bands there are.
static const float DRIFT_PHASE_STEP = 0.618034f;

// The position of every band right now. `control` is -1..1 per band, or null.
// `driftPhase` is the phase of the drift, 0..1.
inline void panPositions(const PanPattern& pattern, float driftPhase, const float* control, float out[NUM_BANDS]) {
    float turn = pattern.rotate - std::floor(pattern.rotate);
    if (!(turn >= 0.f)) turn = 0.f;   // not a number
    float shift = turn * NUM_BANDS;
    int whole = (int)shift;
    float fraction = shift - whole;

    for (int b = 0; b < NUM_BANDS; b++) {
        int from = ((b - whole) % NUM_BANDS + NUM_BANDS) % NUM_BANDS;
        int before = (from - 1 + NUM_BANDS) % NUM_BANDS;
        float place = pattern.position[from] * (1.f - fraction) + pattern.position[before] * fraction;
        place *= pattern.width;
        if (pattern.scatter > 0.f) place += pattern.scatter * std::sin(2.f * PI * (driftPhase + b * DRIFT_PHASE_STEP));
        if (control) place += control[b] * pattern.controlAmount[b];
        out[b] = clampf(place, -1.f, 1.f);
    }
}

}   // namespace fd
