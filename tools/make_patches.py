#!/usr/bin/env python3
"""Writes the example patches (patches/), the factory presets (presets/) and
the patches the tests use (build/testpatches/).

The examples use only Filterdirk modules and Rack's own Audio module, so they
open on any installation. The one exception is "05 Saw through the bank", which feeds the bank
an oscillator from VCV's free Fundamental plugin. Every one is measured by
test/verify.py.
Controls are named, not numbered: module_ids.py reads the numbers from src/.

    python3 tools/make_patches.py
"""
import json
import math
import os

from module_ids import BANDS, CORE, IO, MOD, NUM_BANDS, PAN, ROOT, SEQ, WEFT

CABLE_COLOR = "#ffa21f"
PANEL_HP = 34
PLUGIN_SLUG = json.load(open(os.path.join(ROOT, "plugin.json")))["slug"]   # what a patch calls the plugin
EXTERNAL, NOISE, OSCILLATORS = 0, 1, 2                           # the core's CARRIER switch
OPEN, PLAY, REST = 0, 1, 2                                       # a step button in Seq
FORWARD, REVERSE, PENDULUM, RANDOM, ALL = 0, 1, 2, 3, 4          # Seq's DIRECTION
VCO_FREQ_PARAM, SAW_OUTPUT = 2, 2                                # Fundamental's VCO
LFO, ENVELOPE = 0, 1                                             # a channel of Mod
CHAIN_OFF, CHAIN_LOOP, CHAIN_ONCE = 0, 1, 2                      # Mod's CHAIN
TWO_SECOND_DECAY = math.log(2 / 0.005) / math.log(20 / 0.005)     # where Mod's decay knob stands for 2 s
UNITY = 0.70710678                                               # a Bands fader at 0 dB


def params(module, **values):
    """params(CORE, SCAN_PARAM=0.3) or, for a per-band control, params(BANDS, FADER_PARAMS={0: 0.0})."""
    result = []
    for name, value in values.items():
        if isinstance(value, dict):
            result += [{"id": module.param[name] + band, "value": float(v)} for band, v in value.items()]
        else:
            result.append({"id": module.param[name], "value": float(value)})
    return result


def module(module_id, model, column, row, prm=None, data=None, bypass=False):
    m = {"id": module_id, "plugin": PLUGIN_SLUG, "model": model, "params": prm or [], "pos": [column * PANEL_HP, row]}
    if data:
        m["data"] = data
    if bypass:
        m["bypass"] = True
    return m


def audio(module_id, column, row):
    return {"id": module_id, "plugin": "Core", "model": "AudioInterface2", "params": [], "pos": [round(column * PANEL_HP), row]}


def saw_oscillator(module_id, column, row, semitones):
    """Fundamental's VCO, tuned in semitones from C4. Its SAW output is SAW_OUTPUT."""
    return {"id": module_id, "plugin": "Fundamental", "model": "VCO", "params": [{"id": VCO_FREQ_PARAM, "value": float(semitones)}],
            "pos": [column * PANEL_HP, row]}


def fundamental(module_id, model, column, row, **values):
    """A module of VCV's free Fundamental plugin, its params by number (as in Fundamental's source)."""
    return {"id": module_id, "plugin": "Fundamental", "model": model, "params": [{"id": int(key[1:]), "value": float(value)}
                                                                                 for key, value in values.items()],
            "pos": [round(column), row]}


# Jacks and knobs of Fundamental, numbered as in its source (src/LFO.cpp, VCO.cpp, VCF.cpp, ADSR.cpp, VCA-1.cpp, Sum.cpp).
LFO_FREQ, LFO_SQUARE_OUT = "p2", 3
VCO_PITCH_IN = 0
VCF_FREQ, VCF_RES, VCF_FREQ_CV, VCF_FREQ_IN, VCF_IN, VCF_LOWPASS_OUT = "p0", "p2", "p3", 0, 3, 0
ADSR_ATTACK, ADSR_DECAY, ADSR_SUSTAIN, ADSR_RELEASE, ADSR_GATE_IN, ADSR_OUT = "p0", "p1", "p2", "p3", 4, 0
VCA_CV_IN, VCA_IN, VCA_OUT = 0, 1, 0
SUM_LEVEL, SUM_IN, SUM_OUT = "p0", 0, 0


