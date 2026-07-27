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
| MATRIX | 変調マトリクス 18 レーン（2列表示、レーン毎に Uni/Bip） |
| FX | Chorus / Delay / Reverb / Amp（▲▼で順序入れ替え） |
| COLOR | Color IR ジェネレータ（8タイプ）+ Sparkle Arp |
| DYN | 3バンド OTT + Soothe（レゾナンス抑制） |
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

変調宛先に `FLT A: Vowel` / `FLT B: Vowel` を追加（→ Ver2.1 で `FLT: Mix (B)` を加えて全 30 宛先）。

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

---

## Ver 2.0 — Phase 2 の変更（モジュレーション / ダイナミクス / IR）

### MATRIX を 18 レーンに拡張、極性はレーン毎に独立

変調ソースは「自然な形」（Mod Env / Velocity 系 = 0..1、LFO / MSEG = −1..1）のまま保持し、
極性の変換は各レーンで行うようになった。同じ LFO 1 を、あるレーンではバイポーラ、
別のレーンではユニポーラとして同時に使える。

これに伴い LFO / MSEG / ENV / CONFIG タブの UNI・BIP ボタンは廃止
（`lfo*_unipolar` / `mseg*_unipolar` / `mod*_bipolar` / `cfg_*_bipolar` パラメータも削除）。

CPU 面では、未設定レーンを事前に除外してから毎サンプルのループを回すため、
18 レーンに増えても実際に使っているレーン数ぶんのコストしか掛からない。

### OTT を NextGenKick2 相当へ刷新

| ノブ | 内容 |
|---|---|
| DEPTH | Dry/Wet |
| TIME | エンベロープ時定数 ×0.15 〜 ×4.0 |
| UPWARD / DOWNWARD | マスター量（各バンドの値に乗算） |
| GATE | ノイズゲート閾値 −70 〜 −20 dBFS。弱音でのフロアノイズ増幅を抑える |
| OUT GAIN | 出力ゲイン |
| LO/MID・MID/HI | クロスオーバー周波数（可変） |
| LOW / MID / HIGH × UP・DOWN・GAIN | バンド個別の 9 ノブ |

クロスオーバーは Linkwitz-Riley + オールパス位相補正（従来実装を踏襲）。

> **NextGenKick2 からの修正点**
> NGK2 の Upward 側は `pow(ratio, (1/0.5) - 1)` = `pow(ratio, +1)` となっており、
> しきい値以下（ratio < 1）で必ずゲインが 1 未満になるため、実際には「引き上げ」ではなく
> 「引き下げ（ダウンワード・エキスパンダ）」として動作していた。+18dB クランプ（7.94）も
> 到達不能なデッドコードだった。本実装では Downward と同じ規約 `gain = (env/T)^(1/R − 1)` に揃え、
> R = 2（1:2 アップワード）→ 指数 −0.5 として正しく引き上げるようにしている。

### Soothe を新規実装

BassSynth 時代からパラメータだけ存在して DSP が無かった箇所を実装。

1. 12 バンドのバンドパス（200Hz から 0.5 オクターブ刻み）で信号を解析
2. 各バンドのエンベロープと全バンド平均（＝スペクトルの地の高さ）を比較
3. 平均から突出したバンドだけを減衰
4. 減算方式で本線へ適用（`out = in − Σ bandpass × (1 − gain)`）

DEPTH 0 で完全バイパス（フィルタバンクも回さない）。
SELECT = 反応する突出量の閾値、SHARP = 解析バンドの Q（2〜14）、FOCUS = 低域寄り／高域寄り。

### IR タイプを 8 種に拡張＋音色整形ノブ

煌びやか・メタリック方向の 3 タイプを追加:

| # | タイプ | アルゴリズム |
|---|---|---|
| 5 | **Metallic Bar** | 自由振動する金属棒の理論モード比（1 : 2.756 : 5.404 : 8.933 : 13.34 : 18.64）。整数倍音でないため鐘・金属の質感。高次モードほど速く減衰させ、打撃直後だけ金属的に輝く |
| 6 | **Glass Shimmer** | 基音は速く減衰し、+1oct / +2oct / 上方倍音が遅れて立ち上がる。時間とともに開いていくきらめき |
| 7 | **Ring Sparkle** | 非整数比（3.7倍）のリングモジュレーション。和音の音程差そのものが輝きになるため、学習したコードごとに違う色が出る |

さらに全タイプ共通で:

- **TILT**（−1 〜 +1）: IR 全体の明暗。+ 側で高域が持ち上がり煌びやかに、− 側で丸く太くなる
- **SPREAD**（0 〜 2）: 生成される IR のステレオ幅

TILT / SPREAD / ATTACK / DECAY / IR TYPE を動かすと IR が自動的に再生成される。

### タブ構成の変更

COLOR タブが手狭になったため **DYN タブを新設**し、OTT と Soothe を移動。
COLOR は IR ジェネレータと Sparkle Arp に集約した。

---

## Ver 2.0 — Phase 2 修正版

### フィルターの発振・クリップを修正（重要）

原因は係数 `h` の補間方法だった。`h = 1/(1 + R2·g + g²)` は `g` と `R2` から一意に決まる
**従属変数**なのに、16 サンプル補間の際に `g`・`R2` と独立して線形補間していたため、
補間中だけ「その `g`/`R2` に対応しない `h`」になり、レゾナンスが高い状態でカットオフを
大きく動かすとフィルターが発散していた。

対策:

1. 補間するのは `g` と `R2` のみとし、`h` は毎サンプル両者から算出（除算 1 回。`tan()` より遥かに軽い）
2. カットオフが 4 倍以上飛んだ場合は補間せず即座に追従＋状態変数を減衰
3. 状態変数が非有限または 1000 を超えたら 0 にリセットする安全装置
4. **Vowel の出力を正規化**（バンドパスのピークゲインは Q 倍。Q=8 で 3 バンド合計 20 倍以上になり確実にクリップしていた）

あわせて **FILTER A / B に個別の ON ボタン**を追加。両方 OFF なら処理を完全にスキップする。

### ユニゾン／デチューンを SPECTRA8 方式へ

SPECTRA8 `ExcitationEngine` のデチューン分散アルゴリズムを移植。MAIN タブに `DET MODE` を追加。

| モード | 内容 |
|---|---|
| Classic | 交互符号 × 固定比率（`sign × (0.15 + 0.1·⌊i/2⌋)`） |
| Linear | ボイスを均等間隔で拡散 |
| Exp | 中心密・外側疎（スーパーソウ的。ボイス 0 はセンター純音） |
| Drift | ランダムウォークで比率が揺らぐ（アナログ VCO 風） |
| Chorus | ボイス毎の低速 LFO でポジションがうねる |

セント基準（`freq = base × 2^(cents·p/1200)`）に変更。Detune ノブ 0..1 を 0..100 セントに
マッピングしており、Classic・12 ボイス時の最大は約 ±65 セント＝旧実装（最大 ±50 セント）と
ほぼ同じ振れ幅になるため、既存プリセットの聴感は大きく変わらない。

Drift / Chorus の時間変化は既存の 32 サンプル毎ドリフト更新に相乗りさせているので、
毎サンプルの追加コストはゼロ。

> **1 点だけ literal ではない箇所**: SPECTRA8 はボイスごとに L/R 独立した位相アキュムレータを持ち、
> L に +offset、R に −offset を与えている。本機のオシレータは 1 ボイス 1 位相 + パンで
> ステレオを作る SIMD 構造のため、これを入れるとオシレータ最内ループのコストが 2 倍になる。
> 今回は分散アルゴリズムのみ移植し、広がりは既存のパン分散で得ている。
> デュアル位相版が必要なら別途対応可能。

