# Verification

Written by `python3 test/verify.py`. Every row is measured; none is judged by ear.
Levels are relative to 5 V (0 dB). A peak is linear, where 2.0 is the 10 V ceiling of the output stage.

**133 checks, 0 failed.**

## Unit tests

| Check, with what was measured | Result |
|---|---|
| fifths tuning: within 3 dB and around unity (-0.8 to +1.5 dB) | pass |
| even tuning: within 3 dB and around unity (-0.2 to +1.4 dB) | pass |
| fifths: every band is an E or a B (furthest 0.00 cents) | pass |
| fifths: 62 Hz to 10.5 kHz (61.7 to 10548) | pass |
| even: 80 Hz to 10.2 kHz (80.0 to 10240) | pass |
| SHIFT +7 semitones: band 9 sounds at 1479.5 Hz (expected 1480.0) | pass |
| what the followers hear: neighbours -17 and -12 dB, next -27 dB | pass |
| what the bands put out at RES 0: neighbours -10 and -7 dB | pass |
| white noise over the whole RES range: -6.7 to -2.4 dB | pass |
| at 0 the bank is at unity on pink noise (-2.3 dB) | pass |
| at 0.5 and 1 steady pink noise stays in range (-6.4, -10.4 dB) | pass |
| freeze holds the spectrum while the input goes silent | pass |
| a captured shape runs from 0 to exactly 1 | pass |
| adds nothing to a plain filter bank, with or without a carrier patched | pass |
| is active while a carrier is vocoded | pass |
| every band of the output follows the same band of the voice (mean correlation 0.86) | pass |
| without the sibilance helper, s sounds come out 11.5 dB weaker than in the voice | pass |
| with it, they are within 0.0 dB of the voice | pass |
| an envelope acts on the very next sample | pass |
| a gain is smoothed: not silent at once, silent 100 ms later | pass |
| a 0.5 ms envelope opens a band in 0.38 ms; the same ramp as a gain takes 3.25 ms | pass |
| all bands hard left: right channel 222 dB below left | pass |
| all bands hard right: left channel 147 dB below right | pass |
| all bands centre: channels equal, whatever STEREO says (0.00 dB apart) | pass |
| the default pan pattern equals the core on its own at STEREO half | pass |
| NOISE: audible, below the clipper (-8.3 dB rms, peak 1.42) | pass |
| OSC: audible, below the clipper (-6.2 dB rms, peak 1.40) | pass |
| two engines with different seeds make different noise | pass |
| external source with nothing patched: silence | pass |
| every shape stays within -1 and 1 | pass |
| 10 Hz gives 10 cycle starts in a second (10) | pass |
| clocked random shape, LFO at 3.9 Hz on a 4 Hz clock: 12 pulses give 11 cycles | pass |
| clocked random shape, LFO at 4.0 Hz on a 4 Hz clock: 12 pulses give 11 cycles | pass |
| clocked random shape, LFO at 4.1 Hz on a 4 Hz clock: 12 pulses give 12 cycles | pass |
| after 5 minutes with no knob touched, no band has moved more than 0.037 dB | pass |
| NaN and infinity on inputs and parameters never reach the output | pass |
| and the engine still passes sound afterwards (-22.0 dB) | pass |
| a captured shape holds only numbers | pass |
| 22050 Hz: random settings and hot input, output stays finite | pass |
| 44100 Hz: random settings and hot input, output stays finite | pass |
| 48000 Hz: random settings and hot input, output stays finite | pass |
| 88200 Hz: random settings and hot input, output stays finite | pass |
| 96000 Hz: random settings and hot input, output stays finite | pass |
| 192000 Hz: random settings and hot input, output stays finite | pass |
| gain at 1 kHz is the same at 44.1 and 96 kHz (0.02 dB apart) | pass |
| at 11 kHz the 10.5 kHz band follows nothing, the 247 Hz band does | pass |
| forward: open bands are skipped, a rest takes a step without a pluck | pass |
| reverse | pass |
| pendulum turns at both ends without repeating them | pass |
| all: every playing band at once, on every step | pass |
| random only ever lands on steps of the sequence | pass |
| length 8: band 10 is out of the sequence and left alone | pass |
| divide 3: one step every third tick | pass |
| reset: the next tick plays the first step | pass |
| no steps set: nothing is plucked | pass |
| envelope: 10 ms attack takes 10.0 ms, 0.5 s decay reaches -60 dB in 0.500 s | pass |
| knob ranges: attack from 0.5 ms, decay up to 4 s times 4 | pass |
| default: bands alternate half left, half right | pass |
| width 0: everything in the centre | pass |
| rotate by three bands moves band 1's place to band 4 | pass |
| rotate wraps round and glides between bands | pass |
| a rotate value that is not a number is ignored | pass |
| control moves only the bands with an amount set | pass |
| scatter at full width uses the whole field and never leaves it | pass |
| an LFO runs from 0.031 to 32 Hz, 1 Hz in the middle | pass |
| a typed rate or time lands on the knob position that shows it again (off by 6.0e-08 at most), nonsense stays in range | pass |
| attack runs from 1 ms to 10 s, decay from 5 ms to 20 s | pass |
| every LFO uses the whole range, 0 to 1 | pass |
| the default rate is 1 Hz: 4 cycles in 4 s | pass |
| after a reset the LFOs form one wave: channel 9 stays half a cycle from channel 1 (sum 1.0000 to 1.0000) | pass |
| the rate knob fully up is 32 Hz: 64 cycles in 2 s | pass |
| one octave of speed doubles a channel: 4 cycles in 2 s at 1 Hz | pass |
| a sine starts at the bottom and tops half way | pass |
| the shape knob glides from sine through triangle and saw to square | pass |
| the random shape uses the range and stays inside it: 0.00 to 1.00 | pass |
| the random shape glides, it never jumps: largest step 0.0003 | pass |
| random channels are unrelated to each other: mean difference 0.27 | pass |
| an envelope rests at zero until it is triggered | pass |
| a 10 ms attack tops at 9.98 ms, a 500 ms decay is over at 510.0 ms | pass |
| the decay is a curve, not a line: 0.076 half way | pass |
| a trigger during the decay rises from where the envelope is: 0.40, then 0.41 | pass |
| a trigger does nothing to an LFO | pass |
| in a chain one channel plays at a time: at most 1 open | pass |
| a chain plays channel 1 to 16 in order and starts again: 32 steps in 4 s | pass |
| ONCE plays every channel, envelopes too, and stops with all at zero | pass |
| a reset starts the chain again at channel 1 | pass |
| the playing channel switched to an envelope plays it and the chain moves on (now at channel 3) | pass |
| full FM from a channel at zero slows the next three octaves: 4 cycles against 32 | pass |
| FM DEPTH at zero leaves the speed alone: 8 cycles in 8 s | pass |
| values that are not a number never leave a channel | pass |
| sixteen channels with FM cost 0.63% of one core at 48 kHz on this machine | pass |
| every band sent out and brought straight back: the same mix one sample later (largest difference 3e-08) | pass |
| white noise, all sixteen bands back 3 samples late: -0.00 dB; only every other band, 1 sample late: -0.62 dB, 3 samples: -1.59 dB | pass |
| all bands taken out of the mix: the output glides to silence (-240 dB), band 9 still plays on its send (-37 dB) | pass |
| RETURN at half: what came back is 6.01 dB softer than at full | pass |
| a return sits where its band sits: band hard left, right channel 220 dB down | pass |
| silence returned for every band: silence out, the bands themselves are replaced | pass |
| a return or a mix that is not a number never reaches the output | pass |
| the threshold knob runs from -40 to +12 dB, -14 dB in the middle | pass |
| pink noise at -17 dB reads -19 to -7 dB on the bands | pass |
| a 62 Hz note: gate 1 is high 37 ms after it starts and low 116 ms after it stops, the other fifteen stay low | pass |
| a level wobbling 3 dB around the threshold opens the gate once, not ten times (1) | pass |
| as triggers: one pulse of 1 ms each time the band gets loud (2 pulses, 1.00 ms each) | pass |
| a level or a threshold that is not a number leaves every gate low | pass |
| 1.15% of one core at 48 kHz on this machine | pass |

