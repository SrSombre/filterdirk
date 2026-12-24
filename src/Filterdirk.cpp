// Filterdirk: the core's panel. The spectrum display you draw in, the morph
// pad, and the layout of the controls.
#include "Filterdirk.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// Meters per band, the curve the bank follows right now, and the shape being
// drawn. Drag across it to draw that shape.
struct SpectrumDisplay : Screen {
    Filterdirk* core = nullptr;

protected:
    void drawLit(NVGcontext* vg) override {
        nvgSave(vg);
        nvgScissor(vg, 0, 0, box.size.x, box.size.y);
        Values v = read();
        drawGrid(vg);
        drawMeters(vg, v);
        // What the bank is doing right now: the morphed shape times the window.
        strokePolyline(vg, NUM_BANDS, overlay(Overlay::Curve), 1.2f, [&](int b) { return pointFor(b, v.curve[b]); });
        drawEditedShape(vg, v);
        drawScanLine(vg, v);
        drawText(vg, v);
        nvgRestore(vg);
    }

    void pressed(Vec position) override {
        lastBand = -1;
        dragged(position);
    }

    // Sets every band the mouse passed over since the last event, so a fast
    // stroke leaves no gaps.
    void dragged(Vec position) override {
        if (!core) return;
        Rect bars = barArea();
        int band = clamp((int)((position.x - bars.pos.x) / (bars.size.x / NUM_BANDS)), 0, NUM_BANDS - 1);
        float value = clamp(1.f - (position.y - bars.pos.y) / bars.size.y, 0.f, 1.f);
        int shape = core->editShape.load(std::memory_order_relaxed);
        int from = lastBand < 0 ? band : lastBand;
        for (int b = std::min(from, band); b <= std::max(from, band); b++)
            core->shapeValues[shape][b].store(value, std::memory_order_relaxed);
        lastBand = band;
    }

private:
    int lastBand = -1;

    struct Values {
        float meter[NUM_BANDS], curve[NUM_BANDS], shape[NUM_BANDS], frequency[NUM_BANDS];
        bool silenced[NUM_BANDS];
        int editShape = 0, source = 0;
        float scan = 0.5f, width = 1.f;
        bool frozen = false, carrierPatched = false;
    };

    // One consistent set of values for this frame. Without a module (the module
    // browser) it is a sample picture.
    Values read() {
        Values v;
        float defaults[NUM_BANDS];
        if (!core) bandFrequencies(Tuning::Fifths, defaults);
        for (int b = 0; b < NUM_BANDS; b++) {
            if (core) {
                v.meter[b] = meterHeight(core->display.level[b].load(std::memory_order_relaxed));
                v.curve[b] = core->display.curve[b].load(std::memory_order_relaxed);
                v.frequency[b] = core->display.frequency[b].load(std::memory_order_relaxed);
                v.silenced[b] = core->display.bandGain[b].load(std::memory_order_relaxed) < SILENCE;
            }
            else {
                float t = b / (float)(NUM_BANDS - 1);
                v.meter[b] = clamp(0.25f + 0.6f * std::exp(-std::pow((t - 0.35f) * 4.f, 2.f)) + 0.15f * std::sin(b * 2.1f), 0.05f, 1.f);
                v.curve[b] = std::exp(-std::pow((t - 0.4f) * 2.6f, 2.f));
                v.frequency[b] = defaults[b];
                v.silenced[b] = false;
            }
        }
        if (core) {
            v.editShape = core->editShape.load(std::memory_order_relaxed);
            v.source = core->display.source.load(std::memory_order_relaxed);
            v.scan = core->display.scan.load(std::memory_order_relaxed);
            v.width = core->display.width.load(std::memory_order_relaxed);
            v.frozen = core->display.frozen.load(std::memory_order_relaxed);
            v.carrierPatched = core->display.carrierPatched.load(std::memory_order_relaxed);
        }
        for (int b = 0; b < NUM_BANDS; b++) v.shape[b] = core ? core->shapeValues[v.editShape][b].load(std::memory_order_relaxed) : 1.f;
        return v;
    }

    // The part of the screen the bars live in, inside the text lines.
    Rect barArea() const {
        const float side = 8.f, top = 17.f, bottom = 13.f;
        return Rect(Vec(side, top), Vec(box.size.x - 2 * side, box.size.y - top - bottom));
    }

