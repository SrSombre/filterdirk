# Filterdirk manual

For Filterdirk 2.2. The same text with sound and patches is at [dirk.works/filterdirk](https://dirk.works/filterdirk).

Filterdirk splits sound into sixteen four-pole bands between 62 Hz and 10.5 kHz and lets you decide, per band and per moment, how much comes through. The bands sit on B and E in every octave, so everything that rings, oscillates or gets plucked is in tune with everything else. Used on its own signal it is a filter bank you can sweep, draw and morph. With a second signal on the carrier input it is a vocoder.

The modules share one idea: **a band's level is the product of everything that touches it**. Shape, window, LFO, fader, mute, sequencer envelope and modulator multiply. Nothing overrides anything else.

## First sound

1. Add **Filterdirk** and Rack's **Audio** module, and pick your output device in Audio. A fresh Audio module may have none selected, and then nothing sounds.
2. Cable **L** and **R** to inputs 1 and 2 of Audio.
3. Set **CARRIER** to **OSC** or **NSE**: the module makes sound by itself. Or leave it on **EXT** and patch any sound into **IN**. On EXT with nothing in IN it stays silent.

The plugin comes with eight example patches that do this for you. They are in the `patches` folder of the plugin (in Rack: Help, Open user folder, then the plugins folder, then Filterdirk). All but the fifth need nothing but Filterdirk; the fifth takes its sound from an oscillator of VCV's free Fundamental plugin. In every one you still choose your own device in Audio.

## Filterdirk (the core)

### Signal

| Jack | |
|---|---|
| **IN** | The sound to analyse. Without a carrier this is also the sound you hear, filtered. |
| **CAR** | Carrier. When patched, this is what you hear, and IN only steers the band levels (vocoder). |
| **L / R** | Output. With only L patched you get a mono mix. |
| **ENV** | Polyphonic, 16 channels: the envelope of each band of the input, 0 to 10 V. |

The **CARRIER** switch picks what is filtered when nothing is patched into CAR: **EXT** is the input itself, **NSE** is white noise, **OSC** is sixteen sine waves, one on each band. With NSE or OSC the module makes sound without any input.

### Main row

| Knob | |
|---|---|
| **SCAN** | Centre of the window that decides which bands are open. |
| **WIDTH** | Width of that window. Fully right opens all bands and SCAN does nothing; fully left leaves a single band. |
| **RES** | Resonance of the bands. At zero the sixteen bands add up to the original sound, within 2.4 dB when the two outputs are summed. Turning it up makes each band narrower until they ring like tuned resonators. |
| **SHIFT** | Moves the whole bank up or down, two octaves each way. The V/OCT input adds to it, so the bank can track a keyboard. |
| **FOLLOW** | How much each band follows the level of the same band in the input. At zero (the default) it is a fixed filter bank. At full the input's spectrum opens and closes the bands: with a carrier that is the vocoder, on its own signal it works as a per-band expander that makes loud bands louder and quiet bands quieter. **A vocoder needs FOLLOW turned up.** |
| **SMOOTH** | How quickly the bands follow: left is tight and articulate, right is slow and washy. |

### Shapes and morph

A shape is one level per band. There are four: A, B, C and D.

- The buttons under the pad pick which shape you **draw**. Drag in the display to paint it; the squares are the shape, the white line is what the bank is doing right now.
- The **morph pad** and the **MORPH X / Y** knobs blend the four. A is top left, B top right, C bottom left, D bottom right.
- Right-click the module for **Capture the current spectrum**: it stores what the input sounds like right now as a shape. **Reset all four shapes** brings back the defaults: flat, lows, highs and a comb.

### LFO

| Control | |
|---|---|
| **LFO RATE** | 0.03 to 32 Hz. With a clock patched it becomes a ratio, from /8 to x8. |
| **SWEEP** | The LFO moves SCAN back and forth. Needs WIDTH below full to be heard. |
| **WAVE** | The LFO ripples the band levels. |
| **SPREAD** | Phase offset from band to band for WAVE. At zero all bands move together (tremolo), higher up a wave travels across the spectrum. |
| **SHAPE** | Click to step through sine, triangle, saw, square and random. |

### The rest

- **DRIVE** pushes the mix into a soft clipper. At 1 it is clean for normal levels; the output never exceeds 10 V.
- **STEREO** spreads the bands: bands 1, 3, 5 and so on lean left, bands 2, 4, 6 and so on lean right. With a Filterdirk Pan connected, that module places the bands and this knob does nothing.
- **FREEZE** holds the band envelopes where they are. The FRZ input does the same from a gate. Frozen, the bank keeps the spectrum it had, so FOLLOW keeps working while the input changes or stops.
- **CLK** locks the LFO to a clock and passes that clock on to Filterdirk Seq.
- Right-click, **Band tuning**: *Fifths* (the default) puts the bands on B and E in every octave. The oscillator bank is then an open fifth across seven octaves, high RES rings in tune, and SHIFT or V/OCT transposes all of it. *Even* spaces the bands in equal steps from 80 Hz to 10 kHz: slightly flatter as a filter bank (1.6 instead of 2.4 dB), but the bands form no musical interval.
- Right-click, **Vocoder sibilance**: a vocoder loses s and t sounds when the carrier has little treble. At *Full* (the default) a little noise is added to the carrier's top bands, only while a carrier is being vocoded and in proportion to FOLLOW, so those sounds come out as strong as in the voice. It never adds anything to a plain filter bank.
- CV inputs **SCAN, WIDTH, RES, X, Y** add to their knobs: 10 V covers the full range.
- The small violet light in the header is on when a satellite is connected.

## Filterdirk Bands

Put it next to the core or directly below it. The violet light in the header confirms the link. See *Placing satellites* at the end.

- **Faders**: level per band. The line marks unity, the top is +6 dB, the bottom is off. The handle follows the mouse one to one; hold Cmd for fine moves. Each fader shows that band's output level. Double-click resets one fader.
- **Mute buttons** under the faders.
- **FLAT** sets all faders to unity, **UNMUTE** clears all mutes.
- **LEVEL CV**: polyphonic, 0 to 10 V per band scales that band from off to its fader level. A mono cable scales all bands.
- **MUTE**: polyphonic gates, a high gate mutes that band. A mono cable mutes everything.
- **BANDS**: polyphonic output, each band on its own channel, after all gains and before drive. Use it to pan, process or record bands separately.

## Filterdirk Seq

Next to or below the core, in any order with Bands.

Each band has a button with three states:

- **dark**: open. The band is not part of the sequence and plays as usual.
- **amber**: play. The band is silent until the sequence reaches it, then its envelope fires. The step the sequence is on has a white ring.
- **dim amber**: rest. A silent step in the sequence.

Open bands are skipped, so the pattern is as long as the number of lit buttons.

| Control | |
|---|---|
| **ATTACK / DECAY** | Envelope times for all bands. The attack goes down to half a millisecond and the core applies it as it is, so short settings really click. |
| **Trimmers** | Decay per band, from a quarter to four times the DECAY knob. |
| **LENGTH** | Only the first N bands take part. |
| **DIRECTION** | Forward, reverse, pendulum, random, or all playing bands at once. |
| **DIVIDE** | Step on every Nth clock. |
| **CLOCK** | Own clock. Without it the sequence follows the core: its CLK input, or one step per LFO cycle when the core has no clock. |
| **RESET** | Back to the first step. |
| **TRIGS** | Polyphonic triggers, channel 1 fires band 1 and so on. A band with a trigger channel is gated by its envelope even when its button is dark, so you can play the bands from any other sequencer or from a keyboard. |
| **ENV** | Polyphonic, the sixteen envelopes at 0 to 10 V. Works without a core too. |

Tip: set the core's CARRIER to OSC, FOLLOW to zero, and let Seq play: an arpeggio over fifths and octaves, with no input at all. With NSE and RES turned up the same patch becomes sixteen tuned resonators. SHIFT or V/OCT sets the key.

## Filterdirk Pan

Places every band in the stereo field. While it is connected it takes over from the core's STEREO knob; bypass it and the core's own spread comes back. Out of the box it gives the same picture as the core with STEREO at half, so adding it changes nothing until you turn something.

| Control | |
|---|---|
| **PAN** (16 knobs) | Where each band sits, left to right. The strip below shows where it is right now, brighter when the band is louder. |
| **CV AMOUNT** (16 trimmers) | How far the PAN CV input moves that band, either way. |
| **WIDTH** | Scales the whole picture, from mono at zero to twice as wide. |
| **ROTATE** | Slides the pattern of positions along the bands and wraps it round: band 1's place moves to band 2, and so on. Sweeping it makes the picture travel through the spectrum. |
| **SCATTER** | Every band drifts around its place, each on its own phase. |
| **RATE** | Speed of that drift. |
| **PAN CV** | Polyphonic, one channel per band, 5 V is fully right. A mono cable reaches every band through its CV AMOUNT. |
| **ROTATE** | CV for ROTATE, 10 V is once around. |
| **POS** | Polyphonic, the sixteen positions as -5 to 5 V, for driving something else from the same movement. |

## Filterdirk Mod

Sixteen modulators. Each one is an LFO or an attack/decay envelope, with two knobs, its own input and its own output. Next to a Filterdirk core, channel 1 moves the level of band 1 and channel 16 that of band 16, without cables. Without a core it is sixteen LFOs and envelopes for anything else in your rack: nothing about it needs Filterdirk.

Untouched, it plays sixteen 1 Hz LFOs that form one wave across the channels.

| Per channel | |
|---|---|
| **Screen** | The outline of what the channel plays, filled as far as its level is right now. |
| **Button** | Lit: envelope. Dark: LFO. |
| **First knob** | LFO: rate, 0.03 to 32 Hz, 1 Hz in the middle. Envelope: attack, 1 ms to 10 s. |
| **Second knob** | LFO: shape, gliding from sine through triangle, saw and square to random. Envelope: decay, 5 ms to 20 s. |
| **FM** | The channel before it moves this channel's speed, up to three octaves each way. Channel 1 follows channel 16. |
| **Jack** | Envelope: its trigger. LFO: its pitch, 1 V per octave. |
| **Output** | The channel, 0 to 10 V. |

| For all channels | |
|---|---|
| **RATE** | Speeds everything up or down, three octaves each way: LFOs run faster, envelopes get shorter. |
| **FM DEPTH** | How far FM reaches. |
| **CHAIN** | **OFF**: every channel runs by itself. **LOOP**: the channels play one after another, each for one cycle of its LFO or one run of its envelope, and start again after the last. **ONCE**: the same, but it stops after channel 16 until a reset. While a chain plays, the other channels wait at zero. |
| **DEPTH** | How deep the channels reach into the bands of Filterdirk. At zero the bands are left alone; the outputs keep working. |
| **CLOCK** | Starts every envelope that has no trigger of its own. Without a cable, the core's clock does that: its CLK input, or one pulse per LFO cycle of the core. |
| **RESET** | LFOs back in step, as one wave; a chain back to channel 1. |
| **ALL** | Polyphonic, the sixteen channels as 0 to 10 V. Into PAN CV of Filterdirk Pan it makes the bands move in stereo instead of in level. |

## Filterdirk I/O

Every band of the core on its own jacks: a send, a return and a gate per band. Use it to process single bands with other modules, to mix the bands somewhere else, or to let the spectrum of a sound trigger things.

| Per band | |
|---|---|
| **Meter** | How loud the input is in this band, with the gate threshold as a white line. The bar lights up fully while the band's gate is high. |
| **Button** | Lit: the band is taken out of the core's mix. Its send still plays, so you can mix that band elsewhere. |
| **SEND** | The band by itself, after its faders, envelopes and mutes, before the core's DRIVE. |
| **RETURN** | What you patch here takes the band's place in the core's mix, at the band's place in the stereo field. Send a band out, through a delay or a distortion, and back in. |
| **GATE** | 10 V while the input is loud in this band. It listens to what the core listens to: the IN input, or the carrier when IN is empty. While FREEZE holds the envelopes, the gates and meters hold too. |

| For all bands | |
|---|---|
| **THRESHOLD** | How loud a band has to be for its gate, -40 to +12 dB. A gate falls again 6 dB below where it rose, so it does not chatter. How fast gates react follows the core's SMOOTH. |
| **TRIGGER / GATE** | Gate: high for as long as the band is loud. Trigger: a 1 ms pulse each time it gets loud. |
| **RETURN** | From the band itself (left) to only what came back (right). In between, both. |
| **RETURNS** | Polyphonic: channel 1 returns into band 1 and so on. A band's own jack goes first. |
| **SENDS**, **GATES** | Polyphonic, all sixteen on one cable. |

Two things to know:

- Every other band leaves the core inverted; that is what makes the bank add up flat. A send carries its band as it is in the mix, so sends summed in another mixer give the core's own sound.
- A band that makes the trip through a cable comes back a few samples after the bands that stayed. You will not hear that as a delay, but next to its neighbours the band adds up slightly differently: measured, about 0.6 dB less on white noise with every other band returned one sample late, 1.6 dB at three samples. With all bands returned, or with an effect in the loop, it does not matter.

Ideas: GATES into LEVEL CV of Bands is a gate per band, so only the loud parts of a spectrum pass. A single GATE into a drum module makes a kick or a hi-hat in your input play something else. SENDS into the RETURNS of a second tower puts one sound's bands in another core's stereo picture.

## How to read the panels

The same on every dirk.works module:

- **White plate** behind a jack: an output.
- **Violet ring** and violet label: a control (CV) input. A bare jack is audio or clock.
- **Amber** is sound and value: meters, the shape you draw, a step that plays, freeze.
- **Red** is mute.
- Bands 1 to 4 and 9 to 12 are tinted so you can count columns at a glance, and the ticks under the header line up through a tower.

One exception: on the core's display and morph pad the four shapes are amber, red, violet and white, only to tell A, B, C and D apart.

## Placing satellites

All six modules are 34 HP wide, so they line up when stacked.

A satellite works for a core when it stands

- in the same row, with nothing but Filterdirk satellites between it and the core on its left, or
- directly below the core, or below a satellite that is already linked, or
- beside a satellite that is linked in one of those ways.

If both apply, the row wins: a satellite in a row that starts at a core belongs to that core.

So a tower, a row, or Bands under the core with Seq beside Bands all work. Two towers side by side stay separate. The violet light in the header of every module shows the link; a satellite that finds no core says so in red (Mod does not: it also works on its own). Two cores each keep their own satellites.
