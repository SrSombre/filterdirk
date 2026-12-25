// Filterdirk engine: a 16-band spectral filter bank and vocoder.
//
// Plain C++11 with no dependencies, so the same file runs in the Rack plugin,
// in the offline tests (test/) and on hardware. It is single-threaded by
// design: one thread owns an Engine and calls process(). Sharing values with a
// user interface is the host's job (Filterdirk.hpp shows how the plugin does it).
//
// Signal levels: 1.0 is nominal full scale (5 V in Rack). The output stage
// soft-clips towards 2.0.
#pragma once
#include <cmath>
#include <cstdint>

namespace fd {

static const int NUM_BANDS = 16;
static const int NUM_SHAPES = 4;

// ── Design values ─────────────────────────────────────────────────────────────
// Each is held in place by a check in test/engine_test.cpp; the comment says
// what moves when you change it.

// A band is two band-pass stages in series (four poles) and every other band is
// inverted. Together these make the bank sum flat within 2.4 dB at unity gain
// while a neighbouring band sits 12 to 17 dB down. With single-stage bands the
// neighbour is only 7 dB down, too little for a vocoder.
static const float ANALYSIS_Q = 5.f;
static const float SYNTH_Q_MIN = 3.f;      // RES at zero: the flattest sum
static const float SYNTH_Q_RANGE = 16.f;   // RES at full: Q 48, the bands ring
// Two stages in series narrow the band; each is widened by this factor so the
// pair has the Q that was asked for.
static const float TWO_STAGE_Q_FACTOR = 0.644f;
// Narrow bands pass less of a broadband sound. This exponent gives some of the
// level back as RES goes up without letting a sine at a band centre run away.
static const float RES_MAKEUP_EXPONENT = 0.33f;

// The follower output times this is the gain a band gets at FOLLOW 1. Set so
// that music, drums and speech at a normal level come out 2 to 4 dB above the
// input, and a vocoded voice about as loud as the voice itself.
static const float ENVELOPE_MAKEUP = 10.f;
static const float ENVELOPE_GAIN_MAX = 4.f;   // +12 dB ceiling for a followed band

static const float EVEN_FREQ_LOW = 80.f;   // even tuning: equal steps between these
static const float EVEN_FREQ_HIGH = 10240.f;
static const float FIFTHS_FREQ_LOW = 61.7354f;   // fifths tuning: B1, then B E B E ...

static const float GAIN_SLEW_SECONDS = 0.0015f;   // fader and mute moves: no clicks, still snappy
static const float METER_ATTACK_SECONDS = 0.002f;
static const float METER_RELEASE_SECONDS = 0.120f;
static const float CONTROL_RATE_HZ = 3000.f;   // how often slow things are recalculated
static const float NYQUIST_GUARD = 0.45f;      // no filter is tuned above this fraction of the sample rate
static const float INPUT_CEILING = 8.f;        // inputs are clamped to this (40 V): far beyond any real signal
static const float SHIFT_LIMIT_SEMITONES = 48.f;
static const float LFO_RATE_MAX_HZ = 200.f;
static const float DRIVE_MAX = 16.f;
static const float SILENCE = 1e-4f;   // -80 dB: below this a level counts as nothing
static const float PI = 3.14159265358979f;
static const float SQRT2 = 1.41421356f;

enum class Source { External, Noise, Oscillators };
enum class LfoShape { Sine, Triangle, Saw, Square, Random };
// Fifths: band centres on B and E in every octave, 62 Hz to 10.5 kHz, so ringing
// bands, the oscillator bank and a sequencer plucking them are in tune.
// Even: equal steps from 80 Hz to 10 kHz, 0.8 dB flatter, no musical interval.
enum class Tuning { Fifths, Even };

static const int NUM_SOURCES = 3;
static const int NUM_LFO_SHAPES = 5;
static const int NUM_TUNINGS = 2;

// NaN-safe: anything that is not a number comes out as `low`.
inline float clampf(float x, float low, float high) {
    if (!(x >= low)) return low;
    return x > high ? high : x;
}

inline const char* sourceName(Source s) {
    switch (s) {
    case Source::Noise: return "NOISE";
    case Source::Oscillators: return "OSC";
    default: return "EXT";
    }
}

// One cycle of an LFO shape, phase 0..1, output -1..1. `randomFrom` and
// `randomTo` are the two values the Random shape glides between.
inline float lfoValue(LfoShape shape, float phase, float randomFrom = 0.f, float randomTo = 0.f) {
    phase -= std::floor(phase);
    switch (shape) {
    case LfoShape::Triangle: return 1.f - 4.f * std::fabs(phase - 0.5f);
    case LfoShape::Saw: return 2.f * phase - 1.f;
    case LfoShape::Square: return phase < 0.5f ? 1.f : -1.f;
    case LfoShape::Random: return randomFrom + phase * (randomTo - randomFrom);
    default: return std::sin(2.f * PI * phase);
    }
}

// Band centre frequencies for a tuning, before SHIFT.
inline void bandFrequencies(Tuning tuning, float out[NUM_BANDS]) {
    if (tuning == Tuning::Even) {
        float ratio = std::pow(EVEN_FREQ_HIGH / EVEN_FREQ_LOW, 1.f / (NUM_BANDS - 1));
        float f = EVEN_FREQ_LOW;
        for (int b = 0; b < NUM_BANDS; b++) {
            out[b] = f;
            f *= ratio;
        }
        return;
    }
    float f = FIFTHS_FREQ_LOW;
    for (int b = 0; b < NUM_BANDS; b++) {
        out[b] = f;
        f *= std::pow(2.f, ((b % 2 == 0) ? 5.f : 7.f) / 12.f);   // up a fourth, then a fifth
    }
}

// A small, fast pseudo-random generator (xorshift32). Good enough for noise and dice.
struct Xorshift32 {
    uint32_t state = 0x9E3779B9u;
    void seed(uint32_t s) { state = s ? s : 0x9E3779B9u; }
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float bipolar() { return (int32_t)next() * (1.f / 2147483648.f); }
};

// Trapezoidal state variable filter, band-pass output. Stable while its
// frequency is being modulated.
struct StateVariableFilter {
    float ic1 = 0.f, ic2 = 0.f, a1 = 0.f, a2 = 0.f, a3 = 0.f;

