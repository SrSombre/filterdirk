// The house style of every dirk.works module: colours with one job each, the
// two typefaces, the header and footer, and helpers that place jacks and knobs
// the same way everywhere.
#pragma once
#include "Layout.hpp"
#include "plugin.hpp"

namespace fd {
namespace ui {

// ── Colour roles ──────────────────────────────────────────────────────────────
static const NVGcolor AMBER = nvgRGB(0xff, 0xa2, 0x1f);         // sound and value
static const NVGcolor AMBER_DIM = nvgRGB(0x6b, 0x47, 0x12);     // a value that waits: a resting step
static const NVGcolor VIOLET = nvgRGB(0x7a, 0x5c, 0xff);        // control (CV)
static const NVGcolor VIOLET_TEXT = nvgRGB(0xb3, 0xa2, 0xff);   // labels of control inputs
static const NVGcolor RED = nvgRGB(0xff, 0x3a, 0x1f);           // mute, and warnings
static const NVGcolor WHITE = nvgRGB(0xf2, 0xf0, 0xea);         // text, and the plate under an output
static const NVGcolor DIM = nvgRGB(0x8a, 0x87, 0x91);           // secondary text
static const NVGcolor ON_PLATE = nvgRGB(0x0b, 0x0b, 0x0d);      // text on the white output plate
static const NVGcolor SCREEN = nvgRGB(0x05, 0x05, 0x06);        // display background
static const NVGcolor LINE = nvgRGB(0x2a, 0x2a, 0x31);
static const NVGcolor CONTROL_BODY = nvgRGB(0x24, 0x24, 0x2c);   // an unlit button
static const NVGcolor CONTROL_EDGE = nvgRGB(0x05, 0x05, 0x08);
static const NVGcolor HANDLE_BODY = nvgRGB(0x2c, 0x2c, 0x36);   // a fader handle
static const NVGcolor HANDLE_EDGE = nvgRGB(0x55, 0x55, 0x66);

// White laid thinly over a dark screen: grid lines, empty meter slots, outlines.
enum class Overlay { Faintest = 4, Slot = 10, Grid = 14, Frame = 22, Outline = 40, Mark = 50, Cursor = 60, Curve = 150 };
inline NVGcolor overlay(Overlay strength) { return nvgRGBA(255, 255, 255, (int)strength); }

inline NVGcolor withAlpha(NVGcolor c, float alpha) {
    c.a = alpha;
    return c;
}

// The four shapes are told apart by colour only on the core's display and pad.
inline NVGcolor shapeColor(int shape) {
    static const NVGcolor colors[NUM_SHAPES] = {AMBER, RED, VIOLET, WHITE};
    return colors[clamp(shape, 0, NUM_SHAPES - 1)];
}
inline const char* shapeName(int shape) {
    static const char* const names[NUM_SHAPES] = {"A", "B", "C", "D"};
    return names[clamp(shape, 0, NUM_SHAPES - 1)];
}

// ── Typefaces ─────────────────────────────────────────────────────────────────
enum class Face { Label, Name, Brand, Count };

// The typefaces ship in res/fonts. If one is missing the panel falls back to a
// font Rack always has, so it never ends up blank. Paths are resolved once.
inline std::shared_ptr<window::Font> font(Face face) {
    static const char* const files[(int)Face::Count] = {"JetBrainsMono-Medium.ttf", "SpaceGrotesk-Bold.ttf", "SpaceGrotesk-Medium.ttf"};
    static std::string paths[(int)Face::Count];
    std::string& path = paths[(int)face];
    if (path.empty()) {
        path = asset::plugin(pluginInstance, std::string("res/fonts/") + files[(int)face]);
        if (!system::exists(path)) path = asset::system("res/fonts/ShareTechMono-Regular.ttf");
    }
    return APP->window->loadFont(path);
}

// Panel text. nanosvg does not draw <text>, so all lettering is drawn here.
struct Label : TransparentWidget {
    std::string text;
    NVGcolor color = WHITE;
    float size = layout::TEXT_LABEL;
    float spacing = 0.4f;
    int align = NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE;
    Face face = Face::Label;

