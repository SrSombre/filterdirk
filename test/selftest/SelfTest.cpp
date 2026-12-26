// Self-test build only (make SELFTEST=1). Logs one line of facts per core per
// second, which test/verify.py reads. Nothing here is compiled into a release.
#ifdef FD_SELFTEST
#include "Filterdirk.hpp"

namespace {

struct Stats {
    int64_t coreId = -1;
    int samples = 0;
    float peak = 0.f;
    double powerLeft = 0., powerRight = 0.;
    float envelopeMin = 9.f, envelopeMax = 0.f;
};

// A handful of cores at most; a fixed table keeps the audio thread free of allocation.
const int MAX_CORES = 8;
Stats table[MAX_CORES];

Stats* statsFor(int64_t coreId) {
    for (Stats& s : table)
        if (s.coreId == coreId) return &s;
    for (Stats& s : table)
        if (s.coreId < 0) {
            s.coreId = coreId;
            return &s;
        }
    return nullptr;
}

float decibels(double power, int samples) { return (float)(10. * std::log10(power / (samples > 0 ? samples : 1) + 1e-12)); }

// The band whose satellite envelope is logged as a range: band 5.
const int WATCHED_BAND = 4;

}   // namespace

void fdSelfTestAudio(Filterdirk& core) {
    Stats* s = statsFor(core.id);
    if (!s) return;
    const fd::Engine& e = core.engine;
    s->peak = std::max(s->peak, std::max(std::fabs(e.outLeft), std::fabs(e.outRight)));
    s->powerLeft += (double)e.outLeft * e.outLeft;
    s->powerRight += (double)e.outRight * e.outRight;
    s->envelopeMin = std::min(s->envelopeMin, e.params.bandEnvelope[WATCHED_BAND]);
    s->envelopeMax = std::max(s->envelopeMax, e.params.bandEnvelope[WATCHED_BAND]);
    if (++s->samples < (int)APP->engine->getSampleRate()) return;

    INFO("FD_SELFTEST core %lld linked=%d g0=%.3f g1=%.3f g3=%.3f g4=[%.3f..%.3f] g8=%.3f peak=%.3f rmsL=%.1f rmsR=%.1f pan=%d",
         (long long)core.id, core.linkedSatellites() > 0 ? 1 : 0, e.params.bandGain[0], e.params.bandGain[1], e.params.bandGain[3],
         s->envelopeMin, s->envelopeMax, e.params.bandGain[8], s->peak, decibels(s->powerLeft, s->samples),
         decibels(s->powerRight, s->samples), e.params.hasBandPan ? 1 : 0);
    int64_t id = s->coreId;
    *s = Stats();
    s->coreId = id;
}

// ── Weft: read from its output jacks, as a cable would ────────────────────────
#include "Weft.hpp"

namespace {

struct WeftStats {
    int64_t id = -1;
    int samples = 0;
    int64_t highestTick = 0;
    bool wasHigh = false;
    int rises = 0, highSamples = 0;   // of the gate of channel 1
};
const int MAX_WEFTS = 4;
WeftStats weftTable[MAX_WEFTS];

WeftStats* weftStatsFor(int64_t id) {
    for (WeftStats& s : weftTable)
        if (s.id == id) return &s;
    for (WeftStats& s : weftTable)
        if (s.id < 0) {
            s.id = id;
            return &s;
        }
    return nullptr;
}

}   // namespace

void fdSelfTestWeft(Weft& weft) {
    WeftStats* s = weftStatsFor(weft.id);
    if (!s) return;
    const float HIGH = 5.f;
    rack::engine::Output& gates = weft.outputs[Weft::GATES_OUTPUT];
    rack::engine::Output& values = weft.outputs[Weft::VALUES_OUTPUT];
    int64_t tick = weft.shown.tick.load();
    s->highestTick = std::max(s->highestTick, tick);
    bool high = weft.outputs[Weft::GATE_OUTPUTS].getVoltage() > HIGH;
    if (high && !s->wasHigh) s->rises++;
    if (high) s->highSamples++;
    s->wasHigh = high;
    float rate = APP->engine->getSampleRate();
    if (++s->samples < (int)rate) return;

    unsigned mask = 0;
    for (int c = 0; c < fd::NUM_BANDS; c++)
        if (gates.getVoltage(c) > HIGH) mask |= 1u << c;
    INFO("FD_SELFTEST weft %lld linked=%d tick=%lld highest=%lld gates=%04x rises=%d high_ms=%.2f v1=%.3f v2=%.3f v3=%.3f v15=%.3f v16=%.3f",
         (long long)weft.id, weft.linked ? 1 : 0, (long long)tick, (long long)s->highestTick, mask, s->rises,
         s->rises ? 1000.f * s->highSamples / s->rises / rate : 0.f, values.getVoltage(0), values.getVoltage(1), values.getVoltage(2),
         values.getVoltage(14), values.getVoltage(15));
    int64_t id = s->id;
    *s = WeftStats();
    s->id = id;
}
#endif
