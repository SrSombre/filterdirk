// Filterdirk: the core module. The sound lives in dsp/FilterBankEngine.hpp;
// this file connects it to Rack: knobs, jacks, clock, patch storage, the
// satellite bus, and the exchange of values between the audio thread and the panel.
#pragma once
#include "Conventions.hpp"
#include "CoreLink.hpp"
#include "SelfTestHook.hpp"
#include "ui.hpp"

namespace fd {

// Measures the time between clock pulses.
struct ClockFollower {
    dsp::SchmittTrigger trigger;
    float sinceEdge = 0.f;
    float period = 0.f;   // seconds between the last two pulses, 0 when there is no steady clock
    bool seenEdge = false;

    // Returns true on a pulse.
    bool process(float volts, float sampleTime) {
        static const float SHORTEST_PERIOD = 0.002f, LONGEST_PERIOD = 10.f;
        bool edge = trigger.process(volts, TRIGGER_LOW, TRIGGER_HIGH);
        if (seenEdge) sinceEdge += sampleTime;
        if (edge) {
            // The first pulse only starts the stopwatch; a period needs two.
            if (seenEdge && sinceEdge > SHORTEST_PERIOD) period = sinceEdge;
            seenEdge = true;
            sinceEdge = 0.f;
        }
        if (sinceEdge > LONGEST_PERIOD) reset();   // the clock stopped
        return edge;
    }
    void reset() {
        sinceEdge = period = 0.f;
        seenEdge = false;
    }
    bool locked() const { return period > 0.f; }
};

// With a clock patched, LFO RATE picks one of these ratios instead of a frequency.
static const int NUM_LFO_RATIOS = 7;
static const float LFO_RATIOS[NUM_LFO_RATIOS] = {0.125f, 0.25f, 0.5f, 1.f, 2.f, 4.f, 8.f};
static const char* const LFO_RATIO_NAMES[NUM_LFO_RATIOS] = {"/8", "/4", "/2", "x1", "x2", "x4", "x8"};
static const float LFO_RATE_KNOB_MIN = -5.f, LFO_RATE_KNOB_MAX = 5.f;   // octaves around 1 Hz

inline int lfoRatioIndex(float knob) {
    float position = (knob - LFO_RATE_KNOB_MIN) / (LFO_RATE_KNOB_MAX - LFO_RATE_KNOB_MIN);
    return clamp((int)std::round(position * (NUM_LFO_RATIOS - 1)), 0, NUM_LFO_RATIOS - 1);
}
inline float lfoRatio(float knob) { return LFO_RATIOS[lfoRatioIndex(knob)]; }

}   // namespace fd

struct Filterdirk : Module {
    enum ParamId {
        SCAN_PARAM,
        WIDTH_PARAM,
        RESONANCE_PARAM,
        SHIFT_PARAM,
        FOLLOW_PARAM,
        SMOOTH_PARAM,
        MORPH_X_PARAM,
        MORPH_Y_PARAM,
        LFO_RATE_PARAM,
        LFO_SWEEP_PARAM,
        LFO_WAVE_PARAM,
        LFO_SPREAD_PARAM,
        LFO_SHAPE_PARAM,
        DRIVE_PARAM,
        STEREO_PARAM,
        SOURCE_PARAM,
        FREEZE_PARAM,
        ENUMS(SHAPE_SELECT_PARAMS, fd::NUM_SHAPES),
        NUM_PARAMS
    };
    enum InputId {
        IN_INPUT,
        CARRIER_INPUT,
        CLOCK_INPUT,
        SCAN_INPUT,
        WIDTH_INPUT,
        RESONANCE_INPUT,
        SHIFT_INPUT,
        MORPH_X_INPUT,
        MORPH_Y_INPUT,
        FREEZE_INPUT,
        NUM_INPUTS
    };
    enum OutputId { ENVELOPE_OUTPUT, LEFT_OUTPUT, RIGHT_OUTPUT, NUM_OUTPUTS };
    enum LightId { FREEZE_LIGHT, ENUMS(SHAPE_SELECT_LIGHTS, fd::NUM_SHAPES), LINK_LIGHT, NUM_LIGHTS };

