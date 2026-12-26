// Offline unit tests for everything under src/dsp. Build and run with `make test`.
// They measure rather than listen, need no Rack, and print the measured value
// next to every check so a failure says how far off it is.
#include "../src/dsp/BandGates.hpp"
#include "../src/dsp/BandModulator.hpp"
#include "../src/dsp/BandSequencer.hpp"
#include "../src/dsp/FilterBankEngine.hpp"
#include "../src/dsp/ModuloPattern.hpp"
#include "../src/dsp/PanPattern.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <vector>

using namespace fd;

namespace {

const float SAMPLE_RATE = 48000.f;
int failures = 0;

void check(bool ok, const char* format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", text);
    if (!ok) failures++;
}
void section(const char* title) { std::printf("%s\n", title); }
float decibels(double ratio) { return (float)(20. * std::log10(ratio < 1e-12 ? 1e-12 : ratio)); }

// ── signals ───────────────────────────────────────────────────────────────────
struct PinkNoise {
    Xorshift32 random;
    float b0 = 0, b1 = 0, b2 = 0;
    float next() {   // about -17 dB rms
        float white = random.bipolar();
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        return (b0 + b1 + b2 + white * 0.1848f) * 0.08f;
    }
};

struct Levels {
    double left = 0, right = 0, input = 0;
    float peak = 0;
    int count = 0;
    float leftDb() const { return decibels(std::sqrt(left / count)); }
    float rightDb() const { return decibels(std::sqrt(right / count)); }
    float gainDb() const { return decibels(std::sqrt(0.5 * (left + right) / input)); }
};

// Runs `seconds` of a signal through the engine and measures after a settling time.
template <class Signal>
Levels run(Engine& engine, float seconds, Signal signal, float sampleRate = SAMPLE_RATE) {
    Levels levels;
    int total = (int)(seconds * sampleRate), settle = total / 4;
    for (int i = 0; i < total; i++) {
        float x = signal(i);
        engine.process(x, 0.f);
        if (i < settle) continue;
        levels.left += (double)engine.outLeft * engine.outLeft;
        levels.right += (double)engine.outRight * engine.outRight;
        levels.input += (double)x * x;
        levels.peak = std::fmax(levels.peak, std::fmax(std::fabs(engine.outLeft), std::fabs(engine.outRight)));
        levels.count++;
    }
    return levels;
}

// Gain of the bank for a sine, summed to mono, in dB.
float sineGain(Engine& engine, float freq, float sampleRate = SAMPLE_RATE) {
    engine.reset();
    Levels levels = run(engine, 0.4f, [&](int i) { return 0.1f * std::sin(2.f * PI * freq * i / sampleRate); }, sampleRate);
    return levels.gainDb();
}

struct Range {
    float low = 1e9f, high = -1e9f;
    void add(float v) {
        low = std::fmin(low, v);
        high = std::fmax(high, v);
    }
    float span() const { return high - low; }
};

// ── the filter bank ───────────────────────────────────────────────────────────
void testFlatSum() {
    section("Filter bank: all bands open add up to the input (mono sum)");
    for (Tuning tuning : {Tuning::Fifths, Tuning::Even}) {
        Engine engine;
        engine.params.tuning = tuning;
        engine.params.stereo = 0.f;
        engine.process(0.f, 0.f);
        // Between the second and second-to-last band: the outer two have no neighbour on one side.
        float from = engine.baseFrequency(1), to = engine.baseFrequency(NUM_BANDS - 2);
        Range gain;
        for (int i = 0; i <= 60; i++) gain.add(sineGain(engine, from * std::pow(to / from, i / 60.f)));
        check(gain.span() < 3.f && gain.low > -2.f && gain.high < 2.f, "%s tuning: within 3 dB and around unity (%+.1f to %+.1f dB)",
              tuning == Tuning::Even ? "even" : "fifths", gain.low, gain.high);
    }
}

void testTuning() {
    section("Tuning");
    float freq[NUM_BANDS];
    bandFrequencies(Tuning::Fifths, freq);
    float worstCents = 0.f;
    for (int b = 0; b < NUM_BANDS; b++) {
        float semitonesFromE = 12.f * std::log2(freq[b] / 82.4069f);
        float toE = std::fabs(semitonesFromE - 12.f * std::round(semitonesFromE / 12.f));
        float toB = std::fabs(semitonesFromE - 7.f - 12.f * std::round((semitonesFromE - 7.f) / 12.f));
        worstCents = std::fmax(worstCents, std::fmin(toE, toB) * 100.f);
    }
    check(worstCents < 1.f, "fifths: every band is an E or a B (furthest %.2f cents)", worstCents);
    check(std::fabs(freq[0] - 61.74f) < 0.1f && std::fabs(freq[NUM_BANDS - 1] - 10548.f) < 2.f, "fifths: 62 Hz to 10.5 kHz (%.1f to %.0f)",
          freq[0], freq[NUM_BANDS - 1]);
    bandFrequencies(Tuning::Even, freq);
    check(std::fabs(freq[0] - 80.f) < 0.1f && std::fabs(freq[NUM_BANDS - 1] - 10240.f) < 2.f, "even: 80 Hz to 10.2 kHz (%.1f to %.0f)",
          freq[0], freq[NUM_BANDS - 1]);

    // SHIFT moves the synthesis bank by exact semitones. Checked on the oscillator
    // bank: with only band 9 open, count the cycles of what comes out.
    Engine engine;
    engine.params.source = Source::Oscillators;
    engine.params.hasInput = false;
    engine.params.shift = 7.f;
    for (int s = 0; s < NUM_SHAPES; s++)
        for (int b = 0; b < NUM_BANDS; b++) engine.shapes[s][b] = b == 8 ? 1.f : 0.f;
    int crossings = 0;
    float previous = 0.f;
    const int seconds = 2;
    for (int i = 0; i < (int)SAMPLE_RATE * (seconds + 1); i++) {
        engine.process(0.f, 0.f);
        if (i >= (int)SAMPLE_RATE && previous <= 0.f && engine.outLeft > 0.f) crossings++;
        previous = engine.outLeft;
    }
    float measured = crossings / (float)seconds, expected = engine.baseFrequency(8) * std::pow(2.f, 7.f / 12.f);
    check(std::fabs(measured / expected - 1.f) < 0.003f, "SHIFT +7 semitones: band 9 sounds at %.1f Hz (expected %.1f)", measured,
          expected);
}

void testIsolation() {
    section("Band isolation: a sine on band 9");
    Engine engine;
    engine.params.stereo = 0.f;
    engine.process(0.f, 0.f);
    float freq = engine.baseFrequency(8);
    run(engine, 1.f, [&](int i) { return 0.25f * std::sin(2.f * PI * freq * i / SAMPLE_RATE); });
    float heardBelow = decibels(engine.bandEnvelopeLevel(7) / engine.bandEnvelopeLevel(8));
    float heardAbove = decibels(engine.bandEnvelopeLevel(9) / engine.bandEnvelopeLevel(8));
    float heardNext = decibels(engine.bandEnvelopeLevel(10) / engine.bandEnvelopeLevel(8));
    check(heardBelow < -10.f && heardAbove < -10.f && heardNext < -22.f,
          "what the followers hear: neighbours %+.0f and %+.0f dB, next %+.0f dB", heardBelow, heardAbove, heardNext);
    float outBelow = decibels(engine.bandLevel[7] / engine.bandLevel[8]);
    float outAbove = decibels(engine.bandLevel[9] / engine.bandLevel[8]);
    check(outBelow < -6.f && outAbove < -6.f, "what the bands put out at RES 0: neighbours %+.0f and %+.0f dB", outBelow, outAbove);
}

void testResonanceLevel() {
    section("RES: the level of a broadband sound stays in the same region");
    Range level;
    for (float resonance : {0.f, 0.15f, 0.3f, 0.5f, 0.75f, 1.f}) {
        Engine engine;
        engine.params.resonance = resonance;
        Xorshift32 random;
        level.add(run(engine, 3.f, [&](int) { return random.bipolar() * 0.2f; }).gainDb());
    }
    check(level.span() < 6.f, "white noise over the whole RES range: %+.1f to %+.1f dB", level.low, level.high);
}

// ── follow, vocoding ──────────────────────────────────────────────────────────
void testFollow() {
    section("FOLLOW");
    float gain[3];
    const float amounts[3] = {0.f, 0.5f, 1.f};
    for (int i = 0; i < 3; i++) {
        Engine engine;
        engine.params.follow = amounts[i];
        PinkNoise pink;
        gain[i] = run(engine, 3.f, [&](int) { return pink.next(); }).gainDb();
    }
    check(std::fabs(gain[0]) < 3.f, "at 0 the bank is at unity on pink noise (%+.1f dB)", gain[0]);
    // Following a signal with itself is an expander, so the level depends on the
    // input. Steady noise is the quiet extreme; music, drums and speech come out
    // 2 to 4 dB above the input (measured on recordings while the makeup gain was set).
    check(gain[1] > -9.f && gain[1] < 3.f && gain[2] > -13.f && gain[2] < 3.f,
          "at 0.5 and 1 steady pink noise stays in range (%+.1f, %+.1f dB)", gain[1], gain[2]);

    Engine frozen;
    Xorshift32 random;
    for (int i = 0; i < 24000; i++) frozen.process(random.bipolar() * 0.3f, 0.f);
    frozen.params.freeze = true;
    float held[NUM_BANDS];
    for (int b = 0; b < NUM_BANDS; b++) held[b] = frozen.bandEnvelopeLevel(b);
    for (int i = 0; i < 24000; i++) frozen.process(0.f, 0.f);
    bool same = held[5] > 0.f;
    for (int b = 0; b < NUM_BANDS; b++) same = same && frozen.bandEnvelopeLevel(b) == held[b];
    check(same, "freeze holds the spectrum while the input goes silent");

    frozen.captureShape(1);
    float loudest = 0.f;
    bool inRange = true;
    for (int b = 0; b < NUM_BANDS; b++) {
        inRange = inRange && frozen.shapes[1][b] >= 0.f && frozen.shapes[1][b] <= 1.f;
        loudest = std::fmax(loudest, frozen.shapes[1][b]);
    }
    check(inRange && loudest == 1.f, "a captured shape runs from 0 to exactly 1");
}

void testSibilance() {
    section("Vocoder sibilance");
    Engine off, on;
    off.params.sibilance = 0.f;
    on.params.sibilance = 1.f;
    Xorshift32 random;
    bool identical = true;
    for (int i = 0; i < 24000; i++) {   // plain filter bank
        float x = random.bipolar() * 0.2f;
        off.process(x, 0.f);
        on.process(x, 0.f);
        identical = identical && off.outLeft == on.outLeft;
    }
    off.params.hasCarrier = on.params.hasCarrier = true;   // carrier patched, FOLLOW still 0
    for (int i = 0; i < 24000; i++) {
        float x = random.bipolar() * 0.2f;
        off.process(x, x);
        on.process(x, x);
        identical = identical && off.outLeft == on.outLeft;
    }
    check(identical, "adds nothing to a plain filter bank, with or without a carrier patched");

    off.params.follow = on.params.follow = 1.f;
    bool differs = false;
    for (int i = 0; i < 24000; i++) {
        float x = random.bipolar() * 0.2f;
        off.process(x, 0.1f);
        on.process(x, 0.1f);
        differs = differs || off.outLeft != on.outLeft;
    }
    check(differs, "is active while a carrier is vocoded");
}

// ── the vocoder, on a synthetic voice ─────────────────────────────────────────
// A voice reduced to what a vocoder has to cope with: vowels with moving
// formants, hissing sibilants and short silences. Made here, so anyone can
// repeat the measurement.
struct SyntheticVoice {
    enum class Sound { Vowel, Sibilant, Silence };
    Sound sound = Sound::Silence;

