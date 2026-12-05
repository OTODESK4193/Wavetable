# WAVETABLE

![Release](https://img.shields.io/badge/release-v1.1.5-blue)
[![Downloads](https://img.shields.io/github/downloads/OTODESK4193/Wavetable/total?color=brightgreen)](https://github.com/OTODESK4193/Wavetable/releases)
![License](https://img.shields.io/badge/license-AGPLv3-green)
![JUCE](https://img.shields.io/badge/JUCE-8.0.x-blue)
![Platform](https://img.shields.io/badge/platform-Windows-lightgrey)

[![Demo Video](https://img.shields.io/badge/YouTube-Demo%20Video-red?style=for-the-badge&logo=youtube)](https://www.youtube.com/watch?v=HNKUTONbrgI)
[![Full Guide Video](https://img.shields.io/badge/YouTube-Full%20Guide%20%2F%20Tutorial-red?style=for-the-badge&logo=youtube)](https://youtu.be/rinoGgHa-y4)

<a href="https://www.youtube.com/watch?v=HNKUTONbrgI">
  <img src="https://img.youtube.com/vi/HNKUTONbrgI/maxresdefault.jpg" width="700" alt="Wavetable Demo Video">
</a>

▶ **Demo Video:** https://www.youtube.com/watch?v=HNKUTONbrgI

<a href="https://youtu.be/rinoGgHa-y4">
  <img src="https://img.youtube.com/vi/rinoGgHa-y4/maxresdefault.jpg" width="700" alt="Wavetable Full Guide Video">
</a>

▶ **Full Guide / Tutorial:** https://youtu.be/rinoGgHa-y4

##
<img src="Assets/Main.jpg" width="700">

## Overview

**WAVETABLE** is a polyphonic wavetable synthesiser VST3 that pairs a proven synth engine with a fast, readable interface: the DSP is carried over unchanged from OTODESK's **BassSynth**, and the GUI is rebuilt on **Granular**'s ArcDial / dot-matrix visual language, with 11 switchable colour themes (including **Ableton Light**) and 11 functional tabs.

At the core sits a single wavetable oscillator with three independent **Morph** slots. Each slot can run any of **19 processing modes** — from simple bending and PWM to FFT-based spectral effects like Spec Gate, Spec Mirror and Harm Shift — so one wavetable can be pushed from a clean tone into a completely different spectral shape without swapping the table itself. 

V1.1.5 builds on the V1.1.x foundation — featuring 11 switchable colour themes including high-contrast **Ableton Light** with instant live-sync across every tab, combo box, and browser, the powerhouse **Arpeggiator & 16-Step Sequencer (ARP)** tab, **28 curated Factory presets with 100% embedded wavetables**, an upgraded **Intelligent Sound Generator ("GENERATE")** with a **right-click category filter window**, Poly/Mono Brass synthesis, and full utilization of all 20 embedded wavetables, plus major **Dual Filter upgrades**: true logarithmic Cutoff scaling (20 Hz–20 kHz, synced 1:1 with the enhanced Filter Curve display), symmetric single-filter bypass routing, automatic control disabling for unused algorithm parameters (`VOWEL` / `COMB MIX` / `24dB`), and click-free parameter smoothing across all 12 filter types. Complete with sub oscillator, 5-mode unison/detune, a 3-source/18-slot modulation matrix, IR-based Color engine, 3-band OTT + 12-band Soothe dynamics, reorderable 4-slot FX rack, 82-scale pitch quantizer, micro-crossfade de-clicking, clickable header **GUIDE** link, and 75%–200% scalable GUI.

**Design goal:** BassSynth's low end, viewed and shaped through a modern modulation-first GUI.

## What's New in V1.1.5

* **Fixed Browser Category Crash:** Resolved an access violation crash when switching categories (e.g., clicking `Factory`) in the **Wavetable Browser** and **Preset Browser** by adding bounds checks to all `ListBoxModel` callbacks and fixing the `updateContent()` / `selectRow()` update order.
* **Fixed Duplicate Guide Tab Opening:** Fixed a bug where clicking the top-left **WAVETABLE** logo opened the guide twice in the browser.

## Key Features

### Wavetable Oscillator & Morph

* **20 embedded factory wavetables** (bass, growls, vocals, saws, FM, organ, digital/metallic shapes) plus 14 mathematical tables loaded via drag-and-drop or the **WT BROWSE** panel; **◀ ▶** steps through the list, **RND** jumps to a random one.
* **Formula Generator (Real-time Mathematical Wavetable Synthesizer)**: Built into the **WT BROWSE** panel, allowing custom wavetables to be built from math expressions. Supports advanced logic including **ternary operators (`? :`)**, **comparison operators (`<`, `>`, `<=`, `>=`, `==`, `!=`)**, and **logical operators (`&&`, `||`)**. Features **3 MOD slots** with 4-state link modes (**`x`** for phase slope, **`X`** for phase window × Pos link, **`y`** for static offset, **`Y`** for frame y-gradient) that dynamically inject modulation math into the formula with live mini-scope visualization and 1-click wavetable update / WAV export.
* **3 independent Morph slots (A/B/C)**, each with **19 modes**: Bend, PWM, Sync, Mirror, Fold, Quantize, Saturate, Random Amp, Vocode, Harm Stretch, Spec Cut, Form Scale, Spec Blur, Odd/Even, Ring Lock, Harm Shift, Spec Gate, Spec Mirror. Every slot has its own AMOUNT and SHIFT.
* **DSP Refinements & Click Elimination**: Mode 4 Asymmetry adopts Mirror Point mapping, Mode 3 Phase Repeat features windowed sync, Mode 8 Random Amp boundary alignment, Phase Bend CPU optimization, and Harm Stretch physical inverted functions for crystal-clear playback.
* **Micro-Crossfade De-Clicking**: Zero-latency micro-crossfades on note onsets, cycle transitions, and arp step boundaries completely eradicate transient clicks.
* **FM** with selectable modulator wave and continuous **FM RATIO** (phase-locked).
* **High-power 5-mode unison/detune** (Classic / Linear / Exp / Drift / Chorus) up to 12 voices with **Hybrid Gain Compensation** (+3.5 dB boost at 12 voices), voice-scaled spread boost, and phase-cancellation prevention for massive super-saw and chorus soundscapes. Plus stereo WIDTH and slow analog DRIFT.
* **Pitch envelope** (P.DECAY / P.TIME) for percussive pitch drop, independent of the amp envelope.
* **Sub oscillator** (4 waves) with its own level/pitch, routable to its own bus.
* **Distortion & Sine Shaper** (Drive, Shaper amount, bitcrush Rate/Bits) ahead of the filters.

### Dual Multi-Mode Filter

<img src="Assets/Filter.jpg" width="700">

* **Two independent filters (A/B)**, each with **12 types**: LPF, HPF, BPF, Notch, Comb, Analog Ladder LPF, **Vowel** (A–E–I–O–U formant morph), **Comb+** (DC-free dry/wet comb), **Phaser** (4/8-stage stereo all-pass), **Diode Acid** (TB-303 style), **Sample & Hold** (decimator), and **Drive SVF** (MS-20/OTA style).
* **True Logarithmic Cutoff Scaling (20 Hz – 20 kHz)**: Gives generous, octave-even precision across the critical 200 Hz–4 kHz sweet spot, synced 1:1 with the real-time Filter Curve frequency axis and modulation ring display.
* **Smart Context-Aware Controls**: `VOWEL` activates only for Vowel, `COMB MIX` / `WET MIX` activates only for Comb+ and Phaser, `24dB` / `8-STG` activates only for supported modes, and `MIX` activates only when both A and B are enabled — unused knobs/buttons automatically grey out.
* **Symmetric Serial / Parallel routing** with a live signal-flow diagram (single active filter cleanly outputs 100% on either A or B) and an enhanced real-time Filter Curve (50 Hz–10 kHz grid, 200 Hz–4 kHz sweet-spot highlight, and live cutoff frequency badges).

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

### Arpeggiator & 16-Step Sequencer (ARP Tab)

<img src="Assets/ARP.jpg" width="700">

* **Dedicated Performance Hub**: Complete polyphonic/monophonic arpeggiator and step sequencing suite tightly synced to DAW transport (PPQ lock).
* **25 Arpeggiator Patterns**: Up, Down, Up-Down, Down-Up, Up-Down (Incl), Converge, Diverge, Pedal Low, Pedal High, As Played, Random, Random Walk, Chord, Inward, Outward, Thumb Bass, Pinky Top, Zig-Zag, Spiral Up, Spiral Down, Brownian Walk, Double Step Up, Double Step Down, Leapfrog, Strum.
* **Basic Controls**: LATCH mode, DAW SYNC (13 divisions: 1/1 to 1/32, dotted & triplet) or free rate (1.0–30.0 Hz), GATE (1%–200%), SWING (-50% to +50%), OCTAVES (1–4), OFFSET (-12 to +12 st), REPEAT (1–4), and ACCENT.
* **32-Step Euclidean Rhythm Generator**:
  - Algorithmic geometric rhythm generation (STEPS 1–32, HITS 1–32, OFFSET 0–31) with real-time circular Euclidean radar display.
  - **Euclid SyncRND**: Automatically re-rolls the rhythm offset at host-synced intervals (1/1 to 1/32) for ever-evolving polymetric grooves.
* **Humanize**: Independent **HUMAN VEL** and **HUMAN TIME** knobs introduce natural timing deviations and velocity humanization.
* **Integrated Scale Quantizer**:
  - Snaps arpeggiated pitches to **82 musical scales** (Western modes, Pentatonics, Japanese/Asian traditional, Symmetric, and Chords) with real-time active scale tone readouts. Fully synchronized bidirectionally with the CONFIG tab.
* **5-Tier 16-Step Sequencer**:
  - **Loop**: Custom drag-adjustable loop start and loop end markers for arbitrary sub-loop lengths (e.g. 3, 5, 7, 12 steps).
  - **Velocity**: Per-step dynamic velocity bar graph.
  - **Duration (Gate / Tie)**: Per-step gate scaling with **Tie** mode for seamless legato slides.
  - **Octave**: Per-step octave shifts (-2, -1, 0, +1, +2).
  - **Step**: Individual step active toggle (Note / Rest).
  - **Step Seq SyncRND**: Host-synced pattern randomization that strictly respects the defined LOOP range and smoothly resets playback to the loop head without stutter or clicks.
* **Independent Engine Architecture**: Euclidean rhythm and 16-step sequencer run 100% independently or can be layered together for unprecedented polyrhythmic complexity.

### Intelligent Sound Generator ("GENERATE" Button)

* **1-Click Sound Design & Right-Click Category Window**: Located on the top-left of the header, left-clicking `GENERATE` algorithmically synthesizes high-grade, production-ready patches across 7 categories (**Bass, Brass [Poly & Mono], Leads, Mallets, Organ, Pads, Plucks**), leveraging both core tables and all **20 embedded wavetables**.
* **Right-Click Target Filter Window**: Right-clicking `GENERATE` opens a dedicated **GENERATE TARGETS** window where you can freely toggle multiple categories (with `All On`, `All Off`, and in-window `GENERATE` buttons) without the popup closing after every click.
* Follows disciplined acoustic rules: safeguards low-end mono integrity on bass patches, assigns appropriate polyphony per category (including Poly Brass), dials in musical filter envelopes, bounds OTT to sweet spots, and keeps reverb/delay clean.

### CONFIG

<img src="Assets/Config.jpg" width="700">

* **Source smoothing**: independent one-pole smoothing for Velocity, Vel>n (gate) and Trig.Ran.
* **Scale Quantizer**: **82 scales** — western modes, pentatonics, Japanese/Asian scales (Hirajoshi, In-Sen, Iwato, Kumoi, Yo…), symmetric/synth scales, chord tones — snapping Master Pitch and Arpeggiator notes to the nearest scale tone with live note visualization.
* **11 colour themes**: Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic, and **Ableton Light** (grey surface with high-visibility orange & cyan-blue arcs) — follows all 11 tabs, knobs, and panels.
* **Signal-flow diagram** showing the live OSC/SUB routing across every stage, from oscillator to limiter.

### Scalable Interface

* Resizable window from **75% to 200%** with fixed aspect ratio constraint (base size: 1180 × 800 px). Fully vector-rendered dials, scopes, and graphs maintain razor-sharp clarity on HiDPI / 4K displays.

### Preset Browser

**28 curated factory presets** across 9 categories (Bass, Brass, Arp, Color, Leads, Mallets, Organ, Pads, Plucks) with **100% embedded wavetables** (zero external file dependencies), loaded instantly by click, stepped with **◀ ▶** or the keyboard, saved with a name via the browser. User presets are stored in **Documents/WavetablePresets/**. Click the top-left **W A V E T A B L E** logo at any time to open the interactive HTML Guide.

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
| Type | 12 types | LPF | LPF, HPF, BPF, Notch, Comb, Analog Ladder, Vowel, Comb+, Phaser, Diode Acid, Sample & Hold, Drive SVF |
| Cutoff | 20 – 20000 Hz (true log) | 20000 Hz | True logarithmic scaling synced 1:1 with the Filter Curve (200 Hz–4 kHz centered) |
| Reso | 0.0 – 1.0 | 0.0 | Resonance / feedback amount (smoothly interpolated across all 12 modes) |
| Vowel / Comb Mix | 0.0 – 1.0 | 0.0 / 0.5 | Auto-enabled only when used (`Vowel` / `Comb+` & `Phaser`) |
| 24dB / 8-STG | Off / On | Off | Cascades LPF/HPF/BPF/Notch/Drive SVF (24 dB) or Phaser (8-stage); auto-disabled otherwise |
| A / D / S / R | 0.001 – 5.0 s / 0–1 | 10ms/200ms/50%/300ms | Filter envelope, scaled by ENV AMT |
| Routing / Mix | Serial, Parallel / 0.0–1.0 | Serial / 0.5 | Mix applies when both A & B are ON; single active filter outputs 100% |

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

### Arpeggiator (ARP)

| Parameter | Range | Default | Description |
|---|---|---|---|
| ARP On / Latch / Sync | Off/On, Off/On, Off/On | Off / Off / On | Enable arpeggiator / sustain notes / tempo-sync |
| Pattern | 25 types | Up | Up, Down, Up-Down, Down-Up, Converge, Diverge, Random, Walk, Chord, Strum... |
| Rate | 1/1 – 1/32 (synced) or 1.0 – 30.0 Hz | 1/16 / 8.0 Hz | Sync mode follows host tempo (inc. dotted/triplet) |
| Gate / Swing | 10% – 200% / -50% – +50% | 80% / 0% | Note duration percentage / swing groove |
| Octaves / Offset | 1 – 4 oct / -12 – +12 st | 1 / 0 st | Arp octave span / semitone pitch offset |
| Repeat / Accent | 1 – 4 / -100% – +100% | 1 / 0% | Note repeat per step / dynamic accentuation |
| Euclid On / Steps / Hits | Off/On / 1 – 32 / 1 – 32 | Off / 16 / 16 | Algorithmic Euclidean rhythm generator |
| Euclid Offset / Sync RND | 0 – 31 / Off/On | 0 / Off | Rhythm phase shift / auto-randomize offset on synced intervals |
| Euclid Sync Rate | 1/1 – 1/32 | 1/4 | Interval for Euclid Sync RND |
| Human Vel / Human Time | 0% – 100% / 0% – 100% | 0% / 0% | Micro-velocity humanization / timing drift |
| Scale Quantize / Key / Scale | Off/On / C–B / 82 types | Off / C / Minor | Snaps notes to active scale; synced with CONFIG tab |
| Step Seq On | Off/On | Off | 5-tier 16-step sequencer activation |
| Loop Start / Loop End | Step 1 – 16 / Step 1 – 16 | 1 / 16 | Sub-loop range markers for arbitrary loop lengths |
| Step Velocity (1–16) | 0.0 – 1.0 | 1.0 | Visual bar graph volume control per step |
| Step Duration / Tie (1–16) | 0.0 – 1.0 / Off/On | 0.8 / Off | Step gate length / Tie to next step (legato slide) |
| Step Octave (1–16) | -2 – +2 oct | 0 | Per-step octave shift |
| Step Active (1–16) | Rest / Note | Note | Step trigger enable/mute |
| Step Seq Sync RND / Rate | Off/On / 1/1 – 1/32 | Off / 1/4 | Auto-randomize sequencer pattern at synced beat intervals |

### FX

| FX | Parameters |
|---|---|
| **Chorus** | Mix, Depth, Speed (0.05–8 Hz), Tone, Width |
| **Delay** | Time (10ms–2s), Feedback (0–0.95), Mix, Damping, Duck, Ping-Pong, Sync |
| **Reverb** | Mix, Size, Width, Decay, Damp, Pre-Delay |
| **Amp** | Type (Stack/Modern/Vintage), Drive, Mix, Presence, Tone |

### CONFIG

| Parameter | Range | Default | Description |
|---|---|---|---|
| Vel / Vel>n / Trig.Ran Smooth | 0.0 – 1.0 | 0.2 | Source smoothing |
| Vel>n Threshold | 1 – 127 | 120 | |
| Scale Quantize | Off / On | Off | Snaps Master Pitch and Arp to scale tones |
| Key / Scale | C–B / 82 types | C / Natural Minor | 82 scales (Western, Pentatonic, Asian, Symmetric, Chords) |
| Color Theme | 11 themes | Midnight | Includes Ableton Light; updates all tabs and knobs live |

## Signal Flow

```
MIDI In
   │
   ▼
[Arpeggiator / Step Sequencer] (25 patterns, 32-step Euclid, 5-tier 16-step seq, Scale Quantize)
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

11 themes selectable from CONFIG: **Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic, and Ableton Light.** Every knob, panel and waveform display follows the theme; it is a display-only parameter and never changes the audio.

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

1. Download `Wavetable1.1.5.vst3` from the Releases page (or build it — see below).
2. Copy it to your VST3 directory:
   ```
   C:\Program Files\Common Files\VST3\
   ```
3. Rescan plugins in your DAW.

`PLUGIN_CODE = Wvt5` and `PRODUCT_NAME = Wavetable1.1.5`, so it coexists cleanly with `Wavetable1.1.0`–`1.1.4` and BassSynth in your DAW without conflicting.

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

* **Instant Patch Inspiration:** Hit the header **GENERATE** button to quickly spawn acoustic-guided patches across Bass, Brass, Leads, Mallets, Organ, Pads, and Plucks.
* **Polymetric Rhythms with ARP:** Enable both **EUCLID** and **STEP SEQ**. Set Euclid to 7 hits over 16 steps and Step Seq Loop to 12 steps. The intersecting rhythms generate rich, evolving patterns that never feel static.
* **Generative Ambient Sequences:** Turn on **STEP SEQ** and **SYNC RND** (set to 2 or 4 bars). Pair with a lush reverb and high delay feedback to create an ever-transforming ambient soundscape.
* **Glitch-Free Acid Basslines:** Set Arp pattern to **Random Walk** or run the **16-Step Sequencer**, toggle **Tie** on selective steps, and route MSEG to Filter Cutoff. The built-in micro-crossfades ensure ultra-punchy attacks with zero clicks.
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