    // ── audio thread only ────────────────────────────────────────────────────
    fd::Engine engine;
    fd::ClockFollower clock;
    int clockPulses = 0;   // counts pulses towards the next LFO restart
    fd::ControlDivider control;
    dsp::BooleanTrigger selectTriggers[fd::NUM_SHAPES];

    // ── to the satellites ────────────────────────────────────────────────────
    fd::CoreBus bus;

    // ── panel to audio ───────────────────────────────────────────────────────
    // The panel never touches the engine. It writes here, and the audio thread
    // copies into the engine at control rate.
    std::atomic<float> shapeValues[fd::NUM_SHAPES][fd::NUM_BANDS];
    std::atomic<int> editShape{0};   // the shape the display draws into
    std::atomic<int> tuning{(int)fd::Tuning::Fifths};
    std::atomic<float> sibilance{1.f};
    std::atomic<int> captureRequest{-1};   // a shape to fill with the current spectrum, or -1
    std::atomic<bool> resetShapesRequest{false};

    // ── audio to panel ───────────────────────────────────────────────────────
    struct Display {
        std::atomic<float> level[fd::NUM_BANDS];      // output level per band
        std::atomic<float> curve[fd::NUM_BANDS];      // 0..1: the morphed shape times the window
        std::atomic<float> bandGain[fd::NUM_BANDS];   // what the satellites do to each band
        std::atomic<float> frequency[fd::NUM_BANDS];
        std::atomic<float> scan{0.5f}, width{1.f};
        std::atomic<float> morphX{0.f}, morphY{0.f};   // after CV
        std::atomic<int> source{0};
        std::atomic<bool> frozen{false}, carrierPatched{false}, clocked{false};
        Display() {
            for (int b = 0; b < fd::NUM_BANDS; b++) {
                level[b] = 0.f;
                curve[b] = 1.f;
                bandGain[b] = 1.f;
                frequency[b] = 0.f;
            }
        }
    };
    Display display;

    struct LfoRateQuantity : ParamQuantity {
        bool clocked() {
            Filterdirk* core = dynamic_cast<Filterdirk*>(module);
            return core && core->display.clocked.load(std::memory_order_relaxed);
        }
        std::string getDisplayValueString() override {
            if (clocked()) return std::string("clock ") + fd::LFO_RATIO_NAMES[fd::lfoRatioIndex(getValue())];
            return string::f("%.3g", std::pow(2.f, getValue()));
        }
        std::string getUnit() override { return clocked() ? "" : " Hz"; }
        void setDisplayValueString(std::string text) override {
            float hz = 0.f;
            if (fd::parseNumber(text, hz) && hz > 0.f) setValue(std::log2(hz));
        }
    };