def weft_voice(weft_id, first_column, first_cable, ticks_per_second_log2=2):
    """Sixteen voices played by a Weft that stands alone: an LFO clocks it, its notes pitch a
    polyphonic oscillator, its gates open an envelope per voice, and Sum brings them to one
    cable. Returns the modules, the cables, and the id of the Sum module."""
    lfo, vco, vcf, adsr, vca, total = 30, 31, 32, 33, 34, 35
    columns = [first_column + 12 * i for i in range(6)]   # 12 HP apart: room for the widest of them
    modules = [
        fundamental(lfo, "LFO", columns[0], 1, **{LFO_FREQ: ticks_per_second_log2}),
        fundamental(vco, "VCO", columns[1], 1),
        fundamental(vcf, "VCF", columns[2], 1, **{VCF_FREQ: 0.55, VCF_RES: 0.25, VCF_FREQ_CV: 0.35}),
        fundamental(adsr, "ADSR", columns[3], 1, **{ADSR_ATTACK: 0.05, ADSR_DECAY: 0.5, ADSR_SUSTAIN: 0.35, ADSR_RELEASE: 0.5}),
        fundamental(vca, "VCA-1", columns[4], 1),
        fundamental(total, "Sum", columns[5], 1, **{SUM_LEVEL: 0.3})]
    c = first_cable
    cables = [
        cable(c, lfo, LFO_SQUARE_OUT, weft_id, WEFT.input["CLOCK_INPUT"]),
        cable(c + 1, weft_id, WEFT.output["VALUES_OUTPUT"], vco, VCO_PITCH_IN),
        cable(c + 2, weft_id, WEFT.output["GATES_OUTPUT"], adsr, ADSR_GATE_IN),
        cable(c + 3, vco, SAW_OUTPUT, vcf, VCF_IN),
        cable(c + 4, adsr, ADSR_OUT, vcf, VCF_FREQ_IN),
        cable(c + 5, vcf, VCF_LOWPASS_OUT, vca, VCA_IN),
        cable(c + 6, adsr, ADSR_OUT, vca, VCA_CV_IN),
        cable(c + 7, vca, VCA_OUT, total, SUM_IN)]
    return modules, cables, total


# Weft by itself: a weave where one value of seven is open, and every channel takes the next note each time it comes round.
ALONE_WEFT = params(WEFT, SLANT_PARAM=3, SPEED_PARAM=1, MODULO_PARAM=7, WIDTH_PARAM=0.15, NOTES_PARAM=1)


def weft_alone(listen):
    """Weft with no Filterdirk anywhere. For listening the voices go to Audio; for
    measuring they go into a core, which reports what it hears."""
    voice, cables, total = weft_voice(2, 0, 1)
    if listen:
        return patch([module(2, "Weft", 0, 0, ALONE_WEFT)] + voice + [audio(9, 72 / PANEL_HP, 1)],
                     cables + [cable(20, total, SUM_OUT, 9, 0), cable(21, total, SUM_OUT, 9, 1)])
    return patch([module(2, "Weft", 0, 0, ALONE_WEFT)] + voice + [module(1, "Filterdirk", 0, 3, params(CORE, SOURCE_PARAM=EXTERNAL))],
                 cables + [cable(20, total, SUM_OUT, 1, CORE.input["IN_INPUT"])])


def cable(cable_id, from_module, output, to_module, to_input):
    return {"id": cable_id, "outputModuleId": from_module, "outputId": output, "inputModuleId": to_module,
            "inputId": to_input, "color": CABLE_COLOR}


def to_audio(core_id, audio_id, first_cable=1):
    return [cable(first_cable, core_id, CORE.output["LEFT_OUTPUT"], audio_id, 0),
            cable(first_cable + 1, core_id, CORE.output["RIGHT_OUTPUT"], audio_id, 1)]


def patch(modules, cables=()):
    return {"version": "2.6.6", "modules": modules, "cables": list(cables)}


