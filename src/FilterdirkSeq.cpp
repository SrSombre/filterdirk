#include "FilterdirkSeq.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// Step button, drawn here rather than with Rack's lit bezel: that one has a
// white core, which washes amber and dim amber out to nearly the same tone.
struct StepButton : app::Switch {
    int band = 0;

    StepButton() {
        momentary = true;
        box.size = mm2px(Vec(layout::BAND_CONTROL_WIDTH, layout::BAND_CONTROL_WIDTH));
    }

    void draw(const DrawArgs& args) override {
        float radius = box.size.x / 2;
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, radius, radius, radius);
        nvgFillColor(args.vg, CONTROL_EDGE);
        nvgFill(args.vg);
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, radius, radius, radius - RIM);
        nvgFillColor(args.vg, CONTROL_BODY);
        nvgFill(args.vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        FilterdirkSeq* seq = dynamic_cast<FilterdirkSeq*>(module);
        // Without a module (the module browser) show a sample pattern.
        StepMode mode = seq ? (StepMode)seq->stepModes[band].load(std::memory_order_relaxed)
                            : (band % 4 == 0   ? StepMode::Play
                               : band % 4 == 2 ? StepMode::Rest
                                               : StepMode::Open);
        if (mode == StepMode::Open) return;

        bool current = seq && seq->currentBand.load(std::memory_order_relaxed) == band;
        bool inSequence = !seq || band < (int)std::round(seq->params[FilterdirkSeq::LENGTH_PARAM].getValue());
        // Play is full amber, rest a held-back amber: violet is kept for control inputs.
        NVGcolor color = mode == StepMode::Play ? AMBER : AMBER_DIM;
        float radius = box.size.x / 2;
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, radius, radius, radius - RIM);
        nvgFillColor(args.vg, withAlpha(color, inSequence ? 1.f : 0.25f));
        nvgFill(args.vg);
        if (current) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, radius, radius, radius - RIM / 2);
            nvgStrokeColor(args.vg, WHITE);
            nvgStrokeWidth(args.vg, 1.4f);
            nvgStroke(args.vg);
        }
    }

private:
    static constexpr float RIM = 1.6f;   // pixels
};

}   // namespace

struct FilterdirkSeqWidget : SatelliteWidget {
    FilterdirkSeqWidget(FilterdirkSeq* seq) {
        setModule(seq);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/FilterdirkSeq.svg")));
        addFrame(this, "SEQ", "FILTERDIRK SATELLITE", FilterdirkSeq::LINK_LIGHT);
        const float lightY = 20.f, stepY = 29.f, legendY = 36.2f, trimY = 43.f, frequencyY = 51.f, hintY = 62.f;
        addBandLegend(this, seq, frequencyY, hintY);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            addChild(createLightCentered<SmallLight<AmberLight>>(mm2px(Vec(x, lightY)), seq, FilterdirkSeq::ENVELOPE_LIGHTS + b));
            StepButton* step = createParamCentered<StepButton>(mm2px(Vec(x, stepY)), seq, FilterdirkSeq::STEP_PARAMS + b);
            step->band = b;
            addParam(step);
            addParam(createParamCentered<Trimpot>(mm2px(Vec(x, trimY)), seq, FilterdirkSeq::DECAY_TRIM_PARAMS + b));
        }
        addRowLabel(this, legendY, "DECAY PER BAND");
        addLabel(this, layout::PANEL_WIDTH - layout::EDGE_INSET, legendY, "AMBER PLAYS   DIM AMBER RESTS   DARK STAYS OPEN", DIM,
                 layout::TEXT_TINY, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);

        const float knobY = 86.f;
        const float* x = layout::SATELLITE_KNOB_X;
        addLargeKnob(this, x[0], knobY, FilterdirkSeq::ATTACK_PARAM, "ATTACK");
        addLargeKnob(this, x[1], knobY, FilterdirkSeq::DECAY_PARAM, "DECAY");
        addLargeSnapKnob(this, x[2], knobY, FilterdirkSeq::LENGTH_PARAM, "LENGTH", "1 TO 16");
        addLargeSnapKnob(this, x[3], knobY, FilterdirkSeq::DIRECTION_PARAM, "DIRECTION", "FWD REV PNG RND ALL");
        addLargeSnapKnob(this, x[4], knobY, FilterdirkSeq::DIVIDE_PARAM, "DIVIDE", "1 TO 16");

        addInputJack(this, layout::SATELLITE_INPUT_X[0], FilterdirkSeq::CLOCK_INPUT, "CLOCK", Signal::Audio);
        addInputJack(this, layout::SATELLITE_INPUT_X[1], FilterdirkSeq::RESET_INPUT, "RESET", Signal::Audio);
        addInputJack(this, layout::SATELLITE_INPUT_X[2], FilterdirkSeq::TRIGGER_INPUT, "TRIGS", Signal::Control);
        addOutputJack(this, layout::SATELLITE_OUTPUT_X, FilterdirkSeq::ENVELOPE_OUTPUT, "ENV");
    }
};

Model* modelFilterdirkSeq = createModel<FilterdirkSeq, FilterdirkSeqWidget>("FilterdirkSeq");
