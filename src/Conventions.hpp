// Small things every module does the same way: voltages, thresholds, and how
// often the slow work runs.
#pragma once
#include "plugin.hpp"

namespace fd {

static const float AUDIO_VOLTS = 5.f;            // 1.0 in the engine
static const float BAND_CEILING_VOLTS = 12.f;    // a single band on a jack never goes beyond this
static const float CV_FULL_RANGE_VOLTS = 10.f;   // a control voltage this large moves a knob across its whole range
static const float TRIGGER_LOW = 0.1f;           // Schmitt thresholds for clocks, gates and triggers, in volts
static const float TRIGGER_HIGH = 1.f;
// A clock and a reset that mean the same moment rarely arrive on the same
// sample: this close together, in seconds, they count as one (the Rack convention).
static const float SAME_MOMENT_SECONDS = 0.001f;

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

// Reads the number a text starts with ("-12", "3.5 Hz"). False when it starts
// with none, so a typing mistake in a value field changes nothing.
inline bool parseNumber(const std::string& text, float& number) {
    const char* start = text.c_str();
    char* end = nullptr;
    double value = std::strtod(start, &end);
    if (end == start || !std::isfinite(value)) return false;
    number = (float)value;
    return true;
}

// A button or switch that is down or on.
inline bool isOn(Param& param) { return param.getValue() > 0.5f; }

// The position of a switch or snapped knob as one of an enum's values.
template <class Choice>
Choice choiceOf(Param& param) {
    return (Choice)(int)std::round(param.getValue());
}

}   // namespace fd
