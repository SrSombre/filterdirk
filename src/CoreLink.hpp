// The link between a Filterdirk core and its satellites.
//
// Rack's expander messages only reach direct horizontal neighbours, and
// satellites may also be stacked under the core. So the link is a small shared
// bus instead: the core publishes its state, each satellite publishes what it
// wants done to the bands, and the core takes in every satellite that names it.
//
// Threading. Every value is a single number behind an atomic, written by one
// module and read by others, so a reader is at most one sample behind and never
// sees a torn value. The registries below are fixed arrays of atomics rather
// than containers: Rack for DAWs loads this plugin once for several engines,
// and a module being added on one must never move memory under the audio
// thread of another.
#pragma once
#include "dsp/FilterBankEngine.hpp"
#include "plugin.hpp"
#include <atomic>

namespace fd {

// What the core tells its satellites.
struct CoreBus {
    std::atomic<float> envelope[NUM_BANDS];     // follower level per band, 1.0 = open
    std::atomic<float> level[NUM_BANDS];        // output level per band, for meters
    std::atomic<float> bandOutput[NUM_BANDS];   // per-band audio, 1.0 = 5 V
    std::atomic<float> frequency[NUM_BANDS];    // centre frequency per band, Hz
    std::atomic<uint32_t> clockCount{0};        // goes up by one on every tick: the core's clock, or its LFO cycle when unclocked

    CoreBus() {
        silence();
        for (int b = 0; b < NUM_BANDS; b++) frequency[b] = 0.f;
    }

    // What satellites see while the core is bypassed. The frequencies stay: the
    // bands are still where they were.
    void silence() {
        for (int b = 0; b < NUM_BANDS; b++) {
            envelope[b] = 0.f;
            level[b] = 0.f;
            bandOutput[b] = 0.f;
        }
    }
};

// What a satellite asks of the core.
struct SatelliteBus {
    std::atomic<int64_t> coreId{-1};          // the core this satellite works for, -1 for none
    std::atomic<float> gain[NUM_BANDS];       // levels the core smooths against clicks: faders, mutes
    std::atomic<float> envelope[NUM_BANDS];   // envelopes the core applies as they are, sample by sample
    std::atomic<bool> placesBands{false};     // this satellite places the bands in the stereo field
    std::atomic<float> pan[NUM_BANDS];        // -1 left .. +1 right
    std::atomic<float> mix[NUM_BANDS];        // 1 = the band stays in the core's mix, 0 = taken out
    std::atomic<float> returnMix[NUM_BANDS];      // above 0: this satellite brings a signal back for the band; 1 = it replaces the band
    std::atomic<float> returnAudio[NUM_BANDS];    // that signal, 1.0 = 5 V

    SatelliteBus() {
        for (int b = 0; b < NUM_BANDS; b++) {
            gain[b] = 1.f;
            envelope[b] = 1.f;
            pan[b] = 0.f;
            mix[b] = 1.f;
            returnMix[b] = 0.f;
            returnAudio[b] = 0.f;
        }
    }
};

// Live modules of one kind, across every Rack engine in the process.
// `owner` is the engine's context: a module only ever looks at entries of its
// own engine, whose add and remove are serialised with its audio thread by
// Rack, so a bus pointer it reads is always alive.
template <class Bus>
class Registry {
public:
    static const int CAPACITY = 128;

    // False when every slot is taken; the module then simply does not link.
    bool add(void* owner, int64_t moduleId, Bus* bus) {
        for (int i = 0; i < CAPACITY; i++) {
            Slot& slot = slots[i];
            Bus* empty = nullptr;
            if (!slot.bus.compare_exchange_strong(empty, bus)) continue;
            slot.moduleId.store(moduleId);
            slot.owner.store(owner);   // last: from here on readers may use the slot
            int seen = used.load();
            while (seen < i + 1 && !used.compare_exchange_weak(seen, i + 1)) {
            }
            return true;
        }
        return false;
    }

    // Safe to call for a bus that was never added, or twice.
    void remove(Bus* bus) {
        for (Slot& slot : slots) {
            if (slot.bus.load() != bus) continue;
            slot.owner.store(nullptr);   // first: readers stop using the slot
            slot.moduleId.store(-1);
            slot.bus.store(nullptr);
            return;
        }
    }

    Bus* find(void* owner, int64_t moduleId) const {
        int count = used.load(std::memory_order_relaxed);
        for (int i = 0; i < count; i++) {
            const Slot& slot = slots[i];
            if (slot.owner.load(std::memory_order_relaxed) == owner && slot.moduleId.load(std::memory_order_relaxed) == moduleId)
                return slot.bus.load(std::memory_order_relaxed);
        }
        return nullptr;
    }

    template <class Visit>
    void forEach(void* owner, Visit visit) const {
        int count = used.load(std::memory_order_relaxed);
        for (int i = 0; i < count; i++) {
            const Slot& slot = slots[i];
            if (slot.owner.load(std::memory_order_relaxed) != owner) continue;
            if (Bus* bus = slot.bus.load(std::memory_order_relaxed)) visit(*bus);
        }
    }

private:
    struct Slot {
        std::atomic<void*> owner{nullptr};
        std::atomic<int64_t> moduleId{-1};
        std::atomic<Bus*> bus{nullptr};
    };
    Slot slots[CAPACITY];
    std::atomic<int> used{0};   // slots beyond this were never taken, so loops stop here
};

inline Registry<CoreBus>& coreRegistry() {
    static Registry<CoreBus> registry;
    return registry;
}
inline Registry<SatelliteBus>& satelliteRegistry() {
    static Registry<SatelliteBus> registry;
    return registry;
}

// Adds a module's bus, and says so in the log if the registry is full.
template <class Bus>
void registerBus(Registry<Bus>& registry, void* owner, Module* module, Bus* bus) {
    if (!registry.add(owner, module->id, bus))
        WARN("Filterdirk: more than %d modules of one kind, this one will not link", Registry<Bus>::CAPACITY);
}

inline bool isCore(Module* m) { return m && m->model == modelFilterdirk; }

}   // namespace fd