    void set(float freq, float damping, float sampleRate) {
        float g = std::tan(PI * clampf(freq, 20.f, sampleRate * NYQUIST_GUARD) / sampleRate);
        a1 = 1.f / (1.f + g * (g + damping));
        a2 = g * a1;
        a3 = g * a2;
    }
    float bandPass(float in) {
        float v3 = in - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return v1;
    }
    void reset() { ic1 = ic2 = 0.f; }
};

// One band: two band-pass stages in series, unity gain at the centre.
struct BandFilter {
    StateVariableFilter first, second;
    float damping = 1.f;

    void set(float freq, float q, float sampleRate) {
        damping = 1.f / (q * TWO_STAGE_Q_FACTOR);
        first.set(freq, damping, sampleRate);
        second.set(freq, damping, sampleRate);
    }
    float process(float in) { return second.bandPass(first.bandPass(in) * damping) * damping; }
    void reset() {
        first.reset();
        second.reset();
    }
};

// A sine oscillator as a rotating vector: two multiplies per sample, no sin().
struct RotatingOscillator {
    float sine = 0.f, cosine = 1.f, stepSin = 0.f, stepCos = 1.f;

    void setFrequency(float freq, float sampleRate) {
        float w = 2.f * PI * freq / sampleRate;
        stepSin = std::sin(w);
        stepCos = std::cos(w);
    }
    float next() {
        float s = sine * stepCos + cosine * stepSin;
        cosine = cosine * stepCos - sine * stepSin;
        sine = s;
        return s;
    }
    // Rounding slowly changes the vector's length; pull it back to 1.
    void renormalise() {
        float correction = 0.5f * (3.f - (sine * sine + cosine * cosine));
        sine *= correction;
        cosine *= correction;
    }
    void reset() {
        sine = 0.f;
        cosine = 1.f;
    }
};

// Everything the host sets. All of it may change between any two samples.
struct Params {
    float scan = 0.5f;        // 0..1  centre of the spectral window
    float width = 1.f;        // 0..1  window width, 1 = all bands open
    float resonance = 0.f;    // 0..1  0 = the flattest sum, 1 = ringing bands
    float shift = 0.f;        // semitones, moves the synthesis bank
    float follow = 0.f;       // 0..1  0 = fixed filter bank, 1 = bands follow the input spectrum
    float smooth = 0.35f;     // 0..1  envelope follower speed, fast to slow
    float morphX = 0.f;       // 0..1  shapes A and C towards B and D
    float morphY = 0.f;       // 0..1  shapes A and B towards C and D
    float lfoRate = 1.f;      // Hz
    float lfoSweep = 0.f;     // 0..1  LFO moves the window
    float lfoWave = 0.f;      // 0..1  LFO ripples the band levels
    float lfoSpread = 0.5f;   // 0..1  phase offset across the bands for the ripple
    LfoShape lfoShape = LfoShape::Sine;
    float drive = 1.f;     // output gain into the soft clipper
    float stereo = 0.5f;   // 0..1  bands 1, 3, 5.. lean left, 2, 4, 6.. lean right
    Source source = Source::External;
    Tuning tuning = Tuning::Fifths;
    float sibilance = 1.f;     // 0..1  noise in the top bands of an external carrier, so s and t survive vocoding
    bool freeze = false;       // hold the band envelopes
    bool hasInput = true;      // something is patched into the input
    bool hasCarrier = false;   // something is patched into the carrier input

