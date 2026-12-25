// Filterdirk Seq: plays the core's bands as sixteen plucked voices.
// The sequencing itself is dsp/BandSequencer.hpp; this file gives it knobs,
// jacks, a clock and a place in the patch.
#pragma once
#include "Satellite.hpp"
#include "dsp/BandSequencer.hpp"

struct FilterdirkSeq : fd::Satellite {
    enum ParamId {
        ENUMS(STEP_PARAMS, fd::NUM_BANDS),
        ENUMS(DECAY_TRIM_PARAMS, fd::NUM_BANDS),
        ATTACK_PARAM,
        DECAY_PARAM,
        LENGTH_PARAM,
        DIRECTION_PARAM,
        DIVIDE_PARAM,
        NUM_PARAMS
    };
    enum InputId { CLOCK_INPUT, RESET_INPUT, TRIGGER_INPUT, NUM_INPUTS };
    enum OutputId { ENVELOPE_OUTPUT, NUM_OUTPUTS };
    enum LightId { ENUMS(ENVELOPE_LIGHTS, fd::NUM_BANDS), LINK_LIGHT, NUM_LIGHTS };

    // ── for the panel and the patch file ─────────────────────────────────────
    std::atomic<int> stepModes[fd::NUM_BANDS];   // fd::StepMode per band
    std::atomic<int> currentBand{-1};            // the band the sequence is on, or -1

    FilterdirkSeq() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            configButton(STEP_PARAMS + b, string::f("Band %d: open, play or rest", b + 1));
            configParam(DECAY_TRIM_PARAMS + b, -1.f, 1.f, 0.f, string::f("Band %d decay", b + 1), "x", 4.f);
            stepModes[b] = (int)fd::StepMode::Open;
            envelopeLevel[b] = 1.f;
            openness[b] = 1.f;
            decayKnobSeen[b] = decayTrimSeen[b] = -2.f;
        }
        configParam(ATTACK_PARAM, 0.f, 1.f, 0.1f, "Attack", " ms", 400.f, 0.5f);
        configParam(DECAY_PARAM, 0.f, 1.f, 0.5f, "Decay", " ms", 400.f, 10.f);
        configParam(LENGTH_PARAM, 1.f, fd::NUM_BANDS, fd::NUM_BANDS, "Length", " bands")->snapEnabled = true;
        configSwitch(DIRECTION_PARAM, 0.f, fd::NUM_DIRECTIONS - 1, 0.f, "Direction",
                     {"Forward", "Reverse", "Pendulum", "Random", "All at once"});
        configParam(DIVIDE_PARAM, 1.f, MAX_DIVIDE, 1.f, "Clock divide")->snapEnabled = true;
        configInput(CLOCK_INPUT, "Clock (uses the core's clock or LFO when empty)");
        configInput(RESET_INPUT, "Reset");
        configInput(TRIGGER_INPUT, "Band triggers (polyphonic, one channel per band)");
        configOutput(ENVELOPE_OUTPUT, "Envelopes (polyphonic, 16 channels)");
        configLight(LINK_LIGHT, "Connected to Filterdirk");
        random.seed(random::u32());
    }

    void onReset() override {
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            stepModes[b].store((int)fd::StepMode::Open);
            envelopes[b].reset();
        }
        sequencer.reset();
    }

    void onRandomize() override {
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            // Mostly notes, some rests, the rest of the bands left open.
            const float playShare = 0.45f, restShare = 0.25f;
            float chance = random::uniform();
            fd::StepMode mode =
                chance < playShare ? fd::StepMode::Play : (chance < playShare + restShare ? fd::StepMode::Rest : fd::StepMode::Open);
            stepModes[b].store((int)mode);
        }
    }

    void process(const ProcessArgs& args) override {
        receive();
        if (controlTick()) readControls(args);
        followClock(args);
        runEnvelopes();
        fd::Contribution contribution;
        contribution.envelope = envelopeLevel;   // unsmoothed, so a short attack stays short
        publish(contribution);
    }

    json_t* dataToJson() override {
        json_t* root = fd::Satellite::dataToJson();
        json_t* modes = json_array();
        for (int b = 0; b < fd::NUM_BANDS; b++) json_array_append_new(modes, json_integer(stepModes[b].load()));
        json_object_set_new(root, "modes", modes);
        return root;
    }

    void dataFromJson(json_t* root) override {
        fd::Satellite::dataFromJson(root);
        json_t* modes = json_object_get(root, "modes");
        for (int b = 0; modes && b < fd::NUM_BANDS && b < (int)json_array_size(modes); b++)
            stepModes[b].store(clamp((int)json_integer_value(json_array_get(modes, b)), 0, fd::NUM_STEP_MODES - 1));
    }