    Vec pointFor(int band, float value) const {
        Rect bars = barArea();
        return Vec(bars.pos.x + (band + 0.5f) * bars.size.x / NUM_BANDS, bars.pos.y + bars.size.y * (1.f - clamp(value, 0.f, 1.f)));
    }

    void drawGrid(NVGcontext* vg) {
        Rect bars = barArea();
        nvgStrokeWidth(vg, 0.5f);
        nvgStrokeColor(vg, overlay(Overlay::Grid));
        for (int i = 0; i <= 4; i++) {
            float y = bars.pos.y + bars.size.y * i / 4.f;
            nvgBeginPath(vg);
            nvgMoveTo(vg, bars.pos.x, y);
            nvgLineTo(vg, bars.pos.x + bars.size.x, y);
            nvgStroke(vg);
        }
    }

    void drawMeters(NVGcontext* vg, const Values& v) {
        Rect bars = barArea();
        float columnWidth = bars.size.x / NUM_BANDS;
        NVGpaint glow = nvgLinearGradient(vg, 0, bars.pos.y, 0, bars.pos.y + bars.size.y, withAlpha(AMBER, 0.95f), withAlpha(AMBER, 0.35f));
        for (int b = 0; b < NUM_BANDS; b++) {
            float x = bars.pos.x + b * columnWidth + 1.f;
            // A band a satellite has closed shows a darker slot.
            nvgBeginPath(vg);
            nvgRect(vg, x, bars.pos.y, columnWidth - 2.f, bars.size.y);
            nvgFillColor(vg, overlay(v.silenced[b] ? Overlay::Faintest : Overlay::Slot));
            nvgFill(vg);

            float height = v.meter[b] * bars.size.y;
            if (height < 0.5f) continue;
            nvgBeginPath(vg);
            nvgRect(vg, x, bars.pos.y + bars.size.y - height, columnWidth - 2.f, height);
            nvgFillPaint(vg, glow);
            nvgFill(vg);
        }
    }

    void drawEditedShape(NVGcontext* vg, const Values& v) {
        NVGcolor color = shapeColor(v.editShape);
        strokePolyline(vg, NUM_BANDS, withAlpha(color, 0.55f), 1.f, [&](int b) { return pointFor(b, v.shape[b]); });
        const float handle = 5.f;
        for (int b = 0; b < NUM_BANDS; b++) {
            Vec p = pointFor(b, v.shape[b]);
            nvgBeginPath(vg);
            nvgRect(vg, p.x - handle / 2, p.y - handle / 2, handle, handle);
            nvgFillColor(vg, color);
            nvgFill(vg);
        }
    }

    // Shown only while the window actually narrows things.
    void drawScanLine(NVGcontext* vg, const Values& v) {
        if (v.width >= 0.99f) return;
        Rect bars = barArea();
        float x = bars.pos.x + (v.scan * (NUM_BANDS - 1) + 0.5f) * bars.size.x / NUM_BANDS;
        nvgBeginPath(vg);
        nvgMoveTo(vg, x, bars.pos.y);
        nvgLineTo(vg, x, bars.pos.y + bars.size.y);
        nvgStrokeColor(vg, overlay(Overlay::Cursor));
        nvgStrokeWidth(vg, 1.f);
        nvgStroke(vg);
    }

    void drawText(NVGcontext* vg, const Values& v) {
        std::shared_ptr<window::Font> f = font(Face::Label);
        if (!f) return;
        Rect bars = barArea();
        nvgFontFaceId(vg, f->handle);
        nvgTextLetterSpacing(vg, 0.5f);

        nvgFontSize(vg, 9.f);
        nvgFillColor(vg, DIM);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
        for (int b = 0; b < NUM_BANDS; b += 3)
            nvgText(vg, pointFor(b, 0.f).x, box.size.y - 2.f, frequencyText(v.frequency[b]).c_str(), nullptr);

        std::string status = v.carrierPatched ? "CARRIER IN" : sourceName((Source)v.source);
        if (v.frozen) status += "  FROZEN";
        nvgFontSize(vg, 10.f);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(vg, WHITE);
        nvgText(vg, bars.pos.x, 4.f, status.c_str(), nullptr);

        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
        nvgFillColor(vg, shapeColor(v.editShape));
        nvgText(vg, bars.pos.x + bars.size.x, 4.f, (std::string("DRAW ") + shapeName(v.editShape)).c_str(), nullptr);
    }
};