    // What satellites do to the bands.
    float bandGain[NUM_BANDS];       // smoothed against clicks: faders, mutes
    float bandEnvelope[NUM_BANDS];   // applied as it is, sample by sample: envelopes with their own edges
    bool hasBandPan = false;         // a satellite places the bands; `stereo` is then ignored
    float bandPan[NUM_BANDS];        // -1 left .. +1 right
    // A band can leave the mix and still be heard on its own (bandOutput), and
    // a signal from outside can take its place: a send and a return per band.
    float bandMix[NUM_BANDS];         // 1 = in the mix, 0 = taken out; smoothed against clicks
    float bandReturnMix[NUM_BANDS];   // 0 = the band itself, 1 = only what came back; smoothed
    float bandReturn[NUM_BANDS];      // what came back, 1.0 = full scale

    Params() {
        for (int b = 0; b < NUM_BANDS; b++) {
            bandGain[b] = bandEnvelope[b] = bandMix[b] = 1.f;
            bandPan[b] = bandReturnMix[b] = bandReturn[b] = 0.f;
        }
    }
};

// `params` and `shapes` are the host's to write. Everything under "Results" and
// "For displays" is the engine's output: read it, do not write it.
class Engine {
public:
    Params params;

    // Four spectral shapes to morph between, 0..1 per band. A band's gain is the square.
    float shapes[NUM_SHAPES][NUM_BANDS];

    // ── Results of process() ─────────────────────────────────────────────────
    float outLeft = 0.f, outRight = 0.f;
    float bandOutput[NUM_BANDS] = {};   // each band after its gain, before the output stage
    float bandLevel[NUM_BANDS] = {};    // smoothed level of each band's output, for meters
    bool lfoCycleStarted = false;       // true for the one sample on which the LFO starts a cycle

    // ── For displays, updated at control rate ────────────────────────────────
    float synthFrequency[NUM_BANDS] = {};   // where each band sits after SHIFT
    float windowGain[NUM_BANDS] = {};       // 0..1, the scanning window
    float morphedShape[NUM_BANDS] = {};     // 0..1, the shape at the current morph position
    float scanPosition = 0.5f;              // SCAN after the LFO

    Engine() {
        resetShapes();
        for (int b = 0; b < NUM_BANDS; b++) windowGain[b] = morphedShape[b] = 1.f;
        bandFrequencies(params.tuning, baseFreq);
        for (int b = 0; b < NUM_BANDS; b++) synthFrequency[b] = baseFreq[b];
        setSampleRate(48000.f);
    }

    void setSampleRate(float newSampleRate) {
        sampleRate = newSampleRate > 1000.f ? newSampleRate : 1000.f;
        gainSlew = onePole(GAIN_SLEW_SECONDS);
        meterAttack = onePole(METER_ATTACK_SECONDS);
        meterRelease = onePole(METER_RELEASE_SECONDS);
        setControlBlock((int)(sampleRate / CONTROL_RATE_HZ + 0.5f));
        // Filter and oscillator states mean nothing at another rate, but a held
        // spectrum does, so that is kept.
        clearFilters();
        tuningStale = synthesisStale = followerStale = true;
        snapGains = true;
    }

    // Samples between recalculations of the slow things. Tests set 1 as the reference.
    void setControlBlock(int samples) {
        controlBlock = samples < 1 ? 1 : samples;
        blockPosition = 0;
    }