### その他の修正

- **DYN タブの文字化け**: JUCE の `String(const char*)` は ASCII 専用で、非 ASCII 文字（`—` など）を
  直接書くと化ける。該当箇所を ASCII に置換（他ファイルで `String::fromUTF8` を使っているのはこのため）
- **DYN タブのレイアウト重なり**: ノブラベルと説明文が衝突していたので行位置を再設計
- **COLOR タブの MASTER VOL を削除** — MAIN タブの GAIN に一本化（同じ `m_gain` の重複表示だった）
- **Sparkle Arp の音量**が小さすぎたため内部ゲインを 0.24 → 0.75 に引き上げ
- **MAIN タブに FX BYPASS セクション**を新設。Chorus / Delay / Reverb / Amp を個別に ON/OFF
  （FX タブのカード ON と同じパラメータを共有）

---

## Ver 2.0 — Phase 3（GUI）

### FILTER タブで OUTPUT 欄にフィルターカーブを表示

FILTER タブを選ぶと、OUTPUT（Dynamic Stream）の位置が **FILTER A / B の周波数特性**に切り替わる。
ノブ・タイプ・スロープ・Vowel・Comb Mix の変更が即座に反映され、
Matrix でカットオフを変調している場合は**変調後のカットオフ**で描画される。

特性の計算は `DualFilterEngine::getMagnitudeForFrequency()` を GUI と DSP で共有しているため、
表示用の別式を持たない ＝ 実際に鳴っている音と必ず一致する。

### 全ノブに現在値のリアルタイム表示

- **アーク上の白ドット**: いま実際に掛かっている変調後の位置
- **ノブ下のラベル**: 通常は現在値を数値表示（変調中は変調後の実効値）。
  マウスオーバー／ドラッグ中はパラメータ名に戻るので、名前も確認できる

ライブ変調量はボイス側で毎ブロック記録し、`std::atomic` 経由でロックフリーに GUI へ渡している
（表示専用でオーディオ処理には一切影響しない）。

### FORMULA の生成中表示

数式生成は 64 × 2048 = 131,072 回の評価でメッセージスレッドを数百 ms 占有するため、
同期実行のままでは "Generating..." が塗られる前にブロックされて何も見えなかった。
先にステータスを出してから描画の猶予を置いて本処理へ入るよう変更し、
生成中は GENERATE ボタンを無効化するようにした。

### Master Pitch のスケールクオンタイズ（LIFT-X 完全移植）

`ScaleQuantizer.h` を LIFT-X からそのまま移植（**70 スケール**）。
CONFIG タブに SCALE QUANTIZE トグル + KEY + SCALE を設置し、
**M.PITCH のレンジを ±12 → ±24 半音**に拡張した。

- 基本: Chromatic / Major / Natural Minor / ペンタトニック / 各種チャーチモード
- 民族音階: Hungarian / Persian / Oriental / インド 4 種
- 日本・アジア: Hirajoshi / In-Sen / Iwato / Kumoi / Yo / 都節 / 琉球 / 中国 / エジプト / ペログ
- 対称・シンセ向き: Whole Tone / Augmented / ディミニッシュ / Bebop
- コードトーン: 各種トライアド / 7th / 9th

Matrix で `PRF: M.Pitch` を変調すると、その結果もスケールにスナップされるため
階段状のピッチランが作れる。隣接オクターブを含めた最短距離でスナップするので、
スケール端でも不自然な折り返しが起きない。

CPU 面では、量子化の出力が階段状であることを利用して 16 サンプルに 1 回だけ再計算し、
`log2` とスケール探索のコストを 1/16 に抑えている。

### レイアウト調整

- FX BYPASS のボタンを文字が読める最小幅（66px）まで縮小
- SUB OSC のノブ間隔を標準グリッド（78px）まで広げて余白を確保

---

## Ver 2.0 — Phase 3 修正版

