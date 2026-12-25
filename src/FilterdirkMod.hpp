// Filterdirk Mod: sixteen modulators, each an LFO or an attack/decay envelope
// with its own trigger input and output. Next to a Filterdirk core channel 1
// moves band 1 and channel 16 band 16; without a core it is sixteen LFOs and
// envelopes for anything else. The modulators themselves are dsp/BandModulator.hpp.
#pragma once
#include "Satellite.hpp"
#include "dsp/BandModulator.hpp"

struct FilterdirkMod : fd::Satellite {
    enum ParamId {
        ENUMS(MODE_PARAMS, fd::NUM_BANDS),
        ENUMS(FIRST_PARAMS, fd::NUM_BANDS),
        ENUMS(SECOND_PARAMS, fd::NUM_BANDS),
        ENUMS(FM_PARAMS, fd::NUM_BANDS),
        RATE_PARAM,
        FM_DEPTH_PARAM,
        CHAIN_PARAM,
        DEPTH_PARAM,
        NUM_PARAMS
    };
    enum InputId { ENUMS(TRIGGER_INPUTS, fd::NUM_BANDS), CLOCK_INPUT, RESET_INPUT, NUM_INPUTS };
    enum OutputId { ENUMS(CHANNEL_OUTPUTS, fd::NUM_BANDS), ALL_OUTPUT, NUM_OUTPUTS };
    enum LightId { LINK_LIGHT, ENUMS(MODE_LIGHTS, fd::NUM_BANDS), ENUMS(FM_LIGHTS, fd::NUM_BANDS), NUM_LIGHTS };

    static constexpr float MASTER_RATE_OCTAVES = 3.f;   // RATE moves everything this far, each way

    // For the panel: every channel's level, and which channel a chain is playing (-1 for none).
    std::atomic<float> levelOut[fd::NUM_BANDS];
    std::atomic<int> chainShown{-1};

    bool isEnvelope(int channel) { return fd::isOn(params[MODE_PARAMS + channel]); }

    // The two knobs of a channel mean something else in each mode; their
    // tooltips say which and show the value in its own unit.
    static constexpr int NUM_SHAPE_NAMES = 5;
    static const char* shapeName(int shape) {
        static const char* const NAMES[NUM_SHAPE_NAMES] = {"sine", "triangle", "saw", "square", "random"};
        return NAMES[clamp(shape, 0, NUM_SHAPE_NAMES - 1)];
    }

    struct ChannelKnobQuantity : ParamQuantity {
        bool second = false;
        int channel() const { return paramId - (second ? (int)SECOND_PARAMS : (int)FIRST_PARAMS); }
        bool envelope() {
            FilterdirkMod* mod = dynamic_cast<FilterdirkMod*>(module);
            return mod && mod->isEnvelope(channel());
        }
        std::string getLabel() override {
            const char* what = envelope() ? (second ? "decay" : "attack") : (second ? "shape" : "rate");
            return string::f("Channel %d %s", channel() + 1, what);
        }
        std::string getDisplayValueString() override {
            if (envelope()) return timeText(second ? fd::modDecaySeconds(getValue()) : fd::modAttackSeconds(getValue()));
            if (!second) return string::f("%.3g Hz", fd::modLfoHertz(getValue()));
            return shapeName((int)std::round(getValue() * (NUM_SHAPE_NAMES - 1)));
        }
        // Typed in: "5" or "5 Hz" for a rate, "30 ms" or "2 s" for a time (no
        // unit means the one on show), a shape by its name.
        void setDisplayValueString(std::string text) override {
            if (!envelope() && second) return setShapeByName(text);
            float number = 0.f;
            if (!fd::parseNumber(text, number)) return;
            if (!envelope()) return setValue(fd::modLfoKnob(number));
            float shown = second ? fd::modDecaySeconds(getValue()) : fd::modAttackSeconds(getValue());
            bool milliseconds = text.find("ms") != std::string::npos
                                || (text.find('s') == std::string::npos && shown < 1.f);
            float seconds = milliseconds ? number / 1000.f : number;
            setValue(second ? fd::modDecayKnob(seconds) : fd::modAttackKnob(seconds));
        }
        void setShapeByName(const std::string& text) {
            for (int shape = 0; shape < NUM_SHAPE_NAMES; shape++)
                if (text.find(shapeName(shape)) != std::string::npos) setValue(shape / float(NUM_SHAPE_NAMES - 1));
        }
        static std::string timeText(float seconds) {
            return seconds < 1.f ? string::f("%.3g ms", seconds * 1000.f) : string::f("%.3g s", seconds);
        }
    };