    void seedNoise(uint32_t seed) { random.seed(seed); }

    // Silence and a clean slate. Also the way back from a non-finite state.
    void reset() {
        clearFilters();
        for (int b = 0; b < NUM_BANDS; b++) follower[b] = envelope[b] = bandLevel[b] = bandOutput[b] = 0.f;
        outLeft = outRight = 0.f;
        lfoPhase = 0.;
        snapGains = true;
    }

    void resetShapes() {
        for (int b = 0; b < NUM_BANDS; b++) {
            float t = b / (float)(NUM_BANDS - 1);
            shapes[0][b] = 1.f;                                  // A: flat
            shapes[1][b] = clampf(1.15f - 1.3f * t, 0.f, 1.f);   // B: lows
            shapes[2][b] = clampf(1.3f * t - 0.15f, 0.f, 1.f);   // C: highs
            shapes[3][b] = (b % 2 == 0) ? 1.f : 0.12f;           // D: comb
        }
    }

    // Stores the current input spectrum in a shape, with the loudest band at full.
    void captureShape(int shape) {
        if (shape < 0 || shape >= NUM_SHAPES) return;
        float loudest = 0.f;
        for (int b = 0; b < NUM_BANDS; b++) loudest = envelope[b] > loudest ? envelope[b] : loudest;
        if (!(loudest > SILENCE)) return;   // silence, or not a number: keep the old shape
        for (int b = 0; b < NUM_BANDS; b++) shapes[shape][b] = std::sqrt(clampf(envelope[b] / loudest, 0.f, 1.f));
    }

    // Restarts the LFO cycle, for clock sync. A clock and the LFO it drives never
    // agree to the sample: when the LFO has only just started a cycle by itself,
    // that cycle is the one the clock means, and it is not started twice.
    void restartLfo() {
        const float justStarted = 0.05f;   // of a cycle
        lfoRestarted = lfoPhase > justStarted;
        lfoPhase = 0.;
    }

    // The follower level of a band, scaled so that 1.0 is "open": the gain that
    // band gets at FOLLOW 1.
    float bandEnvelopeLevel(int b) const { return envelope[b] * ENVELOPE_MAKEUP; }

    float baseFrequency(int b) const { return baseFreq[b]; }

    void process(float input, float carrierInput) {
        if (blockPosition == 0) updateControls();
        if (++blockPosition >= controlBlock) blockPosition = 0;

        float in = sanitise(input);
        float carrier = sanitise(nextCarrier(in, carrierInput));
        float listenTo = params.hasInput ? in : carrier;   // what the envelopes follow
        advanceLfo();

        float hiss = sibilanceLevel > 0.f ? random.bipolar() * sibilanceLevel : 0.f;
        float sumLeft = 0.f, sumRight = 0.f;

        for (int b = 0; b < NUM_BANDS; b++) {
            float heard = std::fabs(analysis[b].process(listenTo)) * analysisEdge[b];
            follower[b] += (heard > follower[b] ? followAttack[b] : followRelease[b]) * (heard - follower[b]);
            if (!params.freeze) envelope[b] = follower[b];

            gain[b] += gainSlew * (gainTarget[b] - gain[b]);
            panLeft[b] += gainSlew * (panLeftTarget[b] - panLeft[b]);
            panRight[b] += gainSlew * (panRightTarget[b] - panRight[b]);

            float out = synthesis[b].process(carrier + hiss * sibilanceBand[b]) * resonanceMakeup * gain[b] *
                        clampf(params.bandEnvelope[b], 0.f, ENVELOPE_GAIN_MAX);
            if (b & 1) out = -out;   // every other band inverted: this is what makes the sum flat
            bandOutput[b] = out;

            float magnitude = std::fabs(out);
            bandLevel[b] += (magnitude > bandLevel[b] ? meterAttack : meterRelease) * (magnitude - bandLevel[b]);

            // Into the mix goes the band, or what came back for it, unless it was taken out.
            mix[b] += gainSlew * (clampf(params.bandMix[b], 0.f, 1.f) - mix[b]);
            returnMix[b] += gainSlew * (clampf(params.bandReturnMix[b], 0.f, 1.f) - returnMix[b]);
            float mixed = (out + returnMix[b] * (sanitise(params.bandReturn[b]) - out)) * mix[b];
            sumLeft += mixed * panLeft[b];
            sumRight += mixed * panRight[b];
        }

        // Unity gain for normal levels, rounding off towards 2.0 (10 V).
        float drive = clampf(params.drive, 0.f, DRIVE_MAX);
        outLeft = 2.f * std::tanh(sumLeft * drive * 0.5f);
        outRight = 2.f * std::tanh(sumRight * drive * 0.5f);
    }

private:
    // ── state ────────────────────────────────────────────────────────────────
    BandFilter analysis[NUM_BANDS], synthesis[NUM_BANDS];
    RotatingOscillator oscillator[NUM_BANDS];
    Xorshift32 random;
    float follower[NUM_BANDS] = {};   // running envelope of each analysis band
    float envelope[NUM_BANDS] = {};   // the same, or held while frozen
    float gain[NUM_BANDS], gainTarget[NUM_BANDS];
    float panLeft[NUM_BANDS], panRight[NUM_BANDS], panLeftTarget[NUM_BANDS], panRightTarget[NUM_BANDS];
    float mix[NUM_BANDS], returnMix[NUM_BANDS];
    // Double precision: at the slowest rates one sample is too small a step for a float to count.
    double lfoPhase = 0., lfoStep = 0.;
    float randomFrom = 0.f, randomTo = 0.f;
    bool lfoRestarted = false;