### ノブの表示方式を変更

| 要素 | 表示 |
|---|---|
| ノブ下のラベル | **パラメータ名を常時表示**（マウスオーバー不要） |
| ノブ中央 | **現在値を常時表示**。変調中は変調後の実効値 |
| アーク上の白ドット | 変調後の位置 |
| 数値の直接入力 | **ダブルクリック**（従来の右クリックは廃止） |

ドラッグ中のポップアップ表示は中央表示と二重になるため廃止した。
ポインターは中央の数値と干渉しないよう `radius × 0.4` → `× 0.32` に短縮している。

### MAIN タブを 4 行編成に

行ピッチ 110px（見出し 20px + セル 81px + 余白 9px）に再設計し、
FILTER タブにあった **DISTORTION & SHAPER** と **AMP ENVELOPE** を MAIN の 3 行目へ移動した。

| 行 | 内容 |
|---|---|
| 1 | WAVETABLE（OSC / 10 ノブ / FM MOD / DET MODE） |
| 2 | MORPH A・B・C |
| 3 | DISTORTION & SHAPER / AMP ENVELOPE / FX BYPASS |
| 4 | SUB OSC / PERFORMANCE |

FILTER タブは ROUTING + FILTER A + FILTER B だけになり、
各バンドのノブをゆったり配置できるようになった。

### DYN タブに OTT / SOOTHE のビジュアライザ

DYN タブを選ぶと OUTPUT 欄が 2 等分され、左右にダイナミクスの動作が表示される。

**左: OTT（3 バンド）**

- 背景の薄いバー = そのバンドの入力レベル（−60dB..0dB）
- 中央線から上（ミント）= 引き上げ / 下（ピンク）= 引き下げ。dB 値も表示
- 下部に現在のクロスオーバー周波数

**右: SOOTHE（12 バンド）**

- 各バンドのレベルを横方向グラデーションのバーで表示
- 平均線（avg）より突出して**実際に抑制された量**をピンクで上乗せ表示
- DEPTH 0 のときは "BYPASSED" と表示（フィルタバンクも回らない）

値はすべて DSP 側が `std::atomic` でブロックごとに 1 回公開しているものを読むだけで、
オーディオ処理には一切影響しない。表示は 30Hz で軽く平滑化してちらつきを抑えている。

### スケールクオンタイズの検証結果

- **MIDI 鍵盤の音程も量子化されます。** 量子化は「絶対ピッチ（MIDI ノート番号スケール）」に対して行っており、
  `noteF = 69 + 12·log2(currentFreq/440) + masterPitch + modulation` を求めてから
  スケールへスナップしているため、演奏したノート自体がスケール外なら構成音へ引き寄せられる
- **70 スケールすべて定義が正しいことを機械検証済み**
  （要素数と `size` の一致 / 度数が 0..11 の範囲内 / ルート(0) が先頭 / 重複なし / 昇順）
- スナップは隣接オクターブを含めた最短距離で行うため、スケール端でも不自然な折り返しが起きない

> なお **WT PITCH / SUB PITCH は量子化の対象外**。これらはオシレータ単位の固定インターバル
> （第 2 オシレータのチューニングに相当）として、量子化後のピッチに対して加算される。

---

## Ver 2.0 — 仕上げ

### Reverb が長くならなかった問題（重要な修正）

原因は残響長の正規化係数だった。

```cpp
// 旧
const float combInGain = 0.15f;
const float wetMakeup  = (1.0f - combFb) * 3.0f;
```

`combFb` は DECAY 0..1 で 0.70..0.985 に変化する。DECAY 全開では
`wetMakeup = (1 − 0.985) × 3 = 0.045` となり、`combInGain` と合わせて実質 **−43dB**。
つまり **DECAY を上げるほどウェットが小さくなり、長い残響がほぼ聴こえなくなっていた**。

