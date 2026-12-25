// Base for every module that works on the bands of a Filterdirk core.
//
// How to add a satellite:
//   1. Derive the module from fd::Satellite and its panel from fd::SatelliteWidget.
//   2. In process(): call receive() first, then publish() what the module does
//      to the bands (gain, envelope, pan, mix and/or returns; leave out what it
//      does not touch).
//   3. Build the panel with ui::addFrame, ui::addInputJack and friends, and add
//      its background to tools/build_panels.py.
//   4. Register the model in plugin.hpp, plugin.cpp and plugin.json.
// Linking, stacking, bypass and patch storage of the link come with the base.
#pragma once
#include "Conventions.hpp"
#include "CoreLink.hpp"
#include "ui.hpp"

namespace fd {

// What a satellite does to the bands this sample. Null means "nothing".
struct Contribution {
    const float* gain = nullptr;       // 0..1 and above, smoothed by the core
    const float* envelope = nullptr;   // 0..1, applied by the core as it is
    const float* pan = nullptr;        // -1..1, and this satellite then places the bands
    const float* mix = nullptr;        // 0..1, how much of the band stays in the core's mix
    // A signal that takes a band's place in the mix: how far (0 = not at all,
    // 1 = fully) and the signal itself, 1.0 = 5 V. Give both or neither.
    const float* returnMix = nullptr;
    const float* returnAudio = nullptr;
};

struct Satellite : Module {
    // ── audio thread ─────────────────────────────────────────────────────────
    struct CoreState {
        float envelope[NUM_BANDS] = {};
        float level[NUM_BANDS] = {};
        float bandOutput[NUM_BANDS] = {};
        bool clock = false;   // true for one sample on every tick of the core
    };
    CoreState core;   // the core's state as of this sample; all zero when unlinked
    bool linked = false;

    // ── for the panel ────────────────────────────────────────────────────────
    std::atomic<bool> linkedShown{false};
    std::atomic<float> levelShown[NUM_BANDS];
    std::atomic<float> frequencyShown[NUM_BANDS];
    // Set by the panel: the core this module belongs to by its place in the rack.
    std::atomic<int64_t> panelCoreId{-1};

    Satellite() {
        float defaults[NUM_BANDS];
        bandFrequencies(Tuning::Fifths, defaults);
        for (int b = 0; b < NUM_BANDS; b++) {
            levelShown[b] = 0.f;
            frequencyShown[b] = defaults[b];
        }
    }

    ~Satellite() { satelliteRegistry().remove(&bus); }

    void onAdd(const AddEvent& e) override {
        owner = contextGet();
        registerBus(satelliteRegistry(), owner, this, &bus);
    }
    void onRemove(const RemoveEvent& e) override { satelliteRegistry().remove(&bus); }

    // Call first in process(): reads what the core published into `core`.
    void receive() {
        controlNow = control.tick();
        // Which core this is depends on where modules stand, which changes
        // rarely: look at control rate. The bus itself is looked up on every
        // sample, by number, so a core that is deleted is never read again.
        if (controlNow) {
            Module* rowCore = coreInRow();
            coreId = rowCore ? rowCore->id : panelCoreId.load(std::memory_order_relaxed);
        }
        CoreBus* coreBus = coreId >= 0 ? coreRegistry().find(owner, coreId) : nullptr;

        linked = coreBus != nullptr;
        bus.coreId.store(linked ? coreId : -1, std::memory_order_relaxed);
        if (linked)
            readCore(*coreBus);
        else {
            core = CoreState();
            lastCoreId = -1;
        }
        if (controlNow) showLink(coreBus);
    }

    // True once every CONTROL_DIVIDER samples, after receive(): the moment to
    // read knobs and set lights.
    bool controlTick() const { return controlNow; }

    // Call last in process().
    void publish(const Contribution& contribution) {
        for (int b = 0; b < NUM_BANDS; b++) {
            bus.gain[b].store(contribution.gain ? contribution.gain[b] : 1.f, std::memory_order_relaxed);
            bus.envelope[b].store(contribution.envelope ? contribution.envelope[b] : 1.f, std::memory_order_relaxed);
            if (contribution.pan) bus.pan[b].store(contribution.pan[b], std::memory_order_relaxed);
            bus.mix[b].store(contribution.mix ? contribution.mix[b] : 1.f, std::memory_order_relaxed);
            bool returns = contribution.returnMix && contribution.returnAudio;
            bus.returnMix[b].store(returns ? contribution.returnMix[b] : 0.f, std::memory_order_relaxed);
            if (returns) bus.returnAudio[b].store(contribution.returnAudio[b], std::memory_order_relaxed);
        }
        bus.placesBands.store(contribution.pan != nullptr, std::memory_order_relaxed);
    }