    // ── derived at control rate ──────────────────────────────────────────────
    float baseFreq[NUM_BANDS] = {};
    float spacingCorrection[NUM_BANDS] = {};   // Q correction so unequal gaps still sum flat
    float sibilanceBand[NUM_BANDS] = {};       // how much of the sibilance noise each band takes
    float analysisEdge[NUM_BANDS] = {};        // 0 for a band the sample rate cannot hold
    float synthesisEdge[NUM_BANDS] = {};
    float followAttack[NUM_BANDS] = {}, followRelease[NUM_BANDS] = {};
    float resonanceMakeup = 1.f;
    float sibilanceLevel = 0.f;
    float gainSlew = 0.01f, meterAttack = 0.01f, meterRelease = 0.001f;
    float sampleRate = 48000.f;
    int controlBlock = 16, blockPosition = 0;

    // What the derived values above were last calculated from, and whether they
    // have to be calculated again whatever the knobs say.
    float seenResonance = 0.f, seenShift = 0.f, seenSmooth = 0.f;
    Tuning seenTuning = Tuning::Fifths;
    bool tuningStale = true, synthesisStale = true, followerStale = true;
    bool snapGains = true;   // jump to the targets instead of gliding, after a reset

    void clearFilters() {
        for (int b = 0; b < NUM_BANDS; b++) {
            analysis[b].reset();
            synthesis[b].reset();
            oscillator[b].reset();
        }
        blockPosition = 0;
    }

    float onePole(float seconds) const { return 1.f - std::exp(-1.f / (seconds * sampleRate)); }

    static float sanitise(float x) { return std::isfinite(x) ? clampf(x, -INPUT_CEILING, INPUT_CEILING) : 0.f; }

    // 1 inside the range a filter can be tuned to, fading to 0 at its edges.
    float edgeFade(float freq) const {
        const float fadeOver = 0.11f;                   // the top 11% below the highest usable frequency
        const float lowest = 20.f, lowestFull = 25.f;   // Hz
        float top = sampleRate * NYQUIST_GUARD;
        if (freq > top * (1.f - fadeOver)) return clampf((top - freq) / (top * fadeOver), 0.f, 1.f);
        if (freq < lowestFull) return clampf((freq - lowest) / (lowestFull - lowest), 0.f, 1.f);
        return 1.f;
    }

    void updateControls() {
        if (tuningStale || params.tuning != seenTuning) updateTuning();
        if (synthesisStale || params.resonance != seenResonance || params.shift != seenShift) updateSynthesisBank();
        if (followerStale || params.smooth != seenSmooth) updateFollowerTimes();
        // Rounding slowly changes the length of the oscillators' vectors. Left
        // alone for an hour they drift tens of decibels apart, so pull them back
        // on every block, not only when their frequency changes.
        if (params.source == Source::Oscillators)
            for (int b = 0; b < NUM_BANDS; b++) oscillator[b].renormalise();
        lfoStep = (double)clampf(params.lfoRate, 0.f, LFO_RATE_MAX_HZ) / sampleRate;
        updateBandTargets();
        if (snapGains) {
            for (int b = 0; b < NUM_BANDS; b++) {
                gain[b] = gainTarget[b];
                panLeft[b] = panLeftTarget[b];
                panRight[b] = panRightTarget[b];
                mix[b] = clampf(params.bandMix[b], 0.f, 1.f);
                returnMix[b] = clampf(params.bandReturnMix[b], 0.f, 1.f);
            }
            snapGains = false;
        }
    }

