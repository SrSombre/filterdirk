// Weft: a pattern generator. One count, sixteen channels: each channel takes
// what a line of arithmetic leaves over (dsp/ModuloPattern.hpp) and gives it as
// a gate and as a stepped voltage. Next to a Filterdirk core the gates open and
// close the bands; without a core it is sixteen gates and voltages for anything.
#pragma once
#include "Satellite.hpp"
#include "SelfTestHook.hpp"
#include "dsp/BandGates.hpp"
#include "dsp/ModuloPattern.hpp"

struct Weft : fd::Satellite {
    enum ParamId {
        ENUMS(TRIM_PARAMS, fd::NUM_BANDS),
        SLANT_PARAM,
        SPEED_PARAM,
        MODULO_PARAM,
        SHIFT_PARAM,
        WIDTH_PARAM,
        EACH_PARAM,
        GATE_MODE_PARAM,
        DEPTH_PARAM,
        // How far, and which way, each control voltage moves its knob.
        SLANT_CV_PARAM,
        SPEED_CV_PARAM,
        MODULO_CV_PARAM,
        SHIFT_CV_PARAM,
        WIDTH_CV_PARAM,
        NOTES_PARAM,
        NUM_PARAMS
    };
    enum InputId { SLANT_INPUT, SPEED_INPUT, MODULO_INPUT, SHIFT_INPUT, WIDTH_INPUT, CLOCK_INPUT, RESET_INPUT, NUM_INPUTS };
    enum OutputId { ENUMS(GATE_OUTPUTS, fd::NUM_BANDS), GATES_OUTPUT, VALUES_OUTPUT, NUM_OUTPUTS };
    enum LightId { LINK_LIGHT, NUM_LIGHTS };

    // For the panel: the pattern as it is played right now, knobs and control
    // voltages together, and the tick it stands at.
    struct Shown {
        std::atomic<int> slant{1}, speed{1}, modulo{8}, shift{0};
        std::atomic<float> width{0.25f};
        std::atomic<bool> each{false};
        std::atomic<int> trim[fd::NUM_BANDS];
        std::atomic<int64_t> tick{0};
        std::atomic<int64_t> steps{0};    // where the count stands: all the speeds added up
        std::atomic<bool> notes{false};
        std::atomic<int64_t> period{8};   // ticks until the pattern repeats

        fd::PatternSettings settings() const {
            fd::PatternSettings s;
            s.slant = slant.load(std::memory_order_relaxed);
            s.speed = speed.load(std::memory_order_relaxed);
            s.modulo = modulo.load(std::memory_order_relaxed);
            s.shift = shift.load(std::memory_order_relaxed);
            s.width = width.load(std::memory_order_relaxed);
            s.each = each.load(std::memory_order_relaxed);
            for (int b = 0; b < fd::NUM_BANDS; b++) s.trim[b] = trim[b].load(std::memory_order_relaxed);
            return s;
        }
    };
    Shown shown;

    struct WidthQuantity : ParamQuantity {
        int modulo() {
            Weft* weft = dynamic_cast<Weft*>(module);
            return weft ? weft->shown.modulo.load(std::memory_order_relaxed) : 8;
        }
        std::string getDisplayValueString() override { return string::f("%d of %d", (int)std::floor(getValue() * modulo() + 0.5f), modulo()); }
        // Typed in: a count of the modulo ("2", or "2 of 8"), or a share with a percent sign ("25%").
        void setDisplayValueString(std::string text) override {
            float number = 0.f, whole = modulo();
            if (!fd::parseNumber(text, number)) return;
            size_t of = text.find("of");
            if (text.find('%') != std::string::npos)
                whole = 100.f;
            else if (of != std::string::npos && !fd::parseNumber(text.substr(of + 2), whole))
                return;
            if (whole > 0.f) setValue(number / whole);
        }
    };

    // A channel's own modulo is set as a distance from MODULO; its tooltip says what it then counts to.
    struct TrimQuantity : ParamQuantity {
        std::string getDisplayValueString() override {
            Weft* weft = dynamic_cast<Weft*>(module);
            int common = weft ? weft->shown.modulo.load(std::memory_order_relaxed) : 8;
            int trim = (int)std::floor(getValue() + 0.5f);
            return string::f("%+d: counts to %d", trim, clamp(common + trim, fd::PATTERN_MODULO_MIN, fd::PATTERN_MODULO_MAX));
        }
    };