この式は「定常入力に対するコムのゲイン `1/(1−fb)`」を打ち消すためのものだが、
リバーブの実体はインパルス応答（減衰する尾）なので、過剰補正になっていた。

```cpp
// 新
const float combInGain = 0.25f;
const float wetMakeup  = 1.0f / (1.0f + combFb * 1.2f); // 約 0.46..0.54（ほぼ一定）
```

さらに **SIZE がコムの遅延長に効いていなかった**（拡散オールパスの feedback にしか
掛かっておらず、部屋の大きさが変わらなかった）ため、コム長を可変にした。
バッファを最大長で確保し、読み出し位置を `基準長 × (0.4 〜 1.6)` で動かしている。

これで SIZE / DECAY 全開時は 20 秒以上の残響が得られる。

### OUTPUT（Dynamic Stream）の表示スケール

リニア振幅をそのまま高さにしていたため、−20dB（＝0.1）では高さが 10% しかなく、
実用音量帯でほとんど描画されなかった。**−54dB 〜 0dBFS を 0..1 にマップする dB スケール**へ変更。

- −20dB → 高さ 63%
- −6dB  → 高さ 89%
- 0dBFS → 枠の上端ちょうど（振り切れない）

### スケールの構成音表示

CONFIG タブの KEY / SCALE を変えると、その下に構成音が `C D E F G A B` のように表示される。
`ScaleQuantizer::getNoteNames()` を追加し、パネルのタイマーで変更を検出して更新している
（変わったときだけ再描画するので負荷はほぼゼロ）。

### FX / OTT / SOOTHE の汎用プリセット

LIFT-X の CurveEditor "CURVES" ボタンと同じ操作感で、**PRESET ボタン → ポップアップメニュー**から
関連パラメータを一括適用できるようにした。APVTS の `setValueNotifyingHost()` で書き換えるので、
ホストのオートメーションや Undo とも整合する。

| 対象 | プリセット |
|---|---|
| CHORUS | Subtle Width / Classic / Lush Ensemble / Slow Drift / Vibrato / Off |
| DELAY | Slapback / Short Tight / Eighth Note / Ping-Pong / Dub Echo / Ambient Wash / Off |
| REVERB | Tight Room / Plate / Hall / Cathedral / Infinite Wash / Off |
| AMP | Stack Clean / Stack Crunch / Modern Tight / Modern Heavy / Vintage Warm / Parallel Grit / Off |
| OTT | Gentle Glue / Classic OTT / Aggressive / Bass Focus / Air Lift / Clean Up Only / Bypass |
| SOOTHE | Light Polish / De-Harsh / Tame Low Mids / Surgical / Heavy Smooth / Bypass |

プリセットに含まれないパラメータは触らない設計なので、
「Mix だけ自分の値を残したい」といった使い方もできる。
全 40 個のパラメータ ID とその値がレンジ内に収まっていることは機械検証済み。

---

## Ver 2.0 — 最終調整

### OTT / SOOTHE を COLOR から独立

従来は `processDynamics()` が COLOR ブロックの内側にあり、**COLOR を ON にしないと
OTT も Soothe も動かなかった**。両者を COLOR の外へ出し、`ott_on` / `soothe_on` を新設して
DYN タブに ON ボタンを配置した。Soothe は OFF のとき depth=0 が渡り、12 バンドの
フィルタバンクごと停止する（CPU ゼロ）。

### FX BYPASS のスコープについて

**FX BYPASS は SUB OSC 専用ではありません。** FX タブの各カードの ON と同じパラメータを
共有した「グローバルの FX チェーン」のバイパスです（Chorus / Delay / Reverb / Amp は
すべてマスター段で 1 回だけ処理されます）。誤解を避けるため **`FX BYPASS (GLOBAL)`** と明記しました。

「サブにだけ FX を掛けない」用途には、下記の **SUB NO FX** を使ってください。

### SUB OSC の FX バイパス（新規ルーティング）