private:
    fd::BandSequencer sequencer;
    fd::PluckEnvelope envelopes[fd::NUM_BANDS];
    fd::Xorshift32 random;
    float envelopeLevel[fd::NUM_BANDS];   // what goes to the core: the envelope, or 1 for a band left alone
    float openness[fd::NUM_BANDS];        // 1 for a band left alone, 0 for one the envelope gates
    float opennessStep = 1.f;
    float attackStep = 1.f;
    float decayFactor[fd::NUM_BANDS] = {};
    // What the decay factors were last worked out from. Starting below any
    // knob's range forces the first calculation.
    float decayKnobSeen[fd::NUM_BANDS], decayTrimSeen[fd::NUM_BANDS], sampleRateSeen = 0.f;
    dsp::SchmittTrigger clockTrigger, resetTrigger, bandTriggers[fd::NUM_BANDS];
    dsp::BooleanTrigger stepButtons[fd::NUM_BANDS];
    float sinceTick = 1.f;      // seconds since the last clock tick
    uint32_t lastPlucked = 0;   // the bands that tick plucked

    static constexpr float MAX_DIVIDE = 16.f;
    static constexpr float OPEN_GLIDE_SECONDS = 0.0015f;

    void readControls(const ProcessArgs& args) {
        for (int b = 0; b < fd::NUM_BANDS; b++) {
            if (stepButtons[b].process(fd::isOn(params[STEP_PARAMS + b])))
                stepModes[b].store((stepModes[b].load(std::memory_order_relaxed) + 1) % fd::NUM_STEP_MODES, std::memory_order_relaxed);
            sequencer.modes[b] = (fd::StepMode)stepModes[b].load(std::memory_order_relaxed);

            // The decay time is only worked out again when its knob, this band's
            // trimmer or the sample rate has changed.
            float knob = params[DECAY_PARAM].getValue(), trim = params[DECAY_TRIM_PARAMS + b].getValue();
            if (knob != decayKnobSeen[b] || trim != decayTrimSeen[b] || args.sampleRate != sampleRateSeen) {
                decayKnobSeen[b] = knob;
                decayTrimSeen[b] = trim;
                decayFactor[b] = fd::decayFactorFor(fd::pluckDecaySeconds(knob, trim), args.sampleRate);
            }
            lights[ENVELOPE_LIGHTS + b].setBrightness(envelopes[b].level);
        }
        sampleRateSeen = args.sampleRate;
        opennessStep = args.sampleTime / OPEN_GLIDE_SECONDS;
        attackStep = fd::attackStepFor(fd::pluckAttackSeconds(params[ATTACK_PARAM].getValue()), args.sampleRate);
        sequencer.length = fd::choiceOf<int>(params[LENGTH_PARAM]);
        sequencer.direction = fd::choiceOf<fd::Direction>(params[DIRECTION_PARAM]);
        sequencer.divide = fd::choiceOf<int>(params[DIVIDE_PARAM]);
        currentBand.store(sequencer.currentBand(), std::memory_order_relaxed);
        lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
    }

    // Its own clock when one is patched, otherwise the core's.
    void followClock(const ProcessArgs& args) {
        bool reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH);
        bool tick = inputs[CLOCK_INPUT].isConnected()
                        ? clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), fd::TRIGGER_LOW, fd::TRIGGER_HIGH)
                        : core.clock;
        sinceTick += args.sampleTime;

        if (reset) {
            sequencer.reset();
            // A clock and a reset that mean the same moment rarely arrive on the
            // same sample. If the clock came first, the step it played was not the
            // first step: play the first step now, and take the other back while it
            // is still on its way up (once it has sounded, cutting it would click).
            if (!tick && sinceTick < fd::SAME_MOMENT_SECONDS) {
                for (int b = 0; b < fd::NUM_BANDS; b++)
                    if ((lastPlucked & (1u << b)) && envelopes[b].rising) envelopes[b].reset();
                tick = true;
            }
        }
        if (!tick) return;

        sinceTick = 0.f;
        lastPlucked = sequencer.tick(random);
        for (int b = 0; b < fd::NUM_BANDS; b++)
            if (lastPlucked & (1u << b)) envelopes[b].trigger();
    }

    void runEnvelopes() {
        int triggerChannels = inputs[TRIGGER_INPUT].getChannels();
        bool wanted = outputs[ENVELOPE_OUTPUT].isConnected();
        if (wanted) outputs[ENVELOPE_OUTPUT].setChannels(fd::NUM_BANDS);

        for (int b = 0; b < fd::NUM_BANDS; b++) {
            bool hasTrigger = b < triggerChannels;
            if (hasTrigger && bandTriggers[b].process(inputs[TRIGGER_INPUT].getVoltage(b), fd::TRIGGER_LOW, fd::TRIGGER_HIGH))
                envelopes[b].trigger();
            float level = envelopes[b].process(attackStep, decayFactor[b]);
            // A band is silenced between plucks once it is in the sequence or has
            // a trigger patched. Every other band is left alone.
            // Going from one to the other is a short glide, or a sounding band
            // would click when its step button or LENGTH takes it in or out.
            bool open = !(sequencer.gates(b) || hasTrigger);
            openness[b] = open ? std::min(1.f, openness[b] + opennessStep) : std::max(0.f, openness[b] - opennessStep);
            envelopeLevel[b] = openness[b] >= 1.f ? 1.f : level + openness[b] * (1.f - level);
            if (wanted) outputs[ENVELOPE_OUTPUT].setVoltage(level * fd::CV_FULL_RANGE_VOLTS, b);
        }
    }
};
