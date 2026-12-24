// Filterdirk Pan: places each band in the stereo field, and lets the picture move.
// The placing itself is dsp/PanPattern.hpp.
#pragma once
#include "Satellite.hpp"
#include "dsp/PanPattern.hpp"

struct FilterdirkPan : fd::Satellite {
    enum ParamId {
        ENUMS(PAN_PARAMS, fd::NUM_BANDS),
        ENUMS(CV_AMOUNT_PARAMS, fd::NUM_BANDS),
        WIDTH_PARAM,
        ROTATE_PARAM,
        SCATTER_PARAM,
        RATE_PARAM,
        NUM_PARAMS
    };
    enum InputId { PAN_INPUT, ROTATE_INPUT, NUM_INPUTS };
    enum OutputId { POSITION_OUTPUT, NUM_OUTPUTS };
    enum LightId { LINK_LIGHT, NUM_LIGHTS };

    // Where every band sits right now, for the panel.
    std::atomic<float> positionShown[fd::NUM_BANDS];

    FilterdirkPan() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        fd::PanPattern defaults;
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configParam(PAN_PARAMS + b, -1.f, 1.f, defaults.position[b], string::f("Band %d pan", b + 1), "%", 0.f, 100.f);
            configParam(CV_AMOUNT_PARAMS + b, -1.f, 1.f, 0.f, string::f("Band %d pan CV amount", b + 1), "%", 0.f, 100.f);
            position[b] = defaults.position[b];
            positionShown[b] = defaults.position[b];
        }
        configParam(WIDTH_PARAM, 0.f, 2.f, 1.f, "Width", "%", 0.f, 100.f);
        configParam(ROTATE_PARAM, 0.f, 1.f, 0.f, "Rotate", " bands", 0.f, fd::NUM_BANDS);
        configParam(SCATTER_PARAM, 0.f, 1.f, 0.f, "Scatter", "%", 0.f, 100.f);
        configParam(RATE_PARAM, -5.f, 3.f, -2.f, "Scatter rate", " Hz", 2.f, 1.f);
        configInput(PAN_INPUT, "Pan CV (polyphonic, one channel per band, 5 V is fully right)");
        configInput(ROTATE_INPUT, "Rotate CV (10 V is once around)");
        configOutput(POSITION_OUTPUT, "Band positions (polyphonic, -5 V left to 5 V right)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
    }

    void process(const ProcessArgs& args) override {
        receive();
        if (controlTick()) readControls(args);

        if (outputs[POSITION_OUTPUT].isConnected()) {
            outputs[POSITION_OUTPUT].setChannels(fd::NUM_BANDS);
            for (int b = 0; b < fd::NUM_BANDS; b++) outputs[POSITION_OUTPUT].setVoltage(position[b] * FULL_SIDE_VOLTS, b);
        }
        fd::Contribution contribution;
        contribution.pan = position;
        publish(contribution);
    }

private:
    static constexpr float FULL_SIDE_VOLTS = 5.f;   // this much CV is all the way to one side

    float position[fd::NUM_BANDS];
    float driftPhase = 0.f;

    // Positions move slowly, so they are worked out at control rate; the core
    // smooths what it receives.
    void readControls(const ProcessArgs& args) {
        driftPhase += std::pow(2.f, params[RATE_PARAM].getValue()) * args.sampleTime * fd::CONTROL_DIVIDER;
        driftPhase -= std::floor(driftPhase);

        fd::PanPattern pattern;
        float control[fd::NUM_BANDS];
        bool anyControl = inputs[PAN_INPUT].isConnected();
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            pattern.position[b] = params[PAN_PARAMS + b].getValue();
            pattern.controlAmount[b] = params[CV_AMOUNT_PARAMS + b].getValue();
            float volts = 0.f;
            control[b] = fd::bandVoltage(inputs[PAN_INPUT], b, volts) ? volts / FULL_SIDE_VOLTS : 0.f;
        }
        pattern.width = params[WIDTH_PARAM].getValue();
        pattern.rotate = params[ROTATE_PARAM].getValue() + inputs[ROTATE_INPUT].getVoltage() / fd::CV_FULL_RANGE_VOLTS;
        pattern.scatter = params[SCATTER_PARAM].getValue();

        fd::panPositions(pattern, driftPhase, anyControl ? control : nullptr, position);
        for (int b = 0; b < fd::NUM_BANDS; b++) positionShown[b].store(position[b], std::memory_order_relaxed);
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }
};