def all_bands(value):
    return {band: value for band in range(NUM_BANDS)}


EXAMPLES = {
    # A tune without any input: the oscillator bank is an open fifth over seven
    # octaves, Seq plucks it, Pan lets every note drift.
    "01 Fifths arpeggio": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, RESONANCE_PARAM=0.3, LFO_RATE_PARAM=2.6, DRIVE_PARAM=0.8)),
        module(2, "FilterdirkSeq", 0, 1, params(SEQ, ATTACK_PARAM=0.05, DECAY_PARAM=0.55, DIRECTION_PARAM=PENDULUM),
               {"modes": [OPEN, OPEN, PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, OPEN, OPEN, OPEN, OPEN]}),
        module(3, "FilterdirkPan", 0, 2, params(PAN, SCATTER_PARAM=0.35, RATE_PARAM=-2.5)),
        audio(9, 1, 0)], to_audio(1, 9)),

    # Noise through ringing bands, plucked at random: tuned drops.
    "02 Resonator rain": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE, RESONANCE_PARAM=0.8, LFO_RATE_PARAM=3.2, DRIVE_PARAM=2)),
        module(2, "FilterdirkSeq", 0, 1, params(SEQ, ATTACK_PARAM=0, DECAY_PARAM=0.5, DIRECTION_PARAM=RANDOM), {"modes": [PLAY] * NUM_BANDS}),
        module(3, "FilterdirkPan", 0, 2, params(PAN, WIDTH_PARAM=1.6, ROTATE_PARAM=0.25)),
        audio(9, 1, 0)], to_audio(1, 9)),

    # The core alone: a narrow window sweeps slowly through the chord.
    "03 Scanner drone": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, WIDTH_PARAM=0.32, LFO_SWEEP_PARAM=0.85, LFO_RATE_PARAM=-2.5,
                                             LFO_SHAPE_PARAM=1, STEREO_PARAM=1, RESONANCE_PARAM=0.2)),
        audio(9, 1, 0)], to_audio(1, 9)),

    # A vocoder with no voice: the left tower makes noise bursts, the right tower
    # lets them open and close a chord. Swap the cable into IN for your own voice.
    "04 Rhythm vocoder": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE, RESONANCE_PARAM=0.35, LFO_RATE_PARAM=3.0)),
        module(2, "FilterdirkSeq", 0, 1, params(SEQ, ATTACK_PARAM=0, DECAY_PARAM=0.3),
               {"modes": [PLAY, REST, PLAY, REST, PLAY, PLAY, REST, PLAY, REST, PLAY, PLAY, REST, PLAY, REST, PLAY, REST]}),
        module(11, "Filterdirk", 1, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, FOLLOW_PARAM=1, SMOOTH_PARAM=0.2, RESONANCE_PARAM=0.15)),
        module(12, "FilterdirkBands", 1, 1),
        audio(9, 2, 0)],
        [cable(1, 1, CORE.output["LEFT_OUTPUT"], 11, CORE.input["IN_INPUT"])] + to_audio(11, 9, 2)),

    # The bank on a sound from outside: a low saw goes in, Seq plucks its
    # harmonics, Pan spreads them. Swap the oscillator for anything you like.
    "05 Saw through the bank": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=EXTERNAL, RESONANCE_PARAM=0.3, LFO_RATE_PARAM=2.6)),
        module(2, "FilterdirkBands", 0, 1),
        module(3, "FilterdirkSeq", 0, 2, params(SEQ, ATTACK_PARAM=0.05, DECAY_PARAM=0.55, DIRECTION_PARAM=PENDULUM),
               {"modes": [OPEN, OPEN, PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, OPEN, OPEN, OPEN, OPEN]}),
        module(4, "FilterdirkPan", 1, 1, params(PAN, SCATTER_PARAM=0.35, RATE_PARAM=-2.5)),
        saw_oscillator(20, 1, 0, -24),
        audio(9, 1.4, 0)],
        [cable(1, 20, SAW_OUTPUT, 1, CORE.input["IN_INPUT"])] + to_audio(1, 9, 2)),

    # Mod as sixteen LFOs: one wave runs up through the chord, and every fourth
    # channel runs at its own speed so the picture never quite repeats.
    "06 Wave through the chord": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, RESONANCE_PARAM=0.3, DRIVE_PARAM=0.8)),
        module(2, "FilterdirkMod", 0, 1, params(MOD, RATE_PARAM=-1, FIRST_PARAMS={3: 0.56, 7: 0.44, 11: 0.6, 15: 0.4})),
        module(3, "FilterdirkPan", 0, 2, params(PAN, SCATTER_PARAM=0.3, RATE_PARAM=-2.5)),
        audio(9, 1, 0)], to_audio(1, 9)),

    # Mod as sixteen envelopes: the core's LFO is the clock, every band gets a
    # longer decay than the one below it, and FM lets the top ones wobble.
    "07 Sixteen envelopes": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE, RESONANCE_PARAM=0.75, LFO_RATE_PARAM=1.6, DRIVE_PARAM=1.6)),
        module(2, "FilterdirkMod", 0, 1, params(MOD, MODE_PARAMS=all_bands(ENVELOPE), FIRST_PARAMS=all_bands(0.05),
                                                SECOND_PARAMS={band: 0.3 + 0.025 * band for band in range(NUM_BANDS)})),
        audio(9, 1, 0)], to_audio(1, 9)),

    # I/O as a gate per band: the left tower makes noise bursts, the right tower
    # listens to them. Where a burst is loud a gate goes high and opens that note
    # of the chord, hard on and hard off. Turn THRESHOLD to let more or fewer through.
    "08 Gated chord": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE, RESONANCE_PARAM=0.35, LFO_RATE_PARAM=3.0)),
        module(2, "FilterdirkSeq", 0, 1, params(SEQ, ATTACK_PARAM=0, DECAY_PARAM=0.3, DIRECTION_PARAM=RANDOM),
               {"modes": [PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, REST, PLAY, REST, PLAY, PLAY, REST, PLAY, PLAY, REST]}),
        module(11, "Filterdirk", 1, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, RESONANCE_PARAM=0.2, DRIVE_PARAM=0.8)),
        module(12, "FilterdirkIO", 1, 1, params(IO, THRESHOLD_PARAM=0.62)),
        module(13, "FilterdirkBands", 1, 2),
        audio(9, 2, 0)],
        [cable(1, 1, CORE.output["LEFT_OUTPUT"], 11, CORE.input["IN_INPUT"]),
         cable(2, 12, IO.output["GATES_OUTPUT"], 13, BANDS.input["LEVEL_INPUT"])] + to_audio(11, 9, 3)),

    # Weft under an oscillator-bank core: a weave of open and shut notes that the
    # core's LFO steps through, eight ticks a second. Turn SLANT and MODULO for
    # other weaves, WIDTH for how many notes sound, SPEED to the left to run it back.
    "09 Weave": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=OSCILLATORS, RESONANCE_PARAM=0.3, LFO_RATE_PARAM=3.0, DRIVE_PARAM=0.8)),
        module(2, "Weft", 0, 1, params(WEFT, SLANT_PARAM=3, SPEED_PARAM=1, MODULO_PARAM=7, WIDTH_PARAM=0.3)),
        module(3, "FilterdirkPan", 0, 2, params(PAN, SCATTER_PARAM=0.35, RATE_PARAM=-2.5)),
        audio(9, 1, 0)], to_audio(1, 9)),

    # Weft with no Filterdirk at all, playing sixteen voices of VCV's Fundamental:
    # an LFO is its clock, its notes pitch a polyphonic oscillator and its gates
    # open an envelope per voice. Try WIDTH for more voices at once, SLANT and
    # MODULO for other weaves, EACH with a few of the small knobs for voices that drift apart.
    "10 Weft alone": weft_alone(listen=True),
}

