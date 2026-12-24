// Small things every module does the same way: voltages, thresholds, and how
// often the slow work runs.
#pragma once
#include "plugin.hpp"

namespace fd {

static const float AUDIO_VOLTS = 5.f;            // 1.0 in the engine
static const float CV_FULL_RANGE_VOLTS = 10.f;   // a control voltage this large moves a knob across its whole range
static const float TRIGGER_LOW = 0.1f;           // Schmitt thresholds for clocks, gates and triggers, in volts
static const float TRIGGER_HIGH = 1.f;

// Knobs, lights and displays are handled once every this many samples.
static const int CONTROL_DIVIDER = 8;

// Counts samples and says when it is time for the slow work.
struct ControlDivider {
    int count = 0;
    bool tick() {
        bool now = count == 0;
        if (++count >= CONTROL_DIVIDER) count = 0;
        return now;
    }
};

// A button or switch that is down or on.
inline bool isOn(Param& param) { return param.getValue() > 0.5f; }

// The position of a switch or snapped knob as one of an enum's values.
template <class Choice>
Choice choiceOf(Param& param) {
    return (Choice)(int)std::round(param.getValue());
}

}   // namespace fd
