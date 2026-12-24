#include "FilterdirkBands.hpp"

using namespace fd;
using namespace fd::ui;

namespace {

// A fader with its band's level meter inside the slot. The handle stays under
// the mouse: the full range over the fader's own travel.
struct BandFader : app::SliderKnob {
    int band = 0;

    BandFader() {
        box.size = mm2px(Vec(layout::BAND_CONTROL_WIDTH, 66.f));
        // Rack moves a knob by this fraction of its range per pixel at speed 1.
        const float rackKnobSensitivity = 0.0015f;
        speed = 1.f / (rackKnobSensitivity * (box.size.y - HANDLE_HEIGHT));
    }

    void draw(const DrawArgs& args) override {
        NVGcontext* vg = args.vg;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, slotLeft(), 0, SLOT_WIDTH, box.size.y, 2.f);
        nvgFillColor(vg, SCREEN);
        nvgFill(vg);

        float unityY = handleTop(FilterdirkBands::UNITY_POSITION) + HANDLE_HEIGHT / 2;
        nvgBeginPath(vg);
        nvgRect(vg, 0, unityY - 0.4f, box.size.x, 0.8f);
        nvgFillColor(vg, overlay(Overlay::Mark));
        nvgFill(vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        NVGcontext* vg = args.vg;
        FilterdirkBands* bands = dynamic_cast<FilterdirkBands*>(module);
        float meter = bands ? meterHeight(bands->levelShown[band].load(std::memory_order_relaxed)) : 0.f;
        if (meter > 0.01f) {
            float height = meter * (box.size.y - 2.f);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, slotLeft() + 1.f, box.size.y - 1.f - height, SLOT_WIDTH - 2.f, height, 1.f);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0, 0, 0, box.size.y, withAlpha(AMBER, 0.95f), withAlpha(AMBER, 0.3f)));
            nvgFill(vg);
        }

        ParamQuantity* quantity = getParamQuantity();
        float top = handleTop(quantity ? quantity->getScaledValue() : FilterdirkBands::UNITY_POSITION);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.5f, top, box.size.x - 1.f, HANDLE_HEIGHT, 1.5f);
        nvgFillColor(vg, HANDLE_BODY);
        nvgFill(vg);
        nvgStrokeColor(vg, HANDLE_EDGE);
        nvgStrokeWidth(vg, 0.7f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRect(vg, 2.f, top + HANDLE_HEIGHT / 2 - 0.75f, box.size.x - 4.f, 1.5f);
        nvgFillColor(vg, WHITE);
        nvgFill(vg);
    }

private:
    static constexpr float HANDLE_HEIGHT = 9.f;   // pixels
    static constexpr float SLOT_WIDTH = 6.f;

    float slotLeft() const { return (box.size.x - SLOT_WIDTH) / 2; }
    float handleTop(float position) const { return (box.size.y - HANDLE_HEIGHT) * (1.f - position); }
};

}   // namespace

struct FilterdirkBandsWidget : SatelliteWidget {
    FilterdirkBandsWidget(FilterdirkBands* bands) {
        setModule(bands);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/FilterdirkBands.svg")));
        addFrame(this, "BANDS", "FILTERDIRK SATELLITE", FilterdirkBands::LINK_LIGHT);
        const float faderTop = 19.f, muteY = 93.f, frequencyY = 101.f, hintY = 106.5f;
        addBandLegend(this, bands, frequencyY, hintY);

        for (int b = 0; b < NUM_BANDS; b++) {
            float x = layout::bandX(b);
            BandFader* fader =
                createParam<BandFader>(mm2px(Vec(x - layout::BAND_CONTROL_WIDTH / 2, faderTop)), bands, FilterdirkBands::FADER_PARAMS + b);
            fader->band = b;
            addParam(fader);
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<RedLight>>>(
                mm2px(Vec(x, muteY)), bands, FilterdirkBands::MUTE_PARAMS + b, FilterdirkBands::MUTE_LIGHTS + b));
        }

        addInputJack(this, layout::SATELLITE_INPUT_X[0], FilterdirkBands::LEVEL_INPUT, "LEVEL CV", Signal::Control);
        addInputJack(this, layout::SATELLITE_INPUT_X[1], FilterdirkBands::MUTE_INPUT, "MUTE", Signal::Control);
        addButton(layout::bandX(6), FilterdirkBands::FLAT_PARAM, "FLAT");
        addButton(layout::bandX(8), FilterdirkBands::UNMUTE_PARAM, "UNMUTE");
        addOutputJack(this, layout::SATELLITE_OUTPUT_X, FilterdirkBands::BANDS_OUTPUT, "BANDS");
    }

private:
    void addButton(float x, int paramId, const char* text) {
        addParam(createParamCentered<VCVButton>(mm2px(Vec(x, layout::JACK_Y)), module, paramId));
        addLabel(this, x, layout::JACK_LABEL_Y, text, WHITE, layout::TEXT_SMALL);
    }
};

Model* modelFilterdirkBands = createModel<FilterdirkBands, FilterdirkBandsWidget>("FilterdirkBands");