    void draw(const DrawArgs& args) override {
        std::shared_ptr<window::Font> f = font(face);
        if (!f) return;
        nvgFontFaceId(args.vg, f->handle);
        nvgFontSize(args.vg, size);
        nvgTextLetterSpacing(args.vg, spacing);
        nvgFillColor(args.vg, color);
        nvgTextAlign(args.vg, align);
        nvgText(args.vg, 0.f, 0.f, text.c_str(), nullptr);
    }
};

inline Label* addLabel(ModuleWidget* w, float xMm, float yMm, const std::string& text, NVGcolor color = WHITE,
                       float size = layout::TEXT_LABEL, int align = NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE) {
    Label* label = createWidget<Label>(mm2px(Vec(xMm, yMm)));
    label->text = text;
    label->color = color;
    label->size = size;
    label->align = align;
    w->addChild(label);
    return label;
}

// A label at the left edge that names a row of per-band controls.
inline Label* addRowLabel(ModuleWidget* w, float yMm, const std::string& text, NVGcolor color = DIM) {
    return addLabel(w, layout::EDGE_INSET, yMm, text, color, layout::TEXT_TINY, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
}

// Lights in the house colours, for use with Rack's light widgets.
struct VioletLight : GrayModuleLightWidget {
    VioletLight() { addBaseColor(VIOLET); }
};
struct AmberLight : GrayModuleLightWidget {
    AmberLight() { addBaseColor(AMBER); }
};

// ── Header and footer, identical on every module ──────────────────────────────
// Name left, what it is right, link light at the far right, dirk.works centred
// at the bottom, screws in the corners.
inline void addFrame(ModuleWidget* w, const std::string& name, const std::string& what, int linkLightId) {
    float width = w->box.size.x;
    w->addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
    w->addChild(createWidget<ScrewBlack>(Vec(width - 2 * RACK_GRID_WIDTH, 0)));
    w->addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
    w->addChild(createWidget<ScrewBlack>(Vec(width - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

    Label* title = addLabel(w, layout::HEADER_INSET, layout::HEADER_Y, name, WHITE, layout::TEXT_NAME, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    title->face = Face::Name;
    title->spacing = 1.6f;
    addLabel(w, layout::PANEL_WIDTH - layout::HEADER_INSET, layout::HEADER_Y, what, DIM, layout::TEXT_SMALL,
             NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);

    Label* brand = addLabel(w, layout::PANEL_WIDTH * 0.5f, layout::BRAND_Y, "dirk.works", DIM, layout::TEXT_LABEL);
    brand->face = Face::Brand;
    brand->spacing = 0.3f;

    w->addChild(createLightCentered<SmallLight<VioletLight>>(mm2px(Vec(layout::PANEL_WIDTH - layout::LINK_LIGHT_INSET, layout::HEADER_Y)),
                                                             w->module, linkLightId));
}

// ── Jacks ─────────────────────────────────────────────────────────────────────
// What a jack carries decides how it is marked: a control input gets a violet
// label (and a violet ring in the panel artwork), an output sits on the plate.
enum class Signal { Audio, Control };

inline void addInputJack(ModuleWidget* w, float xMm, int inputId, const std::string& text, Signal kind) {
    w->addInput(createInputCentered<PJ301MPort>(mm2px(Vec(xMm, layout::JACK_Y)), w->module, inputId));
    addLabel(w, xMm, layout::JACK_LABEL_Y, text, kind == Signal::Control ? VIOLET_TEXT : WHITE, layout::TEXT_SMALL);
}

inline void addOutputJack(ModuleWidget* w, float xMm, int outputId, const std::string& text) {
    w->addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(xMm, layout::JACK_Y)), w->module, outputId));
    addLabel(w, xMm, layout::JACK_LABEL_Y, text, ON_PLATE, layout::TEXT_SMALL);
}

// ── Knobs ─────────────────────────────────────────────────────────────────────
template <class TKnob>
void addKnob(ModuleWidget* w, float xMm, float yMm, float labelRise, int paramId, const char* text, const char* hint) {
    w->addParam(createParamCentered<TKnob>(mm2px(Vec(xMm, yMm)), w->module, paramId));
    addLabel(w, xMm, yMm - labelRise, text);
    if (hint) addLabel(w, xMm, yMm + layout::HINT_DROP, hint, DIM, layout::TEXT_TINY);
}

// A large knob with its label above and, if given, a small hint below.
inline void addLargeKnob(ModuleWidget* w, float xMm, float yMm, int paramId, const char* text, const char* hint = nullptr) {
    addKnob<RoundBlackKnob>(w, xMm, yMm, layout::LARGE_KNOB_LABEL_RISE, paramId, text, hint);
}
// The same with a knob that clicks from value to value.
inline void addLargeSnapKnob(ModuleWidget* w, float xMm, float yMm, int paramId, const char* text, const char* hint = nullptr) {
    addKnob<RoundBlackSnapKnob>(w, xMm, yMm, layout::LARGE_KNOB_LABEL_RISE, paramId, text, hint);
}
inline void addSmallKnob(ModuleWidget* w, float xMm, float yMm, int paramId, const char* text) {
    addKnob<RoundSmallBlackKnob>(w, xMm, yMm, layout::SMALL_KNOB_LABEL_RISE, paramId, text, nullptr);
}

// ── Displays ──────────────────────────────────────────────────────────────────
// Turns a band level into a meter height, 0..1. The square root gives quiet
// bands some visible height.
inline float meterHeight(float level) { return clamp(std::sqrt(std::max(level, 0.f)) * 1.5f, 0.f, 1.f); }

// A dark screen whose contents stay lit when the room is dimmed, and that
// reports where the mouse is while it is held down.
struct Screen : OpaqueWidget {
    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 3.f);
        nvgFillColor(args.vg, SCREEN);
        nvgFill(args.vg);
        Widget::draw(args);
    }
    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer == 1) drawLit(args.vg);
        Widget::drawLayer(args, layer);
    }
    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            pointer = e.pos;
            pressed(pointer);
            e.consume(this);
            return;
        }
        OpaqueWidget::onButton(e);
    }
    void onDragMove(const DragMoveEvent& e) override {
        if (e.button != GLFW_MOUSE_BUTTON_LEFT) return;
        pointer = pointer.plus(e.mouseDelta.div(getAbsoluteZoom()));
        dragged(pointer);
    }