SUB OSC セクションの **`NO FX`** ボタン（`sub_bypass_fx` / **既定 ON**）で、
サブオシレーターを専用バスへ分岐できるようになった。

```
[通常]        WT osc -> Shaper -> (+SUB) -> Filter -> Color -> OTT -> Soothe -> FX -> Gain -> Limiter
[NO FX = ON]  WT osc -> Shaper --------> Filter -> Color -> OTT -> Soothe -> FX ┐
              SUB osc ---------------------------------------------------------┴-> Gain -> Limiter
```

サブは **フィルター / COLOR IR / OTT / Soothe / FX チェーンをすべて迂回**し、
マスターゲインとリミッターの直前で合流する。低域にリバーブやディレイが乗らないので、
ベースの芯が濁らない。Amp Envelope と Velocity 感度は共通で掛かる。

CPU 追加コストはステレオ 1 バッファのクリアと加算ループのみ。

### フィルターカーブが変調に追従するように

従来は Matrix のカットオフ変調しか反映していなかったが、**フィルター ENV も含めた
実効値**で描画するようにした。計算式はボイス側と完全に同一:

```cpp
mc = cutoff * 2^(cutMod * 8) + filterEnv * envAmt * 10000
```

カットオフだけでなく **レゾナンスと Vowel も変調後の値**で描かれるため、
エンベロープやマトリクスの動きがそのままカーブの動きとして見える。

フィルター ENV のライブ値はボイスが毎ブロック記録し、`std::atomic` でロックフリーに
GUI へ渡している（表示専用でオーディオ処理には影響しない）。

### ビルドエラーの修正

`DynPanel::resized()` で Soothe の ON/OFF とプリセットボタンを配置する行が、
`r3`（Soothe 行の Y 座標）の宣言より **前** に書かれていた。宣言の後ろへ移動。

---

## Ver 2.0 — Morph の全面見直し

### ノブ操作の追加

| 操作 | 動作 |
|---|---|
| ドラッグ | 値の変更 |
| **左ダブルクリック** | 数値を直接入力 |
| **右ダブルクリック** | **デフォルト値へ復帰** |

デフォルト値は `addKnob` の時点で APVTS のパラメータから取得して
スライダーのプロパティに保持している。JUCE は右ボタンの `mouseDoubleClick` を
必ずしも発行しないため、`mouseDown` 側でも 450ms 以内の二度押しを自前で判定している
（右ボタンではドラッグによる値変更は行わない）。

### 発見した Morph のバグ（修正済み）

| モード | 問題 |
|---|---|
| **Sync (3)** | `applyPhaseWarp` が `sat_shift_half` を参照するのに `precomputeWarp` が設定しておらず、**SHIFT ノブが完全に無効**だった |
| **Quantize (6)** | 同上。SHIFT が無効だった |
| **Saturate (7, 旧 Remap)** | **Amount ブレンドが存在しなかった**。他モードは全て `v*(1-amt) + out*amt` で混ぜているのに、これだけ素通しで、**Amount = 0 でも `tanh(v)` が掛かって音が変わっていた** |

### 効果が薄かったモードの差し替え（番号は据え置き）

モード番号はプリセットに整数で保存されるため、**番号を変えずに中身だけ差し替えた**。
既存プリセットはエラーなく読み込める。