    Weft() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        fd::PatternSettings defaults;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configParam<TrimQuantity>(TRIM_PARAMS + b, -fd::PATTERN_TRIM_MAX, fd::PATTERN_TRIM_MAX, 0.f,
                                      string::f("Channel %d: its own modulo, fewer or more than MODULO (when EACH is on)", b + 1))
                ->snapEnabled = true;
            configOutput(GATE_OUTPUTS + b, string::f("Channel %d gate or trigger", b + 1));
            gain[b] = 1.f;
            shown.trim[b] = 0;
        }
        configParam(SLANT_PARAM, 0.f, fd::PATTERN_SLANT_MAX, defaults.slant, "Slant: added per channel")->snapEnabled = true;
        configParam(SPEED_PARAM, -fd::PATTERN_SPEED_MAX, fd::PATTERN_SPEED_MAX, defaults.speed, "Speed: added per tick")->snapEnabled = true;
        configParam(MODULO_PARAM, fd::PATTERN_MODULO_MIN, fd::PATTERN_MODULO_MAX, defaults.modulo, "Modulo: what the count runs up to")
            ->snapEnabled = true;
        configParam(SHIFT_PARAM, 0.f, fd::PATTERN_SHIFT_MAX, defaults.shift, "Shift: moves the pattern")->snapEnabled = true;
        configParam<WidthQuantity>(WIDTH_PARAM, 0.f, 1.f, defaults.width, "Width: how much of every cycle is open");
        configSwitch(EACH_PARAM, 0.f, 1.f, 0.f, "Modulo", {"One for all channels", "Each channel its own"});
        configSwitch(GATE_MODE_PARAM, 0.f, 1.f, 0.f, "Outputs give", {"Gates: high while a channel is open", "Triggers: a pulse on every tick a channel is open"});
        configParam(DEPTH_PARAM, 0.f, 1.f, 1.f, "Depth on the bands of Filterdirk", "%", 0.f, 100.f);
        const char* const cvNames[5] = {"Slant", "Speed", "Modulo", "Shift", "Width"};
        for (int i = 0; i < 5; i++)
            configParam(SLANT_CV_PARAM + i, -1.f, 1.f, 1.f, string::f("%s CV amount (left of the middle: the other way)", cvNames[i]), "%", 0.f, 100.f);
        configSwitch(NOTES_PARAM, 0.f, 1.f, 0.f, "VALUES gives",
                     {"Volts: the value, 0 to 10 V in steps", "Notes: the next band of Filterdirk each time a channel comes round, 1 V per octave"});
        fd::bandFrequencies(fd::Tuning::Fifths, ownFrequency);
        // Randomize makes a new pattern. It leaves alone what a patch around the module relies on:
        // what the outputs give, how deep it reaches into a core, and how far the control voltages reach.
        for (int id : {(int)GATE_MODE_PARAM, (int)NOTES_PARAM, (int)DEPTH_PARAM, (int)SLANT_CV_PARAM, (int)SPEED_CV_PARAM, (int)MODULO_CV_PARAM,
                       (int)SHIFT_CV_PARAM, (int)WIDTH_CV_PARAM})
            getParamQuantity(id)->randomizeEnabled = false;
        configInput(SLANT_INPUT, "Slant CV");
        configInput(SPEED_INPUT, "Speed CV");
        configInput(MODULO_INPUT, "Modulo CV");
        configInput(SHIFT_INPUT, "Shift CV");
        configInput(WIDTH_INPUT, "Width CV");
        configInput(CLOCK_INPUT, "Clock: one tick (the core's clock or LFO when empty and linked)");
        configInput(RESET_INPUT, "Reset: back to tick 0");
        configOutput(GATES_OUTPUT, "All gates or triggers (polyphonic, 16 channels)");
        configOutput(VALUES_OUTPUT, "All values (polyphonic, 16 channels: 0 to 10 V in steps, or notes at 1 V per octave)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        counter.reset();
    }

    void process(const ProcessArgs& args) override {
        receive();
        bool ticked = followClock(args);
        // A tick is heard on the sample it arrives; knobs and control voltages at control rate.
        if (controlTick() || ticked) readPattern();
        writeOutputs(args, ticked);
        fd::Contribution contribution;
        contribution.gain = gain;
        publish(contribution);
        FD_SELFTEST_WEFT(*this);
    }

