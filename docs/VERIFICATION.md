# Verification

Written by `python3 test/verify.py`. Every row is measured; none is judged by ear.
Levels are relative to 5 V (0 dB). A peak is linear, where 2.0 is the 10 V ceiling of the output stage.

**77 checks, 0 failed.**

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
| 0.96% of one core at 48 kHz on this machine | pass |

## Link

| Check | Measured | Result |
|---|---|---|
| a fader down, a fader up, a mute and the sequencer all arrive at the core | band 1 x0, band 2 x2, band 4 x0, band 5 swings 0.00 to 1.00, band 9 x1 | pass |
| two cores each take only their own satellites | first: only its Bands (band 1 x0, band 2 x1); second: only its Seq and Bands (band 1 x1, band 2 x2, band 5 plucked) | pass |

## Panels

| Check | Measured | Result |
|---|---|---|
| arrangement 'row': draw, morph pad, knobs, switch, faders, mute, steps, pan | all four linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px | pass |
| arrangement 'stack': draw, morph pad, knobs, switch, faders, mute, steps, pan | all four linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px | pass |
| arrangement 'mixed': draw, morph pad, knobs, switch, faders, mute, steps, pan | all four linked; fader 0.71 to 0.42 over 80 px; pan knob -0.50 to -0.02 over 200 px | pass |

## Pan

| Check | Measured | Result |
|---|---|---|
| all bands hard left: the right channel is silent | peak 1.75, L -5 dB, R -120 dB | pass |
| Pan bypassed: the core's own stereo spread is back | peak 1.46, L -8 dB, R -8 dB | pass |

## Example patches

| Check | Measured | Result |
|---|---|---|
| 01 Fifths arpeggio | linked, panned, the sequencer opens and closes band 5, peak 1.35, L -9 dB, R -9 dB | pass |
| 02 Resonator rain | linked, panned, peak 1.75, L -23 dB, R -26 dB | pass |
| 03 Scanner drone | the core alone, peak 0.61, L -12 dB, R -12 dB | pass |
| 04 Rhythm vocoder | both towers linked; bursts peak 1.21, L -35 dB, R -42 dB; vocoded chord peak 1.69, L -28 dB, R -34 dB | pass |
| 05 Saw through the bank | an oscillator from Fundamental into IN; linked, panned, the sequencer opens and closes band 5, peak 1.23, L -4 dB, R -12 dB | pass |
