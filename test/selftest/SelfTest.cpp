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
#endif