| # | 旧 | 新 | 理由 |
|---|---|---|---|
| 4 | Mirror | **Mirror（改修）** | 旧実装は位相を 0〜0.5 に畳んでいたため**ウェーブテーブルの前半しか読まれず**、細いオクターブ上の音になっていた。ピボットで折り返しつつ 0〜1 の全域を使うよう変更 |
| 5 | Flip | **Fold** | 旧 Flip は SHIFT=0（既定）で厳密に `-v`＝**ただの極性反転で無音変化**、SHIFT≠0 では出力が **±1 を超えてクランプもされていなかった**（v=−1 / SHIFT=0.4 で +1.8）。周期 4 の三角折り返しによる本物のウェーブフォルダに置換。出力は必ず −1〜1（検証済み） |
| 7 | Remap | **Saturate** | 実体が飽和なので名前を実態に合わせた。Amount ブレンドを修正 |
| 8 | Smear | **Random Amp** | 旧 Smear は位相を触らない移動平均で効果が薄く、24 ボイスで**毎秒 7,500 万回規模**の加算が走っていた。倍音ごとに固定乱数ゲインを掛ける Vital 系へ差し替え |
| 10 | Stretch | **Harm Stretch** | 旧実装は `amt * 0.10` で伸縮が**±10% しかなく**ほぼ聴き取れなかった。**0.5〜2.0 倍**の実用レンジへ |
| 12 | Shepard | **Form Scale** | 旧 Shepard は静的な窓を掛けるだけで**時間変化が無く**、シェパード効果になっていなかった。ピッチと独立にフォルマントを伸縮する Vital 系へ |
| 13 | Comb | **Time Skew** | 動作自体は正しかったが FILTER の Comb / Comb+ と役割が重複。周波数ごとに位相をずらす分散処理へ |

### 新モードの実装

- **Random Amp (8)** — 倍音ごとに固定の乱数ゲイン。テーブルは `reset()` で一度だけ生成するので
  フレーム毎に揺れてノイズ化することはない。SHIFT でテーブルを回して別パターンを選べる
- **Harm Stretch (10)** — `2^amt` で 0.5〜2.0 倍。SHIFT が伸縮の支点
- **Form Scale (12)** — 累積和による O(nB) の移動平均でスペクトル包絡を取り出し、
  `scale` 倍の位置から読み直して元の包絡で割る。ピッチを変えずにフォルマントだけ動く。
  SHIFT が包絡の解像度（平滑化幅）
- **Time Skew (13)** — `phase[k] += depth * t^curve` で周波数ごとに到達時間をずらす。
  低域と高域の時間差による金属的なウォッシュ。SHIFT が曲線の形（0.25〜4.0 の正値に制限。
  素直に `1 + shift*2` にすると shift=−1 で指数が負になり `t^-1` が発散するため）

位相を扱う必要が出たため、`applyMorphToMagnitude()` を
`applyMorphToSpectrum(mag, phase, tmp, ...)` へ拡張した。

### 既知の CPU 特性（仕様）

`SpectralMorphProcessor` は**ボイス毎**に実体を持つ。スペクトル系モード（8〜13）を
Amount > 0 で使うと、そのボイスは 1024 サンプルごとに 2048 点 FFT / IFFT を
L/R 分で計 4 回実行する。24 ボイスなら毎秒およそ 4,500 回。

和音でも各声部が独立してスペクトル処理される音質を優先した設計のため、
**ポリフォニーを上げた状態でスペクトル系 Morph を多用すると CPU が跳ねる**。
Amount = 0 のときは FFT ごとスキップされるので、使っていなければコストはゼロ。

### プリセット保存の検証

- `getStateInformation()` は `apvts.copyState()` を使っているため、**全ノブ・全コンボ・
  全トグルが保存されます**（267 パラメータ）。加えてカスタム波形パス / MSEG の点データ /
  Color の学習コード / プリセット名も XML 属性として保存されます
- **カラーテーマは保存対象から除外**しました。見た目の好みであってプリセットの一部では
  ないため、プリセットを切り替えてもテーマが変わりません。古いプリセットに残っていても
  無視して現在の見た目を維持します

### FILTER TYPE に Phaser を追加（QuadMorphFilter 移植）

QuadMorphFilter の "Model 8: All-Pass Phaser" を移植（タイプ 8）。

```
ladderG = g / (1 + g)          … QuadMorphFilter TptFilter.cpp と同一式
fb      = RESO * 0.95
段数     = 4（24dB トグル ON で 8 段）
出力     = dry と APF 出力のブレンド（COMB MIX ノブで比率可変）
```