// One hand on all four shapes: A top left, B top right, C bottom left, D bottom right.
struct MorphPad : Screen {
    Filterdirk* core = nullptr;

protected:
    void drawLit(NVGcontext* vg) override {
        Rect field = fieldArea();
        nvgStrokeColor(vg, overlay(Overlay::Frame));
        nvgStrokeWidth(vg, 0.6f);
        nvgBeginPath(vg);
        nvgRect(vg, field.pos.x, field.pos.y, field.size.x, field.size.y);
        nvgMoveTo(vg, field.pos.x + field.size.x / 2, field.pos.y);
        nvgLineTo(vg, field.pos.x + field.size.x / 2, field.pos.y + field.size.y);
        nvgMoveTo(vg, field.pos.x, field.pos.y + field.size.y / 2);
        nvgLineTo(vg, field.pos.x + field.size.x, field.pos.y + field.size.y / 2);
        nvgStroke(vg);

        // Where the knobs are, and where CV has pushed the morph to.
        float knobX = 0.3f, knobY = 0.35f, x = knobX, y = knobY;
        if (core) {
            knobX = core->params[Filterdirk::MORPH_X_PARAM].getValue();
            knobY = core->params[Filterdirk::MORPH_Y_PARAM].getValue();
            x = core->display.morphX.load(std::memory_order_relaxed);
            y = core->display.morphY.load(std::memory_order_relaxed);
        }
        drawCornerNames(vg, x, y);

        Vec knob(field.pos.x + knobX * field.size.x, field.pos.y + knobY * field.size.y);
        Vec now(field.pos.x + x * field.size.x, field.pos.y + y * field.size.y);
        if (knob.minus(now).norm() > 1.f) {
            nvgBeginPath(vg);
            nvgMoveTo(vg, knob.x, knob.y);
            nvgLineTo(vg, now.x, now.y);
            nvgStrokeColor(vg, withAlpha(AMBER, 0.4f));
            nvgStrokeWidth(vg, 1.f);
            nvgStroke(vg);
            nvgBeginPath(vg);
            nvgCircle(vg, knob.x, knob.y, 3.f);
            nvgStrokeColor(vg, withAlpha(AMBER, 0.6f));
            nvgStroke(vg);
        }
        nvgBeginPath(vg);
        nvgCircle(vg, now.x, now.y, 11.f);
        nvgFillPaint(vg, nvgRadialGradient(vg, now.x, now.y, 1.f, 11.f, withAlpha(AMBER, 0.5f), withAlpha(AMBER, 0.f)));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, now.x, now.y, 4.f);
        nvgFillColor(vg, AMBER);
        nvgFill(vg);
    }

    void dragged(Vec position) override {
        if (!core) return;
        Rect field = fieldArea();
        core->params[Filterdirk::MORPH_X_PARAM].setValue(clamp((position.x - field.pos.x) / field.size.x, 0.f, 1.f));
        core->params[Filterdirk::MORPH_Y_PARAM].setValue(clamp((position.y - field.pos.y) / field.size.y, 0.f, 1.f));
    }

private:
    Rect fieldArea() const {
        const float margin = 12.f;
        return Rect(Vec(margin, margin), box.size.minus(Vec(2 * margin, 2 * margin)));
    }

    // Each corner's letter is as bright as that shape's share of the mix.
    void drawCornerNames(NVGcontext* vg, float x, float y) {
        std::shared_ptr<window::Font> f = font(Face::Label);
        if (!f) return;
        const float inset = 6.f;
        const Vec corner[NUM_SHAPES] = {Vec(inset, inset), Vec(box.size.x - inset, inset), Vec(inset, box.size.y - inset),
                                        Vec(box.size.x - inset, box.size.y - inset)};
        const float share[NUM_SHAPES] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};
        nvgFontFaceId(vg, f->handle);
        nvgFontSize(vg, 10.f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int s = 0; s < NUM_SHAPES; s++) {
            nvgFillColor(vg, withAlpha(shapeColor(s), 0.35f + 0.65f * share[s]));
            nvgText(vg, corner[s].x, corner[s].y, shapeName(s), nullptr);
        }
    }
};

