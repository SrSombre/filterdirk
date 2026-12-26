#include "Weft.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// Where the rows sit, in mm.
const int ROWS = 12;                                   // the tick of now and the eleven before it
const float GRID_TOP = 17.5f, ROW_HEIGHT = 2.5f;
const float BARS_TOP = 49.f, BARS_HEIGHT = 8.f;
const float TRIM_Y = 67.f;
const float MASTER_Y = 85.f, CV_Y = 101.f;             // the knobs for all channels, and their control inputs
const float SLANT_X = 11.f, SPEED_X = 31.f, MODULO_X = 51.f, EACH_X = 65.f, SHIFT_X = 87.f, WIDTH_X = 107.f;
const float MODE_X = 121.f, NOTES_X = 139.f, DEPTH_X = 161.f;
const float CV_JACK_LEFT = 4.5f, CV_AMOUNT_RIGHT = 5.5f;   // under a knob: its control input, and how far that reaches
const float CLOCK_X = 127.f, RESET_X = 138.f, GATES_X = 152.f, VALUES_X = 164.f;
const float PERIOD_Y = TRIM_Y - 5.7f;                   // on the line of the row label, at the right
const float JACK_LABEL_RISE = layout::JACK_Y - layout::JACK_LABEL_Y;   // a jack's label sits this far above it
const float PLATE_LABEL_RISE = JACK_LABEL_RISE - 1.f;                  // on a plate with sixteen jacks, a little closer

float columnWidth() { return mm2px(layout::BAND_CONTROL_WIDTH + 1.6f); }
float columnLeft(int channel) { return mm2px(layout::bandX(channel)) - columnWidth() / 2; }

// The pattern: sixteen channels across, the tick of now at the bottom and the
// ticks before it above. It is worked out from the settings, so turning a knob
// redraws all of it, also while the clock stands still: the rows above show
// how it got here at the speed of now.
struct PatternGrid : TransparentWidget {
    Weft* weft = nullptr;

    void draw(const DrawArgs& args) override {
        for (int row = 0; row < ROWS; row++)
            for (int b = 0; b < NUM_BANDS; b++) fillCell(args.vg, row, b, row == ROWS - 1 ? CONTROL_BODY : SCREEN);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        PatternSettings settings = weft ? weft->shown.settings() : PatternSettings();
        int64_t now = weft ? weft->shown.steps.load(std::memory_order_relaxed) : ROWS - 1;
        for (int row = 0; row < ROWS; row++) {
            int age = ROWS - 1 - row;
            float alpha = age == 0 ? 1.f : 0.55f - 0.035f * age;
            for (int b = 0; b < NUM_BANDS; b++)
                if (patternOpenAt(settings, b, now - (int64_t)settings.speed * age)) fillCell(args.vg, row, b, withAlpha(AMBER, alpha));
        }
    }

private:
    void fillCell(NVGcontext* vg, int row, int channel, NVGcolor color) {
        const float gap = 1.f;
        float height = box.size.y / ROWS;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, columnLeft(channel), row * height, columnWidth(), height - gap, 1.f);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }
};

// What VALUES gives for every channel right now, as a bar: the value, or on NOTES the round.
struct ValueBars : TransparentWidget {
    Weft* weft = nullptr;

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, box.size.y - 0.5f, box.size.x, 0.5f);
        nvgFillColor(args.vg, LINE);
        nvgFill(args.vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        PatternSettings settings = weft ? weft->shown.settings() : PatternSettings();
        int64_t now = weft ? weft->shown.steps.load(std::memory_order_relaxed) : ROWS - 1;
        bool notes = weft && weft->shown.notes.load(std::memory_order_relaxed);
        const float least = 1.5f;   // a value of zero still shows as a line
        for (int b = 0; b < NUM_BANDS; b++) {
            float level = notes ? patternRoundLevelAt(settings, b, now) : patternLevelAt(settings, b, now);
            float height = least + level * (box.size.y - least);
            nvgBeginPath(args.vg);
            nvgRect(args.vg, columnLeft(b), box.size.y - height, columnWidth(), height);
            nvgFillColor(args.vg, withAlpha(AMBER, patternOpenAt(settings, b, now) ? 1.f : 0.45f));
            nvgFill(args.vg);
        }
    }
};

// After how many ticks the pattern repeats.
struct PeriodText : TransparentWidget {
    Weft* weft = nullptr;

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        std::shared_ptr<window::Font> face = font(Face::Label);
        if (!face) return;
        long long period = weft ? (long long)weft->shown.period.load(std::memory_order_relaxed) : 8;
        std::string text = period == 1 ? "STANDS STILL" : string::f("REPEATS EVERY %lld TICKS", period);
        nvgFontFaceId(args.vg, face->handle);
        nvgFontSize(args.vg, layout::TEXT_TINY);
        nvgTextLetterSpacing(args.vg, 0.6f);
        nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg, AMBER);
        nvgText(args.vg, box.size.x, box.size.y * 0.5f, text.c_str(), nullptr);
    }
};

}   // namespace