# What the link test sets, and test/verify.py expects to arrive at the core.
LINK_BANDS = params(BANDS, FADER_PARAMS={0: 0.0, 1: 1.0}, MUTE_PARAMS={3: 1})
LINK_SEQ_MODES = [OPEN, OPEN, OPEN, OPEN, PLAY, REST, PLAY] + [OPEN] * (NUM_BANDS - 7)
NOISE_CORE = params(CORE, SOURCE_PARAM=NOISE, LFO_RATE_PARAM=3.0)


def tower(layout):
    """Core, Bands, Seq, Pan, Mod, I/O and Weft in one of three arrangements, for the panel test."""
    places = {"row": [(1, 0), (2, 0), (3, 0), (4, 0), (5, 0), (6, 0)], "stack": [(0, 1), (0, 2), (0, 3), (0, 4), (0, 5), (0, 6)],
              "mixed": [(0, 1), (1, 1), (1, 0), (2, 1), (1, 2), (2, 0)]}[layout]
    return patch([module(1, "Filterdirk", 0, 0),
                  module(2, "FilterdirkBands", *places[0]),
                  module(3, "FilterdirkSeq", *places[1]),
                  module(4, "FilterdirkPan", *places[2]),
                  module(5, "FilterdirkMod", *places[3]),
                  module(6, "FilterdirkIO", *places[4]),
                  module(7, "Weft", *places[5])])


