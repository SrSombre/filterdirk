#include "FilterdirkMod.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// Where the rows of a channel sit, in mm.
const float SCOPE_TOP = 17.5f, SCOPE_HEIGHT = 8.5f;
const float MODE_Y = 32.5f, FIRST_Y = 43.5f, SECOND_Y = 55.5f, FM_Y = 66.f, TRIGGER_Y = 78.5f;
const float MASTER_Y = 97.f;   // the row of controls for all channels
const float JACK_LABEL_RISE = layout::JACK_Y - layout::JACK_LABEL_Y;   // a jack's label sits this far above it

// One small screen per channel: the outline of what the channel plays, filled
// as far as its level is right now.
struct Scopes : TransparentWidget {
    FilterdirkMod* mod = nullptr;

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
        const int points = 24;
        float height = box.size.y - 2 * inset, span = width() - 2 * inset;
        int playing = mod ? mod->chainShown.load(std::memory_order_relaxed) : -1;
        for (int b = 0; b < NUM_BANDS; b++) {
            float level = mod ? mod->levelOut[b].load(std::memory_order_relaxed) : 0.f;
            if (level > 0.01f) {
                float filled = clamp(level, 0.f, 1.f) * height;
                nvgBeginPath(args.vg);
                nvgRect(args.vg, left(b) + inset, inset + height - filled, span, filled);
                nvgFillColor(args.vg, withAlpha(AMBER, 0.28f));
                nvgFill(args.vg);
            }
            bool envelope = mod && mod->isEnvelope(b);
            float first = mod ? mod->params[FilterdirkMod::FIRST_PARAMS + b].getValue() : 0.5f;
            float second = mod ? mod->params[FilterdirkMod::SECOND_PARAMS + b].getValue() : 0.f;
            float x0 = left(b) + inset;
            strokePolyline(args.vg, points, withAlpha(AMBER, b == playing || playing < 0 ? 1.f : 0.45f), 1.1f, [&](int i) {
                float t = i / (float)(points - 1);
                return Vec(x0 + t * span, inset + height * (1.f - shapeAt(envelope, first, second, t)));
            });
        }
    }

private:
    // The level at `t`, 0..1 of what is drawn: one cycle of an LFO, or a whole envelope.
    static float shapeAt(bool envelope, float first, float second, float t) {
        if (!envelope) return modLfoLevel(second, t, 0.25f, 0.85f);
        // The picture shows the balance between attack and decay, not their length.
        float attack = modAttackSeconds(first), decay = modDecaySeconds(second);
        float turn = clamp(attack / (attack + decay), 0.06f, 0.94f);
        return t < turn ? t / turn : modDecayLevel((t - turn) / (1.f - turn));
    }
    static float width() { return mm2px(layout::BAND_CONTROL_WIDTH + 1.6f); }
    static float left(int band) { return mm2px(layout::bandX(band)) - width() / 2; }
};

}   // namespace

struct FilterdirkModWidget : SatelliteWidget {
    FilterdirkModWidget(FilterdirkMod* mod) {
        setModule(mod);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/FilterdirkMod.svg")));
        addFrame(this, "MOD", "16 LFOS AND ENVELOPES", FilterdirkMod::LINK_LIGHT);

        Scopes* scopes = createWidget<Scopes>(mm2px(Vec(0.f, SCOPE_TOP)));
        scopes->box.size = mm2px(Vec(layout::PANEL_WIDTH, SCOPE_HEIGHT));
        scopes->mod = mod;
        addChild(scopes);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            addLabel(this, x, layout::BAND_NUMBER_Y, string::f("%d", b + 1));
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<WhiteLight>>>(mm2px(Vec(x, MODE_Y)), mod, FilterdirkMod::MODE_PARAMS + b,
                                                                                            FilterdirkMod::MODE_LIGHTS + b));
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, FIRST_Y)), mod, FilterdirkMod::FIRST_PARAMS + b));
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, SECOND_Y)), mod, FilterdirkMod::SECOND_PARAMS + b));
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<VioletLight>>>(mm2px(Vec(x, FM_Y)), mod, FilterdirkMod::FM_PARAMS + b,
                                                                                             FilterdirkMod::FM_LIGHTS + b));
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, TRIGGER_Y)), mod, FilterdirkMod::TRIGGER_INPUTS + b));
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, layout::JACK_Y)), mod, FilterdirkMod::CHANNEL_OUTPUTS + b));
            addLabel(this, x, layout::JACK_LABEL_Y + 1.f, string::f("%d", b + 1), ON_PLATE, layout::TEXT_SMALL);
        }
        // A row's name sits just above it, at the left edge.
        addRowLabel(this, MODE_Y - 4.4f, "LIT: ENVELOPE   DARK: LFO");
        addRowLabel(this, FIRST_Y - 5.7f, "RATE / ATTACK");
        addRowLabel(this, SECOND_Y - 5.7f, "SHAPE / DECAY");
        addRowLabel(this, FM_Y - 4.4f, "FM FROM THE CHANNEL BEFORE");
        addRowLabel(this, TRIGGER_Y - 6.9f, "TRIGGER / LFO PITCH", VIOLET_TEXT);

        addLargeKnob(this, 14.f, MASTER_Y, FilterdirkMod::RATE_PARAM, "RATE", "ALL SIXTEEN");
        addLargeKnob(this, 38.f, MASTER_Y, FilterdirkMod::FM_DEPTH_PARAM, "FM DEPTH");
        addParam(createParamCentered<CKSSThreeHorizontal>(mm2px(Vec(64.f, MASTER_Y)), mod, FilterdirkMod::CHAIN_PARAM));
        addLabel(this, 64.f, MASTER_Y - layout::LARGE_KNOB_LABEL_RISE, "CHAIN");
        addLabel(this, 64.f, MASTER_Y + layout::HINT_DROP, "OFF  LOOP  ONCE", DIM, layout::TEXT_TINY);
        addLargeKnob(this, 92.f, MASTER_Y, FilterdirkMod::DEPTH_PARAM, "DEPTH", "ON FILTERDIRK");
        addMasterInput(120.f, FilterdirkMod::CLOCK_INPUT, "CLOCK");
        addMasterInput(135.f, FilterdirkMod::RESET_INPUT, "RESET");
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(159.5f, MASTER_Y)), mod, FilterdirkMod::ALL_OUTPUT));
        addLabel(this, 159.5f, MASTER_Y - JACK_LABEL_RISE, "ALL", ON_PLATE, layout::TEXT_SMALL);
    }

private:
    void addMasterInput(float x, int inputId, const char* text) {
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, MASTER_Y)), module, inputId));
        addLabel(this, x, MASTER_Y - JACK_LABEL_RISE, text, WHITE, layout::TEXT_SMALL);
    }
};

Model* modelFilterdirkMod = createModel<FilterdirkMod, FilterdirkModWidget>("FilterdirkMod");