    void updateTuning() {
        seenTuning = params.tuning;
        tuningStale = false;
        bandFrequencies(params.tuning, baseFreq);
        const float evenStep = std::log2(EVEN_FREQ_HIGH / EVEN_FREQ_LOW) / (NUM_BANDS - 1);
        for (int b = 0; b < NUM_BANDS; b++) {
            float below = std::log2(baseFreq[b > 0 ? b : 1] / baseFreq[b > 0 ? b - 1 : 0]);
            float above = b < NUM_BANDS - 1 ? std::log2(baseFreq[b + 1] / baseFreq[b]) : below;
            spacingCorrection[b] = evenStep / (0.5f * (below + above));
            // Sibilance noise goes to the bands from 2.5 kHz up, fully from 5 kHz.
            sibilanceBand[b] = clampf(std::log2(baseFreq[b] / 2500.f), 0.f, 1.f);
            analysis[b].set(baseFreq[b], ANALYSIS_Q * spacingCorrection[b], sampleRate);
            analysisEdge[b] = edgeFade(baseFreq[b]);
        }
        synthesisStale = followerStale = true;   // both depend on the band frequencies
    }

    void updateSynthesisBank() {
        seenResonance = params.resonance;
        seenShift = params.shift;
        synthesisStale = false;
        float q = SYNTH_Q_MIN * std::pow(SYNTH_Q_RANGE, clampf(params.resonance, 0.f, 1.f));
        resonanceMakeup = std::pow(q / SYNTH_Q_MIN, RES_MAKEUP_EXPONENT);
        float transpose = std::pow(2.f, clampf(params.shift, -SHIFT_LIMIT_SEMITONES, SHIFT_LIMIT_SEMITONES) / 12.f);
        for (int b = 0; b < NUM_BANDS; b++) {
            float freq = baseFreq[b] * transpose;
            synthFrequency[b] = freq;
            synthesisEdge[b] = edgeFade(freq);
            synthesis[b].set(freq, q * spacingCorrection[b], sampleRate);
            oscillator[b].setFrequency(clampf(freq, 20.f, sampleRate * NYQUIST_GUARD), sampleRate);
        }
    }

    void updateFollowerTimes() {
        seenSmooth = params.smooth;
        followerStale = false;
        float s = clampf(params.smooth, 0.f, 1.f);
        float attackMs = 0.5f * std::pow(60.f, s);    // 0.5 to 30 ms
        float releaseMs = 8.f * std::pow(250.f, s);   // 8 ms to 2 s
        for (int b = 0; b < NUM_BANDS; b++) {
            // Low bands need more time, or the envelope rides the waveform itself:
            // at least a quarter of a cycle to rise and two cycles to fall.
            float cycleMs = 1000.f / baseFreq[b];
            float attack = std::fmax(attackMs, 0.25f * cycleMs);
            float release = std::fmax(releaseMs, 2.f * cycleMs);
            followAttack[b] = onePole(attack * 0.001f);
            followRelease[b] = onePole(release * 0.001f);
        }
    }

    // The scanning window: a bell over the bands. Near full width it blends into
    // "everything open", so the last part of the knob has no edge.
    void updateWindow() {
        const float narrowest = 0.6f;   // in bands: below this the level dips between bands
        const float openFrom = 0.85f;   // of the knob: from here the bell fades into "all open"
        float lfoNow = lfoValue(params.lfoShape, (float)lfoPhase, randomFrom, randomTo);
        scanPosition = clampf(params.scan + lfoNow * clampf(params.lfoSweep, 0.f, 1.f) * 0.5f, 0.f, 1.f);

        float width = clampf(params.width, 0.f, 1.f);
        float sigma = narrowest * std::pow(NUM_BANDS / narrowest, width);
        float bell = 1.f / (2.f * sigma * sigma);
        float allOpen = clampf((width - openFrom) / (1.f - openFrom), 0.f, 1.f);
        allOpen = allOpen * allOpen * (3.f - 2.f * allOpen);
        float centre = scanPosition * (NUM_BANDS - 1);
        for (int b = 0; b < NUM_BANDS; b++) {
            float distance = b - centre;
            float window = std::exp(-distance * distance * bell);
            windowGain[b] = window + (1.f - window) * allOpen;
        }
    }

