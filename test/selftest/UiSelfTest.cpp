// Self-test build only (make SELFTEST=1), and only when the environment variable
// FD_UITEST names an output folder. Plays the modules through Rack's own event
// path (hover, press, drag, release), logs what changed and saves screenshots of
// the live window. Run by test/verify.py.
#ifdef FD_SELFTEST
#include "Filterdirk.hpp"
#include "FilterdirkBands.hpp"
#include "FilterdirkIO.hpp"
#include "Weft.hpp"
#include "FilterdirkMod.hpp"
#include "FilterdirkPan.hpp"
#include "FilterdirkSeq.hpp"
#include <functional>

namespace {

struct UiTest {
    std::string outputFolder;
    ModuleWidget *core = nullptr, *bands = nullptr, *seq = nullptr, *pan = nullptr, *mod = nullptr, *io = nullptr, *weft = nullptr;

    struct Step {
        int framesAfter;   // frames to wait before the next step
        std::function<void()> action;
    };
    std::vector<Step> steps;
    size_t next = 0;
    int wait = 40;
    Vec pointer;

    // ── driving the mouse ────────────────────────────────────────────────────
    // A point on a panel given in millimetres, and the centre of one of its controls.
    Vec at(ModuleWidget* w, float xMm, float yMm) { return w->getAbsoluteOffset(mm2px(Vec(xMm, yMm))); }
    Vec centreOf(ModuleWidget* w, int paramId) {
        ParamWidget* control = w->getParam(paramId);
        return control->getAbsoluteOffset(control->box.size.div(2));
    }
    // A point inside one of the core's two screens, as fractions of its size.
    Vec inDisplay(float x, float y) {
        return at(core, fd::layout::CORE_DISPLAY_X + x * fd::layout::CORE_DISPLAY_WIDTH,
                  fd::layout::CORE_DISPLAY_Y + y * fd::layout::CORE_DISPLAY_HEIGHT);
    }
    Vec inPad(float x, float y) {
        return at(core, fd::layout::CORE_PAD_X + x * fd::layout::CORE_PAD_SIZE, fd::layout::CORE_PAD_Y + y * fd::layout::CORE_PAD_SIZE);
    }
    void hover(Vec p) {
        APP->event->handleHover(p, p.minus(pointer));
        pointer = p;
    }
    void press(int button = GLFW_MOUSE_BUTTON_LEFT) { APP->event->handleButton(pointer, button, GLFW_PRESS, 0); }
    void release(int button = GLFW_MOUSE_BUTTON_LEFT) { APP->event->handleButton(pointer, button, GLFW_RELEASE, 0); }
    void click(Vec p) {
        hover(p);
        press();
        release();
    }
    void drag(const std::vector<Vec>& points) {
        hover(points[0]);
        press();
        for (size_t i = 1; i < points.size(); i++) hover(points[i]);
        release();
    }
    void dragBy(Vec from, float pixelsDown) { drag({from, from.plus(Vec(0, pixelsDown / 2)), from.plus(Vec(0, pixelsDown))}); }

    // ── reading results ──────────────────────────────────────────────────────
    float param(ModuleWidget* w, int id) { return w->module->params[id].getValue(); }
    Filterdirk* coreModule() { return dynamic_cast<Filterdirk*>(core->module); }
    bool linked(ModuleWidget* w) { return dynamic_cast<fd::Satellite*>(w->module)->linkedShown.load(); }

    std::string shapeText(int shape) {
        std::string text;
        for (int b = 0; b < fd::NUM_BANDS; b++) text += string::f("%.2f ", coreModule()->shapeValues[shape][b].load());
        return text + string::f("| editShape %d", coreModule()->editShape.load());
    }
    std::string seqText() {
        std::string text;
        FilterdirkSeq* module = dynamic_cast<FilterdirkSeq*>(seq->module);
        for (int b = 0; b < fd::NUM_BANDS; b++) text += string::f("%d", module->stepModes[b].load());
        return text;
    }
    // Rack marks its screenshot call as internal. A test tool is the one place that is acceptable.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    void screenshot(const std::string& name) { APP->window->screenshot(system::join(outputFolder, name)); }
#pragma GCC diagnostic pop
    void then(int framesAfter, std::function<void()> action) { steps.push_back({framesAfter, action}); }