    // Bypassed: stay linked but leave the bands alone.
    void processBypass(const ProcessArgs& args) override {
        receive();
        publish(Contribution());
    }

    // The link is stored so that a loaded patch is connected from its first
    // sample, before the panel has had a frame to work it out again. (A
    // duplicated satellite starts with its original's core for the same reason,
    // until its own panel has looked, a few frames later.) A module that has
    // already looked keeps what it found: a preset made in another patch carries
    // a core that is not here.
    json_t* dataToJson() override {
        json_t* root = json_object();
        json_object_set_new(root, "core", json_integer(panelCoreId.load()));
        return root;
    }
    void dataFromJson(json_t* root) override {
        json_t* stored = json_object_get(root, "core");
        if (stored && panelCoreId.load() < 0) panelCoreId.store(json_integer_value(stored));
    }

private:
    SatelliteBus bus;
    void* owner = nullptr;   // the Rack engine this module lives in
    ControlDivider control;
    bool controlNow = false;
    int64_t coreId = -1;   // the core this module works for right now
    uint32_t lastClock = 0;
    int64_t lastCoreId = -1;   // the core `lastClock` was read from

    // The core at the start of this row, if nothing but satellites stands between.
    Module* coreInRow() {
        static const int MAX_ROW = 32;   // more modules than fit in any real row
        Module* m = leftExpander.module;
        for (int hop = 0; hop < MAX_ROW && dynamic_cast<Satellite*>(m); hop++) m = m->leftExpander.module;
        return isCore(m) ? m : nullptr;
    }

    void readCore(const CoreBus& coreBus) {
        for (int b = 0; b < NUM_BANDS; b++) {
            core.envelope[b] = coreBus.envelope[b].load(std::memory_order_relaxed);
            core.level[b] = coreBus.level[b].load(std::memory_order_relaxed);
            core.bandOutput[b] = coreBus.bandOutput[b].load(std::memory_order_relaxed);
        }
        // A counter rather than a pulse: no tick is lost or seen twice, whatever
        // order Rack runs the modules in.
        uint32_t count = coreBus.clockCount.load(std::memory_order_relaxed);
        core.clock = coreId == lastCoreId && count != lastClock;
        lastClock = count;
        lastCoreId = coreId;
    }

    void showLink(const CoreBus* coreBus) {
        linkedShown.store(linked, std::memory_order_relaxed);
        for (int b = 0; b < NUM_BANDS; b++) {
            levelShown[b].store(core.level[b], std::memory_order_relaxed);
            if (coreBus) frequencyShown[b].store(coreBus->frequency[b].load(std::memory_order_relaxed), std::memory_order_relaxed);
        }
    }
};

inline bool isSatellite(Module* m) { return dynamic_cast<Satellite*>(m) != nullptr; }
inline bool isFamily(Module* m) { return isCore(m) || isSatellite(m); }

// The voltage meant for one band: a mono cable reaches every band, a poly cable
// goes band by band. False when this band gets none.
inline bool bandVoltage(Input& input, int band, float& volts) {
    int channels = input.getChannels();
    if (channels == 1)
        volts = input.getVoltage(0);
    else if (band < channels)
        volts = input.getVoltage(band);
    else
        return false;
    return true;
}

// Panel base. A module does not know where it stands in the rack, so the panel
// works out which core it belongs to and tells the module.
struct SatelliteWidget : ModuleWidget {
    void appendContextMenu(Menu* menu) override { ui::addManualMenuItem(menu); }

    void step() override {
        ModuleWidget::step();
        static const int FRAMES_BETWEEN_LOOKS = 6;
        Satellite* satellite = dynamic_cast<Satellite*>(module);
        if (!satellite || ++framesSinceLook < FRAMES_BETWEEN_LOOKS) return;
        framesSinceLook = 0;
        satellite->panelCoreId.store(coreFor(this), std::memory_order_relaxed);
    }

private:
    int framesSinceLook = 0;