    // The four shapes mixed at the morph position: A top left, D bottom right.
    void updateMorph() {
        float x = clampf(params.morphX, 0.f, 1.f), y = clampf(params.morphY, 0.f, 1.f);
        for (int b = 0; b < NUM_BANDS; b++) {
            float mixed =
                shapes[0][b] * (1.f - x) * (1.f - y) + shapes[1][b] * x * (1.f - y) + shapes[2][b] * (1.f - x) * y + shapes[3][b] * x * y;
            morphedShape[b] = clampf(mixed, 0.f, 1.f);
        }
    }

    // Constant-power pan. On its own the core leans bands 1, 3, 5.. left and
    // 2, 4, 6.. right by STEREO; a pan satellite places each band instead.
    void updatePan() {
        float spread = clampf(params.stereo, 0.f, 1.f);
        for (int b = 0; b < NUM_BANDS; b++) {
            float pan =
                params.hasBandPan ? 0.5f + 0.5f * clampf(params.bandPan[b], -1.f, 1.f) : 0.5f + ((b % 2 == 0) ? -0.5f : 0.5f) * spread;
            panLeftTarget[b] = SQRT2 * std::cos(pan * PI * 0.5f);
            panRightTarget[b] = SQRT2 * std::sin(pan * PI * 0.5f);
        }
    }

    // The gain of every band from all that acts on it: shape, window, LFO,
    // satellites and the follower.
    void updateBandTargets() {
        updateWindow();
        updateMorph();
        updatePan();

        float wave = clampf(params.lfoWave, 0.f, 1.f);
        // Without an input there is nothing to follow, unless a spectrum is held.
        float follow = (params.hasInput || params.freeze) ? clampf(params.follow, 0.f, 1.f) : 0.f;
        // Sibilance only while vocoding an external carrier, and in step with
        // FOLLOW, so a plain filter bank never gets noise added.
        const float sibilanceFullLevel = 0.32f;   // measured: s and t as strong as in the voice
        sibilanceLevel = (params.hasCarrier && params.hasInput) ? follow * clampf(params.sibilance, 0.f, 1.f) * sibilanceFullLevel : 0.f;

        for (int b = 0; b < NUM_BANDS; b++) {
            float target = morphedShape[b] * morphedShape[b] * windowGain[b] * synthesisEdge[b];
            if (wave > 0.f) {
                float ripple = lfoValue(params.lfoShape, (float)lfoPhase + params.lfoSpread * b / (float)NUM_BANDS, randomFrom, randomTo);
                target *= 1.f - wave * (0.5f - 0.5f * ripple);
            }
            target *= clampf(params.bandGain[b], 0.f, ENVELOPE_GAIN_MAX);

            // FOLLOW blends in decibels from unity to the band's own envelope.
            if (follow > 0.f) {
                float followed = clampf(bandEnvelopeLevel(b), SILENCE, ENVELOPE_GAIN_MAX);
                target *= follow >= 1.f ? followed : std::pow(followed, follow);
            }
            gainTarget[b] = target;
        }
    }

    // What gets filtered: the carrier input, an internal source, or the input itself.
    float nextCarrier(float input, float carrierInput) {
        if (params.hasCarrier) return carrierInput;
        if (params.source == Source::Noise) return random.bipolar();
        if (params.source == Source::Oscillators) {
            const float levelPerOscillator = 0.18f;   // sixteen of them peak just under the clipper
            float sum = 0.f;
            for (int b = 0; b < NUM_BANDS; b++) sum += oscillator[b].next() * synthesisEdge[b];
            return sum * levelPerOscillator;
        }
        return params.hasInput ? input : 0.f;
    }

    void advanceLfo() {
        lfoCycleStarted = lfoRestarted;
        lfoRestarted = false;
        lfoPhase += lfoStep;
        if (lfoPhase >= 1.) {
            lfoPhase -= std::floor(lfoPhase);
            lfoCycleStarted = true;
        }
        if (lfoCycleStarted) {
            randomFrom = randomTo;
            randomTo = random.bipolar();
        }
    }
};

}   // namespace fd
