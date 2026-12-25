// Filterdirk Bands: sixteen faders and mutes for the core's bands.
#pragma once
#include "Satellite.hpp"

struct FilterdirkBands : fd::Satellite {
    enum ParamId { ENUMS(FADER_PARAMS, fd::NUM_BANDS), ENUMS(MUTE_PARAMS, fd::NUM_BANDS), FLAT_PARAM, UNMUTE_PARAM, NUM_PARAMS };
    enum InputId { LEVEL_INPUT, MUTE_INPUT, NUM_INPUTS };
    enum OutputId { BANDS_OUTPUT, NUM_OUTPUTS };
    enum LightId { ENUMS(MUTE_LIGHTS, fd::NUM_BANDS), LINK_LIGHT, NUM_LIGHTS };

    // Fader law: gain is twice the square of the position, so unity sits at
    // about 71% of the travel and the top is +6 dB.
    static constexpr float UNITY_POSITION = 0.70710678f;
    static float faderGain(float position) { return 2.f * position * position; }

    struct FaderQuantity : ParamQuantity {
        std::string getDisplayValueString() override {
            float gain = faderGain(getValue());
            if (gain < 1e-4f) return "-inf";
            return string::f("%+.1f", 20.f * std::log10(gain));
        }
        std::string getUnit() override { return " dB"; }
        void setDisplayValueString(std::string text) override {
            float db = 0.f;
            if (text.find("inf") != std::string::npos) return setValue(0.f);
            if (!fd::parseNumber(text, db)) return;
            setValue(std::sqrt(std::pow(10.f, db / 20.f) * 0.5f));
        }
    };

    FilterdirkBands() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configParam<FaderQuantity>(FADER_PARAMS + b, 0.f, 1.f, UNITY_POSITION, string::f("Band %d level", b + 1));
            configSwitch(MUTE_PARAMS + b, 0.f, 1.f, 0.f, string::f("Band %d mute", b + 1), {"Playing", "Muted"});
            gain[b] = 1.f;
        }
        configButton(FLAT_PARAM, "All faders to unity");
        configButton(UNMUTE_PARAM, "Unmute all bands");
        configInput(LEVEL_INPUT, "Band level CV (polyphonic, 0 to 10 V per band)");
        configInput(MUTE_INPUT, "Band mute gates (polyphonic, high mutes)");
        configOutput(BANDS_OUTPUT, "Separate bands (polyphonic, 16 channels)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
    }

    void process(const ProcessArgs& args) override {
        receive();
        if (controlTick()) readControls();
        writeBands();
        fd::Contribution contribution;
        contribution.gain = gain;
        publish(contribution);
    }

private:
    float gain[fd::NUM_BANDS];
    dsp::BooleanTrigger flatTrigger, unmuteTrigger;

    void readControls() {
        if (flatTrigger.process(fd::isOn(params[FLAT_PARAM])))
            for (int b = 0; b < fd::NUM_BANDS; b++) params[FADER_PARAMS + b].setValue(UNITY_POSITION);
        if (unmuteTrigger.process(fd::isOn(params[UNMUTE_PARAM])))
            for (int b = 0; b < fd::NUM_BANDS; b++) params[MUTE_PARAMS + b].setValue(0.f);

        for (int b = 0; b < fd::NUM_BANDS; b++) {
            float volts = 0.f;
            bool muted = fd::isOn(params[MUTE_PARAMS + b]);
            if (fd::bandVoltage(inputs[MUTE_INPUT], b, volts)) muted = muted || volts > fd::TRIGGER_HIGH;

            float level = faderGain(params[FADER_PARAMS + b].getValue());
            if (fd::bandVoltage(inputs[LEVEL_INPUT], b, volts)) level *= fd::clampf(volts / fd::CV_FULL_RANGE_VOLTS, 0.f, 1.f);

            gain[b] = muted ? 0.f : level;
            lights[MUTE_LIGHTS + b].setBrightness(muted ? 1.f : 0.f);
        }
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }

    // Every band on its own channel, after all gains and before the core's drive.
    void writeBands() {
        if (!outputs[BANDS_OUTPUT].isConnected()) return;
        outputs[BANDS_OUTPUT].setChannels(fd::NUM_BANDS);
        for (int b = 0; b < fd::NUM_BANDS; b++)
            outputs[BANDS_OUTPUT].setVoltage(fd::clampf(core.bandOutput[b] * fd::AUDIO_VOLTS, -fd::BAND_CEILING_VOLTS, fd::BAND_CEILING_VOLTS), b);
    }
};