private:
    fd::PatternSettings settings;
    fd::PatternCounter counter;
    bool open[fd::NUM_BANDS] = {};
    float value[fd::NUM_BANDS] = {};   // what VALUES gives, in volts
    float ownFrequency[fd::NUM_BANDS];   // the bands of a Filterdirk in its usual tuning, for notes without a core
    float gain[fd::NUM_BANDS];
    float pulseLeft[fd::NUM_BANDS] = {};   // seconds a trigger pulse still has to go
    float sinceReset = 1.f;                // seconds
    dsp::SchmittTrigger clockTrigger, resetTrigger;

    // Its own clock when one is patched, otherwise the core's. True on a tick.
    bool followClock(const ProcessArgs& args) {
        sinceReset += args.sampleTime;
        if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH)) {
            counter.reset();
            sinceReset = 0.f;
            // A clock that came just before the reset meant the same moment. The pulses it
            // started are taken back; the reset starts its own for what is open at tick 0.
            for (int b = 0; b < fd::NUM_BANDS; b++) pulseLeft[b] = 0.f;
        }
        bool clock = inputs[CLOCK_INPUT].isConnected()
                         ? clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH)
                         : core.clock;
        // A clock that arrives with the reset means the same moment: tick 0 stays.
        if (!clock || sinceReset < fd::SAME_MOMENT_SECONDS) return sinceReset == 0.f;
        counter.advance(settings.speed);
        return true;
    }

    // What a control voltage adds to its knob, as a share of the knob's range:
    // ten volts cross all of it with the amount fully open.
    float voltageShare(int inputId, int amountId) {
        return inputs[inputId].getVoltage() / fd::CV_FULL_RANGE_VOLTS * params[amountId].getValue();
    }
    // A knob with its control voltage, as a whole number.
    int stepped(int paramId, int inputId, int amountId, float range) {
        float value = params[paramId].getValue() + voltageShare(inputId, amountId) * range;
        // Held within what an int can be, so a wild voltage gives the same result on every machine.
        const float farthest = 4096.f;
        return std::isfinite(value) ? (int)std::floor(fd::clampf(value, -farthest, farthest) + 0.5f) : 0;
    }

    void readPattern() {
        settings.slant = clamp(stepped(SLANT_PARAM, SLANT_INPUT, SLANT_CV_PARAM, fd::PATTERN_SLANT_MAX), 0, fd::PATTERN_SLANT_MAX);
        settings.speed = clamp(stepped(SPEED_PARAM, SPEED_INPUT, SPEED_CV_PARAM, 2 * fd::PATTERN_SPEED_MAX), -fd::PATTERN_SPEED_MAX,
                               fd::PATTERN_SPEED_MAX);
        settings.modulo = clamp(stepped(MODULO_PARAM, MODULO_INPUT, MODULO_CV_PARAM, fd::PATTERN_MODULO_MAX - fd::PATTERN_MODULO_MIN),
                                fd::PATTERN_MODULO_MIN, fd::PATTERN_MODULO_MAX);
        // Shift goes round, so a control voltage may push it past the ends of the knob.
        settings.shift = clamp(stepped(SHIFT_PARAM, SHIFT_INPUT, SHIFT_CV_PARAM, fd::PATTERN_SHIFT_MAX + 1), -1024, 1024);
        settings.width = fd::clampf(params[WIDTH_PARAM].getValue() + voltageShare(WIDTH_INPUT, WIDTH_CV_PARAM), 0.f, 1.f);
        settings.each = fd::isOn(params[EACH_PARAM]);
        float depth = params[DEPTH_PARAM].getValue();
        bool notes = fd::isOn(params[NOTES_PARAM]);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            settings.trim[b] = fd::choiceOf<int>(params[TRIM_PARAMS + b]);
            open[b] = fd::patternOpenAt(settings, b, counter.steps);
            // As a note, round 0 is the pitch of band 1, round 1 that of band 2, and so on:
            // the bands of the core it is linked to, or of a Filterdirk in its usual tuning.
            int band = fd::patternRoundAt(settings, b, counter.steps);
            float hertz = linked ? frequencyShown[band].load(std::memory_order_relaxed) : ownFrequency[band];
            value[b] = notes ? fd::pitchVolts(hertz) : fd::patternLevelAt(settings, b, counter.steps) * fd::CV_FULL_RANGE_VOLTS;
            gain[b] = 1.f - depth * (open[b] ? 0.f : 1.f);
            shown.trim[b].store(settings.trim[b], std::memory_order_relaxed);
        }
        shown.slant.store(settings.slant, std::memory_order_relaxed);
        shown.speed.store(settings.speed, std::memory_order_relaxed);
        shown.modulo.store(settings.modulo, std::memory_order_relaxed);
        shown.shift.store(settings.shift, std::memory_order_relaxed);
        shown.width.store(settings.width, std::memory_order_relaxed);
        shown.each.store(settings.each, std::memory_order_relaxed);
        shown.tick.store(counter.ticks, std::memory_order_relaxed);
        shown.steps.store(counter.steps, std::memory_order_relaxed);
        shown.notes.store(notes, std::memory_order_relaxed);
        shown.period.store(fd::patternPeriod(settings, notes), std::memory_order_relaxed);
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }

    void writeOutputs(const ProcessArgs& args, bool ticked) {
        bool triggers = fd::choiceOf<fd::GateMode>(params[GATE_MODE_PARAM]) == fd::GateMode::Trigger;
        outputs[GATES_OUTPUT].setChannels(fd::NUM_BANDS);
        outputs[VALUES_OUTPUT].setChannels(fd::NUM_BANDS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            if (ticked && open[b]) pulseLeft[b] = fd::TRIGGER_SECONDS;
            bool high = triggers ? pulseLeft[b] > 0.f : open[b];
            if (pulseLeft[b] > 0.f) pulseLeft[b] -= args.sampleTime;
            float volts = high ? fd::CV_FULL_RANGE_VOLTS : 0.f;
            outputs[GATE_OUTPUTS + b].setVoltage(volts);
            outputs[GATES_OUTPUT].setVoltage(volts, b);
            outputs[VALUES_OUTPUT].setVoltage(value[b], b);
        }
    }
};