struct WeftWidget : SatelliteWidget {
    WeftWidget(Weft* weft) {
        setModule(weft);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Weft.svg")));
        // What it does, in the header: the percent sign is how the modulo is written.
        addFrame(this, "WEFT", "(SLANT \u00d7 CHANNEL + SPEED \u00d7 TICK + SHIFT) % MODULO", Weft::LINK_LIGHT);

        PatternGrid* grid = createWidget<PatternGrid>(mm2px(Vec(0.f, GRID_TOP)));
        grid->box.size = mm2px(Vec(layout::PANEL_WIDTH, ROWS * ROW_HEIGHT));
        grid->weft = weft;
        addChild(grid);
        ValueBars* bars = createWidget<ValueBars>(mm2px(Vec(0.f, BARS_TOP)));
        bars->box.size = mm2px(Vec(layout::PANEL_WIDTH, BARS_HEIGHT));
        bars->weft = weft;
        addChild(bars);
        PeriodText* period = createWidget<PeriodText>(mm2px(Vec(layout::PANEL_WIDTH - 62.f, PERIOD_Y - 2.f)));
        period->box.size = mm2px(Vec(62.f - layout::EDGE_INSET, 4.f));
        period->weft = weft;
        addChild(period);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            std::string number = string::f("%d", b + 1);
            addLabel(this, x, layout::BAND_NUMBER_Y, number);
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, TRIM_Y)), weft, Weft::TRIM_PARAMS + b));
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, layout::JACK_Y)), weft, Weft::GATE_OUTPUTS + b));
            addLabel(this, x, layout::JACK_Y - PLATE_LABEL_RISE, number, ON_PLATE, layout::TEXT_SMALL);
        }
        // A row's name sits just above it, at the left edge.
        addRowLabel(this, PERIOD_Y, "OWN MODULO: FEWER OR MORE THAN MODULO, WHEN EACH IS ON");
        addRowLabel(this, layout::JACK_Y - 11.4f, "PER CHANNEL: A GATE WHILE IT IS OPEN, OR A TRIGGER ON EVERY OPEN TICK");

        addLargeSnapKnob(this, SLANT_X, MASTER_Y, Weft::SLANT_PARAM, "SLANT", "PER CHANNEL");
        addLargeSnapKnob(this, SPEED_X, MASTER_Y, Weft::SPEED_PARAM, "SPEED", "PER TICK");
        addLargeSnapKnob(this, MODULO_X, MASTER_Y, Weft::MODULO_PARAM, "MODULO", "COUNTS UP TO");
        addSwitch(EACH_X, Weft::EACH_PARAM, "EACH", "ONE");
        addLargeSnapKnob(this, SHIFT_X, MASTER_Y, Weft::SHIFT_PARAM, "SHIFT", "MOVES IT");
        addLargeKnob(this, WIDTH_X, MASTER_Y, Weft::WIDTH_PARAM, "WIDTH", "HOW MUCH IS OPEN");
        addSwitch(MODE_X, Weft::GATE_MODE_PARAM, "TRIGGER", "GATE", "OUTPUTS");
        addSwitch(NOTES_X, Weft::NOTES_PARAM, "NOTES", "VOLTS", "VALUES");
        addLargeKnob(this, DEPTH_X, MASTER_Y, Weft::DEPTH_PARAM, "DEPTH");

        // Under each of the five knobs: its control input, and a small knob for how far that reaches.
        const float cvX[5] = {SLANT_X, SPEED_X, MODULO_X, SHIFT_X, WIDTH_X};
        const int cvInput[5] = {Weft::SLANT_INPUT, Weft::SPEED_INPUT, Weft::MODULO_INPUT, Weft::SHIFT_INPUT, Weft::WIDTH_INPUT};
        for (int i = 0; i < 5; i++) {
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(cvX[i] - CV_JACK_LEFT, CV_Y)), weft, cvInput[i]));
            addParam(createParamCentered<Trimpot>(mm2px(Vec(cvX[i] + CV_AMOUNT_RIGHT, CV_Y)), weft, Weft::SLANT_CV_PARAM + i));
        }
        addMasterJack(CLOCK_X, Weft::CLOCK_INPUT, "CLOCK", false);
        addMasterJack(RESET_X, Weft::RESET_INPUT, "RESET", false);
        addMasterJack(GATES_X, Weft::GATES_OUTPUT, "GATES", true);
        addMasterJack(VALUES_X, Weft::VALUES_OUTPUT, "VALUES", true);
    }

private:
    // A two-way switch with what each position means beside it.
    void addSwitch(float x, int paramId, const char* up, const char* down, const char* what = nullptr) {
        addParam(createParamCentered<CKSS>(mm2px(Vec(x, MASTER_Y)), module, paramId));
        if (what) addLabel(this, x + 4.f, MASTER_Y - layout::LARGE_KNOB_LABEL_RISE, what, DIM, layout::TEXT_TINY);
        addLabel(this, x + 4.f, MASTER_Y - 2.4f, up, DIM, layout::TEXT_TINY, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        addLabel(this, x + 4.f, MASTER_Y + 2.4f, down, DIM, layout::TEXT_TINY, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    }

    void addMasterJack(float x, int id, const char* text, bool output) {
        if (output)
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, CV_Y)), module, id));
        else
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, CV_Y)), module, id));
        addLabel(this, x, CV_Y - JACK_LABEL_RISE, text, output ? ON_PLATE : WHITE, layout::TEXT_SMALL);
    }
};

Model* modelWeft = createModel<Weft, WeftWidget>("Weft");
