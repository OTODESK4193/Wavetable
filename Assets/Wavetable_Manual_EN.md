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
12. [CONFIG tab](#12-config-tab)
13. [Presets](#13-presets)
14. [Tips](#14-tips)

---

## 1. Make a sound

**OTODESK / Polyphonic Wavetable Synth (VST3 / Standalone)**

WAVETABLE plays back a single wavetable through three Morph slots, a sub oscillator, dual filters, a full modulation section (LFO / MSEG / Mod Env / 18-slot Matrix), Color (IR-based tone shaping), OTT + Soothe dynamics, and a reorderable FX rack.

### Installation

1. Copy `Wavetable.vst3` to:
   ```
   C:\Program Files\Common Files\VST3\
   ```
2. Rescan plugins in your DAW.

### First steps

1. Play a MIDI keyboard — the plugin comes with a wavetable already loaded.
2. Use **WT BROWSE** in the header to pick a different wavetable, or step through them with **◀ ▶**, or press **RND** for a random one.
3. Click the preset name field (top centre) to open the preset browser and load a factory patch.

---

## 2. Layout

At the top: **SOURCE / WAVETABLE SHAPE** always shows the currently selected wavetable's cycle, and **OUTPUT / DYNAMIC STREAM** shows the live output as a dot-matrix stream — this area switches to a filter curve on the FILTER tab, and to an OTT/Soothe visualizer on the DYN tab.

Below that are **10 tabs**:

| Tab | Contents |
|-----|----------|
| **MAIN** | Wavetable oscillator, Morph A/B/C, Distortion & Shaper, Amp Envelope, Routing table, Sub Osc, Performance |
| **FILTER** | Routing (Serial/Parallel diagram + OSC/SUB), Filter A & B (9 types, 12/24 dB) |
| **LFO** | LFO 1–3, each with waveform + live playhead display |
| **MSEG** | MSEG 1–2, drag-editable curve, 13 presets, Loop, live playhead |
| **ENV** | Mod Envelope 1–3, Speed knob, 9 ADSR presets, live curve |
| **MATRIX** | 18-slot modulation matrix, 2-column view, per-lane polarity |
| **COLOR** | IR tone generator (8 types) + Learn + Sparkle Arp |
| **DYN** | 3-band OTT + 12-band Soothe, each with OSC/SUB routing |
| **FX** | Chorus / Delay / Reverb / Amp, drag to reorder, live visuals |
| **CONFIG** | Velocity/Trig smoothing, Scale Quantizer, Colour Theme, Signal-flow diagram |

> **Right double-click a knob** to reset it to its default value. **Double-click** to type an exact value. The tab order follows the actual signal path (… → COLOR → DYN → FX).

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

## 12. CONFIG tab

- **VELOCITY / VEL>N / TRIG.RAN**: independent smoothing (and threshold, for Vel>n) for these three modulation sources
- **MASTER PITCH / SCALE QUANTIZE**: turn on Scale Quantize and pick a Key + one of **70 scales** (western modes, pentatonics, Japanese/Asian scales, symmetric scales, chord tones) — Master Pitch and any modulation routed to `PRF: M.Pitch` snap to the nearest scale tone. The current scale's notes are shown live.
- **APPEARANCE**: **10 colour themes** (Midnight, Sakura, Ocean, Forest, Sunset, Mono, Neon, Vaporwave, Amber, Arctic) — display-only, reopen the plugin window for a full refresh
- **SIGNAL FLOW diagram**: shows the live OSC/SUB routing across every stage

---

## 13. Presets

Click the preset name field (top centre) to open the browser.

- **29 factory presets** across 7 categories: Bass, Bell, Color Presets, Guitar, Lead, PAD, Synth
- Click a row to load instantly; step with **▲▼** or the keyboard
- **Saving**: type a name and Save. User presets are stored as `.xml` in `Documents/WavetablePresets/`

---

## 14. Tips

- **Fatten a bass:** enable the Sub Oscillator, set Detune Mode to Exp with 4–6 unison voices, and route a slow MSEG to `FLT A: Cutoff`.
- **Glassy pads:** Morph Spec Gate or Odd/Even with a slow LFO on Amount, paired with the Glass Shimmer Color IR.
- **Metallic/bell tones:** Morph Ring Lock or Harm Shift, paired with the Metallic Bar or Ring Sparkle Color IR.
- **Smoother modulation without changing the shape:** raise LFO SMOOTH instead of switching waveform.
- **Let the note breathe:** raise LFO/MSEG DELAY so movement only kicks in once the note has settled.
- **In-key pitch runs:** turn on Scale Quantize and route a MSEG or Mod Env to `PRF: M.Pitch`.
- **Keep the sub clean:** turn off SUB routing on Reverb/Delay/Color in the Routing table.

### Audio drops out / high CPU

- Lower **POLY** on the MAIN tab (e.g. 24 → 12)
- Turn off unused Morph slots (Amount = 0 skips spectral processing entirely) and unused FX slots

### Colour theme doesn't fully change

- Knob accent colours are cached when the UI is built. Close and reopen the plugin window to apply a theme completely.

---

## License

This software is distributed under the **AGPLv3**. The DSP is carried over unchanged from BassSynth (same author).

---

**Developer:** @kijyoumusic (OTODESK)
[X (Twitter)](https://x.com/kijyoumusic) | [Official Website](https://otodesk4193.github.io/OTODESK_SITE/)