    float next() {
        static const float SECONDS[3] = {0.18f, 0.09f, 0.05f};   // vowel, sibilant, silence
        static const float FORMANTS[4][3] = {{800, 1200, 2500}, {300, 2300, 3000}, {350, 800, 2300}, {500, 1900, 2600}};
        if (--samplesLeft <= 0) {
            sound = (Sound)(((int)sound + 1) % 3);
            samplesLeft = (int)(SECONDS[(int)sound] * SAMPLE_RATE);
            if (sound == Sound::Vowel) {
                vowel = (vowel + 1) % 4;
                for (int f = 0; f < 3; f++) formant[f].set(FORMANTS[vowel][f], 8.f, SAMPLE_RATE);
            }
        }
        if (sound == Sound::Silence) return 0.f;
        if (sound == Sound::Sibilant) return hiss.process(random.bipolar()) * 0.5f;
        pitchPhase += 120.f / SAMPLE_RATE;
        if (pitchPhase >= 1.f) pitchPhase -= 1.f;
        float pulse = 2.f * pitchPhase - 1.f;
        return (formant[0].process(pulse) + formant[1].process(pulse) * 0.7f + formant[2].process(pulse) * 0.5f) * 1.5f;
    }

    SyntheticVoice() { hiss.set(6500.f, 1.5f, SAMPLE_RATE); }

private:
    BandFilter formant[3], hiss;
    Xorshift32 random;
    float pitchPhase = 0.f;
    int samplesLeft = 0, vowel = 0;
};

// Three detuned pairs of saws: a carrier with plenty of harmonics and little treble.
struct SawChord {
    double phase[6] = {};
    float next() {
        static const double FREQ[6] = {110, 110.4, 164.8, 220.3, 277.2, 329.9};
        float sum = 0.f;
        for (int i = 0; i < 6; i++) {
            phase[i] += FREQ[i] / SAMPLE_RATE;
            if (phase[i] >= 1.) phase[i] -= 1.;
            sum += (float)(2. * phase[i] - 1.);
        }
        return sum * 0.12f;
    }
};

struct VocoderRun {
    float meanCorrelation = 0.f;   // does each band of the output rise and fall with the same band of the voice?
    float sibilantsDb = 0.f;       // treble during sibilants, relative to the mids during vowels
};

VocoderRun vocode(float sibilance, bool throughVocoder) {
    const int MID_FROM = 5, MID_TO = 10, TOP_FROM = 12;   // bands that carry vowels, and bands that carry sibilants
    const int FRAME = 240;                                // 5 ms
    Engine vocoder, hearsVoice, hearsOutput;
    vocoder.params.hasCarrier = true;
    vocoder.params.follow = 1.f;
    vocoder.params.sibilance = sibilance;
    hearsVoice.params.smooth = hearsOutput.params.smooth = 0.5f;
    SyntheticVoice voice;
    SawChord chord;

    std::vector<float> a[NUM_BANDS], b[NUM_BANDS];
    double top = 0., mid = 0.;
    int topFrames = 0, midFrames = 0;
    for (int i = 0; i < (int)SAMPLE_RATE * 8; i++) {
        float spoken = voice.next();
        vocoder.process(spoken, chord.next());
        float out = throughVocoder ? 0.5f * (vocoder.outLeft + vocoder.outRight) : spoken;
        hearsVoice.process(spoken, 0.f);
        hearsOutput.process(out, 0.f);
        if (i % FRAME || i < (int)SAMPLE_RATE) continue;
        float topNow = 0.f, midNow = 0.f;
        for (int band = 0; band < NUM_BANDS; band++) {
            a[band].push_back(hearsVoice.bandEnvelopeLevel(band));
            b[band].push_back(hearsOutput.bandEnvelopeLevel(band));
            if (band >= TOP_FROM) topNow += hearsOutput.bandEnvelopeLevel(band);
            if (band >= MID_FROM && band < MID_TO) midNow += hearsOutput.bandEnvelopeLevel(band);
        }
        if (voice.sound == SyntheticVoice::Sound::Sibilant) {
            top += topNow;
            topFrames++;
        }
        if (voice.sound == SyntheticVoice::Sound::Vowel) {
            mid += midNow;
            midFrames++;
        }
    }

    VocoderRun result;
    result.sibilantsDb = decibels((top / topFrames) / (mid / midFrames));
    int counted = 0;
    for (int band = MID_FROM - 2; band < NUM_BANDS; band++) {   // from 247 Hz: below that this voice has nothing
        double meanA = 0, meanB = 0, cross = 0, powerA = 0, powerB = 0;
        size_t n = a[band].size();
        for (size_t i = 0; i < n; i++) {
            meanA += a[band][i];
            meanB += b[band][i];
        }
        meanA /= n;
        meanB /= n;
        for (size_t i = 0; i < n; i++) {
            cross += (a[band][i] - meanA) * (b[band][i] - meanB);
            powerA += (a[band][i] - meanA) * (a[band][i] - meanA);
            powerB += (b[band][i] - meanB) * (b[band][i] - meanB);
        }
        result.meanCorrelation += (float)(cross / std::sqrt(powerA * powerB + 1e-30));
        counted++;
    }
    result.meanCorrelation /= counted;
    return result;
}

void testVocoder() {
    section("Vocoder, a synthetic voice on a saw chord");
    VocoderRun voice = vocode(1.f, false), with = vocode(1.f, true), without = vocode(0.f, true);
    check(with.meanCorrelation > 0.75f, "every band of the output follows the same band of the voice (mean correlation %.2f)",
          with.meanCorrelation);
    check(without.sibilantsDb < voice.sibilantsDb - 6.f, "without the sibilance helper, s sounds come out %.1f dB weaker than in the voice",
          voice.sibilantsDb - without.sibilantsDb);
    check(std::fabs(with.sibilantsDb - voice.sibilantsDb) < 4.f, "with it, they are within %.1f dB of the voice",
          std::fabs(with.sibilantsDb - voice.sibilantsDb));
}

// Time for a band to go from 10% to 90% open on steady noise, in milliseconds.
float openingTime(bool throughEnvelope) {
    Engine gated, open;
    gated.params.source = open.params.source = Source::Noise;
    gated.params.hasInput = open.params.hasInput = false;
    float* path = throughEnvelope ? gated.params.bandEnvelope : gated.params.bandGain;
    for (int b = 0; b < NUM_BANDS; b++) path[b] = 0.f;

    const int START = 24000, RAMP = 24, WINDOW = 6;   // open over 0.5 ms, the fastest attack; measure in 0.125 ms steps
    double powerGated = 0, powerOpen = 0;
    int at10 = -1, at90 = -1;
    for (int i = 0; i < START + 2400; i++) {
        if (i >= START)
            for (int b = 0; b < NUM_BANDS; b++) path[b] = clampf((i - START) / (float)RAMP, 0.f, 1.f);
        gated.process(0.f, 0.f);
        open.process(0.f, 0.f);
        powerGated += gated.outLeft * gated.outLeft;
        powerOpen += open.outLeft * open.outLeft;
        if (i % WINDOW != WINDOW - 1) continue;
        float ratio = (float)std::sqrt(powerGated / (powerOpen + 1e-20));
        powerGated = powerOpen = 0;
        if (i < START) continue;
        if (at10 < 0 && ratio >= 0.1f) at10 = i;
        if (at90 < 0 && ratio >= 0.9f) at90 = i;
    }
    return (at90 - at10) / SAMPLE_RATE * 1000.f;
}

// ── satellites ────────────────────────────────────────────────────────────────
void testSatellitePaths() {
    section("What satellites do to the bands");
    Engine engine;
    engine.params.source = Source::Noise;
    engine.params.hasInput = false;
    for (int i = 0; i < 4800; i++) engine.process(0.f, 0.f);
    for (int b = 0; b < NUM_BANDS; b++) engine.params.bandEnvelope[b] = 0.f;
    engine.process(0.f, 0.f);
    check(engine.outLeft == 0.f && engine.outRight == 0.f, "an envelope acts on the very next sample");

    Engine faded;
    faded.params.source = Source::Noise;
    faded.params.hasInput = false;
    for (int i = 0; i < 4800; i++) faded.process(0.f, 0.f);
    for (int b = 0; b < NUM_BANDS; b++) faded.params.bandGain[b] = 0.f;
    faded.process(0.f, 0.f);
    bool stillSounding = faded.outLeft != 0.f;
    for (int i = 0; i < 4800; i++) faded.process(0.f, 0.f);
    check(stillSounding && std::fabs(faded.outLeft) < 1e-4f, "a gain is smoothed: not silent at once, silent 100 ms later");

    float pluck = openingTime(true), fade = openingTime(false);
    check(pluck < 1.f && fade > 2.f, "a 0.5 ms envelope opens a band in %.2f ms; the same ramp as a gain takes %.2f ms", pluck, fade);

    struct Case {
        float pan;
        bool placed;
        float stereo;
    };
    auto measure = [](Case c) {
        Engine e;
        e.params.stereo = c.stereo;
        e.params.hasBandPan = c.placed;
        for (int b = 0; b < NUM_BANDS; b++) e.params.bandPan[b] = c.pan;
        Xorshift32 random;
        return run(e, 1.f, [&](int) { return random.bipolar() * 0.2f; });
    };
    Levels left = measure({-1.f, true, 0.5f}), right = measure({1.f, true, 0.5f}), centre = measure({0.f, true, 1.f});
    check(left.rightDb() < left.leftDb() - 60.f, "all bands hard left: right channel %.0f dB below left", left.leftDb() - left.rightDb());
    check(right.leftDb() < right.rightDb() - 60.f, "all bands hard right: left channel %.0f dB below right",
          right.rightDb() - right.leftDb());
    check(std::fabs(centre.leftDb() - centre.rightDb()) < 0.2f, "all bands centre: channels equal, whatever STEREO says (%.2f dB apart)",
          std::fabs(centre.leftDb() - centre.rightDb()));

    Engine own, placed;
    placed.params.hasBandPan = true;
    PanPattern defaults;
    for (int b = 0; b < NUM_BANDS; b++) placed.params.bandPan[b] = defaults.position[b];
    Xorshift32 r1, r2;
    Levels a = run(own, 1.f, [&](int) { return r1.bipolar() * 0.2f; }), b = run(placed, 1.f, [&](int) { return r2.bipolar() * 0.2f; });
    check(std::fabs(a.leftDb() - b.leftDb()) < 0.1f && std::fabs(a.rightDb() - b.rightDb()) < 0.1f,
          "the default pan pattern equals the core on its own at STEREO half");
}

// ── sources, LFO ──────────────────────────────────────────────────────────────
void testSources() {
    section("Internal sources");
    for (Source source : {Source::Noise, Source::Oscillators}) {
        Engine engine;
        engine.params.source = source;
        engine.params.hasInput = false;
        engine.params.follow = 1.f;   // must have no effect: there is nothing to follow
        Levels levels = run(engine, 2.f, [](int) { return 0.f; });
        check(levels.leftDb() > -30.f && levels.peak < 1.9f, "%s: audible, below the clipper (%.1f dB rms, peak %.2f)", sourceName(source),
              levels.leftDb(), levels.peak);
    }
    Engine a, b;
    a.params.source = b.params.source = Source::Noise;
    a.params.hasInput = b.params.hasInput = false;
    a.seedNoise(1);
    b.seedNoise(2);
    bool differ = false;
    for (int i = 0; i < 1000; i++) {
        a.process(0.f, 0.f);
        b.process(0.f, 0.f);
        differ = differ || a.outLeft != b.outLeft;
    }
    check(differ, "two engines with different seeds make different noise");

    Engine silent;
    Levels levels = run(silent, 1.f, [](int) { return 0.f; });
    check(levels.peak == 0.f, "external source with nothing patched: silence");
}

void testLfo() {
    section("LFO");
    bool inRange = true;
    for (LfoShape shape : {LfoShape::Sine, LfoShape::Triangle, LfoShape::Saw, LfoShape::Square, LfoShape::Random})
        for (int i = 0; i < 1000; i++) {
            float v = lfoValue(shape, i / 1000.f, -1.f, 1.f);
            inRange = inRange && v >= -1.0001f && v <= 1.0001f;
        }
    check(inRange, "every shape stays within -1 and 1");

    Engine engine;
    engine.params.lfoRate = 10.f;
    int cycles = 0;
    // A few samples past the second, so rounding in the last cycle cannot hide it.
    for (int i = 0; i < (int)SAMPLE_RATE + 16; i++) {
        engine.process(0.f, 0.f);
        cycles += engine.lfoCycleStarted ? 1 : 0;
    }
    check(cycles == 10, "10 Hz gives 10 cycle starts in a second (%d)", cycles);

    // Locked to a clock, the LFO is restarted about when its phase wraps by
    // itself: a sample early or late, never exactly. Either way one clock pulse
    // must mean one new cycle and one new random value, never none and never two.
    for (float rate : {3.9f, 4.f, 4.1f}) {   // the LFO a little slow, on time, a little fast
        Engine clocked;
        clocked.params.lfoShape = LfoShape::Random;
        clocked.params.lfoSweep = 1.f;
        clocked.params.width = 0.3f;
        clocked.params.lfoRate = rate;
        const int pulses = 12, samplesPerPulse = 12000;   // a 4 Hz clock
        int starts = 0, newValues = 0;
        float previous = -1.f;
        for (int i = 0; i < pulses * samplesPerPulse; i++) {
            if (i % samplesPerPulse == 0) clocked.restartLfo();
            clocked.process(0.f, 0.f);
            if (!clocked.lfoCycleStarted) continue;
            starts++;
            if (std::fabs(clocked.scanPosition - previous) > 1e-4f) newValues++;
            previous = clocked.scanPosition;
        }
        // One cycle per pulse. Whether the cycle at the very edge of the run is
        // counted depends on which side of it the LFO wraps.
        check((starts == pulses - 1 || starts == pulses) && newValues >= starts - 1,
              "clocked random shape, LFO at %.1f Hz on a 4 Hz clock: %d pulses give %d cycles", rate, pulses, starts);
    }
}

// A drone left running: the oscillator bank must hold its level for as long as it plays.
void testOscillatorsHoldLevel() {
    section("Oscillator bank over time");
    Engine engine;
    engine.params.source = Source::Oscillators;
    engine.params.hasInput = false;
    const int minutes = 5;
    auto levelOverOneSecond = [&]() {
        float levels[NUM_BANDS] = {};
        for (int i = 0; i < (int)SAMPLE_RATE; i++) {
            engine.process(0.f, 0.f);
            for (int b = 0; b < NUM_BANDS; b++) levels[b] += engine.bandOutput[b] * engine.bandOutput[b];
        }
        std::vector<float> result(levels, levels + NUM_BANDS);
        return result;
    };
    levelOverOneSecond();   // settle
    std::vector<float> first = levelOverOneSecond();
    for (int i = 0; i < (int)SAMPLE_RATE * 60 * minutes; i++) engine.process(0.f, 0.f);
    std::vector<float> last = levelOverOneSecond();
    float worst = 0.f;
    for (int b = 0; b < NUM_BANDS; b++) worst = std::fmax(worst, std::fabs(decibels(std::sqrt(last[b] / first[b]))));
    check(worst < 0.05f, "after %d minutes with no knob touched, no band has moved more than %.3f dB", minutes, worst);
}

// ── robustness ────────────────────────────────────────────────────────────────
void testNonFiniteInput() {
    section("Input that is not a number");
    Engine engine;
    engine.params.follow = 1.f;
    Xorshift32 random;
    for (int i = 0; i < 4800; i++) engine.process(random.bipolar() * 0.2f, 0.f);
    engine.process(NAN, NAN);
    engine.process(INFINITY, -INFINITY);
    engine.params.shift = NAN;
    engine.params.scan = NAN;
    engine.params.bandGain[3] = NAN;
    engine.params.bandPan[2] = NAN;
    bool finite = true;
    for (int i = 0; i < 4800; i++) {
        engine.process(random.bipolar() * 0.2f, 0.f);
        finite = finite && std::isfinite(engine.outLeft) && std::isfinite(engine.outRight);
        for (int b = 0; b < NUM_BANDS; b++)
            finite = finite && std::isfinite(engine.bandOutput[b]) && std::isfinite(engine.bandEnvelopeLevel(b));
    }
    check(finite, "NaN and infinity on inputs and parameters never reach the output");
    engine.params = Params();
    Levels after = run(engine, 0.5f, [&](int) { return random.bipolar() * 0.2f; });
    check(after.leftDb() > -40.f && std::isfinite(after.leftDb()), "and the engine still passes sound afterwards (%.1f dB)",
          after.leftDb());

    engine.captureShape(0);
    bool shapesFinite = true;
    for (int b = 0; b < NUM_BANDS; b++) shapesFinite = shapesFinite && std::isfinite(engine.shapes[0][b]);
    check(shapesFinite, "a captured shape holds only numbers");
}

void testSampleRates() {
    section("Sample rates");
    for (float rate : {22050.f, 44100.f, 48000.f, 88200.f, 96000.f, 192000.f}) {
        Engine engine;
        engine.setSampleRate(rate);
        Xorshift32 random;
        random.seed(12345u + (uint32_t)rate);
        auto unit = [&]() { return random.bipolar() * 0.5f + 0.5f; };
        bool finite = true;
        for (int block = 0; block < 4000; block++) {
            if (block % 8 == 0) {
                Params& p = engine.params;
                p.scan = unit();
                p.width = unit();
                p.resonance = unit();
                p.shift = random.bipolar() * 60.f;
                p.follow = unit();
                p.smooth = unit();
                p.morphX = unit();
                p.morphY = unit();
                p.lfoRate = unit() * unit() * 100.f;
                p.lfoSweep = unit();
                p.lfoWave = unit();
                p.lfoSpread = unit();
                p.lfoShape = (LfoShape)(random.next() % NUM_LFO_SHAPES);
                p.drive = unit() * 8.f;
                p.stereo = unit();
                p.source = (Source)(random.next() % NUM_SOURCES);
                p.tuning = (Tuning)(random.next() % NUM_TUNINGS);
                p.freeze = unit() > 0.8f;
                p.hasInput = unit() > 0.2f;
                p.hasCarrier = unit() > 0.6f;
                p.hasBandPan = unit() > 0.5f;
                for (int b = 0; b < NUM_BANDS; b++) {
                    p.bandGain[b] = unit() * 4.f;
                    p.bandEnvelope[b] = unit();
                    p.bandPan[b] = random.bipolar();
                }
                if (unit() > 0.9f) engine.captureShape((int)(random.next() % NUM_SHAPES));
            }
            for (int i = 0; i < 64; i++) {
                float x = unit() > 0.999f ? 50.f : random.bipolar() * 4.f;   // hot, with the odd spike
                engine.process(x, random.bipolar() * 4.f);
                finite = finite && std::isfinite(engine.outLeft) && std::isfinite(engine.outRight);
            }
        }
        check(finite, "%.0f Hz: random settings and hot input, output stays finite", rate);
    }

    // The bank must keep its shape when the sample rate changes.
    Range atRates;
    for (float rate : {44100.f, 96000.f}) {
        Engine engine;
        engine.setSampleRate(rate);
        engine.params.stereo = 0.f;
        engine.process(0.f, 0.f);
        atRates.add(sineGain(engine, 1000.f, rate));
    }
    check(atRates.span() < 0.5f, "gain at 1 kHz is the same at 44.1 and 96 kHz (%.2f dB apart)", atRates.span());

    // A band the sample rate cannot hold must report silence, not a copy of a lower band.
    Engine low;
    low.setSampleRate(11025.f);
    Xorshift32 random;
    for (int i = 0; i < 11025; i++) low.process(random.bipolar() * 0.3f, 0.f);
    check(low.bandEnvelopeLevel(NUM_BANDS - 1) == 0.f && low.bandEnvelopeLevel(4) > 0.f,
          "at 11 kHz the 10.5 kHz band follows nothing, the 247 Hz band does");
}

void testCost() {
    section("Cost");
    Engine engine;
    engine.params.lfoWave = 0.5f;
    engine.params.lfoSweep = 0.5f;
    engine.params.source = Source::Oscillators;
    engine.params.follow = 0.5f;
    Xorshift32 random;
    const int seconds = 20;
    float sink = 0.f;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < (int)SAMPLE_RATE * seconds; i++) {
        engine.process(random.bipolar(), 0.f);
        sink += engine.outLeft;
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    // Reported, and only checked against a bound loose enough for a busy machine.
    check(elapsed / seconds < 0.25, "%.2f%% of one core at 48 kHz on this machine%s", elapsed / seconds * 100., sink == 12345.f ? "" : "");
}

// ── sequencer ─────────────────────────────────────────────────────────────────
std::vector<int> pluckOrder(BandSequencer& sequencer, int ticks) {
    Xorshift32 random;
    std::vector<int> order;
    for (int i = 0; i < ticks; i++) {
        uint32_t plucked = sequencer.tick(random);
        int band = -1;
        for (int b = 0; b < NUM_BANDS; b++)
            if (plucked & (1u << b)) band = band < 0 ? b : 99;   // 99: more than one at once
        order.push_back(band);
    }
    return order;
}
bool equals(const std::vector<int>& got, std::initializer_list<int> expected) { return got == std::vector<int>(expected); }

void testSequencer() {
    section("Sequencer");
    BandSequencer s;
    s.modes[2] = StepMode::Play;
    s.modes[5] = StepMode::Rest;
    s.modes[7] = StepMode::Play;
    s.modes[9] = StepMode::Play;

    check(equals(pluckOrder(s, 8), {2, -1, 7, 9, 2, -1, 7, 9}), "forward: open bands are skipped, a rest takes a step without a pluck");
    s.reset();
    s.direction = Direction::Reverse;
    check(equals(pluckOrder(s, 5), {9, 7, -1, 2, 9}), "reverse");
    s.reset();
    s.direction = Direction::Pendulum;
    check(equals(pluckOrder(s, 8), {2, -1, 7, 9, 7, -1, 2, -1}), "pendulum turns at both ends without repeating them");
    s.reset();
    s.direction = Direction::All;
    check(equals(pluckOrder(s, 2), {99, 99}), "all: every playing band at once, on every step");
    s.reset();
    s.direction = Direction::Random;
    bool inSet = true;
    for (int band : pluckOrder(s, 200)) inSet = inSet && (band == -1 || band == 2 || band == 7 || band == 9);
    check(inSet, "random only ever lands on steps of the sequence");

    s.reset();
    s.direction = Direction::Forward;
    s.length = 8;
    check(equals(pluckOrder(s, 4), {2, -1, 7, 2}) && !s.gates(9) && s.gates(7), "length 8: band 10 is out of the sequence and left alone");
    s.reset();
    s.length = NUM_BANDS;
    s.divide = 3;
    check(equals(pluckOrder(s, 7), {2, -1, -1, -1, -1, -1, 7}), "divide 3: one step every third tick");
    s.divide = 1;
    pluckOrder(s, 2);
    s.reset();
    check(equals(pluckOrder(s, 1), {2}) && s.currentBand() == 2, "reset: the next tick plays the first step");

    BandSequencer empty;
    check(equals(pluckOrder(empty, 3), {-1, -1, -1}) && empty.currentBand() == -1, "no steps set: nothing is plucked");

    PluckEnvelope envelope;
    float attackStep = attackStepFor(0.010f, SAMPLE_RATE), decayFactor = decayFactorFor(0.5f, SAMPLE_RATE);
    envelope.trigger();
    int toPeak = 0;
    while (envelope.process(attackStep, decayFactor) < 1.f && toPeak < 100000) toPeak++;
    int toSilence = 0;
    while (envelope.process(attackStep, decayFactor) > 0.001f && toSilence < 1000000) toSilence++;
    check(std::abs(toPeak - 480) <= 2 && std::fabs(toSilence / SAMPLE_RATE - 0.5f) < 0.01f,
          "envelope: 10 ms attack takes %.1f ms, 0.5 s decay reaches -60 dB in %.3f s", toPeak / SAMPLE_RATE * 1000.f,
          toSilence / SAMPLE_RATE);
    check(std::fabs(pluckAttackSeconds(0.f) - 0.0005f) < 1e-6f && std::fabs(pluckDecaySeconds(1.f, 1.f) - 16.f) < 0.01f,
          "knob ranges: attack from 0.5 ms, decay up to 4 s times 4");
}

// ── pan pattern ───────────────────────────────────────────────────────────────
void testPanPattern() {
    section("Pan pattern");
    PanPattern pattern;
    float out[NUM_BANDS];
    panPositions(pattern, 0.f, nullptr, out);
    bool alternating = true;
    for (int b = 0; b < NUM_BANDS; b++) alternating = alternating && out[b] == ((b % 2 == 0) ? -0.5f : 0.5f);
    check(alternating, "default: bands alternate half left, half right");

    pattern.width = 0.f;
    panPositions(pattern, 0.f, nullptr, out);
    bool mono = true;
    for (int b = 0; b < NUM_BANDS; b++) mono = mono && out[b] == 0.f;
    check(mono, "width 0: everything in the centre");

    pattern = PanPattern();
    for (int b = 0; b < NUM_BANDS; b++) pattern.position[b] = b == 0 ? 1.f : 0.f;
    pattern.rotate = 3.f / NUM_BANDS;
    panPositions(pattern, 0.f, nullptr, out);
    check(std::fabs(out[3] - 1.f) < 1e-4f && std::fabs(out[0]) < 1e-4f, "rotate by three bands moves band 1's place to band 4");
    pattern.rotate = 15.5f / NUM_BANDS;
    panPositions(pattern, 0.f, nullptr, out);
    check(std::fabs(out[15] - 0.5f) < 1e-4f && std::fabs(out[0] - 0.5f) < 1e-4f, "rotate wraps round and glides between bands");
    pattern.rotate = NAN;
    panPositions(pattern, 0.f, nullptr, out);
    bool finite = true;
    for (int b = 0; b < NUM_BANDS; b++) finite = finite && std::isfinite(out[b]);
    check(finite, "a rotate value that is not a number is ignored");

    pattern = PanPattern();
    float control[NUM_BANDS];
    for (int b = 0; b < NUM_BANDS; b++) {
        pattern.position[b] = 0.f;
        pattern.controlAmount[b] = b == 4 ? 0.5f : 0.f;
        control[b] = 1.f;
    }
    panPositions(pattern, 0.f, control, out);
    check(out[4] == 0.5f && out[5] == 0.f, "control moves only the bands with an amount set");

    pattern = PanPattern();
    pattern.scatter = 1.f;
    pattern.width = 2.f;
    Range positions;
    for (int i = 0; i < 100; i++) {
        panPositions(pattern, i / 100.f, nullptr, out);
        for (int b = 0; b < NUM_BANDS; b++) positions.add(out[b]);
    }
    check(positions.low >= -1.f && positions.high <= 1.f && positions.span() > 1.9f,
          "scatter at full width uses the whole field and never leaves it");
}

// Runs the modulator like the module does: settings every 32 samples, time every sample.
template <class EachSample>
void runModulator(BandModulator& modulator, const ModSettings& settings, float seconds, EachSample eachSample) {
    const float sampleTime = 1.f / SAMPLE_RATE;
    int total = (int)(seconds * SAMPLE_RATE + 0.5f);
    for (int i = 0; i < total; i++) {
        if (i % 32 == 0) modulator.set(settings);
        modulator.process(sampleTime);
        eachSample(i);
    }
}

// How many times a level crossed the middle going up.
struct Risings {
    int count = 0;
    void add(float level) {
        if (started && !high && level > 0.5f) count++;
        high = level > 0.5f;
        started = true;   // a level that starts high has not risen
    }

private:
    bool high = false, started = false;
};

void testModulator() {
    section("Mod: sixteen LFOs and envelopes");
    check(std::fabs(modLfoHertz(0.f) - 1.f / 32.f) < 1e-5f && std::fabs(modLfoHertz(0.5f) - 1.f) < 1e-5f && std::fabs(modLfoHertz(1.f) - 32.f) < 1e-3f,
          "an LFO runs from %.3f to %.0f Hz, 1 Hz in the middle", modLfoHertz(0.f), modLfoHertz(1.f));
    float typedBack = 0.f;
    for (float knob = 0.f; knob <= 1.f; knob += 0.125f) {
        typedBack = std::max(typedBack, std::fabs(modLfoKnob(modLfoHertz(knob)) - knob));
        typedBack = std::max(typedBack, std::fabs(modAttackKnob(modAttackSeconds(knob)) - knob));
        typedBack = std::max(typedBack, std::fabs(modDecayKnob(modDecaySeconds(knob)) - knob));
    }
    check(typedBack < 1e-4f && std::fabs(modLfoHertz(modLfoKnob(5.f)) - 5.f) < 1e-3f && modLfoKnob(0.f) == 0.f
              && modLfoKnob(NAN) == 0.f && modAttackKnob(-1.f) == 0.f && modDecayKnob(1e9f) == 1.f,
          "a typed rate or time lands on the knob position that shows it again (off by %.1e at most), nonsense stays in range",
          typedBack);
    check(std::fabs(modAttackSeconds(0.f) - 0.001f) < 1e-6f && std::fabs(modAttackSeconds(1.f) - 10.f) < 1e-3f &&
              std::fabs(modDecaySeconds(0.f) - 0.005f) < 1e-6f && std::fabs(modDecaySeconds(1.f) - 20.f) < 1e-3f,
          "attack runs from 1 ms to 10 s, decay from 5 ms to 20 s");

    // Free-running LFOs.
    BandModulator modulator;
    ModSettings settings;
    Range each[NUM_BANDS], opposite;
    Risings cycles;
    runModulator(modulator, settings, 4.f, [&](int) {
        for (int b = 0; b < NUM_BANDS; b++) each[b].add(modulator.level[b]);
        opposite.add(modulator.level[0] + modulator.level[NUM_BANDS / 2]);
        cycles.add(modulator.level[0]);
    });
    bool fullRange = true;
    for (int b = 0; b < NUM_BANDS; b++) fullRange = fullRange && each[b].low < 0.001f && each[b].high > 0.999f;
    check(fullRange, "every LFO uses the whole range, 0 to 1");
    check(cycles.count == 4, "the default rate is 1 Hz: %d cycles in 4 s", cycles.count);
    check(std::fabs(opposite.low - 1.f) < 0.0005f && std::fabs(opposite.high - 1.f) < 0.0005f,
          "after a reset the LFOs form one wave: channel 9 stays half a cycle from channel 1 (sum %.4f to %.4f)", opposite.low, opposite.high);

    modulator.reset();
    settings = ModSettings();
    settings.channel[0].first = 1.f;
    settings.channel[1].speedOctaves = 1.f;
    Risings fast, doubled;
    runModulator(modulator, settings, 2.f, [&](int) {
        fast.add(modulator.level[0]);
        doubled.add(modulator.level[1]);
    });
    check(fast.count == 64, "the rate knob fully up is 32 Hz: %d cycles in 2 s", fast.count);
    check(doubled.count == 4, "one octave of speed doubles a channel: %d cycles in 2 s at 1 Hz", doubled.count);

    // Shapes.
    check(std::fabs(modLfoLevel(0.f, 0.f)) < 1e-6f && std::fabs(modLfoLevel(0.f, 0.5f) - 1.f) < 1e-6f, "a sine starts at the bottom and tops half way");
    check(std::fabs(modLfoLevel(0.25f, 0.25f) - 0.5f) < 1e-6f && std::fabs(modLfoLevel(0.5f, 0.25f) - 0.25f) < 1e-6f &&
              modLfoLevel(0.75f, 0.25f) == 1.f && modLfoLevel(0.75f, 0.75f) == 0.f,
          "the shape knob glides from sine through triangle and saw to square");
    modulator.reset();
    settings = ModSettings();
    for (int b = 0; b < NUM_BANDS; b++) {
        settings.channel[b].first = 0.9f;
        settings.channel[b].second = 1.f;
    }
    Range all, jump;
    float last[NUM_BANDS] = {};
    bool started = false;
    double difference = 0.;
    int samples = 0;
    runModulator(modulator, settings, 4.f, [&](int) {
        for (int b = 0; b < NUM_BANDS; b++) {
            all.add(modulator.level[b]);
            if (started) jump.add(std::fabs(modulator.level[b] - last[b]));
            last[b] = modulator.level[b];
        }
        started = true;
        difference += std::fabs(modulator.level[0] - modulator.level[1]);
        samples++;
    });
    check(all.low >= 0.f && all.high <= 1.f && all.span() > 0.9f, "the random shape uses the range and stays inside it: %.2f to %.2f", all.low, all.high);
    check(jump.high < 0.01f, "the random shape glides, it never jumps: largest step %.4f", jump.high);
    check(difference / samples > 0.1, "random channels are unrelated to each other: mean difference %.2f", difference / samples);

    // Envelopes: 10 ms attack, 500 ms decay.
    const float attackKnob = std::log(0.010f / MOD_ATTACK_SHORTEST) / std::log(MOD_ATTACK_LONGEST / MOD_ATTACK_SHORTEST);
    const float decayKnob = std::log(0.5f / MOD_DECAY_SHORTEST) / std::log(MOD_DECAY_LONGEST / MOD_DECAY_SHORTEST);
    modulator.reset();
    settings = ModSettings();
    settings.channel[2].mode = ModMode::Envelope;
    settings.channel[2].first = attackKnob;
    settings.channel[2].second = decayKnob;
    Range untouched;
    runModulator(modulator, settings, 0.2f, [&](int) { untouched.add(modulator.level[2]); });
    check(untouched.high == 0.f, "an envelope rests at zero until it is triggered");
    modulator.trigger(2);
    int peakAt = -1, restAt = -1;
    float halfway = 0.f;
    runModulator(modulator, settings, 1.f, [&](int i) {
        float level = modulator.level[2];
        if (peakAt < 0 && level >= 1.f) peakAt = i;
        if (peakAt >= 0 && restAt < 0 && level <= 0.f) restAt = i;
        if (i == (int)(0.26f * SAMPLE_RATE)) halfway = level;
    });
    float peakMs = peakAt * 1000.f / SAMPLE_RATE, restMs = restAt * 1000.f / SAMPLE_RATE;
    check(std::fabs(peakMs - 10.f) < 0.2f && std::fabs(restMs - 510.f) < 1.f, "a 10 ms attack tops at %.2f ms, a 500 ms decay is over at %.1f ms",
          peakMs, restMs);
    check(halfway > 0.05f && halfway < 0.12f, "the decay is a curve, not a line: %.3f half way", halfway);

    modulator.trigger(2);
    runModulator(modulator, settings, 0.1f, [&](int) {});
    float before = modulator.level[2];
    modulator.trigger(2);
    runModulator(modulator, settings, 0.0001f, [&](int) {});
    check(before > 0.2f && modulator.level[2] >= before, "a trigger during the decay rises from where the envelope is: %.2f, then %.2f", before,
          modulator.level[2]);
    modulator.trigger(0);
    Range lfoAfterTrigger;
    runModulator(modulator, settings, 0.001f, [&](int) { lfoAfterTrigger.add(modulator.level[0]); });
    check(lfoAfterTrigger.span() < 0.01f, "a trigger does nothing to an LFO");

    // A chain: 8 Hz LFOs one after another, so a lap of sixteen takes 2 s.
    BandModulator chain;
    settings = ModSettings();
    settings.chain = ChainMode::Loop;
    for (int b = 0; b < NUM_BANDS; b++) settings.channel[b].speedOctaves = 3.f;
    int mostAtOnce = 0, order[64], visits = 0, lastPlaying = -1;
    runModulator(chain, settings, 4.f, [&](int) {
        int open = 0;
        for (int b = 0; b < NUM_BANDS; b++)
            if (chain.level[b] > 0.f) open++;
        mostAtOnce = std::max(mostAtOnce, open);
        int playing = chain.chainPosition();
        if (playing != lastPlaying && visits < 64) order[visits++] = playing;
        lastPlaying = playing;
    });
    bool inOrder = visits >= 32;
    for (int i = 0; i < visits && i < 33; i++) inOrder = inOrder && order[i] == i % NUM_BANDS;
    check(mostAtOnce == 1, "in a chain one channel plays at a time: at most %d open", mostAtOnce);
    check(inOrder && (visits == 32 || visits == 33), "a chain plays channel 1 to 16 in order and starts again: %d steps in 4 s", visits);

    chain.reset();
    settings.chain = ChainMode::Once;
    settings.channel[5].mode = ModMode::Envelope;   // an envelope takes its own time in the chain
    settings.channel[5].first = attackKnob;
    settings.channel[5].second = decayKnob;
    float envelopePeak = 0.f;
    runModulator(chain, settings, 3.f, [&](int) { envelopePeak = std::max(envelopePeak, chain.level[5]); });
    bool allClosed = true;
    for (int b = 0; b < NUM_BANDS; b++) allClosed = allClosed && chain.level[b] == 0.f;
    check(allClosed && chain.chainPosition() == -1 && envelopePeak == 1.f, "ONCE plays every channel, envelopes too, and stops with all at zero");
    chain.reset();
    runModulator(chain, settings, 0.01f, [&](int) {});
    check(chain.chainPosition() == 0, "a reset starts the chain again at channel 1");
    settings.chain = ChainMode::Loop;
    settings.channel[0].mode = ModMode::Envelope;   // the channel that is playing, switched while it plays
    settings.channel[0].first = settings.channel[0].second = 0.f;
    runModulator(chain, settings, 0.2f, [&](int) {});
    check(chain.chainPosition() > 0, "the playing channel switched to an envelope plays it and the chain moves on (now at channel %d)",
          chain.chainPosition() + 1);

    // FM: channel 2 follows channel 1, an envelope at rest, so it runs three octaves slower.
    BandModulator fm;
    settings = ModSettings();
    settings.fmDepth = 1.f;
    settings.channel[0].mode = ModMode::Envelope;
    settings.channel[1].fm = true;
    settings.channel[1].second = 0.75f;   // square, to count
    settings.channel[2].second = 0.75f;
    Risings slowed, plain;
    runModulator(fm, settings, 32.f, [&](int) {
        slowed.add(fm.level[1]);
        plain.add(fm.level[2]);
    });
    check(plain.count == 32 && slowed.count == 4, "full FM from a channel at zero slows the next three octaves: %d cycles against %d", slowed.count,
          plain.count);
    fm.reset();
    settings.fmDepth = 0.f;
    Risings unmoved;
    runModulator(fm, settings, 8.f, [&](int) { unmoved.add(fm.level[1]); });
    check(unmoved.count == 8, "FM DEPTH at zero leaves the speed alone: %d cycles in 8 s", unmoved.count);

    BandModulator broken;
    settings = ModSettings();
    for (int b = 0; b < NUM_BANDS; b++) {
        settings.channel[b].first = settings.channel[b].second = settings.channel[b].speedOctaves = NAN;
        settings.channel[b].fm = true;
        settings.channel[b].mode = b % 2 ? ModMode::Envelope : ModMode::Lfo;
    }
    settings.fmDepth = NAN;
    bool finite = true;
    broken.process(NAN);
    for (int b = 0; b < NUM_BANDS; b++) broken.trigger(b);
    runModulator(broken, settings, 0.5f, [&](int) {
        for (int b = 0; b < NUM_BANDS; b++) finite = finite && broken.level[b] >= 0.f && broken.level[b] <= 1.f;
    });
    check(finite, "values that are not a number never leave a channel");

    BandModulator costly;
    settings = ModSettings();
    for (int b = 0; b < NUM_BANDS; b++) settings.channel[b].fm = true;
    auto began = std::chrono::steady_clock::now();
    runModulator(costly, settings, 10.f, [&](int) {});
    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    check(took / 10. < 0.02, "sixteen channels with FM cost %.2f%% of one core at 48 kHz on this machine", 100. * took / 10.);
}


// ── sends, returns, gates ─────────────────────────────────────────────────────
void testSendsAndReturns() {
    section("A send and a return per band");
    const int total = 48000, settle = 4800;

    // Every band goes out and comes straight back, one sample later: the mix is
    // the same mix, one sample later.
    Engine reference, looped;
    Xorshift32 r1, r2;
    float before = 0.f, largest = 0.f;
    for (int b = 0; b < NUM_BANDS; b++) looped.params.bandReturnMix[b] = 1.f;
    for (int i = 0; i < total; i++) {
        reference.process(r1.bipolar() * 0.2f, 0.f);
        for (int b = 0; b < NUM_BANDS; b++) looped.params.bandReturn[b] = looped.bandOutput[b];
        looped.process(r2.bipolar() * 0.2f, 0.f);
        if (i > settle) largest = std::fmax(largest, std::fabs(looped.outLeft - before));
        before = reference.outLeft;
    }
    check(largest < 1e-6f, "every band sent out and brought straight back: the same mix one sample later (largest difference %.1g)", largest);

    // In a rack a band that makes the trip arrives a few samples after the
    // bands that stayed. How much does that cost the flat sum?
    auto levelWithLateBands = [&](int samplesLate, bool onlyOdd) {
        Engine e;
        Xorshift32 random;
        std::vector<float> line((size_t)NUM_BANDS * 8, 0.f);
        double power = 0.;
        for (int i = 0; i < total; i++) {
            for (int b = 0; b < NUM_BANDS; b++) {
                bool late = samplesLate > 0 && (!onlyOdd || b % 2 == 0);
                e.params.bandReturnMix[b] = late ? 1.f : 0.f;
                e.params.bandReturn[b] = line[(size_t)b * 8 + (size_t)((i + 8 - samplesLate) % 8)];
                line[(size_t)b * 8 + (size_t)(i % 8)] = e.bandOutput[b];
            }
            e.process(random.bipolar() * 0.2f, 0.f);
            if (i > settle) power += (double)e.outLeft * e.outLeft + (double)e.outRight * e.outRight;
        }
        return decibels(std::sqrt(power / (2. * (total - settle))));
    };
    float direct = levelWithLateBands(0, false), allLate = levelWithLateBands(3, false), halfLate = levelWithLateBands(3, true);
    float oneLate = levelWithLateBands(1, true);
    check(std::fabs(allLate - direct) < 0.05f && std::fabs(oneLate - direct) < 1.f && std::fabs(halfLate - direct) < 2.5f,
          "white noise, all sixteen bands back 3 samples late: %+.2f dB; only every other band, 1 sample late: %+.2f dB, 3 samples: %+.2f dB",
          allLate - direct, oneLate - direct, halfLate - direct);

    Engine cut;
    Xorshift32 r3;
    for (int i = 0; i < settle; i++) cut.process(r3.bipolar() * 0.2f, 0.f);
    for (int b = 0; b < NUM_BANDS; b++) cut.params.bandMix[b] = 0.f;
    cut.process(r3.bipolar() * 0.2f, 0.f);
    bool glides = cut.outLeft != 0.f;
    double out = 0., send = 0.;
    for (int i = 0; i < total; i++) {
        cut.process(r3.bipolar() * 0.2f, 0.f);
        if (i < settle) continue;
        out += (double)cut.outLeft * cut.outLeft;
        send += (double)cut.bandOutput[8] * cut.bandOutput[8];
    }
    check(glides && decibels(std::sqrt(out / total)) < -100.f && decibels(std::sqrt(send / total)) > -40.f,
          "all bands taken out of the mix: the output glides to silence (%.0f dB), band 9 still plays on its send (%.0f dB)",
          decibels(std::sqrt(out / total)), decibels(std::sqrt(send / total)));

    // A return takes the band's place, and its place in the stereo field.
    auto withReturns = [&](float amount, bool placedLeft) {
        Engine e;
        e.params.hasBandPan = placedLeft;
        for (int b = 0; b < NUM_BANDS; b++) {
            e.params.bandReturnMix[b] = amount;
            e.params.bandPan[b] = -1.f;
        }
        return run(e, 1.f, [&](int i) {
            e.params.bandReturn[0] = 0.1f * std::sin(2.f * PI * 440.f * i / SAMPLE_RATE);
            return 0.f;
        });
    };
    Levels full = withReturns(1.f, false), half = withReturns(0.5f, false), left = withReturns(1.f, true);
    check(std::fabs(full.leftDb() - half.leftDb() - 6.02f) < 0.1f, "RETURN at half: what came back is %.2f dB softer than at full",
          full.leftDb() - half.leftDb());
    check(left.rightDb() < left.leftDb() - 60.f, "a return sits where its band sits: band hard left, right channel %.0f dB down",
          left.leftDb() - left.rightDb());

    Engine silent;
    Xorshift32 r4;
    for (int b = 0; b < NUM_BANDS; b++) silent.params.bandReturnMix[b] = 1.f;
    Levels replaced = run(silent, 1.f, [&](int) { return r4.bipolar() * 0.2f; });
    check(replaced.peak == 0.f, "silence returned for every band: silence out, the bands themselves are replaced");

    Engine broken;
    bool finite = true;
    for (int b = 0; b < NUM_BANDS; b++) {
        broken.params.bandReturnMix[b] = b % 2 ? NAN : 1.f;
        broken.params.bandReturn[b] = b % 3 ? NAN : INFINITY;
        broken.params.bandMix[b] = b % 4 ? 1.f : NAN;
    }
    for (int i = 0; i < 4800; i++) {
        broken.process(0.1f, 0.f);
        finite = finite && std::isfinite(broken.outLeft) && std::isfinite(broken.outRight);
    }
    check(finite, "a return or a mix that is not a number never reaches the output");
}

// Which channels are open at a tick, as sixteen bits.
static uint32_t openChannels(const PatternSettings& s, int64_t tick) {
    uint32_t bits = 0;
    for (int c = 0; c < NUM_BANDS; c++)
        if (patternOpen(s, c, tick)) bits |= 1u << c;
    return bits;
}

void testPattern() {
    section("Pattern: one count, sixteen channels");
    PatternSettings comb;
    comb.slant = 1, comb.speed = 0, comb.modulo = 4, comb.width = 0.25f;
    check(openChannels(comb, 0) == 0x1111u && openChannels(comb, 5) == 0x1111u,
          "slant alone: every fourth channel open, and it stands still (channels %04x)", openChannels(comb, 0));

    PatternSettings pulse = comb;
    pulse.slant = 0, pulse.speed = 1;
    bool together = true;
    for (int t = 0; t < 32; t++) together = together && openChannels(pulse, t) == (t % 4 == 0 ? 0xffffu : 0u);
    check(together, "speed alone: all sixteen open together on every fourth tick, shut in between");

    PatternSettings diagonal;
    diagonal.slant = 1, diagonal.speed = -1, diagonal.modulo = 16, diagonal.width = 1.f / 16.f;
    bool forward = true, backward = true;
    for (int t = 0; t < 40; t++) forward = forward && openChannels(diagonal, t) == 1u << (t % 16);
    diagonal.speed = 1;
    for (int t = 0; t < 40; t++) backward = backward && openChannels(diagonal, t) == 1u << ((16 - t % 16) % 16);
    check(forward && backward, "slant and speed: one open channel walks across, a step per tick, and the other way with speed the other way");

    PatternSettings weave;
    weave.slant = 3, weave.speed = 0, weave.modulo = 16;
    uint32_t seen = 0;
    for (int c = 0; c < NUM_BANDS; c++) seen |= 1u << patternValue(weave, c, 7);
    check(seen == 0xffffu, "a slant that shares no divisor with the modulo gives every value once over the channels");

    PatternSettings own;
    own.slant = 0, own.speed = 1, own.modulo = 4, own.width = 0.01f + 1.f / 4.f, own.each = true;
    own.trim[1] = -1;   // channel 2 counts to 3
    int both = 0, first = 0, second = 0;
    for (int t = 0; t < 120; t++) {
        bool a = patternOpen(own, 0, t), b = patternOpen(own, 1, t);
        first += a, second += b, both += a && b;
    }
    own.each = false;
    int unison = 0;
    for (int t = 0; t < 120; t++) unison += patternOpen(own, 0, t) && patternOpen(own, 1, t);
    check(first == 30 && second == 40 && both == 10 && unison == 30,
          "each its own modulo: a channel counting to 4 and one counting to 3 meet every 12 ticks (%d times in 120), with ONE they move together (%d)",
          both, unison);

    PatternSettings edge;
    edge.each = true, edge.trim[0] = 7, edge.trim[1] = -7;
    edge.modulo = 16;
    bool clamped = patternModulo(edge, 0) == 16 && patternModulo(edge, 1) == 9;
    edge.modulo = 2;
    clamped = clamped && patternModulo(edge, 1) == 2 && patternModulo(edge, 0) == 9;
    PatternSettings wide;
    wide.width = 1.f;
    PatternSettings shut;
    shut.width = 0.f;
    PatternSettings broken;
    broken.width = NAN;
    PatternSettings back;
    back.speed = -8, back.shift = -1000, back.slant = 15, back.modulo = 7;
    bool inRange = true;
    for (int t = -50; t < 50; t++)
        for (int c = 0; c < NUM_BANDS; c++) inRange = inRange && patternValue(back, c, t) >= 0 && patternValue(back, c, t) < 7;
    check(clamped && openChannels(wide, 3) == 0xffffu && openChannels(shut, 3) == 0u && openChannels(broken, 3) == 0u && inRange,
          "the ends: a modulo stays between 2 and 16, width at 0 shuts all and at 1 opens all, a width that is not a number shuts all, "
          "counting backwards stays in range");

    PatternSettings steps;
    steps.slant = 1, steps.speed = 0, steps.modulo = 5;
    check(patternLevel(steps, 0, 0) == 0.f && std::fabs(patternLevel(steps, 1, 0) - 0.25f) < 1e-6f && patternLevel(steps, 4, 0) == 1.f &&
              patternLevel(steps, 5, 0) == 0.f,
          "the value as a voltage: a modulo of 5 gives five steps, 0, 0.25 .. 1, then round again");
    PatternSettings share;
    share.width = 0.25f;
    share.modulo = 8;
    int ofEight = patternOpenCount(share, 0);
    share.modulo = 7;
    int ofSeven = patternOpenCount(share, 0);
    share.modulo = 2;
    check(ofEight == 2 && ofSeven == 2 && patternOpenCount(share, 0) == 1,
          "width is a share: a quarter opens 2 of 8, 2 of 7 and 1 of 2 (%d, %d, %d)", ofEight, ofSeven, patternOpenCount(share, 0));

    // When is the pattern back where it was? Counted, and compared with what patternPeriod says.
    auto counted = [](const PatternSettings& s) {
        for (int64_t period = 1; period <= 1000; period++) {
            bool same = true;
            for (int64_t t = 0; t < 40 && same; t++)
                for (int c = 0; c < NUM_BANDS && same; c++) same = patternValue(s, c, t) == patternValue(s, c, t + period);
            if (same) return period;
        }
        return (int64_t)-1;
    };
    PatternSettings still, eight, shared, drift;
    still.speed = 0;
    eight.speed = 3, eight.modulo = 8;
    shared.speed = 6, shared.modulo = 8;
    drift.speed = 1, drift.modulo = 4, drift.each = true, drift.trim[1] = -1, drift.trim[2] = 1;
    check(patternPeriod(still) == 1 && patternPeriod(eight) == 8 && patternPeriod(shared) == 4 && patternPeriod(drift) == 60 &&
              counted(still) == 1 && counted(eight) == 8 && counted(shared) == 4 && counted(drift) == 60,
          "how long until it repeats: 1 tick standing still, 8 for speed 3 in 8, 4 for speed 6 in 8, and 60 for channels counting to 3, 4 and 5 "
          "(counted: %lld, %lld, %lld, %lld)",
          (long long)counted(still), (long long)counted(eight), (long long)counted(shared), (long long)counted(drift));
    auto countedNotes = [](const PatternSettings& s) {
        for (int64_t period = 1; period <= 1000; period++) {
            bool same = true;
            for (int64_t t = 0; t < 300 && same; t++)
                for (int c = 0; c < NUM_BANDS && same; c++) same = patternRound(s, c, t) == patternRound(s, c, t + period);
            if (same) return period;
        }
        return (int64_t)-1;
    };
    PatternSettings whole;
    whole.speed = 8, whole.modulo = 8;
    check(patternPeriod(eight, true) == 64 && countedNotes(eight) == 64 && patternPeriod(whole) == 1 && patternPeriod(whole, true) == 8 &&
              countedNotes(whole) == 8,
          "the notes take longer to repeat than the gates: 64 ticks for speed 3 in 8, and at speed 8 in 8 the gates stand still while the notes "
          "repeat every %lld (counted: %lld and %lld)",
          (long long)patternPeriod(whole, true), (long long)countedNotes(eight), (long long)countedNotes(whole));

    // A channel that opens once per round of four: which note does it have each time it opens?
    PatternSettings rounds;
    rounds.slant = 0, rounds.speed = 1, rounds.modulo = 4, rounds.width = 0.25f;
    int notesAtOpening[6], openings = 0;
    bool steady = true;
    for (int t = 0; t < 24; t++) {
        if (patternOpen(rounds, 0, t) && openings < 6) notesAtOpening[openings++] = patternRound(rounds, 0, t);
        steady = steady && patternRound(rounds, 0, t) == patternRound(rounds, 0, t - t % 4);
    }
    // The other way, and two values wide: the note must still change on the tick the channel opens, not when it shuts.
    PatternSettings down;
    down.slant = 0, down.speed = -1, down.modulo = 8, down.width = 0.25f;
    bool downwards = true;
    int downNotes[4], downOpenings = 0;
    for (int t = 1; t < 40; t++) {
        bool opens = patternOpen(down, 0, t) && !patternOpen(down, 0, t - 1);
        bool changes = patternRound(down, 0, t) != patternRound(down, 0, t - 1);
        downwards = downwards && opens == changes;
        if (opens && downOpenings < 4) downNotes[downOpenings++] = patternRound(down, 0, t);
    }
    downwards = downwards && downOpenings == 4 && downNotes[1] == (downNotes[0] + 7) % 8 && downNotes[2] == (downNotes[1] + 7) % 8;
    PatternSettings up = down;
    up.speed = 1;
    for (int t = 1; t < 40; t++)
        downwards = downwards && (patternOpen(up, 0, t) && !patternOpen(up, 0, t - 1)) == (patternRound(up, 0, t) != patternRound(up, 0, t - 1));
    check(openings == 6 && notesAtOpening[0] == 0 && notesAtOpening[1] == 1 && notesAtOpening[2] == 2 && notesAtOpening[3] == 3 &&
              notesAtOpening[4] == 0 && steady && downwards,
          "the note is the round: a channel that opens every fourth tick plays note %d, %d, %d, %d and starts again, the note holds through "
          "the round; two values wide, up or down, the note changes on the tick the channel opens and never while it sounds",
          notesAtOpening[0], notesAtOpening[1], notesAtOpening[2], notesAtOpening[3]);

    // Played: SPEED turned while the clock runs. The pattern goes on from where it is.
    PatternSettings played;
    played.slant = 0, played.speed = 1, played.modulo = 8;
    PatternCounter counter;
    for (int t = 0; t < 1003; t++) counter.advance(played.speed);
    int before = patternValueAt(played, 0, counter.steps);
    played.speed = -1;
    counter.advance(played.speed);
    int afterBack = patternValueAt(played, 0, counter.steps);
    played.speed = 3;
    counter.advance(played.speed);
    int onward = patternValueAt(played, 0, counter.steps);
    played.speed = 0;
    counter.advance(played.speed);
    int held = patternValueAt(played, 0, counter.steps);
    counter.reset();
    check(before == 3 && afterBack == 2 && onward == 5 && held == 5 && counter.ticks == 0 && patternValueAt(played, 0, counter.steps) == 0,
          "SPEED turned while it runs: after 1003 ticks the value is %d, one tick back gives %d, a tick at speed 3 gives %d, speed 0 holds %d, "
          "and a reset starts at 0",
          before, afterBack, onward, held);

    float bands[NUM_BANDS];
    bandFrequencies(Tuning::Fifths, bands);
    check(std::fabs(pitchVolts(MIDDLE_C_HZ)) < 1e-6f && std::fabs(pitchVolts(2.f * MIDDLE_C_HZ) - 1.f) < 1e-6f && pitchVolts(0.f) == 0.f &&
              std::fabs(pitchVolts(bands[2]) - pitchVolts(bands[0]) - 1.f) < 0.01f,
          "as notes: middle C is 0 V, an octave up 1 V, band 1 of Filterdirk %.2f V and band 3 an octave above it (%.2f V)",
          pitchVolts(bands[0]), pitchVolts(bands[2]));
}

void testGates() {
    section("Gates: which bands are loud");
    check(std::fabs(gateThresholdDb(0.f) + 40.f) < 0.01f && std::fabs(gateThresholdDb(1.f) - 12.f) < 0.01f &&
              std::fabs(20.f * std::log10(gateThresholdLevel(0.5f)) + 14.f) < 0.01f,
          "the threshold knob runs from %.0f to %+.0f dB, %.0f dB in the middle", gateThresholdDb(0.f), gateThresholdDb(1.f),
          gateThresholdDb(0.5f));

    // Where do real levels sit? Pink noise at -17 dB, per band.
    Engine noisy;
    PinkNoise pink;
    for (int i = 0; i < 96000; i++) noisy.process(pink.next(), 0.f);
    Range levels;
    for (int b = 0; b < NUM_BANDS; b++) levels.add(decibels(noisy.bandEnvelopeLevel(b)));
    check(levels.low > -30.f && levels.high < 6.f, "pink noise at -17 dB reads %+.0f to %+.0f dB on the bands", levels.low, levels.high);

    // A low note: half a second of 62 Hz at 2.5 V, faded in and out over 5 ms,
    // with the threshold at +6 dB: 7 dB under where the note reads on its band.
    Engine engine;
    BandGates gates;
    float threshold = std::pow(10.f, 6.f / 20.f);
    const int fade = 240;
    float level[NUM_BANDS];
    int roseAt = -1, fellAt = -1, others = 0;
    const int noteOff = 24000;
    for (int i = 0; i < 96000; i++) {
        float amplitude = i >= noteOff ? 0.f : 0.5f * std::fmin(1.f, std::fmin(i, noteOff - i) / (float)fade);
        engine.process(amplitude * std::sin(2.f * PI * 61.74f * i / SAMPLE_RATE), 0.f);
        for (int b = 0; b < NUM_BANDS; b++) level[b] = engine.bandEnvelopeLevel(b);
        gates.process(level, threshold, GateMode::Gate, 1.f / SAMPLE_RATE);
        if (gates.high[0] && roseAt < 0) roseAt = i;
        if (!gates.high[0] && roseAt >= 0 && fellAt < 0) fellAt = i;
        for (int b = 1; b < NUM_BANDS; b++) others += gates.high[b];
    }
    check(roseAt >= 0 && roseAt < 2400 && fellAt > noteOff && fellAt < noteOff + 24000 && others == 0,
          "a 62 Hz note: gate 1 is high %.0f ms after it starts and low %.0f ms after it stops, the other fifteen stay low",
          roseAt / SAMPLE_RATE * 1000.f, (fellAt - noteOff) / SAMPLE_RATE * 1000.f);

    // A level that hovers around the threshold: 3 dB up and down, ten times.
    BandGates hovering, pulsing;
    int rises = 0, pulseSamples = 0, pulses = 0;
    bool was = false, wasPulse = false;
    for (int i = 0; i < 48000; i++) {
        float wobble = std::pow(10.f, 3.f / 20.f * std::sin(2.f * PI * 10.f * i / SAMPLE_RATE));
        for (int b = 0; b < NUM_BANDS; b++) level[b] = (i < 24000 ? 1.f : 0.1f) * wobble;
        hovering.process(level, 1.f, GateMode::Gate, 1.f / SAMPLE_RATE);
        if (hovering.high[5] && !was) rises++;
        was = hovering.high[5];
        // The same level, twice as loud at the start of each half second, as triggers.
        level[5] = (i % 24000) < 12000 ? 2.f : 0.1f;
        pulsing.process(level, 1.f, GateMode::Trigger, 1.f / SAMPLE_RATE);
        pulseSamples += pulsing.high[5];
        if (pulsing.high[5] && !wasPulse) pulses++;
        wasPulse = pulsing.high[5];
    }
    check(rises == 1, "a level wobbling 3 dB around the threshold opens the gate once, not ten times (%d)", rises);
    check(pulses == 2 && pulseSamples == 2 * 48, "as triggers: one pulse of 1 ms each time the band gets loud (%d pulses, %.2f ms each)", pulses,
          pulses ? pulseSamples / (float)pulses / SAMPLE_RATE * 1000.f : 0.f);

    BandGates broken;
    for (int b = 0; b < NUM_BANDS; b++) level[b] = NAN;
    broken.process(level, 1.f, GateMode::Gate, 1.f / SAMPLE_RATE);
    bool low = true;
    for (int b = 0; b < NUM_BANDS; b++) low = low && !broken.high[b];
    broken.process(level, NAN, GateMode::Trigger, NAN);
    for (int b = 0; b < NUM_BANDS; b++) low = low && !broken.high[b];
    check(low, "a level or a threshold that is not a number leaves every gate low");
}

}   // namespace

int main() {
    testFlatSum();
    testTuning();
    testIsolation();
    testResonanceLevel();
    testFollow();
    testSibilance();
    testVocoder();
    testSatellitePaths();
    testSources();
    testLfo();
    testOscillatorsHoldLevel();
    testNonFiniteInput();
    testSampleRates();
    testSequencer();
    testPanPattern();
    testModulator();
    testSendsAndReturns();
    testGates();
    testPattern();
    testCost();
    std::printf(failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", failures);
    return failures ? 1 : 0;
}
