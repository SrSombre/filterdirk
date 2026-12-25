#include "FilterdirkIO.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// Where the rows sit, in mm.
const float METER_TOP = 18.f, METER_HEIGHT = 11.f;
const float FREQUENCY_Y = 31.5f, CUT_Y = 40.f, SEND_Y = 56.f, RETURN_Y = 71.5f, HINT_Y = 77.5f;
const float MASTER_Y = 93.f;   // the row of controls for all bands
const float JACK_LABEL_RISE = layout::JACK_Y - layout::JACK_LABEL_Y;   // a jack's label sits this far above it
const float PLATE_LABEL_RISE = JACK_LABEL_RISE - 1.f;                  // on a plate with sixteen jacks, a little closer

// One meter per band: how loud the input is there, on the scale of the
// threshold knob, with the threshold drawn across. A band whose gate is high
// lights up fully.
struct GateMeters : TransparentWidget {
    FilterdirkIO* io = nullptr;

    void draw(const DrawArgs& args) override {
        for (int b = 0; b < NUM_BANDS; b++) {
            nvgBeginPath(args.vg);
            nvgRoundedRect(args.vg, left(b), 0, width(), box.size.y, 2.f);
            nvgFillColor(args.vg, SCREEN);
            nvgFill(args.vg);
        }
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        const float inset = 2.f;
        float height = box.size.y - 2 * inset, span = width() - 2 * inset;
        float threshold = io ? io->params[FilterdirkIO::THRESHOLD_PARAM].getValue() : FilterdirkIO::DEFAULT_THRESHOLD;
        uint32_t high = io ? io->gatesShown.load(std::memory_order_relaxed) : 0;
        for (int b = 0; b < NUM_BANDS; b++) {
            float level = io ? io->meterShown[b].load(std::memory_order_relaxed) : 0.f;
            if (level > 0.01f) {
                nvgBeginPath(args.vg);
                nvgRect(args.vg, left(b) + inset, inset + height * (1.f - level), span, height * level);
                nvgFillColor(args.vg, withAlpha(AMBER, (high >> b) & 1 ? 1.f : 0.35f));
                nvgFill(args.vg);
            }
            nvgBeginPath(args.vg);
            nvgRect(args.vg, left(b) + 1.f, inset + height * (1.f - threshold) - 0.5f, width() - 2.f, 1.f);
            nvgFillColor(args.vg, WHITE);
            nvgFill(args.vg);
        }
    }

private:
    static float width() { return mm2px(layout::BAND_CONTROL_WIDTH + 1.6f); }
    static float left(int band) { return mm2px(layout::bandX(band)) - width() / 2; }
};

}   // namespace

struct FilterdirkIOWidget : SatelliteWidget {
    FilterdirkIOWidget(FilterdirkIO* io) {
        setModule(io);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/FilterdirkIO.svg")));
        addFrame(this, "I/O", "A SEND, A RETURN AND A GATE PER BAND", FilterdirkIO::LINK_LIGHT);
        addBandLegend(this, io, FREQUENCY_Y, HINT_Y);

        GateMeters* meters = createWidget<GateMeters>(mm2px(Vec(0.f, METER_TOP)));
        meters->box.size = mm2px(Vec(layout::PANEL_WIDTH, METER_HEIGHT));
        meters->io = io;
        addChild(meters);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            std::string number = string::f("%d", b + 1);
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<RedLight>>>(mm2px(Vec(x, CUT_Y)), io, FilterdirkIO::CUT_PARAMS + b,
                                                                                          FilterdirkIO::CUT_LIGHTS + b));
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, SEND_Y)), io, FilterdirkIO::SEND_OUTPUTS + b));
            addLabel(this, x, SEND_Y - PLATE_LABEL_RISE, number, ON_PLATE, layout::TEXT_SMALL);
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, RETURN_Y)), io, FilterdirkIO::RETURN_INPUTS + b));
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, layout::JACK_Y)), io, FilterdirkIO::GATE_OUTPUTS + b));
            addLabel(this, x, layout::JACK_Y - PLATE_LABEL_RISE, number, ON_PLATE, layout::TEXT_SMALL);
        }
        // A row's name sits just above it, at the left edge.
        addRowLabel(this, CUT_Y - 4.4f, "LIT: OUT OF THE MIX, THE SEND STILL PLAYS");
        addRowLabel(this, SEND_Y - 10.6f, "SEND: THE BAND BY ITSELF");
        addRowLabel(this, RETURN_Y - 6.9f, "RETURN: TAKES THE BAND'S PLACE IN THE MIX");
        addRowLabel(this, layout::JACK_Y - 11.4f, "GATE: HIGH WHILE THE INPUT IS LOUD IN THE BAND");

        addLargeKnob(this, 14.f, MASTER_Y, FilterdirkIO::THRESHOLD_PARAM, "THRESHOLD", "OF THE GATES");
        addParam(createParamCentered<CKSS>(mm2px(Vec(36.f, MASTER_Y)), io, FilterdirkIO::GATE_MODE_PARAM));
        addLabel(this, 41.f, MASTER_Y - 2.4f, "TRIGGER", DIM, layout::TEXT_TINY, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        addLabel(this, 41.f, MASTER_Y + 2.4f, "GATE", DIM, layout::TEXT_TINY, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        addLargeKnob(this, 72.f, MASTER_Y, FilterdirkIO::RETURN_PARAM, "RETURN", "DRY TO WET");

        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(116.f, MASTER_Y)), io, FilterdirkIO::RETURNS_INPUT));
        addLabel(this, 116.f, MASTER_Y - JACK_LABEL_RISE, "RETURNS", WHITE, layout::TEXT_SMALL);
        addMasterOutput(140.f, FilterdirkIO::SENDS_OUTPUT, "SENDS");
        addMasterOutput(159.5f, FilterdirkIO::GATES_OUTPUT, "GATES");
        addLabel(this, 128.f, MASTER_Y + layout::HINT_DROP + 1.5f, "ALL SIXTEEN ON ONE POLYPHONIC CABLE", DIM, layout::TEXT_TINY);
    }

private:
    void addMasterOutput(float x, int outputId, const char* text) {
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, MASTER_Y)), module, outputId));
        addLabel(this, x, MASTER_Y - JACK_LABEL_RISE, text, ON_PLATE, layout::TEXT_SMALL);
    }
};

Model* modelFilterdirkIO = createModel<FilterdirkIO, FilterdirkIOWidget>("FilterdirkIO");