TESTS = {
    # A row, run without panels: the link has to work from the modules alone.
    "link_row": patch([
        dict(module(1, "Filterdirk", 0, 0, NOISE_CORE), rightModuleId=2),
        dict(module(2, "FilterdirkBands", 1, 0, LINK_BANDS), leftModuleId=1, rightModuleId=3),
        dict(module(3, "FilterdirkSeq", 2, 0, data={"modes": LINK_SEQ_MODES}), leftModuleId=2)]),
    # Two cores. The first has Bands under it; the second has Seq under it and its own Bands beside it.
    "two_cores": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkBands", 0, 1, params(BANDS, FADER_PARAMS={0: 0.0}, MUTE_PARAMS={3: 1})),
        module(11, "Filterdirk", 1.2, 0, NOISE_CORE),
        module(12, "FilterdirkSeq", 1.2, 1, data={"modes": LINK_SEQ_MODES}),
        module(13, "FilterdirkBands", 2.2, 0, params(BANDS, FADER_PARAMS={1: 1.0}))]),
    # Mod below a core, untouched: sixteen 1 Hz LFOs, one wave across the bands.
    "mod_wave": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkMod", 0, 1)]),
    # Mod two rows down, so not linked: only its ALL cable into Bands' level CV reaches the core.
    "mod_all_cable": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkBands", 0, 1),
        module(3, "FilterdirkMod", 0, 3)],
        [cable(1, 3, MOD.output["ALL_OUTPUT"], 2, BANDS.input["LEVEL_INPUT"])]),
    # One Mod clocks another: a 1 Hz square from channel 16 triggers the envelope of channel 1
    # (1 ms attack, 2 s decay), whose single output drives every band through Bands.
    "mod_trigger_cable": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkBands", 0, 1),
        module(3, "FilterdirkMod", 0, 3, params(MOD, SECOND_PARAMS={15: 0.75})),
        module(4, "FilterdirkMod", 1, 3, params(MOD, MODE_PARAMS={0: ENVELOPE}, FIRST_PARAMS={0: 0.0}, SECOND_PARAMS={0: TWO_SECOND_DECAY}))],
        [cable(1, 3, MOD.output["CHANNEL_OUTPUTS"] + 15, 4, MOD.input["TRIGGER_INPUTS"]),
         cable(2, 4, MOD.output["CHANNEL_OUTPUTS"], 2, BANDS.input["LEVEL_INPUT"])]),
    # Mod playing its sixteen channels once, at 8 Hz: two seconds, then every band is closed.
    "mod_once": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkMod", 0, 1, params(MOD, CHAIN_PARAM=CHAIN_ONCE, RATE_PARAM=3))]),
    # I/O below a core with nothing patched: the reference level for the next ones.
    "io_untouched": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1)]),
    # Every band out through SENDS and straight back into RETURNS, on one polyphonic cable.
    "io_loop": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1)],
        [cable(1, 2, IO.output["SENDS_OUTPUT"], 2, IO.input["RETURNS_INPUT"])]),
    # A second I/O two rows down has no core, so its sends are silent: returned, they replace every band.
    "io_silent_returns": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1),
        module(3, "FilterdirkIO", 0, 3)],
        [cable(1, 3, IO.output["SENDS_OUTPUT"], 2, IO.input["RETURNS_INPUT"])]),
    # The same, with RETURN at zero: the bands themselves stay.
    "io_dry_returns": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, RETURN_PARAM=0)),
        module(3, "FilterdirkIO", 0, 3)],
        [cable(1, 3, IO.output["SENDS_OUTPUT"], 2, IO.input["RETURNS_INPUT"])]),
    # One band through single jacks: send 9 into return 9, every other band cut.
    "io_one_band": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, CUT_PARAMS={band: 1 for band in range(NUM_BANDS) if band != 8}))],
        [cable(1, 2, IO.output["SEND_OUTPUTS"] + 8, 2, IO.input["RETURN_INPUTS"] + 8)]),
    "io_all_cut": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, CUT_PARAMS=all_bands(1)))]),
    # Gates into the mutes of Bands: noise is loud in every band, so every band mutes itself.
    "io_gates_mute": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, THRESHOLD_PARAM=0.3)),
        module(3, "FilterdirkBands", 0, 2)],
        [cable(1, 2, IO.output["GATES_OUTPUT"], 3, BANDS.input["MUTE_INPUT"])]),
    # The same with the threshold above the noise: no gate, no mute.
    "io_gates_closed": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, THRESHOLD_PARAM=1)),
        module(3, "FilterdirkBands", 0, 2)],
        [cable(1, 2, IO.output["GATES_OUTPUT"], 3, BANDS.input["MUTE_INPUT"])]),
    # A single gate jack: band 9's gate into the mute input, which a mono cable spreads over all bands.
    "io_gate_jack": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkIO", 0, 1, params(IO, THRESHOLD_PARAM=0.3)),
        module(3, "FilterdirkBands", 0, 2)],
        [cable(1, 2, IO.output["GATE_OUTPUTS"] + 8, 3, BANDS.input["MUTE_INPUT"])]),
    # Weft below a core, every fourth channel open and standing still: bands 1 and 9 play, 2 and 4 are shut.
    "weft_comb": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "Weft", 0, 1, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=4, WIDTH_PARAM=0.25))]),
    # The same with EACH on and channel 2 counting to 6: a quarter of 6 is two values, so band 2 opens as well.
    "weft_each": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "Weft", 0, 1, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=4, WIDTH_PARAM=0.25, EACH_PARAM=1,
                                       TRIM_PARAMS={1: 2}))]),
    # Width at 1: every channel open, the bank plays as it does without Weft. The reference for the next one.
    "weft_open": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "Weft", 0, 1, params(WEFT, WIDTH_PARAM=1))]),
    # All sixteen open on every other tick of the core's LFO (8 Hz): half the time, so about half the power.
    "weft_pulse": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "Weft", 0, 1, params(WEFT, SLANT_PARAM=0, SPEED_PARAM=1, MODULO_PARAM=2, WIDTH_PARAM=0.5))]),
    # Weft standing apart, two rows down: the comb through a cable from GATES into the mutes of Bands.
    # An open channel mutes its band, so the picture is the other way round.
    "weft_cable": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "FilterdirkBands", 0, 1),
        module(3, "Weft", 0, 3, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=4, WIDTH_PARAM=0.25))],
        [cable(1, 3, WEFT.output["GATES_OUTPUT"], 2, BANDS.input["MUTE_INPUT"])]),
    # The comb again with DEPTH at half: the shut bands are half open.
    "weft_depth": patch([
        module(1, "Filterdirk", 0, 0, NOISE_CORE),
        module(2, "Weft", 0, 1, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=4, WIDTH_PARAM=0.25, DEPTH_PARAM=0.5))]),
    # From here on Weft stands alone: no core in the patch, and it is read from its own output jacks.
    # A Mod running at 8 Hz is its clock. All channels open, outputs as triggers.
    "weft_alone_clock": patch([
        module(3, "FilterdirkMod", 0, 0, params(MOD, RATE_PARAM=3)),
        module(2, "Weft", 1, 0, params(WEFT, SLANT_PARAM=0, SPEED_PARAM=1, MODULO_PARAM=16, WIDTH_PARAM=1, GATE_MODE_PARAM=1))],
        [cable(1, 3, MOD.output["CHANNEL_OUTPUTS"], 2, WEFT.input["CLOCK_INPUT"])]),
    # The same clock, and channel 2 of Mod at 1 Hz into RESET: the count never gets past a second's worth of ticks.
    "weft_alone_reset": patch([
        module(3, "FilterdirkMod", 0, 0, params(MOD, RATE_PARAM=3, FIRST_PARAMS={1: 0.2})),
        module(2, "Weft", 1, 0, params(WEFT, SLANT_PARAM=0, SPEED_PARAM=1, MODULO_PARAM=16, WIDTH_PARAM=1))],
        [cable(1, 3, MOD.output["CHANNEL_OUTPUTS"], 2, WEFT.input["CLOCK_INPUT"]),
         cable(2, 3, MOD.output["CHANNEL_OUTPUTS"] + 1, 2, WEFT.input["RESET_INPUT"])]),
    # A steady 10 V (the gate of a Weft that is wide open) into MODULO, its amount at half: 8 becomes 15.
    "weft_alone_cv": patch([
        module(3, "Weft", 0, 0, params(WEFT, WIDTH_PARAM=1)),
        module(2, "Weft", 1, 0, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=8, MODULO_CV_PARAM=0.5))],
        [cable(1, 3, WEFT.output["GATE_OUTPUTS"], 2, WEFT.input["MODULO_INPUT"])]),
    # The amount at minus a half: 8 becomes 1, which is held at 2.
    "weft_alone_cv_inverted": patch([
        module(3, "Weft", 0, 0, params(WEFT, WIDTH_PARAM=1)),
        module(2, "Weft", 1, 0, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=8, MODULO_CV_PARAM=-0.5))],
        [cable(1, 3, WEFT.output["GATE_OUTPUTS"], 2, WEFT.input["MODULO_INPUT"])]),
    # The same 10 V into WIDTH with the amount fully the other way: a width of 1 becomes 0, every gate low.
    "weft_alone_width": patch([
        module(3, "Weft", 0, 0, params(WEFT, WIDTH_PARAM=1)),
        module(2, "Weft", 1, 0, params(WEFT, WIDTH_PARAM=1, WIDTH_CV_PARAM=-1))],
        [cable(1, 3, WEFT.output["GATE_OUTPUTS"], 2, WEFT.input["WIDTH_INPUT"])]),
    # Notes, standing still: channels 1 to 4 are in round 0, channels 13 to 16 in round 3.
    "weft_alone_notes": patch([
        module(2, "Weft", 0, 0, params(WEFT, SLANT_PARAM=1, SPEED_PARAM=0, MODULO_PARAM=4, NOTES_PARAM=1))]),
    # The listening patch "10 Weft alone", with its sound into a core that reports what arrives.
    "weft_alone_voice": weft_alone(listen=False),
    "pan_hard_left": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE)),
        module(3, "FilterdirkPan", 0, 1, params(PAN, PAN_PARAMS=all_bands(-1)))]),
    "pan_bypassed": patch([
        module(1, "Filterdirk", 0, 0, params(CORE, SOURCE_PARAM=NOISE)),
        module(3, "FilterdirkPan", 0, 1, params(PAN, PAN_PARAMS=all_bands(-1)), bypass=True)]),
    # The panel test plays these with the mouse, in three arrangements.
    "panel_row": tower("row"),
    "panel_stack": tower("stack"),
    "panel_mixed": tower("mixed"),
}