## Link

| Check | Measured | Result |
|---|---|---|
| a fader down, a fader up, a mute and the sequencer all arrive at the core | band 1 x0, band 2 x2, band 4 x0, band 5 swings 0.00 to 1.00, band 9 x1 | pass |
| two cores each take only their own satellites | first: only its Bands (band 1 x0, band 2 x1); second: only its Seq and Bands (band 1 x1, band 2 x2, band 5 plucked) | pass |

## Panels

| Check | Measured | Result |
|---|---|---|
| arrangement 'row': draw, morph pad, knobs, switch, faders, mute, steps, pan, modulators, cut and threshold | all six linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px; Mod knob 0.50 to 0.57 over 60 px; I/O threshold 0.54 to 0.61 over 60 px | pass |
| arrangement 'stack': draw, morph pad, knobs, switch, faders, mute, steps, pan, modulators, cut and threshold | all six linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px; Mod knob 0.50 to 0.57 over 60 px; I/O threshold 0.54 to 0.61 over 60 px | pass |
| arrangement 'mixed': draw, morph pad, knobs, switch, faders, mute, steps, pan, modulators, cut and threshold | all six linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px; Mod knob 0.50 to 0.57 over 60 px; I/O threshold 0.54 to 0.61 over 60 px | pass |