    Filterdirk() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        configParam(SCAN_PARAM, 0.f, 1.f, 0.5f, "Scan", "%", 0.f, 100.f);
        configParam(WIDTH_PARAM, 0.f, 1.f, 1.f, "Width", "%", 0.f, 100.f);
        configParam(RESONANCE_PARAM, 0.f, 1.f, 0.f, "Resonance", "%", 0.f, 100.f);
        configParam(SHIFT_PARAM, -24.f, 24.f, 0.f, "Shift", " semitones");
        configParam(FOLLOW_PARAM, 0.f, 1.f, 0.f, "Follow", "%", 0.f, 100.f);
        configParam(SMOOTH_PARAM, 0.f, 1.f, 0.35f, "Smooth", "%", 0.f, 100.f);
        configParam(MORPH_X_PARAM, 0.f, 1.f, 0.f, "Morph X", "%", 0.f, 100.f);
        configParam(MORPH_Y_PARAM, 0.f, 1.f, 0.f, "Morph Y", "%", 0.f, 100.f);
        configParam<LfoRateQuantity>(LFO_RATE_PARAM, fd::LFO_RATE_KNOB_MIN, fd::LFO_RATE_KNOB_MAX, 0.f, "LFO rate");
        configParam(LFO_SWEEP_PARAM, 0.f, 1.f, 0.f, "LFO to scan", "%", 0.f, 100.f);
        configParam(LFO_WAVE_PARAM, 0.f, 1.f, 0.f, "LFO to band levels", "%", 0.f, 100.f);
        configParam(LFO_SPREAD_PARAM, 0.f, 1.f, 0.5f, "LFO phase spread across bands", "%", 0.f, 100.f);
        configSwitch(LFO_SHAPE_PARAM, 0.f, fd::NUM_LFO_SHAPES - 1, 0.f, "LFO shape", {"Sine", "Triangle", "Saw", "Square", "Random"});
        configParam(DRIVE_PARAM, 0.f, 4.f, 1.f, "Drive", "x");
        configParam(STEREO_PARAM, 0.f, 1.f, 0.5f, "Stereo spread", "%", 0.f, 100.f);
        configSwitch(SOURCE_PARAM, 0.f, fd::NUM_SOURCES - 1, 0.f, "Carrier", {"External", "Noise", "Oscillator bank"});
        configSwitch(FREEZE_PARAM, 0.f, 1.f, 0.f, "Freeze", {"Off", "On"});
        for (int i = 0; i < fd::NUM_SHAPES; i++) configButton(SHAPE_SELECT_PARAMS + i, std::string("Draw shape ") + fd::ui::shapeName(i));

        configInput(IN_INPUT, "Audio");
        configInput(CARRIER_INPUT, "Carrier");
        configInput(CLOCK_INPUT, "Clock");
        configInput(SCAN_INPUT, "Scan CV");
        configInput(WIDTH_INPUT, "Width CV");
        configInput(RESONANCE_INPUT, "Resonance CV");
        configInput(SHIFT_INPUT, "Shift (1 V/oct)");
        configInput(MORPH_X_INPUT, "Morph X CV");
        configInput(MORPH_Y_INPUT, "Morph Y CV");
        configInput(FREEZE_INPUT, "Freeze gate");
        configOutput(ENVELOPE_OUTPUT, "Band envelopes (polyphonic, 16 channels)");
        configOutput(LEFT_OUTPUT, "Left");
        configOutput(RIGHT_OUTPUT, "Right");
        configLight(LINK_LIGHT, "Satellite connected");
        configBypass(IN_INPUT, LEFT_OUTPUT);
        configBypass(IN_INPUT, RIGHT_OUTPUT);

