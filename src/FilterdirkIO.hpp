// Filterdirk I/O: every band of the core on its own jacks. A send carries the
// band by itself, a return takes the band's place in the core's mix, and a gate
// goes high while the input is loud in that band. The gates are dsp/BandGates.hpp.
#pragma once
#include "Satellite.hpp"
#include "dsp/BandGates.hpp"

struct FilterdirkIO : fd::Satellite {
    enum ParamId { ENUMS(CUT_PARAMS, fd::NUM_BANDS), THRESHOLD_PARAM, GATE_MODE_PARAM, RETURN_PARAM, NUM_PARAMS };
    enum InputId { ENUMS(RETURN_INPUTS, fd::NUM_BANDS), RETURNS_INPUT, NUM_INPUTS };
    enum OutputId { ENUMS(SEND_OUTPUTS, fd::NUM_BANDS), ENUMS(GATE_OUTPUTS, fd::NUM_BANDS), SENDS_OUTPUT, GATES_OUTPUT, NUM_OUTPUTS };
    enum LightId { LINK_LIGHT, ENUMS(CUT_LIGHTS, fd::NUM_BANDS), NUM_LIGHTS };

    static constexpr float DEFAULT_THRESHOLD = 0.54f;   // about -12 dB

    // For the panel: where every band's level stands on the threshold's scale,
    // which gates are high (one bit per band), and the threshold itself.
    std::atomic<float> meterShown[fd::NUM_BANDS];
    std::atomic<uint32_t> gatesShown{0};

    struct ThresholdQuantity : ParamQuantity {
        std::string getDisplayValueString() override { return string::f("%+.0f", fd::gateThresholdDb(getValue())); }
        std::string getUnit() override { return " dB"; }
        void setDisplayValueString(std::string text) override {
            float db = 0.f;
            if (!fd::parseNumber(text, db)) return;
            setValue((db - fd::GATE_THRESHOLD_LOW_DB) / (fd::GATE_THRESHOLD_HIGH_DB - fd::GATE_THRESHOLD_LOW_DB));
        }
    };

    FilterdirkIO() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configSwitch(CUT_PARAMS + b, 0.f, 1.f, 0.f, string::f("Band %d in the core's mix", b + 1), {"In the mix", "Taken out (its send still plays)"});
            configInput(RETURN_INPUTS + b, string::f("Band %d return: takes the band's place in the mix", b + 1));
            configOutput(SEND_OUTPUTS + b, string::f("Band %d send", b + 1));
            configOutput(GATE_OUTPUTS + b, string::f("Band %d gate", b + 1));
            mix[b] = 1.f;
            returnMix[b] = returnAudio[b] = 0.f;
            meterShown[b] = 0.f;
        }
        configParam<ThresholdQuantity>(THRESHOLD_PARAM, 0.f, 1.f, DEFAULT_THRESHOLD, "Gate threshold");
        configSwitch(GATE_MODE_PARAM, 0.f, 1.f, 0.f, "Gate outputs", {"Gate: high while the band is loud", "Trigger: a pulse when the band gets loud"});
        configParam(RETURN_PARAM, 0.f, 1.f, 1.f, "Returns: from the band itself to only what came back", "%", 0.f, 100.f);
        configInput(RETURNS_INPUT, "Returns (polyphonic: channel 1 for band 1 and so on; a band's own jack goes first)");
        configOutput(SENDS_OUTPUT, "Sends (polyphonic, 16 channels)");
        configOutput(GATES_OUTPUT, "Gates (polyphonic, 16 channels)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        gates.reset();
    }

    void process(const ProcessArgs& args) override {
        receive();
        if (controlTick()) readControls();

        gates.process(core.envelope, threshold, mode, args.sampleTime);
        writeOutputs();
        readReturns();

        if (controlTick()) showState();
        fd::Contribution contribution;
        contribution.mix = mix;
        contribution.returnMix = returnMix;
        contribution.returnAudio = returnAudio;
        publish(contribution);
    }

private:
    fd::BandGates gates;
    fd::GateMode mode = fd::GateMode::Gate;
    float threshold = 1.f;
    float returnAmount = 1.f;
    float mix[fd::NUM_BANDS], returnMix[fd::NUM_BANDS], returnAudio[fd::NUM_BANDS];

    void readControls() {
        threshold = fd::gateThresholdLevel(params[THRESHOLD_PARAM].getValue());
        mode = fd::choiceOf<fd::GateMode>(params[GATE_MODE_PARAM]);
        returnAmount = params[RETURN_PARAM].getValue();
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            bool cut = fd::isOn(params[CUT_PARAMS + b]);
            mix[b] = cut ? 0.f : 1.f;
            lights[CUT_LIGHTS + b].setBrightness(cut ? 1.f : 0.f);
        }
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }

    void writeOutputs() {
        static const float GATE_VOLTS = 10.f;
        bool allSends = outputs[SENDS_OUTPUT].isConnected(), allGates = outputs[GATES_OUTPUT].isConnected();
        if (allSends) outputs[SENDS_OUTPUT].setChannels(fd::NUM_BANDS);
        if (allGates) outputs[GATES_OUTPUT].setChannels(fd::NUM_BANDS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            float send = fd::clampf(core.bandOutput[b] * fd::AUDIO_VOLTS, -fd::BAND_CEILING_VOLTS, fd::BAND_CEILING_VOLTS);
            float gate = gates.high[b] ? GATE_VOLTS : 0.f;
            outputs[SEND_OUTPUTS + b].setVoltage(send);
            outputs[GATE_OUTPUTS + b].setVoltage(gate);
            if (allSends) outputs[SENDS_OUTPUT].setVoltage(send, b);
            if (allGates) outputs[GATES_OUTPUT].setVoltage(gate, b);
        }
    }

    // A band's own jack goes before its channel of the polyphonic input.
    void readReturns() {
        int channels = inputs[RETURNS_INPUT].isConnected() ? inputs[RETURNS_INPUT].getChannels() : 0;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            Input& own = inputs[RETURN_INPUTS + b];
            bool returned = true;
            if (own.isConnected())
                returnAudio[b] = own.getVoltageSum() / fd::AUDIO_VOLTS;
            else if (b < channels)
                returnAudio[b] = inputs[RETURNS_INPUT].getVoltage(b) / fd::AUDIO_VOLTS;
            else
                returned = false;
            returnMix[b] = returned ? returnAmount : 0.f;
        }
    }

    void showState() {
        uint32_t high = 0;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            meterShown[b].store(fd::gateMeterPosition(core.envelope[b]), std::memory_order_relaxed);
            if (gates.high[b]) high |= 1u << b;
        }
        gatesShown.store(high, std::memory_order_relaxed);
    }
};