protected:
    virtual void drawLit(NVGcontext* vg) = 0;
    virtual void pressed(Vec position) { dragged(position); }
    virtual void dragged(Vec position) {}

private:
    Vec pointer;
};

// Strokes a line through `count` points; `pointAt(i)` gives each one.
template <class PointAt>
void strokePolyline(NVGcontext* vg, int count, NVGcolor color, float width, PointAt pointAt) {
    nvgBeginPath(vg);
    for (int i = 0; i < count; i++) {
        Vec p = pointAt(i);
        if (i == 0)
            nvgMoveTo(vg, p.x, p.y);
        else
            nvgLineTo(vg, p.x, p.y);
    }
    nvgStrokeColor(vg, color);
    nvgStrokeWidth(vg, width);
    nvgLineJoin(vg, NVG_ROUND);
    nvgStroke(vg);
}

// Short frequency text: 62, 247, 1.3k, 2k, 10.5k.
inline std::string frequencyText(float hz) {
    if (hz < 1000.f) return string::f("%.0f", hz);
    float k = std::round(hz / 100.f) / 10.f;
    return k == std::floor(k) ? string::f("%.0fk", k) : string::f("%.1fk", k);
}

// ── Manual ────────────────────────────────────────────────────────────────────
// The same address is in plugin.json (manualUrl), which Rack's own Info menu uses.
static const char* const MANUAL_URL = "https://dirk.works/filterdirk";

inline void addManualMenuItem(Menu* menu) {
    menu->addChild(new MenuSeparator);
    menu->addChild(createMenuItem("Manual and patches: dirk.works/filterdirk", "", []() { system::openBrowser(MANUAL_URL); }));
}

}   // namespace ui
}   // namespace fd
