# WAVETABLE Quick Manual (English)

**English** | [日本語](Wavetable_Manual_JP.md)

---

## Contents

1. [Make a sound](#1-make-a-sound)
2. [Layout](#2-layout)
3. [MAIN tab](#3-main-tab)
4. [FILTER tab](#4-filter-tab)
5. [LFO tab](#5-lfo-tab)
6. [MSEG tab](#6-mseg-tab)
7. [ENV tab](#7-env-tab)
8. [MATRIX tab](#8-matrix-tab)
9. [COLOR tab](#9-color-tab)
10. [DYN tab](#10-dyn-tab)
11. [FX tab](#11-fx-tab)
12. [ARP tab](#12-arp-tab)
13. [CONFIG tab](#13-config-tab)
14. [Presets](#14-presets)
15. [Tips](#15-tips)

---

## 1. Make a sound

**OTODESK / Polyphonic Wavetable Synth (VST3 / Standalone)**

WAVETABLE plays back a single wavetable through three Morph slots, a sub oscillator, dual filters, a full modulation section (LFO / MSEG / Mod Env / 18-slot Matrix), Color (IR-based tone shaping), OTT + Soothe dynamics, a reorderable FX rack, and a feature-packed Arpeggiator & 16-Step Sequencer.

### Installation

1. Copy `Wavetable.vst3` to:
   ```
   C:\Program Files\Common Files\VST3\
   ```
2. Rescan plugins in your DAW.

### First steps

1. Play a MIDI keyboard — the plugin comes with a wavetable already loaded.
2. Click the **GENERATE** button in the top-left header to instantly roll production-ready sounds across 7 musical categories.
3. Use **WT BROWSE** in the header to pick a different wavetable, step through with **◀ ▶**, or press **RND** for a random table.
4. Click the preset name field (top centre) to open the preset browser and load a curated favorite factory patch.
5. Drag the bottom-right corner of the window to freely scale the GUI from **75% to 200%** with a fixed aspect ratio.

---

## 2. Layout

At the top: **SOURCE / WAVETABLE SHAPE** always shows the currently selected wavetable's cycle, and **OUTPUT / DYNAMIC STREAM** shows the live output as a dot-matrix stream — this area switches to a filter curve on the FILTER tab, and to an OTT/Soothe visualizer on the DYN tab.

Below that are **11 tabs**:

| Tab | Contents |
|-----|----------|
| **MAIN** | Wavetable oscillator, Morph A/B/C, Distortion & Shaper, Amp Envelope, Routing table, Sub Osc, Performance |
| **FILTER** | Routing (Serial/Parallel diagram + OSC/SUB), Filter A & B (9 types, 12/24 dB) |
| **LFO** | LFO 1–3, each with waveform + live playhead display, Smooth & Delay features |
| **MSEG** | MSEG 1–2, drag-editable curve, 13 presets, Loop, live playhead |
| **ENV** | Mod Envelope 1–3, Speed knob, 9 ADSR presets, live curve |
| **MATRIX** | 18-slot modulation matrix, 2-column view, per-lane polarity |
| **COLOR** | IR tone generator (8 types) + Learn + Sparkle Arp |
| **DYN** | 3-band OTT + 12-band Soothe, each with OSC/SUB routing |
| **FX** | Chorus / Delay / Reverb / Amp, drag to reorder, live visuals |
| **ARP** | 25-pattern Arpeggiator, 32-step Euclidean rhythm generator, Humanize, 82-scale quantizer, 5-tier 16-step sequencer |
| **CONFIG** | Velocity/Trig smoothing, 82-Scale Quantizer, 10 Colour Themes, Signal-flow diagram |

> **Right double-click a knob** to reset it to its default value. **Double-click** to type an exact value. The tab order follows the actual signal path (… → COLOR → DYN → FX → ARP).

---

## 3. MAIN tab

- **WT BROWSE / FORMULA Mode**:
  - **Stock Wavetables**: Browse & load 13 factory wavetables via list or drag-and-drop.
  - **Formula Mode (Mathematical Wavetable Synthesizer)**: Build 256-frame × 2048-sample custom wavetables from math expressions in real time.
    - **Advanced Operator Support**: Fully supports arithmetic, trig functions, **ternary operators (`? :`)**, **comparison operators (`<`, `>`, `<=`, `>=`, `==`, `!=`)**, and **logical operators (`&&`, `||`)** for conditional waveform shaping (e.g., `x < 0.5 ? sin(t) : 0` for PWM pulse morph, clipping, and zone modulation).
    - **3 MOD Slots (4-State Link)**: Toggle between **`x`** (phase slope), **`X`** (phase window × Pos link), **`y`** (static offset), and **`Y`** (frame y-gradient) modes to dynamically inject modulation into formulas.
    - **Live Mini Scope & Wavetable Export**: Inspect waveform live, click "Update Wavetable" to send to synth engine, or click "Save as WAV..." to export.
- **WAVETABLE**: LEVEL / POS / PITCH / P.DECAY / P.TIME (pitch envelope) / DRIFT / UNISON (up to 12 voices) / DETUNE / WIDTH / FM AMT / FM RATIO / FM MOD wave / DET MODE (5 distribution modes)
  - **Hybrid Gain Compensation & Spread Boost**: Prevents volume loss at 12 voices (+3.5 dB output boost compared to legacy standard), with evenly spaced phase initialization to eliminate phase cancellation for massive super-saws.
- **MORPH A / B / C**: mode combo (19 types) + AMOUNT + SHIFT, independent per slot
- **DISTORTION & SHAPER**: Drive, Sine Shaper, bitcrush Rate/Bits
- **AMP ENVELOPE**: A / D / S / R for the main amplitude
- **ROUTING table**: which bus (OSC / SUB) each downstream effect is applied to — this is a *routing* switch, not an on/off; turn effects on/off on the FX / DYN tab cards
- **SUB OSC**: wave, level, pitch
- **PERFORMANCE**: Gain, Master Pitch, Poly, Vel Sens, Glide, Ceiling, Legato, Limiter

> **Effect ON/OFF only lives on the FX / DYN tab cards.** The Routing table here (and the matching OSC/SUB buttons on each card) only decides *which bus* an already-enabled effect reaches.

---

## 4. FILTER tab

Two independent filters, **A** and **B**, each with 9 types: LPF, HPF, BPF, Notch, Comb, Analog Ladder LPF, **Vowel** (formant morph A–E–I–O–U), **Comb+** (dry/wet comb), **Phaser**. Toggle **24dB** to cascade for a steeper slope. Each filter has its own **A/D/S/R** envelope with **ENV AMT**.

**ROUTING**: Serial or Parallel, shown as a live diagram — inactive paths grey out, and the line thickness reflects the current **MIX** value.

- **Serial**: MIX sets how much of filter B is blended in after A.
- **Parallel**: MIX sets the balance between A and B.

The filter curve shown in the OUTPUT area always reflects the true modulated cutoff/resonance/vowel, including anything the Matrix is doing to it.

---

## 5. LFO tab

Three LFOs, each with:

- **WAVE**: Sine / Saw / Pulse / Random (S&H) / Triangle
- **TRIG**: Free (runs continuously, syncs across voices) / Retrig / One-Shot
- **SYNC + BEAT**: tempo-locked rate (13 divisions, 1/32 – 16 bars) instead of free Hz
- **RATE / AMOUNT**
- **SMOOTH**: rounds the raw waveform with a one-pole low-pass (up to ~350 ms) — turns stepped Random/Pulse into soft, continuous movement without changing the underlying wave choice
- **DELAY**: holds the LFO at zero for a set time after each note-on, then fades it in — useful for "let the note settle, then start moving"

Each LFO draws its shape with a live playhead and a shaded AMOUNT range.

---

## 6. MSEG tab

Two multi-segment envelope generators with a draggable graph:

- **Double-click** an empty spot to add a node, double-click an existing node to remove it
- **Alt + drag** a segment to bend its curve
- **ON / LOOP / SYNC** stacked vertically; **LOOP ON** cycles continuously like an LFO, **LOOP OFF** plays once and holds the last value
- **TRIG / BEAT / PRESET** stacked vertically; **PRESET** opens **13 curve shapes** — Ramp Up/Down, Triangle, Sine-ish, Square, Stairs Up, Perc Hit, Plateau, Zigzag, Bounce, S-Curve, Double Hump, plus **Init** to restore the default shape
- **RATE / AMOUNT / DELAY** knobs (Delay works the same as on the LFO tab)

---

## 7. ENV tab

Three modulation envelopes (separate from the main amp envelope), each with:

- **A / D / S / R** knobs and a **SPEED** knob that scales A/D/R together (0.25×–8×, Sustain unaffected)
- **PRESET** button: **9 ADSR shapes** — Fast Pluck, Perc Snap, Piano-ish, Pad Swell, Slow Swell, Organ Hold, Bowed, Full Sustain, plus **Init**
- A live curve with a playhead that tracks Attack/Decay/Sustain/Release in real time — it plays all the way through Release after note-off instead of cutting off early

---

## 8. MATRIX tab

18 modulation slots (2-column layout). Each row: **Source → Destination**, a bipolar **Amount** slider, and its own **UNI/BI** toggle.

- **12 sources**: Mod Env 1–3, LFO 1–3, MSEG 1–2, Velocity, Vel>n (gated at a threshold), Trig.Ran (per-note random hold)
- **30 destinations**: wavetable position/FM/morph amounts and shifts, both filters' cutoff/reso/vowel/mix, pitch (master + FM ratio + pitch envelope), distortion, Color mix, and both LFOs' rate
- Modulated destination knobs show a **white arc** for the reachable range and a dot for the live effective value

**One source, many destinations**: assign the same LFO or Mod Env to several rows with different Amounts/polarities to move multiple things together.

---

## 9. COLOR tab

An impulse-response-based tone shaper with **8 IR types**: Crystal Saw, Shimmer PWM, Harmonic Bell, Stacked Shimmer, Crystal Pluck, Metallic Bar, Glass Shimmer, Ring Sparkle.

- **MIX / IR VOL / PRE HPF / POST HPF / ATTACK / DECAY** shape the IR
- **TILT** (dark ↔ bright) and **SPREAD** (stereo width) reshape the generated IR itself
- **LEARN**: hold a chord, click Learn, then click again to generate an IR derived from what you played
- **Sparkle Arp**: a lightweight companion arpeggiator layered on top (wave, mode, octave, speed, level)

---

## 10. DYN tab

- **OTT** (3-band upward/downward compression): DEPTH, TIME, UPWARD, DOWNWARD, GATE, OUT GAIN, plus crossover frequencies and per-band UP/DOWN/GAIN. A live meter shows each band's level and how much gain is being applied.
- **SOOTHE** (12-band resonance suppressor): DEPTH, SELECT, SHARP, FOCUS — ducks whichever band sticks out above the local spectral average, shown as a real-time band display.
- Both run independently of the COLOR tab and have their own **OSC/SUB** routing and **PRESET** menus.

---

## 11. FX tab

Four effects — **Chorus, Delay, Reverb, Amp** (cabinet simulator) — drag any card's header to reorder the signal chain. Each card shows a live visual of what it's doing (chorus wobble, delay taps, reverb tail, amp frequency response) and has a **PRESET** menu. Each effect has its own **OSC/SUB** routing.

---

---

## 12. ARP tab

<img src="ARP.jpg" width="700">

A next-generation polyphonic and monophonic performance powerhouse locked directly to DAW transport (PPQ sync). It unites 25 arpeggiator patterns distilled from legendary synthesizers, an algorithmic 32-step Euclidean rhythm generator, humanization (velocity and timing micro-drift), 82-scale pitch quantization, and a 5-tier 16-step sequencer with custom sub-loop ranges.

### 1. BASIC CONTROLS & PATTERNS (Left Section)

- **ARP ON / LATCH / SYNC**:
  - **ARP ON**: Master toggle for the arpeggiator.
  - **LATCH**: Keeps arpeggios running continuously after releasing keys.
  - **SYNC**: Locks tempo to the host DAW. When OFF, **RATE (Hz)** enables free-running rates from 1.0 to 30.0 Hz.
- **25 Arpeggiator Patterns (PATTERN)**:
  - Standard: `Up`, `Down`, `Up-Down`, `Down-Up`, `Up-Down (Incl)`
  - Converging / Diverging: `Converge`, `Diverge`
  - Pedal styles: `Pedal Low`, `Pedal High`
  - Sequential / Generative: `As Played`, `Random`, `Random Walk`
  - Chords & Classic Classics: `Chord`, `Inward`, `Outward`, `Thumb Bass` (rooted bass note with high lead lines), `Pinky Top` (anchored top note with climbing bass), `Zig-Zag`, `Spiral Up`, `Spiral Down`, `Brownian Walk` (smooth random motion), `Double Step Up`, `Double Step Down`, `Leapfrog`, `Strum` (guitar-style strumming).
- **Performance Knobs**:
  - **BEAT / RATE**: Synced divisions (13 stages: 1/1 to 1/32, including dotted and triplet) or free Hz.
  - **GATE**: Note length ratio (10% to 200%) from tight staccato to overlapping legato.
  - **SWING**: Shuffle / swing groove (-50% to +50%).
  - **OCTAVES**: Octave expansion range (1 to 4 octaves).
  - **OFFSET**: Global pitch transposition (-12 to +12 semitones).
  - **REPEAT**: Note repetition per step (1 to 4 repeats).
  - **ACCENT**: Dynamic emphasis on accented beats (-100% to +100%).

### 2. EUCLIDEAN RHYTHM & HUMANIZE (Center Section)

- **EUCLIDEAN RHYTHM (Geometric Polyrhythm Generator)**:
  - **EUCLID ON**: Toggles Euclidean rhythm generation.
  - **STEPS** (1–32) / **HITS** (1–32) / **OFFSET** (0–31): Algorithmic spacing of hits evenly across the step length. The circular radar display plots the geometric hit distribution and tracks playhead rotation in real time.
  - **SYNC RND (Euclid)**: Automatically randomizes pattern OFFSET at designated host-synced musical intervals (1/1 to 1/32) to generate continuously evolving polyrhythms.
- **HUMANIZE**:
  - **HUMAN VEL** (0%–100%): Injects subtle, musical variations into keystroke velocity.
  - **HUMAN TIME** (0%–100%): Adds micro-timing deviations to break up rigid quantization.

### 3. SCALE QUANTIZE (Pitch Quantization)

- **SCALE QUANTIZE ON / ROOT KEY / SCALE TYPE**:
  - Automatically snaps all generated arpeggio and sequencer pitches to the selected musical scale.
  - **82 Musical Scales**: Covers Western modes, natural/harmonic/melodic minors, pentatonics, Asian & Japanese traditional scales (Hirajoshi, In-Sen, Iwato, Kumoi, Yo), ethnic scales, symmetric scales, and chord triads/seventh intervals.
  - Active scale tones are highlighted on-screen in real time.
  - *Note: Fully synchronized bidirectionally with the CONFIG tab.*

### 4. 16-STEP SEQUENCER (Right Section: 5-Tier Bar Graph Editor)

- **STEP SEQ ON**: Activates the 16-step sequencer.
- **5 Intuitive Editor Tiers**:
  1. **LOOP Tier**: Drag loop start and loop end markers to set custom sub-loop lengths (e.g. 3, 5, 7, or 12 steps) for polymetric odd-meter loops.
  2. **VELOCITY Tier**: 16 draggable bar graphs to dynamically paint volume per step.
  3. **DURATION (Gate / Tie) Tier**: Adjust step gate length via vertical bars. Click the top area to enable **Tie**, creating smooth legato slides into the following note.
  4. **OCTAVE Tier**: Transpose steps individually across -2, -1, 0, +1, or +2 octaves.
  5. **STEP (Active) Tier**: Click to toggle individual steps between Note (active) and Rest (muted).
- **SYNC RND (Step Seq)**:
  - Automatically rolls new sequencer patterns at selected host intervals (1/1 to 1/32).
  - When triggered, playback cleanly resets to the loop head and strictly respects defined LOOP boundaries without clicks or stutter.
- **LED Playhead Tracking**: Visual indicators light up each active step as it plays.

### 5. Independent Engine Architecture

- The Euclidean Rhythm generator and the 16-Step Sequencer operate completely independently.
- When both are engaged, they intertwine (e.g., a 12-step pitch sequence evaluated through a 7-over-16 Euclidean rhythm mask), forming rich polyrhythms that never sound repetitive.

### 6. Micro-Crossfade De-Clicking

- Built-in zero-latency micro-crossfading eliminates transient clicks and pops at note boundaries and loop cycles, preserving razor-sharp attack transients while keeping audio pristine.

---

## 13. CONFIG tab

<img src="Config.jpg" width="700">

- **VELOCITY / VEL>N / TRIG.RAN**: Independent smoothing (and threshold, for Vel>n) for these three modulation sources.
- **MASTER PITCH / SCALE QUANTIZE**: Turn on Scale Quantize and pick a Root Key + one of **82 scales** — Master Pitch, Matrix modulations to `PRF: M.Pitch`, and Arpeggiator notes automatically snap to the nearest scale tone. Active scale notes are displayed live.
- **APPEARANCE**: **10 colour themes** (Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic) — display-only, immediately updating all 11 tabs, dials, and visualizers.
- **SIGNAL FLOW diagram**: Real-time interactive routing diagram showing OSC and SUB paths across each synthesis stage.

---

## 14. Presets

Click the preset name field (top centre) to open the browser.

- **23 Curated Favorite Presets**: Production-ready sounds across 9 categories (Bass, Brass, Arp, Color, Leads, Mallets, Organ, Pads, Plucks).
- Click a row to load instantly; step through with **◀ ▶** or arrow keys.
- **Saving**: Type a name and Save. User presets are stored as `.xml` in `Documents/WavetablePresets/`.
- **GENERATE Button**: Located at the top-left of the header, algorithmically spawns new, acoustically balanced patches across 7 musical categories with one click.

---

## 15. Tips

- **Instant Inspiration:** Hit the header **GENERATE** button to immediately get production-grade bass, lead, pad, or pluck sounds with proper acoustic balancing.
- **Polymetric Rhythms with ARP:** Enable both **EUCLID** and **STEP SEQ**. Set Euclid to 7 hits over 16 steps and Step Seq Loop to 12 steps. The intersecting rhythms generate rich, evolving patterns that never feel static.
- **Generative Ambient Sequences:** Turn on **STEP SEQ** and **SYNC RND** (set to 2 or 4 bars). Pair with a lush reverb and high delay feedback to create an ever-transforming ambient soundscape.
- **Glitch-Free Acid Basslines:** Set Arp pattern to **Random Walk** or run the **16-Step Sequencer**, toggle **Tie** on selective steps, and route MSEG to Filter Cutoff. The built-in micro-crossfades ensure ultra-punchy attacks with zero clicks.
- **Fatten a bass:** Enable the Sub Oscillator, set Detune Mode to Exp with 4–6 unison voices, and route a slow MSEG to `FLT A: Cutoff`.
- **Glassy pads:** Morph Spec Gate or Odd/Even with a slow LFO on Amount, paired with the Glass Shimmer Color IR.
- **Metallic/bell tones:** Morph Ring Lock or Harm Shift, paired with the Metallic Bar or Ring Sparkle Color IR.
- **Smoother modulation without changing the shape:** Raise LFO SMOOTH instead of switching waveform.
- **Let the note breathe:** Raise LFO/MSEG DELAY so movement only kicks in once the note has settled.
- **In-key pitch runs:** Turn on Scale Quantize and route a MSEG or Mod Env to `PRF: M.Pitch`.
- **Keep the sub clean:** Turn off SUB routing on Reverb/Delay/Color in the Routing table.

### Audio drops out / high CPU

- Lower **POLY** on the MAIN tab (e.g. 24 → 12).
- Turn off unused Morph slots (Amount = 0 skips spectral processing entirely) and unused FX slots.

### Resizing the Window

- Drag the bottom-right corner of the plugin window to scale the GUI anywhere from **75% to 200%**. Aspect ratio is automatically locked, and all UI elements scale cleanly on 4K and Retina displays.

---

## License

This software is distributed under the **AGPLv3**. The DSP is carried over unchanged from BassSynth (same author).

---

**Developer:** @kijyoumusic (OTODESK)
[X (Twitter)](https://x.com/kijyoumusic) | [Official Website](https://otodesk4193.github.io/OTODESK_SITE/)