// LFO shape: click to step through, shows the waveform.
struct LfoShapeSwitch : app::Switch {
    LfoShapeSwitch() { box.size = mm2px(Vec(9.f, 7.f)); }

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 2.f);
        nvgFillColor(args.vg, SCREEN);
        nvgFill(args.vg);
        nvgStrokeColor(args.vg, overlay(Overlay::Outline));
        nvgStrokeWidth(args.vg, 0.6f);
        nvgStroke(args.vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        ParamQuantity* quantity = getParamQuantity();
        LfoShape shape = (LfoShape)(quantity ? (int)std::round(quantity->getValue()) : 0);
        const float margin = 4.f;
        const int points = 33;
        // A fixed pair of values so the Random shape draws as one slope.
        strokePolyline(args.vg, points, AMBER, 1.3f, [&](int i) {
            float phase = i / (float)(points - 1) * 0.999f;
            float value = lfoValue(shape, phase, -0.7f, 0.8f);
            return Vec(margin + phase * (box.size.x - 2 * margin), box.size.y / 2 - value * (box.size.y / 2 - margin));
        });
    }
};

}   // namespace

struct FilterdirkWidget : ModuleWidget {
    FilterdirkWidget(Filterdirk* core) {
        setModule(core);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Filterdirk.svg")));
        addFrame(this, "FILTERDIRK", "16 BAND SPECTRAL FILTER BANK", Filterdirk::LINK_LIGHT);
        addScreens(core);
        addShapeButtons();
        addMainRow();
        addSecondRow();
        addJacks();
    }

    void step() override {
        ModuleWidget::step();
        FD_SELFTEST_PANEL(this);
    }

    void appendContextMenu(Menu* menu) override {
        Filterdirk* core = dynamic_cast<Filterdirk*>(module);
        if (!core) return;

        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuLabel("Shapes"));
        for (int s = 0; s < NUM_SHAPES; s++)
            menu->addChild(createMenuItem(std::string("Capture the current spectrum in ") + shapeName(s), "", [core, s]() {
                core->captureRequest.store(s);
                core->editShape.store(s);
            }));
        menu->addChild(createMenuItem("Reset all four shapes", "", [core]() { core->resetShapesRequest.store(true); }));

        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem(
            "Band tuning", {"Fifths (B and E, 62 Hz to 10.5 kHz)", "Even (80 Hz to 10 kHz)"},
            [core]() { return (size_t)core->tuning.load(); }, [core](size_t choice) { core->tuning.store((int)choice); }));
        menu->addChild(createIndexSubmenuItem(
            "Vocoder sibilance", {"Off", "Half", "Full"}, [core]() { return (size_t)std::round(core->sibilance.load() * 2.f); },
            [core](size_t choice) { core->sibilance.store(choice * 0.5f); }));
        addManualMenuItem(menu);
    }

