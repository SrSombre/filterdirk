# Filterdirk

**A filter bank you play like an instrument.** Free and open source, for [VCV Rack 2](https://vcvrack.com), by [dirk.works](https://dirk.works).

Sixteen bands between 62 Hz and 10.5 kHz, tuned to B and E in every octave, that you sweep, draw, morph and freeze. Feed it a second sound and it is a vocoder. Give it nothing at all and it still makes music from its own oscillator bank. Around the core stand satellites of the same width that put every band under your hands.

<img src="docs/images/tower.png" alt="The six Filterdirk modules stacked: Filterdirk, Bands, Seq, Pan, Mod and I/O" width="420">

| Module | What it does |
|---|---|
| **Filterdirk** | The core: filter bank, vocoder, scanning window, four shapes you draw and morph between, freeze, LFO, three sound sources. |
| **Filterdirk Bands** | Sixteen faders and mutes with a meter in every fader, CV per band, every band on its own output channel. |
| **Filterdirk Seq** | Plucks the bands with sixteen envelopes, from the core's clock, its own, or a trigger per band. |
| **Filterdirk Pan** | Places each band in the stereo field: width, rotate, drift, CV per band. |
| **Filterdirk Mod** | Sixteen LFOs or attack/decay envelopes, one per band, that can run as a chain and modulate each other. Works on its own too: sixteen inputs, sixteen outputs. |
| **Filterdirk I/O** | Every band on its own jacks: sixteen sends, sixteen returns that take a band's place in the mix, and sixteen gates that go high while the input is loud in that band. |

| **Weft** | A pattern generator: one count and a line of modulo arithmetic give sixteen gates and stepped voltages, as stripes, diagonals and weaves. Opens and closes the bands without cables, and works on its own. |

**Install**: in Rack, open the Library and search for the brand dirk.works, or go to [library.vcvrack.com/dirkworks](https://library.vcvrack.com/dirkworks) and subscribe. The plugin is called dirk.works; these modules are in it.

All seven are 34 HP. Satellites link to the core without cables, beside it or stacked under it, in any mix.

Every control is described in the [manual](MANUAL.md). The same manual, with sound and patches, lives at [dirk.works/filterdirk](https://dirk.works/filterdirk). There you can also play the instrument in your browser, on music by [Nachtvorst](https://www.instagram.com/nachtvorstmusic/).

## Five minutes with it

1. Patch any sound into **IN** and take **L** and **R** out to Rack's Audio module, with a device chosen there. You hear it through sixteen band-pass filters that add back up to the original.
2. Turn **WIDTH** down and move **SCAN**: a window slides over the bands.
3. Drag across the display. That draws shape A. Pick B, C or D under the pad and draw those too.
4. Drag the dot in the **morph pad** to glide between the four shapes.
5. Patch a synth into **CAR** and turn **FOLLOW** up: a vocoder.
6. Put **Bands** next to the core or right below it. The faders are live at once, and a violet light shows the link.
7. Add **Seq**, click a few step buttons, set CARRIER to OSC: the bands play an arpeggio over fifths and octaves.
8. Add **Pan** and turn SCATTER up: every band starts to drift on its own.

No sound source at hand? Set CARRIER to OSC or NSE and the core plays by itself. Or open one of the [example patches](patches/). The fifth and the tenth also use modules of VCV's free Fundamental plugin; the others need only this plugin and Rack's Audio module.

| Patch | What you hear |
|---|---|
| 01 Fifths arpeggio | The oscillator bank plucked by Seq, every note drifting in stereo. No input needed. |
| 02 Resonator rain | Noise through ringing bands, plucked at random: tuned drops. |
| 03 Scanner drone | The core alone: a narrow window sweeping slowly through the chord. |
| 04 Rhythm vocoder | Two towers: one makes noise bursts, the other lets them open and close a chord. |
| 05 Saw through the bank | A sound from outside: a low saw goes in, Seq plucks its harmonics, Pan spreads them. |
| 06 Wave through the chord | Mod as sixteen LFOs: a wave runs up through the oscillator bank and never quite repeats. |
| 07 Sixteen envelopes | Mod as sixteen envelopes, fired by the core's LFO, every band ringing longer than the one below. |
| 08 Gated chord | I/O as a gate per band: noise bursts from one tower switch the notes of a chord in the other hard on and off. |
| 09 Weave | Weft under the oscillator bank: a weave of open and shut notes that the core's LFO steps through. |
| 10 Weft alone | Weft with no Filterdirk at all: an LFO clocks it, and its notes and gates play sixteen voices of VCV's Fundamental. |

## Reading a panel

Colour means the same thing on every module:

- **Amber** is sound and value: meters, the shape you draw, a step that plays.
- **Violet** is control: CV inputs have a violet ring and a violet label.
- **Red** is mute.
- **White** is output: every output sits on a white plate.

On the core's display and pad the four shapes also borrow red, violet and white, only to tell A, B, C and D apart.

## Measured, not only listened to

Nothing here was tuned by ear alone. `python3 test/verify.py` runs every check and writes [docs/VERIFICATION.md](docs/VERIFICATION.md): 160 checks, from the response of the filter bank to the mouse dragging a fader in a running Rack.

| | |
|---|---|
| All bands open, summed to mono | within 2.4 dB of the input (1.6 dB in the even tuning) |
| What the vocoder hears of a neighbouring band | 12 to 17 dB down, the next one 27 dB |
| What you hear of a neighbouring band at RES 0 | 7 to 10 dB down: the bands overlap on purpose, that is why they add up flat. It rises with RES. |
| Tuning | every band within 0.01 cent of an E or a B |
| Vocoder: output follows the voice | 0.86 mean correlation per band, on a synthetic voice |
| Sibilants through the vocoder | level with the voice; 11.5 dB too weak without the helper |
| Fastest pluck | Seq's 0.5 ms attack opens a band in 0.4 ms |
| A drone left running | no band moves more than 0.05 dB in five minutes |
| Input that is not a number | never reaches the output, and the engine recovers |
| Sample rates | 22 to 192 kHz under random settings |
| Cost | about 1% of one core at 48 kHz |

Every figure in this table comes out of `make test`, which you can run yourself. The voice is made by the test, so nothing depends on recordings that are not in the repository.

What is measured where:

| Tool | Covers |
|---|---|
| `make test` | 118 unit checks of everything under `src/dsp`: the filter bank, the vocoder on a synthetic voice, the sequencer, the pan logic, the modulators, the sends, returns and gates, and the patterns of Weft. Needs only a C++ compiler. |
| `test/verify.py` | The unit checks plus the plugin inside a running Rack: the link between the modules, the panels played through Rack's own mouse-event path, two cores side by side, Mod and I/O linked and through cables, pan, and every example patch. macOS only. |

## Known limits

- The output stage is a soft clipper without oversampling. At high DRIVE on bright material it aliases.
- STEREO sends alternate bands left and right, so each channel on its own is a comb of bands. The flatness figure above is for the two channels summed.
- A band returned through I/O arrives a few samples after the bands that stayed in the core, so next to its neighbours it adds up slightly differently (0.6 to 1.6 dB on white noise with every other band returned). Unavoidable with cables: Rack delays every cable by one sample.
- A bypassed core silences its satellites. That is by design, and it is not among the measured checks.
- Built and measured with Rack 2.6 on macOS (Apple silicon). The code uses nothing platform-specific and the CI builds it on Linux, but it has not been played on Windows or Linux yet.
- FOLLOW on a signal's own spectrum is an expander, so its loudness depends on the material. The makeup gain was set on music, drums and speech at normal levels; very quiet or very dense material will come out quieter.

## Building

```sh
# once: download the Rack 2 SDK from https://vcvrack.com/downloads and unpack it as ./Rack-SDK
make            # build
make install    # package it and copy it into Rack's plugin folder
make test       # unit tests, no SDK needed
```

`make SELFTEST=1` builds the variant with measuring hooks that `test/verify.py` uses. That script builds it itself and puts the normal build back afterwards.

## How it is put together

```
src/dsp/                  plain C++11, no Rack: this is the instrument
    FilterBankEngine.hpp      the filter bank, follower, LFO, sources, output stage
    BandSequencer.hpp         what Seq does
    PanPattern.hpp            what Pan does
    BandModulator.hpp         what Mod does
    BandGates.hpp             the gates of I/O
    ModuloPattern.hpp         what Weft does
src/CoreLink.hpp          how core and satellites find and talk to each other
src/Conventions.hpp       voltages, thresholds and the control rate, the same everywhere
src/Satellite.hpp         base for every satellite, with "how to add one" at the top
src/ui.hpp, Layout.hpp    the house style: colours, typefaces, where things sit
src/Filterdirk*.hpp, Weft.hpp   one module each: knobs, jacks, patch storage
src/Filterdirk*.cpp, Weft.cpp   one panel each
tools/                    generators for the panel artwork, presets and patches
test/                     unit tests, analysis, the in-Rack verification
```

Three decisions shape the code:

- **The sound is separate from Rack.** `src/dsp` has no dependencies, so the same files run in the plugin, in the tests and, later, on hardware. It is also why most of the behaviour can be unit tested.
- **Core and satellites share a bus, not cables or expander messages.** Rack's expander messages only reach a direct horizontal neighbour, and these modules stack. Each value on the bus is one number behind an atomic. The registry that lets modules find each other is a fixed array, safe when Rack for DAWs runs several engines in one process.
- **The panel never touches the engine.** The audio thread owns it. Everything the panel shows or changes crosses in atomics at control rate.

To add a satellite, start at the comment at the top of [`src/Satellite.hpp`](src/Satellite.hpp).

## Licence

Free to use, for any music. The source code is GPL-3.0-or-later. The panel design is CC BY-NC-ND 4.0, and a changed version of the plugin needs its own name and look. The bundled typefaces are under the SIL Open Font License. Details in [LICENSING.md](LICENSING.md).

Made by Dirk Scholten. Changes per release are in the [changelog](CHANGELOG.md).