# ── factory presets of the core ───────────────────────────────────────────────
TOP = NUM_BANDS - 1
FLAT = [1.0] * NUM_BANDS
LOWS = [round(max(0.0, min(1.0, 1.15 - 1.3 * band / TOP)), 3) for band in range(NUM_BANDS)]
HIGHS = [round(max(0.0, min(1.0, 1.3 * band / TOP - 0.15)), 3) for band in range(NUM_BANDS)]
COMB = [1.0 if band % 2 == 0 else 0.12 for band in range(NUM_BANDS)]
DEFAULT_SHAPES = [FLAT, LOWS, HIGHS, COMB]
# Four vowel-like shapes to morph between.
VOWELS = [[.2, .35, .6, .9, 1, .8, .45, .5, .75, .6, .3, .25, .35, .2, .1, .05],
          [.5, .9, 1, .5, .2, .1, .1, .15, .3, .6, .95, 1, .6, .3, .2, .1],
          [.4, .8, 1, .9, .6, .5, .3, .15, .1, .1, .2, .15, .1, .05, .05, .02],
          [.3, .6, 1, .8, .4, .2, .25, .5, .9, 1, .6, .4, .3, .2, .1, .05]]
# Every preset starts from the module's own defaults, so it sets all of the core's knobs.
CORE_DEFAULTS = dict(SCAN_PARAM=0.5, WIDTH_PARAM=1, RESONANCE_PARAM=0, SHIFT_PARAM=0, FOLLOW_PARAM=0, SMOOTH_PARAM=0.35,
                     MORPH_X_PARAM=0, MORPH_Y_PARAM=0, LFO_RATE_PARAM=0, LFO_SWEEP_PARAM=0, LFO_WAVE_PARAM=0,
                     LFO_SPREAD_PARAM=0.5, LFO_SHAPE_PARAM=0, DRIVE_PARAM=1, STEREO_PARAM=0.5, SOURCE_PARAM=EXTERNAL, FREEZE_PARAM=0)