private:
    void addScreens(Filterdirk* core) {
        SpectrumDisplay* display = createWidget<SpectrumDisplay>(mm2px(Vec(layout::CORE_DISPLAY_X, layout::CORE_DISPLAY_Y)));
        display->box.size = mm2px(Vec(layout::CORE_DISPLAY_WIDTH, layout::CORE_DISPLAY_HEIGHT));
        display->core = core;
        addChild(display);

        MorphPad* pad = createWidget<MorphPad>(mm2px(Vec(layout::CORE_PAD_X, layout::CORE_PAD_Y)));
        pad->box.size = mm2px(Vec(layout::CORE_PAD_SIZE, layout::CORE_PAD_SIZE));
        pad->core = core;
        addChild(pad);
    }

    // Under the pad: which shape the display draws into.
    void addShapeButtons() {
        const float buttonY = 59.f, nameY = 65.5f, firstX = layout::CORE_PAD_X + 5.f, step = 10.f;
        for (int s = 0; s < NUM_SHAPES; s++) {
            float x = firstX + s * step;
            addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<WhiteLight>>>(
                mm2px(Vec(x, buttonY)), module, Filterdirk::SHAPE_SELECT_PARAMS + s, Filterdirk::SHAPE_SELECT_LIGHTS + s));
            addLabel(this, x, nameY, shapeName(s), shapeColor(s), 10.f);
        }
    }

    void addMainRow() {
        static const char* const names[8] = {"SCAN", "WIDTH", "RES", "SHIFT", "FOLLOW", "SMOOTH", "MORPH X", "MORPH Y"};
        static const int params[8] = {Filterdirk::SCAN_PARAM,    Filterdirk::WIDTH_PARAM,  Filterdirk::RESONANCE_PARAM,
                                      Filterdirk::SHIFT_PARAM,   Filterdirk::FOLLOW_PARAM, Filterdirk::SMOOTH_PARAM,
                                      Filterdirk::MORPH_X_PARAM, Filterdirk::MORPH_Y_PARAM};
        for (int i = 0; i < 8; i++) addLargeKnob(this, layout::CORE_MAIN_KNOB_X[i], layout::CORE_MAIN_ROW_Y, params[i], names[i]);
    }

    // LFO (on its tile), output stage, carrier and freeze.
    void addSecondRow() {
        const float y = layout::CORE_SECOND_ROW_Y, labelY = y - layout::SMALL_KNOB_LABEL_RISE;
        addSmallKnob(this, layout::CORE_LFO_KNOB_X[0], y, Filterdirk::LFO_RATE_PARAM, "LFO RATE");
        addSmallKnob(this, layout::CORE_LFO_KNOB_X[1], y, Filterdirk::LFO_SWEEP_PARAM, "SWEEP");
        addSmallKnob(this, layout::CORE_LFO_KNOB_X[2], y, Filterdirk::LFO_WAVE_PARAM, "WAVE");
        addSmallKnob(this, layout::CORE_LFO_KNOB_X[3], y, Filterdirk::LFO_SPREAD_PARAM, "SPREAD");
        addParam(createParamCentered<LfoShapeSwitch>(mm2px(Vec(layout::CORE_LFO_SHAPE_X, y)), module, Filterdirk::LFO_SHAPE_PARAM));
        addLabel(this, layout::CORE_LFO_SHAPE_X, labelY, "SHAPE");

        addSmallKnob(this, layout::CORE_OUTPUT_KNOB_X[0], y, Filterdirk::DRIVE_PARAM, "DRIVE");
        addSmallKnob(this, layout::CORE_OUTPUT_KNOB_X[1], y, Filterdirk::STEREO_PARAM, "STEREO");

        // The switch sits a little high to leave room for its three names underneath.
        const float switchRise = 1.8f, namesDrop = 3.2f;
        addParam(
            createParamCentered<CKSSThreeHorizontal>(mm2px(Vec(layout::CORE_CARRIER_X, y - switchRise)), module, Filterdirk::SOURCE_PARAM));
        addLabel(this, layout::CORE_CARRIER_X, labelY, "CARRIER");
        addLabel(this, layout::CORE_CARRIER_X, y + namesDrop, "EXT NSE OSC", DIM, layout::TEXT_TINY);

        addParam(createLightParamCentered<VCVLightBezelLatch<AmberLight>>(mm2px(Vec(layout::CORE_FREEZE_X, y)), module,
                                                                          Filterdirk::FREEZE_PARAM, Filterdirk::FREEZE_LIGHT));
        addLabel(this, layout::CORE_FREEZE_X, labelY, "FREEZE");
    }

    void addJacks() {
        static const char* const audioNames[3] = {"IN", "CAR", "CLK"};
        static const int audioInputs[3] = {Filterdirk::IN_INPUT, Filterdirk::CARRIER_INPUT, Filterdirk::CLOCK_INPUT};
        for (int i = 0; i < 3; i++) addInputJack(this, layout::CORE_AUDIO_INPUT_X[i], audioInputs[i], audioNames[i], Signal::Audio);

        static const char* const controlNames[7] = {"SCAN", "WIDTH", "RES", "V/OCT", "X", "Y", "FRZ"};
        static const int controlInputs[7] = {Filterdirk::SCAN_INPUT,  Filterdirk::WIDTH_INPUT,   Filterdirk::RESONANCE_INPUT,
                                             Filterdirk::SHIFT_INPUT, Filterdirk::MORPH_X_INPUT, Filterdirk::MORPH_Y_INPUT,
                                             Filterdirk::FREEZE_INPUT};
        for (int i = 0; i < 7; i++) addInputJack(this, layout::CORE_CONTROL_INPUT_X[i], controlInputs[i], controlNames[i], Signal::Control);

        static const char* const outputNames[3] = {"ENV", "L", "R"};
        static const int outputs[3] = {Filterdirk::ENVELOPE_OUTPUT, Filterdirk::LEFT_OUTPUT, Filterdirk::RIGHT_OUTPUT};
        for (int i = 0; i < 3; i++) addOutputJack(this, layout::CORE_OUTPUT_X[i], outputs[i], outputNames[i]);
    }
};

Model* modelFilterdirk = createModel<Filterdirk, FilterdirkWidget>("Filterdirk");