        engine.seedNoise(random::u32());   // two cores must not make the same noise
        showShapes();
    }

    ~Filterdirk() { fd::coreRegistry().remove(&bus); }

    void onAdd(const AddEvent& e) override {
        owner = contextGet();
        fd::registerBus(fd::coreRegistry(), owner, this, &bus);
    }
    void onRemove(const RemoveEvent& e) override { fd::coreRegistry().remove(&bus); }

    void onSampleRateChange(const SampleRateChangeEvent& e) override { engine.setSampleRate(e.sampleRate); }

    void onReset() override {
        engine.reset();
        engine.resetShapes();
        showShapes();
        editShape.store(0);
        tuning.store((int)fd::Tuning::Fifths);
        sibilance.store(1.f);
    }

    // Shape A stays as it is, so the starting point at morph 0,0 is kept.
    void onRandomize() override {
        for (int s = 1; s < fd::NUM_SHAPES; s++)
            for (int b = 0; b < fd::NUM_BANDS; b++) shapeValues[s][b].store(random::uniform());
    }

    void process(const ProcessArgs& args) override {
        bool clockPulse = followClock(args);
        if (control.tick()) readControls();

        collectSatellites();

        engine.params.freeze = fd::isOn(params[FREEZE_PARAM]) || inputs[FREEZE_INPUT].getVoltage() > fd::TRIGGER_HIGH;
        engine.params.hasInput = inputs[IN_INPUT].isConnected();
        engine.params.hasCarrier = inputs[CARRIER_INPUT].isConnected();
        engine.process(inputs[IN_INPUT].getVoltageSum() / fd::AUDIO_VOLTS, inputs[CARRIER_INPUT].getVoltageSum() / fd::AUDIO_VOLTS);

        writeOutputs();
        // Satellites step on the core's clock, or once per LFO cycle when it has none.
        publish(inputs[CLOCK_INPUT].isConnected() ? clockPulse : engine.lfoCycleStarted);
        FD_SELFTEST_AUDIO(*this);
    }

    // Bypassed: the input passes straight through (configBypass), and satellites
    // must see silence rather than the last sample before the bypass.
    void processBypass(const ProcessArgs& args) override {
        Module::processBypass(args);
        bus.silence();
    }
    // Back from bypass with a clean slate, not with the ringing of the sound from before.
    void onUnBypass(const UnBypassEvent& e) override { engine.reset(); }

    json_t* dataToJson() override {
        json_t* root = json_object();
        json_object_set_new(root, "editShape", json_integer(editShape.load()));
        json_object_set_new(root, "tuning", json_integer(tuning.load()));
        json_object_set_new(root, "sibilance", json_real(sibilance.load()));
        json_t* all = json_array();
        for (int s = 0; s < fd::NUM_SHAPES; s++) {
            json_t* shape = json_array();
            for (int b = 0; b < fd::NUM_BANDS; b++) json_array_append_new(shape, json_real(shapeValues[s][b].load()));
            json_array_append_new(all, shape);
        }
        json_object_set_new(root, "shapes", all);
        return root;
    }

    void dataFromJson(json_t* root) override {
        if (json_t* j = json_object_get(root, "editShape")) editShape.store(clamp((int)json_integer_value(j), 0, fd::NUM_SHAPES - 1));
        if (json_t* j = json_object_get(root, "tuning")) tuning.store(clamp((int)json_integer_value(j), 0, fd::NUM_TUNINGS - 1));
        if (json_t* j = json_object_get(root, "sibilance")) sibilance.store(fd::clampf((float)json_number_value(j), 0.f, 1.f));
        json_t* all = json_object_get(root, "shapes");
        for (int s = 0; all && s < fd::NUM_SHAPES && s < (int)json_array_size(all); s++) {
            json_t* shape = json_array_get(all, s);
            for (int b = 0; b < fd::NUM_BANDS && b < (int)json_array_size(shape); b++)
                shapeValues[s][b].store(fd::clampf((float)json_number_value(json_array_get(shape, b)), 0.f, 1.f));
        }
    }

    int linkedSatellites() const { return satelliteCount; }

