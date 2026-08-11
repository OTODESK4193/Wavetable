# WAVETABLE

![Release](https://img.shields.io/badge/release-v1.0.0-blue)
![License](https://img.shields.io/badge/license-AGPLv3-green)
![JUCE](https://img.shields.io/badge/JUCE-8.0.x-blue)
![Platform](https://img.shields.io/badge/platform-Windows-lightgrey)

##
<img src="Assets/Main.jpg" width="700">

## Overview

**WAVETABLE** is a polyphonic wavetable synthesiser VST3 that pairs a proven synth engine with a fast, readable interface: the DSP is carried over unchanged from OTODESK's **BassSynth**, and the GUI is rebuilt on **Granular**'s ArcDial / dot-matrix visual language, with 10 switchable colour themes.

At the core sits a single wavetable oscillator with three independent **Morph** slots. Each slot can run any of **19 processing modes** — from simple bending and PWM to FFT-based spectral effects like Spec Gate, Spec Mirror and Harm Shift — so one wavetable can be pushed from a clean tone into a completely different spectral shape without swapping the table itself. A sub oscillator, 5-mode unison/detune, dual multi-mode filters, a 3-source/18-slot modulation matrix, IR-based Color engine, 3-band OTT + 12-band Soothe dynamics, a reorderable 4-slot FX rack and a 70-scale pitch quantizer round out the signal path.

**Design goal:** BassSynth's low end, viewed and shaped through a modern modulation-first GUI.

## Key Features

### Wavetable Oscillator & Morph

* **13 factory wavetables** (bass, growls, vocals, saws, digital/metallic shapes) loaded via drag-and-drop or the **WT BROWSE** panel; **◀ ▶** steps through the list, **RND** jumps to a random one.
* **Formula Generator (Real-time Mathematical Wavetable Synthesizer)**: Built into the **WT BROWSE** panel, allowing custom wavetables to be built from math expressions. Supports advanced logic including **ternary operators (`? :`)**, **comparison operators (`<`, `>`, `<=`, `>=`, `==`, `!=`)**, and **logical operators (`&&`, `||`)**. Features **3 MOD slots** with 4-state link modes (**`x`** for phase slope, **`X`** for phase window × Pos link, **`y`** for static offset, **`Y`** for frame y-gradient) that dynamically inject modulation math into the formula with live mini-scope visualization and 1-click wavetable update / WAV export.
* **3 independent Morph slots (A/B/C)**, each with **19 modes**: Bend, PWM, Sync, Mirror, Fold, Quantize, Saturate, Random Amp, Vocode, Harm Stretch, Spec Cut, Form Scale, Spec Blur, Odd/Even, Ring Lock, Harm Shift, Spec Gate, Spec Mirror. Every slot has its own AMOUNT and SHIFT.
* **FM** with selectable modulator wave and continuous **FM RATIO** (phase-locked).
* **High-power 5-mode unison/detune** (Classic / Linear / Exp / Drift / Chorus) up to 12 voices with **Hybrid Gain Compensation** (+3.5 dB boost at 12 voices), voice-scaled spread boost, and phase-cancellation prevention for massive super-saw and chorus soundscapes. Plus stereo WIDTH and slow analog DRIFT.
* **Pitch envelope** (P.DECAY / P.TIME) for percussive pitch drop, independent of the amp envelope.
* **Sub oscillator** (4 waves) with its own level/pitch, routable to its own bus.
* **Distortion & Sine Shaper** (Drive, Shaper amount, bitcrush Rate/Bits) ahead of the filters.

### Dual Multi-Mode Filter

<img src="Assets/Filter.jpg" width="700">

* **Two independent filters (A/B)**, each with **9 types**: LPF, HPF, BPF, Notch, Comb, Analog Ladder LPF, **Vowel** (A–E–I–O–U formant morph), **Comb+** (dry/wet comb), **Phaser** (4/8-stage all-pass).
* **12 dB or 24 dB slope** per filter, plus a per-filter **ADSR** with ENV AMT.
* **Serial / Parallel routing** with an on-screen diagram that greys out whichever path isn't active and reflects the current MIX value live.
* Filter curves are drawn from the exact function the DSP uses, so what you see is what plays back — including live modulation from the Matrix.

### LFO

<img src="Assets/LFO.jpg" width="700">

* **3 LFOs**, 5 waveforms (Sine, Saw, Pulse, Random S&H, Triangle), free-running (0.01–50 Hz, full-log range) or tempo-synced (13 divisions, 1/32 to 16 bars).
* **SMOOTH** rounds off the raw waveform with a one-pole filter (up to ~350 ms) for glassy, non-stepped modulation even on Random/Pulse.
* **DELAY** holds the LFO at zero after each note-on and fades it in afterwards (up to 5 s) — a classic "let the note settle before the wobble starts" control.
* Free mode runs off a note-independent global clock, so it keeps moving even with no notes held, and every voice starts in phase.
* Each LFO draws its own waveform with a live playhead and an AMOUNT-scaled range band.

### MSEG

<img src="Assets/MSEG.jpg" width="700">

* **2 multi-segment envelope generators**, up to 32 nodes each. **Double-click** to add/remove a node, **Alt + drag** to bend the segment either side of it.
* **LOOP** cycles continuously like an LFO; with LOOP off it plays once and holds the final value like an envelope.
* **DELAY** fades the shape in after note-on, same as the LFO's.
* **13 curve presets** via the **PRESET** button — from basic (Ramp Up/Down, Triangle, Square, Stairs) to creative (Bounce, Zigzag, Double Hump, S-Curve) — plus **Init** to reset to the default shape.
* A live playhead tracks the exact value being output, computed with the same math as the DSP.

### ENV (Mod Envelope)

<img src="Assets/ENV.jpg" width="700">

* **3 modulation envelopes** (Attack/Decay/Sustain/Release + AMOUNT), each with a **SPEED** knob that scales A/D/R together (0.25×–8×) without touching Sustain.
* **9 ADSR presets** (Fast Pluck, Perc Snap, Piano-ish, Pad Swell, Slow Swell, Organ Hold, Bowed, Full Sustain, plus **Init**) via the **PRESET** button.
* The envelope keeps running through its full Release after note-off — it isn't cut short just because the amp envelope already reached silence.
* Live ADSR curve with a playhead that shows the current stage (Attack/Decay/Sustain/Release).

### Modulation Matrix

<img src="Assets/MATRIX.jpg" width="700">

* **18 slots** (2-column view), each: **Source → Destination**, bipolar **Amount**, and its own **UNI/BI** polarity switch — the same source can be bipolar in one slot and unipolar in another.
* **12 sources:** Mod Env 1–3, LFO 1–3, MSEG 1–2, Velocity, Vel>n (gated), Trig.Ran (per-note random S&H).
* **30 destinations**, covering wavetable position/FM/morph, both filters (cutoff, reso, vowel, mix), pitch (main + FM ratio + pitch envelope), distortion, Color mix and both LFOs' rate.
* Modulated knobs draw a **white arc** showing the reachable range and a dot for the current effective value.

### Color

<img src="Assets/Color.jpg" width="700">

* **IR-based tone generator, 8 types**: Crystal Saw, Shimmer PWM, Harmonic Bell, Stacked Shimmer, Crystal Pluck, Metallic Bar, Glass Shimmer, Ring Sparkle.
* **TILT** (dark ↔ bright) and **SPREAD** (stereo width) reshape the impulse response itself; ATTACK/DECAY, PRE/POST HPF and IR VOL round out the tone.
* **LEARN**: hold a chord, press Learn, and the generator derives an impulse response tuned to what you played.
* **Sparkle Arp**: a lightweight companion arpeggiator (wave, mode, octave, speed, level) that layers a shimmering top line.

### DYN (Dynamics)

<img src="Assets/DYN.jpg" width="700">

* **3-band OTT** (upward + downward multiband compression) with adjustable crossovers, per-band Up/Down/Gain, Gate floor and Out Gain — visualised live per band.
* **12-band Soothe** resonance suppressor (Depth, Select, Sharp, Focus) that ducks whatever frequency band sticks out above the local spectral average — shown as a real-time band display.
* Both run independently of the Color tab and have their own OSC/SUB routing.
* **PRESET** buttons on both (OTT: Gentle Glue → Aggressive → Bass Focus → Air Lift…; Soothe: Light Polish → De-Harsh → Surgical…).

### FX Rack

<img src="Assets/FX.jpg" width="700">

* **Chorus, Delay, Reverb, Amp (cabinet sim)** — drag any card's header to reorder the chain.
* Each card draws a live visual of what it's doing (chorus wobble, delay taps, reverb tail, cabinet frequency response).
* **PRESET** menus on every effect (Chorus: Subtle Width → Vibrato; Delay: Slapback → Ambient Wash; Reverb: Tight Room → Infinite Wash; Amp: Stack/Modern/Vintage variants).
* Independent **OSC / SUB** routing per effect, so the sub bass can skip reverb/delay while the main voice keeps them.

### CONFIG

<img src="Assets/Config.jpg" width="700">

* **Source smoothing**: independent one-pole smoothing for Velocity, Vel>n (gate) and Trig.Ran.
* **Scale Quantizer** (from LIFT-X): **70 scales** — western modes, pentatonics, Japanese/Asian scales (Hirajoshi, In-Sen, Iwato, Kumoi, Yo…), symmetric/synth scales, chord tones — snapping Master Pitch (and any modulation routed to it) to the nearest scale tone, with the current key's notes shown live.
* **10 colour themes**: Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic — display-only, never affects audio.
* **Signal-flow diagram** showing the live OSC/SUB routing across every stage, from oscillator to limiter.

### Preset Browser

**29 factory presets** across 7 categories (Bass, Bell, Color Presets, Guitar, Lead, PAD, Synth), loaded instantly by click, stepped with **▲▼** or the keyboard, saved with a name via the browser. User presets are stored in **Documents/WavetablePresets/**.

## Parameter Reference

### Oscillator

| Parameter | Range | Default | Description |
|---|---|---|---|
| Level | 0.0 – 1.0 | 1.0 | Wavetable level |
| Position | 0.0 – 1.0 | 0.0 | Position within the wavetable |
| Pitch | -24 – +24 st | 0 | |
| P.Decay / P.Time | -24 – +24 st / 1 – 2000 ms | 0 / 100 ms | Pitch envelope amount / time |
| FM Amt / Ratio | 0.0 – 3.0 / 0.5 – 8.0x | 0.0 / 1.0 | Phase-locked FM |
| Unison / Detune | 1 – 12 / 0 – 100 c | 1 / 20c | Detune Mode selects the distribution algorithm |
| Width / Drift | 0.0 – 1.0 | 1.0 / 0.1 | Stereo spread / slow analog-style drift |

### Morph (×3 slots)

| Parameter | Range | Default | Description |
|---|---|---|---|
| Mode | 19 types | None | See Key Features above |
| Amount | -1.0 – +1.0 | 0.0 | |
| Shift | -1.0 – +1.0 | 0.0 | Meaning depends on mode |

### Filter (×2, A/B)

| Parameter | Range | Default | Description |
|---|---|---|---|
| Type | 9 types | LPF | LPF/HPF/BPF/Notch/Comb/Analog Ladder/Vowel/Comb+/Phaser |
| Cutoff | 20 – 20000 Hz | 20000 Hz | |
| Reso | 0.0 – 1.0 | 0.0 | Feedback amount on Comb/Comb+/Phaser |
| Vowel / Comb Mix | 0.0 – 1.0 | 0.0 / 0.5 | Used by Vowel / Comb+ only |
| 24dB | Off / On | Off | Cascades the filter for a steeper slope |
| A / D / S / R | 0.001 – 5.0 s / 0–1 | 10ms/200ms/50%/300ms | Filter envelope, scaled by ENV AMT |
| Routing / Mix | Serial, Parallel / 0.0–1.0 | Serial / 0.5 | Mix meaning changes with Routing (see FILTER tab) |

### LFO (×3)

| Parameter | Range | Default | Description |
|---|---|---|---|
| Wave | Sine/Saw/Pulse/Random/Triangle | Sine | |
| Rate | 0.01 – 50 Hz (log) or synced | 1.0 Hz | SYNC toggles Rate/Beat |
| Amount | 0.0 – 1.0 | 1.0 | |
| Smooth | 0.0 – 1.0 | 0.0 | One-pole smoothing, up to ~350 ms |
| Delay | 0.0 – 5.0 s | 0.0 | Fade-in time after note-on |
| Trig | Free / Retrig / One-Shot | Free | |

### MSEG (×2)

| Parameter | Range | Default | Description |
|---|---|---|---|
| Rate | 0.01 – 50 Hz (log) or synced | 1.0 Hz | |
| Amount | 0.0 – 1.0 | 1.0 | |
| Delay | 0.0 – 5.0 s | 0.0 | Fade-in time after note-on |
| Loop | Off / On | On | Off = play once and hold |
| Nodes | up to 32 | 2 | Edited directly on the graph |

### Mod Envelope (×3)

| Parameter | Range | Default | Description |
|---|---|---|---|
| A / D / R | 0.001 – 5.0 s | 10ms / 200ms / 300ms | Scaled together by Speed |
| Sustain | 0.0 – 1.0 | 0.5 | |
| Speed | 0.25 – 8.0x (log) | 1.0x | Multiplies A/D/R speed |
| Amount | 0.0 – 1.0 | 1.0 | |

### Matrix

| Parameter | Range | Default | Description |
|---|---|---|---|
| Source | 12 sources | None | Mod Env×3, LFO×3, MSEG×2, Velocity, Vel>n, Trig.Ran |
| Destination | 30 destinations | None | |
| Amount | -1.0 – +1.0 | 0.0 | |
| Polarity | Uni / Bi | Bi | Per-lane, independent of other lanes using the same source |

### Master

| Parameter | Range | Default | Description |
|---|---|---|---|
| Gain | 0.0 – 1.0 | 0.5 | |
| Poly | 1 – 24 voices | 12 | |
| Vel Sens | 0.0 – 1.0 | 0.5 | |
| Glide | 0 – 1000 ms | 0 ms | |
| Ceiling | -24 – 0 dB | -1.0 dB | Limiter ceiling |

### FX

| FX | Parameters |
|---|---|
| **Chorus** | Mix, Depth, Speed (0.05–8 Hz) |
| **Delay** | Time (10ms–2s), Feedback (0–0.95), Mix, Damping, Ping-Pong |
| **Reverb** | Mix, Size, Width, Decay |
| **Amp** | Type (Stack/Modern/Vintage), Drive, Mix |

### CONFIG

| Parameter | Range | Default | Description |
|---|---|---|---|
| Vel / Vel>n / Trig.Ran Smooth | 0.0 – 1.0 | 0.2 | Source smoothing |
| Vel>n Threshold | 1 – 127 | 120 | |
| Scale Quantize | Off / On | Off | |
| Key / Scale | C–B / 70 types | C / Natural Minor | Applied to Master Pitch (± any modulation on it) |
| Color Theme | 10 themes | Midnight | Reopen the plugin window for full effect |

## Signal Flow

```
MIDI In
   │
   ▼
┌──────────────────────────────────────────────────────────┐
│  Voice (per note)                                         │
│    WT OSC ──► MORPH A/B/C ──► DIST/SHAPER ──► FILTER A/B  │
│    SUB OSC ───────────────────────^   (independent bus)   │
└──────────────────────────────────────────────────────────┘
   │
   ▼
[COLOR IR]  (wavetable bus only)
   │
   ▼
[DYN: OTT ──► Soothe]
   │
   ▼
[FX Rack]  Chorus / Delay / Reverb / Amp — reorderable, per-effect OSC/SUB routing
   │
   ▼
[Gain] ──► [Limiter (Ceiling)]
   │
   ▼
Output (Stereo)
```

Each stage from FILTER onward has an independent **OSC / SUB** switch, so the sub bass can bypass reverb/delay/color while the main voice keeps them — both buses only merge just before the master gain.

## Colour Themes

10 themes selectable from CONFIG: **Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic.** Every knob, panel and waveform display follows the theme; it is a display-only parameter and never changes the audio.

## Knob Controls

* Drag: change the value
* Double-click: type an exact value
* Right double-click: reset to the default value
* White arc: the live modulation range from the Matrix

## 📚 Manual

Quick manuals covering every tab and parameter, with starting points and troubleshooting:

[ ![Manual (EN)](https://img.shields.io/badge/Manual-English-blue?style=for-the-badge) ](Assets/Wavetable_Manual_EN.md)
[ ![Manual (JP)](https://img.shields.io/badge/Manual-日本語-red?style=for-the-badge) ](Assets/Wavetable_Manual_JP.md)

## Installation

1. Download `Wavetable.vst3` from the Releases page (or build it — see below).
2. Copy it to your VST3 directory:
   ```
   C:\Program Files\Common Files\VST3\
   ```
3. Rescan plugins in your DAW.

`PLUGIN_CODE = Wvtb` and `PRODUCT_NAME = Wavetable1.0.0`, so it coexists with BassSynth in your DAW without conflicting.

### Build Requirements

* **JUCE** 8.0.x — place at `C:/JUCE` or update `JUCE_DIR` in `CMakeLists.txt`
* **CMake** 3.22 or higher
* **Visual Studio** 2022 (MSVC, C++20)

```bash
cmake -B build -DJUCE_DIR=C:/JUCE
cmake --build build --config Release
```

## System Requirements

* **OS:** Windows 10 / 11 (64-bit)
* **Format:** VST3 / Standalone
* **Tested Host:** Ableton Live 11 / 12

> ⚠️ **Compatibility Notice:** Verified operation is confirmed in **Ableton Live**. Other DAWs may work but are currently unverified.

## Tips

* **Formula Wavetable Creation:** Open **WT BROWSE → Formula** mode. Try ternary conditional expressions like `x < 0.5 ? sin(t) : 0` (PWM Pulse Morph) or `abs(sin(t)) > 0.5 ? sgn(sin(t)) : sin(t)` (Threshold Clip). Toggle MOD slots to `X` mode for dynamic frame-scanning modulation!
* **Fatten a bass patch:** turn on the Sub Oscillator, set Detune Mode to Exp with 4–6 voices (or 12 voices for max wall of sound), and route a slow MSEG to `FLT A: Cutoff`.
* **Glassy pads:** Morph **Spec Gate** or **Odd/Even** with a slow LFO on Amount, paired with the **Glass Shimmer** Color IR.
* **Metallic/bell tones:** Morph **Ring Lock** or **Harm Shift**, paired with the **Metallic Bar** or **Ring Sparkle** Color IR.
* **Smoother modulation without changing the shape:** raise LFO **SMOOTH** instead of switching waveform — Random/Pulse turn into soft, rounded movement.
* **Let the note breathe before it wobbles:** raise LFO/MSEG **DELAY** so vibrato or movement only kicks in after the note has settled.
* **In-key pitch runs:** turn on Scale Quantize and route a MSEG or Mod Env to `PRF: M.Pitch` — the stepped result always lands on scale tones.
* **Keep the sub clean:** turn off **SUB** routing on Reverb/Delay/Color in the Routing table so low end doesn't get smeared.

## License

This project is licensed under the GNU Affero General Public License v3.0 (AGPLv3) — see [LICENSE](LICENSE) for details.

This software is built with the **JUCE 8** framework. In accordance with JUCE 8's open-source licensing terms, this entire project is distributed under the AGPLv3.

The DSP and voice logic are carried over unchanged from **BassSynth** (same author), so the two plugins always sound identical for a given preset; only the interface differs.

## Credits

**Developer:** @kijyoumusic (OTODESK)

**Framework:** JUCE 8.0.x

**Target DAW:** Ableton Live 11 / 12

## Support

* **Social / Demo:** [@kijyoumusic](https://x.com/kijyoumusic)
* [![Website](https://img.shields.io/badge/Official%20Website-OTODESK-blue?style=for-the-badge)](https://otodesk4193.github.io/OTODESK_SITE/)