    FilterdirkMod() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        fd::ModChannel defaults;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configSwitch(MODE_PARAMS + b, 0.f, 1.f, 0.f, string::f("Channel %d", b + 1), {"LFO", "Envelope"});
            // The names are what a MIDI mapping shows; the tooltip says what the knob does in its mode.
            configParam<ChannelKnobQuantity>(FIRST_PARAMS + b, 0.f, 1.f, defaults.first, string::f("Channel %d rate or attack", b + 1));
            configParam<ChannelKnobQuantity>(SECOND_PARAMS + b, 0.f, 1.f, defaults.second, string::f("Channel %d shape or decay", b + 1))
                ->second = true;
            configSwitch(FM_PARAMS + b, 0.f, 1.f, 0.f, string::f("Channel %d speed follows channel %d", b + 1, b == 0 ? fd::NUM_BANDS : b),
                         {"Off", "On"});
            configInput(TRIGGER_INPUTS + b, string::f("Channel %d: trigger for its envelope, 1 V per octave for its LFO", b + 1));
            configOutput(CHANNEL_OUTPUTS + b, string::f("Channel %d (0 to 10 V)", b + 1));
            gain[b] = 1.f;
            levelOut[b] = 0.f;
        }
        configParam(RATE_PARAM, -MASTER_RATE_OCTAVES, MASTER_RATE_OCTAVES, 0.f, "Speed of all channels", " octaves");
        configParam(FM_DEPTH_PARAM, 0.f, 1.f, 0.5f, "FM depth", "%", 0.f, 100.f);
        configSwitch(CHAIN_PARAM, 0.f, fd::NUM_CHAIN_MODES - 1, 0.f, "Chain", {"Off: every channel by itself", "Loop: one after another", "Once: one after another, then stop"});
        configParam(DEPTH_PARAM, 0.f, 1.f, 1.f, "Depth on the bands of Filterdirk", "%", 0.f, 100.f);
        configInput(CLOCK_INPUT, "Clock: starts every envelope without its own trigger (the core's clock when empty)");
        configInput(RESET_INPUT, "Reset: LFOs back in step, a chain back to channel 1");
        configOutput(ALL_OUTPUT, "All channels (polyphonic, 16 channels, 0 to 10 V)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
        modulator.seed((uint32_t)random::u32());
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        modulator.reset();
    }

    void process(const ProcessArgs& args) override {
        receive();
        followTriggers(args);
        if (controlTick()) readControls();

        // Something listening to the outputs gets every sample. The bands of the
        // core are smoothed there anyway, so for those the control rate will do.
        bool heard = outputsInUse;
        if (heard)
            modulator.process(args.sampleTime);
        else if (controlTick())
            modulator.process(args.sampleTime * fd::CONTROL_DIVIDER);
        if (heard) writeOutputs();

        if (controlTick()) {
            float depth = params[DEPTH_PARAM].getValue();
            for (int b = 0; b < fd::NUM_BANDS; b++) {
                gain[b] = 1.f - depth * (1.f - modulator.level[b]);
                levelOut[b].store(modulator.level[b], std::memory_order_relaxed);
            }
            chainShown.store(modulator.chainPosition(), std::memory_order_relaxed);
        }
        fd::Contribution contribution;
        contribution.gain = gain;
        publish(contribution);
    }

private:
    // Sixteen channels cost a few powers each to set up; doing that on every
    // fourth control tick (1500 times a second at 48 kHz) is still far faster
    // than a hand or an LFO moves.
    static const int SETTINGS_EVERY = 4;

    fd::BandModulator modulator;
    dsp::SchmittTrigger triggers[fd::NUM_BANDS], clockTrigger, resetTrigger;
    float gain[fd::NUM_BANDS];
    bool outputsInUse = false;
    int settingsCountdown = 0;
    float sinceClock = 1.f;     // seconds since the last clock tick
    uint32_t lastClocked = 0;   // the channels that tick started

    // Pulses are short: look at every sample.
    void followTriggers(const ProcessArgs& args) {
        sinceClock += args.sampleTime;
        if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH)) {
            modulator.reset();
            // A clock that came just before the reset meant the same beat: the
            // envelopes it started are started again, or that beat would be silent.
            if (sinceClock < fd::SAME_MOMENT_SECONDS)
                for (int b = 0; b < fd::NUM_BANDS; b++)
                    if (lastClocked & (1u << b)) modulator.trigger(b);
        }
        bool clock = inputs[CLOCK_INPUT].isConnected()
                         ? clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH)
                         : core.clock;
        if (clock) {
            sinceClock = 0.f;
            lastClocked = 0;
        }
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            if (!isEnvelope(b)) continue;
            Input& own = inputs[TRIGGER_INPUTS + b];
            bool byClock = !own.isConnected();
            bool fire = byClock ? clock : triggers[b].process(own.getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH);
            if (!fire) continue;
            modulator.trigger(b);
            if (byClock) lastClocked |= 1u << b;
        }
    }

    void readControls() {
        outputsInUse = outputs[ALL_OUTPUT].isConnected();
        for (int b = 0; b < fd::NUM_BANDS; b++) outputsInUse = outputsInUse || outputs[CHANNEL_OUTPUTS + b].isConnected();
        if (--settingsCountdown > 0) return;
        settingsCountdown = SETTINGS_EVERY;

        fd::ModSettings settings;
        float rate = params[RATE_PARAM].getValue();
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            fd::ModChannel& c = settings.channel[b];
            bool envelope = isEnvelope(b);
            c.mode = envelope ? fd::ModMode::Envelope : fd::ModMode::Lfo;
            c.first = params[FIRST_PARAMS + b].getValue();
            c.second = params[SECOND_PARAMS + b].getValue();
            c.fm = fd::isOn(params[FM_PARAMS + b]);
            // The jack of an LFO is its pitch input; of an envelope, its trigger.
            c.speedOctaves = rate + (envelope ? 0.f : inputs[TRIGGER_INPUTS + b].getVoltage());
            lights[MODE_LIGHTS + b].setBrightness(envelope ? 1.f : 0.f);
            lights[FM_LIGHTS + b].setBrightness(c.fm ? 1.f : 0.f);
        }
        settings.fmDepth = params[FM_DEPTH_PARAM].getValue();
        settings.chain = fd::choiceOf<fd::ChainMode>(params[CHAIN_PARAM]);
        modulator.set(settings);
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }

    void writeOutputs() {
        outputs[ALL_OUTPUT].setChannels(fd::NUM_BANDS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            float volts = modulator.level[b] * fd::CV_FULL_RANGE_VOLTS;
            outputs[CHANNEL_OUTPUTS + b].setVoltage(volts);
            outputs[ALL_OUTPUT].setVoltage(volts, b);
        }
    }
};
