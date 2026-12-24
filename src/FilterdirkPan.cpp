#include "FilterdirkPan.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// One small track per band with a dot where that band sits, brighter when the
// band is louder.
struct PositionStrip : TransparentWidget {
    FilterdirkPan* pan = nullptr;

    void draw(const DrawArgs& args) override {
        NVGcontext* vg = args.vg;
        for (int b = 0; b < NUM_BANDS; b++) {
            float left = trackLeft(b);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, left, (box.size.y - trackHeight()) / 2, trackWidth(), trackHeight(), trackHeight() / 2);
            nvgFillColor(vg, SCREEN);
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRect(vg, left + trackWidth() / 2 - 0.4f, (box.size.y - trackHeight()) / 2, 0.8f, trackHeight());   // centre mark
            nvgFillColor(vg, LINE);
            nvgFill(vg);
        }
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        PanPattern defaults;
        for (int b = 0; b < NUM_BANDS; b++) {
            float position = pan ? pan->positionShown[b].load(std::memory_order_relaxed) : defaults.position[b];
            float meter = pan && pan->linkedShown.load(std::memory_order_relaxed)
                              ? meterHeight(pan->levelShown[b].load(std::memory_order_relaxed))
                              : 0.6f;
            float travel = trackWidth() - trackHeight();
            float x = trackLeft(b) + trackHeight() / 2 + travel * (0.5f + 0.5f * position);
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, x, box.size.y / 2, trackHeight() / 2);
            nvgFillColor(args.vg, withAlpha(AMBER, 0.35f + 0.65f * meter));
            nvgFill(args.vg);
        }
    }

private:
    static float trackWidth() { return mm2px(layout::BAND_CONTROL_WIDTH); }
    static float trackHeight() { return mm2px(1.6f); }
    static float trackLeft(int band) { return mm2px(layout::bandX(band)) - trackWidth() / 2; }
};

}   // namespace

struct FilterdirkPanWidget : SatelliteWidget {
    FilterdirkPanWidget(FilterdirkPan* pan) {
        setModule(pan);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/FilterdirkPan.svg")));
        addFrame(this, "PAN", "FILTERDIRK SATELLITE", FilterdirkPan::LINK_LIGHT);
        const float panY = 26.f, stripY = 36.f, amountY = 48.f, frequencyY = 57.f, hintY = 66.f;
        addBandLegend(this, pan, frequencyY, hintY);

        PositionStrip* strip = createWidget<PositionStrip>(mm2px(Vec(0.f, stripY - 2.f)));
        strip->box.size = mm2px(Vec(layout::PANEL_WIDTH, 4.f));
        strip->pan = pan;
        addChild(strip);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, panY)), pan, FilterdirkPan::PAN_PARAMS + b));
            addParam(createParamCentered<Trimpot>(mm2px(Vec(x, amountY)), pan, FilterdirkPan::CV_AMOUNT_PARAMS + b));
        }
        const float rowLabelRise = 5.7f;   // a row's name sits just above its knobs, at the left edge
        addRowLabel(this, panY - rowLabelRise, "PAN");
        addRowLabel(this, amountY - rowLabelRise, "CV AMOUNT", VIOLET_TEXT);

        const float knobY = 90.f;
        const float* x = layout::SATELLITE_KNOB_X;
        addLargeKnob(this, x[0], knobY, FilterdirkPan::WIDTH_PARAM, "WIDTH", "MONO TO DOUBLE");
        addLargeKnob(this, x[1], knobY, FilterdirkPan::ROTATE_PARAM, "ROTATE", "SLIDES ALONG THE BANDS");
        addLargeKnob(this, x[2], knobY, FilterdirkPan::SCATTER_PARAM, "SCATTER", "EVERY BAND DRIFTS");
        addLargeKnob(this, x[3], knobY, FilterdirkPan::RATE_PARAM, "RATE", "OF THE DRIFT");

        addInputJack(this, layout::SATELLITE_INPUT_X[0], FilterdirkPan::PAN_INPUT, "PAN CV", Signal::Control);
        addInputJack(this, layout::SATELLITE_INPUT_X[1], FilterdirkPan::ROTATE_INPUT, "ROTATE", Signal::Control);
        addOutputJack(this, layout::SATELLITE_OUTPUT_X, FilterdirkPan::POSITION_OUTPUT, "POS");
    }
};

Model* modelFilterdirkPan = createModel<FilterdirkPan, FilterdirkPanWidget>("FilterdirkPan");