    static ModuleWidget* leftOf(ModuleWidget* w) {
        for (ModuleWidget* other : APP->scene->rack->getModules()) {
            bool sameRow = std::fabs(other->box.pos.y - w->box.pos.y) < 1.f;
            bool touching = std::fabs(other->box.pos.x + other->box.size.x - w->box.pos.x) < 1.f;
            if (other != w && isFamily(other->module) && sameRow && touching) return other;
        }
        return nullptr;
    }

    // The family module in the row above that shares the most width.
    static ModuleWidget* aboveOf(ModuleWidget* w) {
        ModuleWidget* best = nullptr;
        float bestOverlap = 0.f;
        for (ModuleWidget* other : APP->scene->rack->getModules()) {
            bool rowAbove = std::fabs(other->box.pos.y + RACK_GRID_HEIGHT - w->box.pos.y) < 1.f;
            if (other == w || !isFamily(other->module) || !rowAbove) continue;
            float right = std::min(other->box.pos.x + other->box.size.x, w->box.pos.x + w->box.size.x);
            float left = std::max(other->box.pos.x, w->box.pos.x);
            if (right - left > bestOverlap) {
                bestOverlap = right - left;
                best = other;
            }
        }
        return best;
    }

    // Which core does this panel belong to? In order: the core its own row
    // starts at, then whatever stands above it, then whatever its left neighbour
    // belongs to. So two towers side by side stay separate, and a module beside
    // a stacked satellite still joins that tower.
    static int64_t coreFor(ModuleWidget* w, int depth = 0) {
        static const int MAX_DEPTH = 16;   // taller than any tower anyone will build
        if (!w || depth > MAX_DEPTH) return -1;
        if (isCore(w->module)) return w->module->id;
        for (ModuleWidget* left = leftOf(w); left; left = leftOf(left))
            if (isCore(left->module)) return left->module->id;
        int64_t id = coreFor(aboveOf(w), depth + 1);
        return id >= 0 ? id : coreFor(leftOf(w), depth + 1);
    }
};

// Band numbers and frequencies over the sixteen columns, and a hint in red
// when no core is found.
struct BandLegend : TransparentWidget {
    Satellite* satellite = nullptr;
    float frequencyY = 0.f;   // mm: the row of band frequencies
    float hintY = 0.f;        // mm: where the "no core" hint goes

    void draw(const DrawArgs& args) override {
        std::shared_ptr<window::Font> f = ui::font(ui::Face::Label);
        if (!f) return;
        NVGcontext* vg = args.vg;
        nvgFontFaceId(vg, f->handle);
        nvgTextLetterSpacing(vg, 0.3f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);

        // Without a module (the module browser) show the default tuning.
        float defaults[NUM_BANDS];
        if (!satellite) bandFrequencies(Tuning::Fifths, defaults);
        for (int b = 0; b < NUM_BANDS; b++) {
            float x = mm2px(layout::bandX(b));
            nvgFontSize(vg, layout::TEXT_LABEL);
            nvgFillColor(vg, ui::WHITE);
            nvgText(vg, x, mm2px(layout::BAND_NUMBER_Y), string::f("%d", b + 1).c_str(), nullptr);

            float hz = satellite ? satellite->frequencyShown[b].load(std::memory_order_relaxed) : defaults[b];
            nvgFontSize(vg, layout::TEXT_TINY);
            nvgFillColor(vg, ui::DIM);
            nvgText(vg, x, mm2px(frequencyY), ui::frequencyText(hz).c_str(), nullptr);
        }
        if (satellite && !satellite->linkedShown.load(std::memory_order_relaxed)) {
            nvgFontSize(vg, layout::TEXT_SMALL);
            nvgFillColor(vg, ui::RED);
            nvgText(vg, box.size.x * 0.5f, mm2px(hintY), "NO CORE: PUT THIS NEXT TO FILTERDIRK OR DIRECTLY BELOW IT", nullptr);
        }
    }
};

inline void addBandLegend(ModuleWidget* w, Satellite* satellite, float frequencyY, float hintY) {
    BandLegend* legend = createWidget<BandLegend>(Vec(0, 0));
    legend->box.size = w->box.size;
    legend->satellite = satellite;
    legend->frequencyY = frequencyY;
    legend->hintY = hintY;
    w->addChild(legend);
}

}   // namespace fd