係数の元になる `g` は既に 16 サンプル補間済みのものを共有できるため、
追加コストは**除算 1 回だけ**。CUTOFF がノッチの位置、RESO がフィードバック量になる。

### MATRIX のレーン寸法

18 レーンを維持したまま行高を 30 → 44px に拡大し、パネル下部の余白を使い切るようにした
（9 行 × 2 列 = 28 + 9×44 = 424px / パネル高 450px）。コンボとスライダーも横幅を拡大。

### 堅牢性・CPU の最終点検

| 項目 | 結果 |
|---|---|
| パラメータ ID 整合 | 267 個すべて一致。GUI 未接続は `m_pb`（PB Range、BassSynth 時代から未使用）のみ |
| 非 ASCII 文字列リテラル | 全ソース 0 件（JUCE の `String(const char*)` は ASCII 専用のため） |
| 波括弧バランス / 宣言・定義の対応 | 全ファイル OK |
| **オーディオスレッドのヒープ確保** | `activeMidiNotes` / `arpNotesScratch` に `reserve(128)` を追加し、ノートオン時の `push_back` による再確保を排除 |
| **不要なロック** | 未使用だった `getActiveMidiNotes()` を削除（GUI がオーディオスレッドのロックを奪い、さらに vector をコピーする実装だった） |
| **文字コード** | `SineShaper.h` だけ Shift-JIS のままだった（`/utf-8` でビルドしているため潜在的な危険）。UTF-8 へ変換済み。これで全ソースが UTF-8 で統一された |
| フィルターの従属係数 | タイプに応じて `h`（SVF 系）か `ladderG`（Phaser）の**どちらか一方だけ**を算出するよう変更。どのタイプでも毎サンプルの除算は最大 1 回 |
| 発散対策 | SVF・Vowel・Phaser すべてに非有限／過大値の検出とリセットを実装 |

---

## Ver2.1: MATRIX 宛先に `FLT: Mix (B)` を追加

FILTER タブの **MIX (B)** ノブ（A/B のブレンド量）を変調できるようにした。宛先番号は **29**、
これで宛先の総数は **30**（`None` を含む）。

| ファイル | 変更 |
|---|---|
| `Logic/BassSynthVoice.h` | `kNumDests` 29 → **30**、`kNumEnvLanes` 19 → **20** |
| 〃 | レーン 19 に `destMods[29]` を毎サンプル格納し、`setRouting()` へ `jlimit(0,1, MIX + mod)` を渡す |
| `PluginProcessor.cpp` | `matrix_dest_*` のレンジ `0..28` → **`0..29`** |
| `GUI/Panels.cpp` | 宛先名リストに `"FLT: Mix (B)"` を追加。`FilterPanel::applyModRings` で MIX ノブにも変調リングを描画 |
| `PluginEditor.cpp` | GUI 側の `kNumDests` 29 → **30** |

MIX (B) は 0..1 の範囲しか意味を持たないため、変調結果は `jlimit(0.0f, 1.0f, …)` で
クランプしている。ROUTING が Serial のときは MIX が使われないので、変調しても音は変わらない
（Parallel / A→B ブレンド時に効く）。

### 検証結果

| 項目 | 結果 |
|---|---|
| 全ソースの UTF-8 妥当性 | OK |
| 非 ASCII 文字列リテラル | 0 件（JUCE の `String(const char*)` は ASCII 専用のため必須） |
| 波括弧バランス（文字列・コメント・生文字列を除外した厳密走査） | 全ファイル 0 |
| パラメータ ID 突合（宣言 252 / 参照 94） | 未宣言の参照なし |
| 宛先名リストの要素数 | 30（`kNumDests` と一致） |
| `destMods[]` の添字上限 | 29（配列サイズ 30 内） |