private:
    void* owner = nullptr;   // the Rack engine this module lives in
    int satelliteCount = 0;

    // Copies one of the engine's shapes to where the panel and the patch file read it.
    void showShape(int shape) {
        for (int b = 0; b < fd::NUM_BANDS; b++) shapeValues[shape][b].store(engine.shapes[shape][b], std::memory_order_relaxed);
    }
    void showShapes() {
        for (int s = 0; s < fd::NUM_SHAPES; s++) showShape(s);
    }

    // The LFO locks to a patched clock. Returns true on a clock pulse.
    bool followClock(const ProcessArgs& args) {
        if (!inputs[CLOCK_INPUT].isConnected()) {
            clock.reset();
            clockPulses = 0;
            return false;
        }
        bool pulse = clock.process(inputs[CLOCK_INPUT].getVoltage(), args.sampleTime);
        if (pulse) {
            // Faster than the clock: restart on every pulse. Slower: every Nth.
            float ratio = fd::lfoRatio(params[LFO_RATE_PARAM].getValue());
            int pulsesPerCycle = ratio >= 1.f ? 1 : (int)std::round(1.f / ratio);
            if (++clockPulses >= pulsesPerCycle) {
                clockPulses = 0;
                engine.restartLfo();
            }
        }
        return pulse;
    }

    float knobWithCv(int paramId, int inputId) {
        return fd::clampf(params[paramId].getValue() + inputs[inputId].getVoltage() / fd::CV_FULL_RANGE_VOLTS, 0.f, 1.f);
    }

    // Knobs, CV, requests from the panel, lights and display values: everything
    // that does not need to happen on every sample.
    void readControls() {
        fd::Params& p = engine.params;
        p.scan = knobWithCv(SCAN_PARAM, SCAN_INPUT);
        p.width = knobWithCv(WIDTH_PARAM, WIDTH_INPUT);
        p.resonance = knobWithCv(RESONANCE_PARAM, RESONANCE_INPUT);
        p.morphX = knobWithCv(MORPH_X_PARAM, MORPH_X_INPUT);
        p.morphY = knobWithCv(MORPH_Y_PARAM, MORPH_Y_INPUT);
        const float semitonesPerVolt = 12.f;
        p.shift = fd::clampf(params[SHIFT_PARAM].getValue() + inputs[SHIFT_INPUT].getVoltage() * semitonesPerVolt,
                             -fd::SHIFT_LIMIT_SEMITONES, fd::SHIFT_LIMIT_SEMITONES);
        p.follow = params[FOLLOW_PARAM].getValue();
        p.smooth = params[SMOOTH_PARAM].getValue();
        p.lfoSweep = params[LFO_SWEEP_PARAM].getValue();
        p.lfoWave = params[LFO_WAVE_PARAM].getValue();
        p.lfoSpread = params[LFO_SPREAD_PARAM].getValue();
        p.lfoShape = fd::choiceOf<fd::LfoShape>(params[LFO_SHAPE_PARAM]);
        p.drive = params[DRIVE_PARAM].getValue();
        p.stereo = params[STEREO_PARAM].getValue();
        p.source = fd::choiceOf<fd::Source>(params[SOURCE_PARAM]);
        p.tuning = (fd::Tuning)tuning.load(std::memory_order_relaxed);
        p.sibilance = sibilance.load(std::memory_order_relaxed);
        p.lfoRate = clock.locked() ? fd::lfoRatio(params[LFO_RATE_PARAM].getValue()) / clock.period
                                   : std::pow(2.f, params[LFO_RATE_PARAM].getValue());

        exchangeShapes();

        for (int i = 0; i < fd::NUM_SHAPES; i++) {
            if (selectTriggers[i].process(fd::isOn(params[SHAPE_SELECT_PARAMS + i]))) editShape.store(i, std::memory_order_relaxed);
            lights[SHAPE_SELECT_LIGHTS + i].setBrightness(editShape.load(std::memory_order_relaxed) == i ? 1.f : 0.f);
        }
        lights[FREEZE_LIGHT].setBrightness(p.freeze ? 1.f : 0.f);
        lights[LINK_LIGHT].setBrightness(satelliteCount > 0 ? 1.f : 0.f);

        showState();
    }

    // Shapes flow from the panel into the engine, except when the panel asked
    // for something only the engine can do: capture the spectrum, or reset.
    void exchangeShapes() {
        if (resetShapesRequest.exchange(false, std::memory_order_relaxed)) {
            engine.resetShapes();
            showShapes();
        }
        for (int s = 0; s < fd::NUM_SHAPES; s++)
            for (int b = 0; b < fd::NUM_BANDS; b++) engine.shapes[s][b] = shapeValues[s][b].load(std::memory_order_relaxed);
        // A capture replaces one shape and leaves the others, and anything being
        // drawn into them at this moment, alone.
        int capture = captureRequest.exchange(-1, std::memory_order_relaxed);
        if (capture >= 0) {
            engine.captureShape(capture);
            showShape(capture);
        }
    }

    void showState() {
        const fd::Params& p = engine.params;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            display.level[b].store(engine.bandLevel[b], std::memory_order_relaxed);
            display.curve[b].store(engine.morphedShape[b] * engine.windowGain[b], std::memory_order_relaxed);
            display.bandGain[b].store(p.bandGain[b], std::memory_order_relaxed);
            display.frequency[b].store(engine.synthFrequency[b], std::memory_order_relaxed);
        }
        display.scan.store(engine.scanPosition, std::memory_order_relaxed);
        display.width.store(p.width, std::memory_order_relaxed);
        display.morphX.store(p.morphX, std::memory_order_relaxed);
        display.morphY.store(p.morphY, std::memory_order_relaxed);
        display.source.store((int)p.source, std::memory_order_relaxed);
        display.frozen.store(p.freeze, std::memory_order_relaxed);
        display.carrierPatched.store(p.hasCarrier, std::memory_order_relaxed);
        display.clocked.store(clock.locked(), std::memory_order_relaxed);
    }

    // Multiplies in every satellite that works for this core. The first one that
    // places the bands wins; a second pan satellite is ignored. Returns for the
    // same band from two satellites are added, and the wetter one decides how
    // much of the band they replace.
    void collectSatellites() {
        fd::Params& p = engine.params;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            p.bandGain[b] = p.bandEnvelope[b] = p.bandMix[b] = 1.f;
            p.bandReturnMix[b] = p.bandReturn[b] = 0.f;
        }
        p.hasBandPan = false;
        int count = 0;
        const int64_t myId = id;
        fd::satelliteRegistry().forEach(owner, [&](const fd::SatelliteBus& satellite) {
            if (satellite.coreId.load(std::memory_order_relaxed) != myId) return;
            count++;
            bool takePan = !p.hasBandPan && satellite.placesBands.load(std::memory_order_relaxed);
            for (int b = 0; b < fd::NUM_BANDS; b++) {
                p.bandGain[b] *= satellite.gain[b].load(std::memory_order_relaxed);
                p.bandEnvelope[b] *= satellite.envelope[b].load(std::memory_order_relaxed);
                if (takePan) p.bandPan[b] = satellite.pan[b].load(std::memory_order_relaxed);
                p.bandMix[b] *= satellite.mix[b].load(std::memory_order_relaxed);
                float returnMix = satellite.returnMix[b].load(std::memory_order_relaxed);
                if (returnMix > 0.f) {
                    p.bandReturn[b] += satellite.returnAudio[b].load(std::memory_order_relaxed);
                    p.bandReturnMix[b] = std::max(p.bandReturnMix[b], returnMix);
                }
            }
            p.hasBandPan = p.hasBandPan || takePan;
        });
        satelliteCount = count;
    }

    void writeOutputs() {
        float left = engine.outLeft * fd::AUDIO_VOLTS, right = engine.outRight * fd::AUDIO_VOLTS;
        if (outputs[RIGHT_OUTPUT].isConnected()) {
            outputs[LEFT_OUTPUT].setVoltage(left);
            outputs[RIGHT_OUTPUT].setVoltage(right);
        }
        else {
            outputs[LEFT_OUTPUT].setVoltage(0.5f * (left + right));   // only L patched: a mono mix
        }
        if (outputs[ENVELOPE_OUTPUT].isConnected()) {
            outputs[ENVELOPE_OUTPUT].setChannels(fd::NUM_BANDS);
            for (int b = 0; b < fd::NUM_BANDS; b++)
                outputs[ENVELOPE_OUTPUT].setVoltage(fd::clampf(engine.bandEnvelopeLevel(b) * fd::AUDIO_VOLTS, 0.f, fd::CV_FULL_RANGE_VOLTS),
                                                    b);
        }
    }

    void publish(bool tick) {
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            bus.envelope[b].store(engine.bandEnvelopeLevel(b), std::memory_order_relaxed);
            bus.level[b].store(engine.bandLevel[b], std::memory_order_relaxed);
            bus.bandOutput[b].store(engine.bandOutput[b], std::memory_order_relaxed);
            bus.frequency[b].store(engine.synthFrequency[b], std::memory_order_relaxed);
        }
        if (tick) bus.clockCount.fetch_add(1, std::memory_order_relaxed);
    }
};
