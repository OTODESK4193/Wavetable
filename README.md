# Wavetable (OTODESK)

BassSynth の DSP / アルゴリズムをそのまま引き継ぎ、GUI を Granular 風（カラーテーマ別 ArcStyle）に
全面再設計したウェーブテーブル・シンセ。

- **音**: BassSynth 1.2.0 と完全に同一（DSP・Logic・パラメータIDを無変更で移植）
- **見た目**: Granular の ArcDial / 10 カラーテーマ / ドットマトリクス波形表示
- **識別子**: `PLUGIN_CODE = Wvtb` / `PRODUCT_NAME = Wavetable1.0.0` → BassSynth と DAW 上で共存可能

## ビルド

```
Visual Studio で D:\VST_Project\Wavetable フォルダを開く（CMake プロジェクト）
→ Wavetable_VST3 / Wavetable_Standalone をビルド
```

JUCE は `C:/JUCE`（CMakeLists.txt の `JUCE_DIR`）を参照します。

## 画面構成

```
┌──────────────────────────────────────────────────────┐
│ W A V E T A B L E        [PRESET] [WT BROWSE] [◀][▶][RND] │
├──────────────────────────────────────────────────────┤
│  SOURCE (ライン波形)  │  OUTPUT (ドットマトリクス)      │
├──────────────────────────────────────────────────────┤
│ MAIN FILTER LFO MSEG ENV MATRIX FX COLOR CONFIG       │
├──────────────────────────────────────────────────────┤
│              選択中のタブのパネル                       │
└──────────────────────────────────────────────────────┘
```

| タブ | 内容 |
|---|---|
| MAIN | WAVETABLE / MORPH A・B・C / SUB OSC / PERFORMANCE |
| FILTER | DISTORTION・AMP ENV・ROUTING / FILTER A・B（同時表示、8タイプ + 12/24dB） |
| LFO | LFO 1–3 |
| MSEG | MSEG 1–2（ダブルクリックで点の追加削除、Alt+ドラッグでカーブ） |
| ENV | Mod Envelope 1–3 |
| MATRIX | 変調マトリクス 10 スロット（2列表示） |
| FX | Chorus / Delay / Reverb / Amp（▲▼で順序入れ替え） |
| COLOR | Color IR / OTT・Soothe / Sparkle Arp |
| CONFIG | Velocity・Vel>n・Trig.Ran 設定、FM Ratio、カラーテーマ |

## カラーテーマ

CONFIG タブの `COLOR THEME` で 10 種類（Midnight / Sakura / Ocean / Forest / Sunset /
Mono / Neon / Vaporwave / Amber / Arctic）を切替。全ノブ・パネル・波形表示が連動します。
表示専用パラメータのため、音には一切影響しません。

## ノブの操作

- ドラッグ: 値の変更
- 右クリック: 数値を直接入力
- 白いアーク: MATRIX で変調が掛かっている範囲

## フォルダ構成

```
Source/
  PluginProcessor.*     BassSynth からそのまま移植（クラス名のみ WavetableAudioProcessor に変更）
  PluginEditor.*        ヘッダー + スコープ + タブ + パネルの土台
  DSP/  Logic/          BassSynth の DSP・音声ロジック（無変更）
  Generated/            埋め込みウェーブテーブル定義
  GUI/                  ColorPalette / ArcDial / GlowToggle / ValueKnob / DotScope / Panels
  UI/                   WavetableBrowser / PresetBrowser（配色のみテーマ対応に変更）
Assets/Wavetables_Factory/   バイナリ埋め込み用の 13 波形
```

ユーザープリセットの保存先は `ドキュメント\WavetablePresets`（BassSynth とは分離）。

---

## Ver 2.0 — Phase 1 の変更（DSP コア）

### フィルター

`DualFilterEngine` を JUCE の `StateVariableTPTFilter` から自前 TPT（Zavalishin）実装に置き換え。
係数（g / h / R2）は 16 サンプルごとにのみ再計算し、その間は線形補間で繋ぐ。
毎サンプル走っていた `std::tan()` が 1/16 になり、24 ボイス時の CPU が大幅に下がる。
伝達関数は JUCE 版と同一式なので、係数が静止していれば従来と同じ音。

タイプを 8 種に拡張（0〜5 は BassSynth と同じ並び＝プリセット互換）:

| # | タイプ | 追加ノブ |
|---|---|---|
| 0–3 | LPF / HPF / BPF / Notch | 24dB トグルで 2 段カスケード |
| 4 | Comb（従来） | — |
| 5 | Analog LPF (Ladder) | — |
| 6 | **Vowel** | VOWEL（A→E→I→O→U モーフ）。CUTOFF がフォルマント全体のシフト、RESO が帯域幅 |
| 7 | **Comb+** | COMB MIX（Dry/Wet）。RESO がフィードバック量 |

変調宛先に `FLT A: Vowel` / `FLT B: Vowel` を追加（全 29 宛先）。

### FX に AMP を追加

LiquidDream の `SineShaper` 内蔵キャビネット EQ を `AmpSim.h` として独立させ、FX の 4 枚目のカードに。

- **Stack**: HPF 120Hz → 900Hz +9dB → LPF 4.5kHz
- **Modern**: 400Hz −5dB → 8kHz +4dB → LPF 12kHz
- **Vintage**: 400Hz +8dB → 2kHz −4dB → LPF 3.5kHz

DRIVE（プリゲイン + tanh 飽和）と MIX を追加。LiquidDream ではボイス毎に処理していたが、
本機ではマスター段で 1 回だけ処理するため発音数に比例して重くならない。

### スムージングの追加

従来スムージングが無くジッパーノイズの原因になっていた以下を修正:

`m_pitch`（Master Pitch）/ `sub_pitch` / `osc_detune` / `osc_width` /
`flt_a/b_env_amt` / `color_mix` / Chorus・Delay・Reverb 全パラメータ / `limit_ceil` /
`color_pre_hp`・`color_post_hp`・`color_ir_vol`

Delay Time のみ 150ms、その他は 10〜20ms の時定数。
Detune / Width / Sub Pitch は `recalculate()` を伴い重いため「スムージング中だけ」16 サンプル間隔で更新し、
静止時は完全にスキップする（従来の毎ブロック更新より軽い）。

`PluginProcessor` にあった未使用の `smoothedSubPitch` / `smoothedWidth` は削除。

### CPU 最適化

| 箇所 | 対応 |
|---|---|
| フィルター係数 | 毎サンプル `tan()` ×4/ボイス → 16 サンプルごと（最大の効果） |
| `tempEnvBuffer` | `setSample()/getSample()` を生ポインタ書き込みへ |
| COLOR ON 時 | 毎ブロックの `std::vector` ヒープ確保を事前確保バッファへ（リアルタイム違反の解消） |
| 同上 | `activeMidiNotes` のロックを `try_lock` 化 |
| 畳み込み | クロスフェード完了後、音量 0 側のエンジンを実行しない（常時 2 倍だったコストを半減） |
| Sparkle Arp | 加算合成の `sin()` 40 回/サンプルをチェビシェフ漸化式へ（`sin`/`cos` 各 1 回に） |
| 出力バッファ | `processBlock` と `renderNextBlock` の二重クリアを解消 |

### 未実装として確認された点

`ColorIREngine::setSootheParameters()` は値を保持するだけで DSP が存在しない。
COLOR タブの Select / Sharp / Focus は現在音に影響しない（BassSynth 時代からの未完成部分）。Phase 2 で対応予定。