## Mod

| Check | Measured | Result |
|---|---|---|
| untouched, its sixteen LFOs lay one wave across the bands | band 1 x0.00, band 4 x0.31, band 9 x1.00 | pass |
| standing apart, the same wave arrives through a cable from ALL into Bands | band 1 x0.00, band 4 x0.31, band 9 x1.00 | pass |
| one Mod's output triggers another's envelope, and its single output drives the bands | every band x0.090, 0.09 expected 15/16 s into a 2 s decay | pass |
| CHAIN on ONCE plays the channels one after another and leaves every band closed | bands 1, 2, 4 and 9 x0, output -120 dB | pass |

## I/O

| Check | Measured | Result |
|---|---|---|
| nothing patched: linked, and the bank plays as it does without it | peak 1.51, L -8 dB, R -8 dB, loudest second -8 dB | pass |
| all sixteen bands out through SENDS and back into RETURNS on one cable: the same sound | -0.05 dB against nothing patched | pass |
| silence into RETURNS replaces every band: silence out | L -118 dB, R -118 dB | pass |
| the same with RETURN at zero: the bands themselves stay | -0.10 dB against nothing patched | pass |
| fifteen bands cut, band 9 through its own send and return jacks: one band is left | -15.9 dB against all sixteen | pass |
| every band cut: the mix is silent | L -120 dB, R -120 dB | pass |
| GATES into the mutes of Bands, threshold under the noise: every gate is high and mutes its band | bands 1, 2, 4 and 9 x0, x0, x0, x0 | pass |
| the same with the threshold above the noise: no gate, no mute | bands 1, 2, 4 and 9 x1, x1, x1, x1 | pass |
| band 9's own gate jack into the mutes: one gate mutes all | bands 1, 2, 4 and 9 x0, x0, x0, x0 | pass |

## Pan

| Check | Measured | Result |
|---|---|---|
| all bands hard left: the right channel is silent | peak 1.75, L -5 dB, R -120 dB, loudest second -5 dB | pass |
| Pan bypassed: the core's own stereo spread is back | peak 1.46, L -8 dB, R -8 dB, loudest second -8 dB | pass |

## Example patches

| Check | Measured | Result |
|---|---|---|
| 01 Fifths arpeggio | linked, panned, the sequencer opens and closes band 5, peak 1.35, L -9 dB, R -9 dB, loudest second -8 dB | pass |
| 02 Resonator rain | linked, panned, peak 1.67, L -36 dB, R -26 dB, loudest second -12 dB | pass |
| 03 Scanner drone | the core alone, peak 0.61, L -12 dB, R -12 dB, loudest second -12 dB | pass |
| 04 Rhythm vocoder | both towers linked; bursts peak 1.34, L -36 dB, R -43 dB, loudest second -16 dB; vocoded chord peak 1.71, L -30 dB, R -34 dB, loudest second -10 dB | pass |
| 05 Saw through the bank | an oscillator from Fundamental into IN; linked, panned, the sequencer opens and closes band 5, peak 1.23, L -4 dB, R -12 dB, loudest second -4 dB | pass |
| 06 Wave through the chord | Mod and Pan linked, peak 1.35, L -9 dB, R -10 dB, loudest second -8 dB | pass |
| 07 Sixteen envelopes | Mod linked, envelopes fired by the core, peak 1.48, L -13 dB, R -12 dB, loudest second -11 dB | pass |
| 08 Gated chord | both towers linked; bursts peak 1.31, L -33 dB, R -33 dB, loudest second -16 dB; the chord, its bands fully open or shut by the gates, peak 1.31, L -22 dB, R -21 dB, loudest second -12 dB | pass |