def preset(shapes=DEFAULT_SHAPES, **changes):
    return {"plugin": "Filterdirk", "model": "Filterdirk", "params": params(CORE, **dict(CORE_DEFAULTS, **changes)),
            "data": {"editShape": 0, "tuning": 0, "sibilance": 1.0, "shapes": shapes}}


PRESETS = {
    "01 Filter bank": preset(),
    "02 Vocoder - patch a carrier": preset(FOLLOW_PARAM=1, RESONANCE_PARAM=0.13, SMOOTH_PARAM=0.3),
    "03 Noise whisper": preset(SOURCE_PARAM=NOISE, FOLLOW_PARAM=1, SMOOTH_PARAM=0.25),
    "04 Scanner": preset(WIDTH_PARAM=0.28, RESONANCE_PARAM=0.2, LFO_SWEEP_PARAM=0.85, LFO_RATE_PARAM=-2, LFO_SHAPE_PARAM=1),
    "05 Travelling wave": preset(LFO_WAVE_PARAM=0.9, LFO_SPREAD_PARAM=1, STEREO_PARAM=1, RESONANCE_PARAM=0.06),
    "06 Vowels - morph me": preset(VOWELS, RESONANCE_PARAM=0.28, MORPH_X_PARAM=0.5, MORPH_Y_PARAM=0.5, STEREO_PARAM=0.7),
    "07 Resonant drone": preset(SOURCE_PARAM=OSCILLATORS, RESONANCE_PARAM=0.64, LFO_WAVE_PARAM=0.6, LFO_SPREAD_PARAM=0.75,
                                LFO_RATE_PARAM=-3, LFO_SHAPE_PARAM=4, STEREO_PARAM=1, DRIVE_PARAM=0.8),
}


def write(folder, patches, extension=".vcv"):
    os.makedirs(folder, exist_ok=True)
    for name, content in patches.items():
        with open(os.path.join(folder, name + extension), "w") as f:
            json.dump(content, f, indent=1 if extension == ".vcvm" else None)


def main():
    write(os.path.join(str(ROOT), "patches"), EXAMPLES)
    write(os.path.join(str(ROOT), "build", "testpatches"), TESTS)
    write(os.path.join(str(ROOT), "presets", "Filterdirk"), PRESETS, ".vcvm")
    print("wrote %d example patches, %d presets and %d test patches" % (len(EXAMPLES), len(PRESETS), len(TESTS)))


if __name__ == "__main__":
    main()
