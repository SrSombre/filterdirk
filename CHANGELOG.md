# Changelog

## 2.3.0

- **Weft**: a pattern generator. One count and a line of modulo arithmetic give sixteen gates and sixteen stepped voltages: stripes, diagonals and weaves, with a modulo per channel when you want the channels to drift apart. The voltages can come out as notes in the tuning of the filter bank, every control input has its own amount knob, and the screen says after how many ticks the pattern repeats. Next to a Filterdirk core it opens and closes the bands without cables; without one it works on its own.
- Two more example patches, for Weft: one under a core, one with no Filterdirk at all.

## 2.2.1

- The plugin is now called dirk.works (slug `dirkworks`), after the brand, so that it can hold other modules later. The modules keep their names. A patch saved with 2.2.0 or older does not find its modules: open the `.vcv` file in a text editor and change `"plugin": "Filterdirk"` to `"plugin": "dirkworks"`.

## 2.2.0

- **Filterdirk I/O**: every band on its own jacks. Sixteen sends, sixteen returns that take a band's place in the core's mix, and sixteen gates that go high while the input is loud in that band, with a threshold and a gate or trigger mode. A button per band takes it out of the mix while its send keeps playing. Polyphonic jacks for all sends, returns and gates.
- One more example patch, for I/O.
- Mod: a rate, a time or a shape can be typed into a channel knob, and both knobs have a name for MIDI mapping. A chain no longer stands still when the channel it is playing is switched between LFO and envelope. A reset that arrives just after the clock no longer silences that beat.
- Seq: taking a sounding band in or out of the sequence is a short glide, not a click.
- The core comes back from bypass with a clean slate, and its LFO keeps exact time at the slowest rates and highest sample rates.
- A preset loaded on a stacked satellite no longer unlinks it for a moment.
- Text that is not a number, typed into a fader or a threshold, is ignored.

## 2.1.0

- **Filterdirk Mod**: sixteen modulators, each an LFO or an attack/decay envelope with its own input and output. CHAIN plays them one after another, FM lets each channel move the speed of the next. Next to a core every channel moves one band; on its own it is sixteen LFOs and envelopes for anything.
- Two more example patches, for Mod.

## 2.0.0

First public release.

- **Filterdirk**: 16-band filter bank and vocoder. Scanning window, four shapes you draw and morph between, FOLLOW from fixed filter bank to vocoder, freeze, SHIFT with a 1 V/oct input, an LFO that sweeps the window or ripples across the bands, noise and oscillator-bank carriers, stereo spread, soft-clipping drive, two band tunings, sibilance for vocoding, a poly output with the sixteen band envelopes.
- **Filterdirk Bands**: sixteen faders and mutes with meters, poly level CV and mute gates, every band on its own poly channel.
- **Filterdirk Seq**: plucks the bands with sixteen envelopes. Five directions, length, clock divide, decay per band, poly trigger in, poly envelope out.
- **Filterdirk Pan**: places each band in the stereo field. Width, rotate, drift, poly pan CV, poly position out.
- Satellites link to the core without cables, beside it or stacked below it.
- Seven factory presets for the core and five example patches.