    void build() {
        then(30, [this]() {
            // A tower needs a tall window, a row a wide one.
            bool stacked = bands->box.pos.y > core->box.pos.y + 1.f;
            APP->window->setSize(stacked ? Vec(900, 1100) : Vec(1900, 520));
            INFO("UITEST layout: %s", stacked ? "stacked under the core" : "side by side");
        });
        // Three times: the first call changes the zoom, and only then is the offset right.
        for (int i = 0; i < 3; i++) then(12, []() { APP->scene->rackScroll->zoomToModules(); });
        then(10, [this]() { screenshot("01_start.png"); });

        // Draw a rising line into shape A, the way a player would: one stroke across the display.
        then(20, [this]() {
            std::vector<Vec> stroke;
            for (int i = 0; i <= 14; i++) stroke.push_back(inDisplay(0.07f + i * 0.061f, 0.86f - i * 0.048f));
            drag(stroke);
            INFO("UITEST draw A: %s", shapeText(0).c_str());
        });
        // Pick B with its button, then draw a dip in the middle.
        then(10, [this]() { click(centreOf(core, Filterdirk::SHAPE_SELECT_PARAMS + 1)); });
        then(20, [this]() {
            std::vector<Vec> stroke;
            for (int i = 0; i <= 14; i++) stroke.push_back(inDisplay(0.07f + i * 0.061f, 0.21f + 0.62f * std::sin(i / 14.f * fd::PI)));
            drag(stroke);
            INFO("UITEST draw B: %s", shapeText(1).c_str());
        });
        // Morph pad: drag from near A to the middle.
        then(20, [this]() {
            drag({inPad(0.1f, 0.1f), inPad(0.3f, 0.3f), inPad(0.5f, 0.5f)});
            INFO("UITEST morph pad: X %.2f Y %.2f (expected about 0.5 0.5)", param(core, Filterdirk::MORPH_X_PARAM),
                 param(core, Filterdirk::MORPH_Y_PARAM));
        });
        // Knobs glide to their target, so they are read a few frames later.
        then(15, [this]() {
            dragBy(centreOf(core, Filterdirk::SCAN_PARAM), -40.f);    // up
            dragBy(centreOf(core, Filterdirk::WIDTH_PARAM), 120.f);   // down
            click(centreOf(core, Filterdirk::SOURCE_PARAM));          // one step
        });
        then(5, [this]() {
            INFO("UITEST knobs: SCAN 0.50 > %.2f (40 px up), WIDTH 1.00 > %.2f (120 px down), carrier %.0f (expected 1)",
                 param(core, Filterdirk::SCAN_PARAM), param(core, Filterdirk::WIDTH_PARAM), param(core, Filterdirk::SOURCE_PARAM));
        });
        then(10, [this]() {
            click(centreOf(core, Filterdirk::LFO_SHAPE_PARAM));
            click(centreOf(core, Filterdirk::LFO_SHAPE_PARAM));
            INFO("UITEST LFO shape after two clicks: %.0f (expected 2)", param(core, Filterdirk::LFO_SHAPE_PARAM));
        });
        then(60, [this]() { screenshot("02_core_played.png"); });

        // Bands: pull fader 3 down, push fader 8 up, mute band 5.
        then(15, [this]() {
            dragBy(centreOf(bands, FilterdirkBands::FADER_PARAMS + 2), 80.f);
            dragBy(centreOf(bands, FilterdirkBands::FADER_PARAMS + 7), -60.f);
            click(centreOf(bands, FilterdirkBands::MUTE_PARAMS + 4));
        });
        then(5, [this]() {
            INFO("UITEST bands: fader 3 0.71 > %.2f (80 px down), fader 8 0.71 > %.2f (60 px up), mute 5 = %.0f (expected 1)",
                 param(bands, FilterdirkBands::FADER_PARAMS + 2), param(bands, FilterdirkBands::FADER_PARAMS + 7),
                 param(bands, FilterdirkBands::MUTE_PARAMS + 4));
        });
        // Seq: band 10 play, band 11 rest (two clicks), bands 12 and 13 play.
        then(10, [this]() {
            click(centreOf(seq, FilterdirkSeq::STEP_PARAMS + 9));
            click(centreOf(seq, FilterdirkSeq::STEP_PARAMS + 10));
        });
        then(10, [this]() {
            click(centreOf(seq, FilterdirkSeq::STEP_PARAMS + 10));
            click(centreOf(seq, FilterdirkSeq::STEP_PARAMS + 11));
            click(centreOf(seq, FilterdirkSeq::STEP_PARAMS + 12));
        });
        then(10, [this]() { INFO("UITEST seq modes: %s (expected 0000000001211000)", seqText().c_str()); });
        // Pan: turn band 1 to the right and widen the picture.
        then(15, [this]() {
            dragBy(centreOf(pan, FilterdirkPan::PAN_PARAMS), -200.f);
            dragBy(centreOf(pan, FilterdirkPan::WIDTH_PARAM), -100.f);
        });
        then(5, [this]() {
            FilterdirkPan* module = dynamic_cast<FilterdirkPan*>(pan->module);
            INFO("UITEST pan: band 1 knob -0.50 > %.2f, WIDTH 1.00 > %.2f, band 1 now at %.2f", param(pan, FilterdirkPan::PAN_PARAMS),
                 param(pan, FilterdirkPan::WIDTH_PARAM), module->positionShown[0].load());
        });
        // Mod: channel 3 becomes an envelope with a longer attack, channel 5 gets FM, the chain goes to LOOP.
        then(15, [this]() {
            click(centreOf(mod, FilterdirkMod::MODE_PARAMS + 2));
            dragBy(centreOf(mod, FilterdirkMod::FIRST_PARAMS + 2), -60.f);
            click(centreOf(mod, FilterdirkMod::FM_PARAMS + 4));
            click(centreOf(mod, FilterdirkMod::CHAIN_PARAM));
        });
        then(5, [this]() {
            INFO("UITEST mod: channel 3 mode %.0f (expected 1), its knob 0.50 > %.2f (60 px up), FM 5 = %.0f (expected 1), chain %.0f (expected 1)",
                 param(mod, FilterdirkMod::MODE_PARAMS + 2), param(mod, FilterdirkMod::FIRST_PARAMS + 2), param(mod, FilterdirkMod::FM_PARAMS + 4),
                 param(mod, FilterdirkMod::CHAIN_PARAM));
        });
        // I/O: band 4 out of the mix, a higher threshold, gates become triggers.
        then(15, [this]() {
            click(centreOf(io, FilterdirkIO::CUT_PARAMS + 3));
            dragBy(centreOf(io, FilterdirkIO::THRESHOLD_PARAM), -60.f);
            click(centreOf(io, FilterdirkIO::GATE_MODE_PARAM));
        });
        then(5, [this]() {
            INFO("UITEST io: cut 4 = %.0f (expected 1), threshold 0.54 > %.2f (60 px up), gates as %.0f (expected 1)",
                 param(io, FilterdirkIO::CUT_PARAMS + 3), param(io, FilterdirkIO::THRESHOLD_PARAM), param(io, FilterdirkIO::GATE_MODE_PARAM));
        });
        // Weft: each channel its own modulo, a higher modulo, gates become triggers.
        then(15, [this]() {
            click(centreOf(weft, Weft::EACH_PARAM));
            dragBy(centreOf(weft, Weft::MODULO_PARAM), -60.f);
            click(centreOf(weft, Weft::GATE_MODE_PARAM));
        });
        then(5, [this]() {
            INFO("UITEST weft: each %.0f (expected 1), modulo 8 > %.0f (60 px up), triggers %.0f (expected 1)", param(weft, Weft::EACH_PARAM),
                 param(weft, Weft::MODULO_PARAM), param(weft, Weft::GATE_MODE_PARAM));
        });
        then(5, [this]() {
            INFO("UITEST link: bands %s, seq %s, pan %s, mod %s, io %s, weft %s", linked(bands) ? "linked" : "NOT linked",
                 linked(seq) ? "linked" : "NOT linked", linked(pan) ? "linked" : "NOT linked", linked(mod) ? "linked" : "NOT linked",
                 linked(io) ? "linked" : "NOT linked", linked(weft) ? "linked" : "NOT linked");
        });
        // A faster LFO so the sequence moves while the picture is taken.
        then(150, [this]() { dragBy(centreOf(core, Filterdirk::LFO_RATE_PARAM), -160.f); });
        then(10, [this]() {
            INFO("UITEST LFO rate 0.00 > %.2f (160 px up)", param(core, Filterdirk::LFO_RATE_PARAM));
            screenshot("03_all_running.png");
        });
        // The core's right-click menu.
        then(20, [this]() {
            hover(at(core, fd::layout::PANEL_WIDTH * 0.5f, fd::layout::HEADER_Y));   // empty panel, in the header
            press(GLFW_MOUSE_BUTTON_RIGHT);
            release(GLFW_MOUSE_BUTTON_RIGHT);
        });
        then(10, [this]() { screenshot("04_menu.png"); });
        then(10, []() {
            INFO("UITEST done");
            APP->window->close();
        });
    }

    bool findModules() {
        for (ModuleWidget* w : APP->scene->rack->getModules()) {
            if (!w->module) continue;
            if (w->module->model == modelFilterdirk) core = w;
            if (w->module->model == modelFilterdirkBands) bands = w;
            if (w->module->model == modelFilterdirkSeq) seq = w;
            if (w->module->model == modelFilterdirkPan) pan = w;
            if (w->module->model == modelFilterdirkMod) mod = w;
            if (w->module->model == modelFilterdirkIO) io = w;
            if (w->module->model == modelWeft) weft = w;
        }
        return core && bands && seq && pan && mod && io && weft;
    }

    void frame(ModuleWidget* caller) {
        if (outputFolder.empty()) return;
        if (steps.empty()) {
            if (!findModules()) return;
            build();
        }
        if (caller != core || --wait > 0 || next >= steps.size()) return;
        steps[next].action();
        wait = steps[next].framesAfter;
        next++;
    }
};

UiTest test;

}   // namespace

void fdSelfTestPanel(ModuleWidget* corePanel) {
    static bool started = false;
    if (!started) {
        started = true;
        if (const char* folder = std::getenv("FD_UITEST")) test.outputFolder = folder;
    }
    test.frame(corePanel);
}
#endif
