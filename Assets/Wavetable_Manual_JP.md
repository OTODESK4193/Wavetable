# WAVETABLE 簡易マニュアル（日本語）

[English](Wavetable_Manual_EN.md) | **日本語**

---

## 目次

1. [まずは音を出す](#1-まずは音を出す)
2. [画面の構成](#2-画面の構成)
3. [MAIN タブ](#3-main-タブ)
4. [FILTER タブ](#4-filter-タブ)
5. [LFO タブ](#5-lfo-タブ)
6. [MSEG タブ](#6-mseg-タブ)
7. [ENV タブ](#7-env-タブ)
8. [MATRIX タブ](#8-matrix-タブ)
9. [COLOR タブ](#9-color-タブ)
10. [DYN タブ](#10-dyn-タブ)
11. [FX タブ](#11-fx-タブ)
12. [CONFIG タブ](#12-config-タブ)
13. [プリセット](#13-プリセット)
14. [使いこなしのヒント](#14-使いこなしのヒント)

---

## 1. まずは音を出す

**OTODESK / ポリフォニック・ウェーブテーブルシンセ（VST3 / Standalone）**

1つのウェーブテーブルを、3系統の Morph・サブオシレーター・デュアルフィルター・
フル装備のモジュレーション（LFO / MSEG / Mod Env / 18スロット Matrix）・
Color（IRベースの音色加工）・OTT + Soothe ダイナミクス・並べ替え可能な FX ラックで鳴らすシンセです。

### インストール

1. `Wavetable.vst3` を以下にコピーします。
   ```
   C:\Program Files\Common Files\VST3\
   ```
2. DAW でプラグインを再スキャンします。

### 最初の一歩

1. MIDIキーボードを弾くとそのまま音が出ます（起動時からウェーブテーブルが読み込み済みです）。
2. ヘッダーの **WT BROWSE** で別のウェーブテーブルを選択、**◀ ▶** で前後に送る、**RND** でランダムに選ぶこともできます。
3. 画面上部中央のプリセット名をクリックするとプリセットブラウザが開き、ファクトリープリセットを読み込めます。

---

## 2. 画面の構成

上部の **SOURCE / WAVETABLE SHAPE** には現在のウェーブテーブル波形が、
**OUTPUT / DYNAMIC STREAM** には実際の出力がドットの帯としてリアルタイム表示されます
（FILTER タブではフィルターカーブに、DYN タブでは OTT/Soothe のビジュアライザに切り替わります）。

その下に **10 個のタブ** があります。

| タブ | 内容 |
|------|------|
| **MAIN** | ウェーブテーブル・オシレーター / MORPH A・B・C / DISTORTION & SHAPER / AMP ENVELOPE / ROUTING 表 / SUB OSC / PERFORMANCE |
| **FILTER** | ROUTING（Serial・Parallel の図示 + OSC/SUB）/ FILTER A・B（9タイプ、12/24dB） |
| **LFO** | LFO 1〜3（波形と再生位置の表示つき） |
| **MSEG** | MSEG 1〜2（ドラッグで編集できるカーブ、13種のプリセット、LOOP、再生ヘッド） |
| **ENV** | Mod Envelope 1〜3（SPEED ノブ、9種のプリセット、ADSR カーブ表示） |
| **MATRIX** | 変調マトリクス 18 レーン（2列表示、レーン毎に極性設定） |
| **COLOR** | IR 音色ジェネレータ（8タイプ）+ LEARN + Sparkle Arp |
| **DYN** | 3バンド OTT + 12バンド Soothe（各 OSC/SUB ルーティングつき） |
| **FX** | Chorus / Delay / Reverb / Amp（ドラッグで並べ替え、効きのビジュアル表示） |
| **CONFIG** | Velocity・Vel>n・Trig.Ran のスムージング、スケール量子化、カラーテーマ、シグナルフロー図 |

> ノブは**右ダブルクリックでデフォルト値へ復帰**、**ダブルクリックで数値を直接入力**できます。
> タブの並びは実際の信号順（… → COLOR → DYN → FX）に合わせてあります。

---

## 3. MAIN タブ

- **WT BROWSE / FORMULA モード**：
  - **Stock Wavetable**：13種類のファクトリーウェーブテーブルのブラウズ・ドラッグ＆ドロップ読込。
  - **Formula モード (数式波形生成器)**：数式を入力してオリジナルウェーブテーブル（256フレーム×2048サンプル）をリアルタイム生成。
    - **高度な演算子に対応**：四則演算・三角関数に加えて、**三項演算子 (`? :`)**、**比較演算子 (`<`, `>`, `<=`, `>=`, `==`, `!=`)**、**論理演算子 (`&&`, `||`)** をフルサポート。`x < 0.5 ? sin(t) : 0` のような条件分岐波形やスライス・クリップ・PWM変調が記述可能。
    - **MODスロット 3基 (4状態切替)**：変調スロットごとに `x`（位相傾き）, `X`（位相ウインドウ×Pos連動）, `y`（固定値）, `Y`（Y軸フレーム傾き）の4モードを装備。数式に動的にモジュレーション項を合成。
    - **リアルタイムスコープ & WAV出力**：ミニスコープで波形を確認し、「Update Wavetable」で本体オシレーターへ即時反映、「Save as WAV...」でWAV保存が可能。
- **WAVETABLE**：LEVEL / POS / PITCH / P.DECAY・P.TIME（ピッチエンベロープ）/ DRIFT / UNISON（最大12ボイス）/ DETUNE / WIDTH / FM AMT / FM RATIO / FM MOD 波形 / DET MODE（デチューンの分散方式 5種）
  - **ハイブリッド音量補償 & デチューンブースト**：12ボイス使用時でも音量が痩せず（従来比+3.5dB）、位相打ち消しを防ぐ等間隔スプレッド初期化とボイス数スケーリングにより、重厚で迫力のあるスーパーソウ/コーラスサウンドを出力。
- **MORPH A・B・C**：モードコンボ（19種）+ AMOUNT + SHIFT。各スロット独立
- **DISTORTION & SHAPER**：Drive / Sine Shaper / ビットクラッシュ（Rate・Bits）
- **AMP ENVELOPE**：音量の A / D / S / R
- **ROUTING 表**：各エフェクトを OSC / SUB のどちらのバスへ掛けるか。**ON/OFF ではなく経路の設定**です。エフェクト自体の ON/OFF は FX / DYN タブのカードで行います
- **SUB OSC**：波形 / レベル / ピッチ
- **PERFORMANCE**：GAIN / MASTER PITCH / POLY / VEL.SENS / GLIDE / CEILING / LEGATO / LIMITER

> **エフェクトの ON/OFF は FX / DYN タブのカードにしかありません。** ここの ROUTING 表（および各カードの OSC/SUB ボタン）は、すでに ON になっているエフェクトを「どちらのバスへ掛けるか」を決めるだけです。

---

## 4. FILTER タブ

独立した2基のフィルター **A・B**。それぞれ9タイプ：LPF / HPF / BPF / Notch / Comb / Analog Ladder LPF /
**Vowel**（A→E→I→O→U のフォルマントモーフ）/ **Comb+**（ドライ/ウェットのコム）/ **Phaser**。
**24dB** トグルで多段カスケードにできます。各フィルターに専用の **A/D/S/R** エンベロープ（ENV AMT）つき。

**ROUTING**：Serial / Parallel を図で表示します。使われていない経路はグレーアウトし、
**MIX** の値に応じて線の太さが変わります。

- **Serial**：MIX は「フィルター B をどれだけ混ぜるか」
- **Parallel**：MIX は「A と B のブレンド比」

OUTPUT 欄に表示されるフィルターカーブは、Matrix による変調も含めた**実際に鳴っている特性**そのものです。

---

## 5. LFO タブ

LFO は3基。それぞれ以下を持ちます。

- **WAVE**：Sine / Saw / Pulse / Random（S&H）/ Triangle
- **TRIG**：Free（常時回り続け、全ボイスで位相が揃う）/ Retrig / One-Shot
- **SYNC + BEAT**：テンポ同期のレート（13段階、1/32 〜 16小節）
- **RATE / AMOUNT**
- **SMOOTH**：波形を1ポールのローパスでなめらかにします（最大 約350ms）。波形を変えずに Random / Pulse の階段状の動きを丸めることができます
- **DELAY**：ノートオン後、一定時間 LFO を0のまま保持し、その後フェードインします。「音が落ち着いてから揺れ始める」演出に使えます

各 LFO は波形と再生ヘッド、AMOUNT の届く範囲を帯で表示します。

---

## 6. MSEG タブ

2基のマルチポイント・エンベロープジェネレータです。

- **ダブルクリック**で点を追加、既存の点をダブルクリックで削除
- **Alt + ドラッグ**でセグメントのカーブを曲げる
- **ON / LOOP / SYNC** を縦に配置。**LOOP ON** で LFO のように周回し続け、**LOOP OFF** で1周して最後の値を保持
- **TRIG / BEAT / PRESET** を縦に配置。**PRESET** から **13種のカーブ**（Ramp Up/Down、Triangle、Sine-ish、Square、Stairs Up、Perc Hit、Plateau、Zigzag、Bounce、S-Curve、Double Hump、および初期形状に戻す **Init**）を選べます
- **RATE / AMOUNT / DELAY** ノブ（DELAY は LFO タブと同じ動作）

---

## 7. ENV タブ

メインの音量エンベロープとは別の、3基のモジュレーション用エンベロープです。

- **A / D / S / R** ノブと、A/D/R をまとめて速く/遅くする **SPEED**（0.25倍〜8倍、Sustain には影響しません）
- **PRESET** ボタン：**9種の ADSR 形状**（Fast Pluck、Perc Snap、Piano-ish、Pad Swell、Slow Swell、Organ Hold、Bowed、Full Sustain、および **Init**）
- ライブカーブに再生ヘッドが表示され、Attack/Decay/Sustain/Release の現在位置が分かります。鍵盤を離した後も **Release 時間いっぱいまで動き続けます**（音量側が先に無音になっても打ち切られません）

---

## 8. MATRIX タブ

18スロットのモジュレーションマトリクス（2列表示）。各行は **Source → Destination**、
両極性の **Amount** スライダー、行ごとの **UNI/BI** トグルを持ちます。

- **12種のソース**：Mod Env 1〜3、LFO 1〜3、MSEG 1〜2、Velocity、Vel>n（閾値ゲート）、Trig.Ran（ノート毎のランダムホールド）
- **30種の宛先**：ウェーブテーブルの Position/FM/Morph 量とシフト、両フィルターの Cutoff/Reso/Vowel/Mix、ピッチ（マスター + FM Ratio + ピッチエンベロープ）、Distortion、Color Mix、両 LFO のレート
- 変調されている宛先ノブには**白いアーク**で変調範囲が、ドットで現在の実効値が表示されます

**1つのソースを複数の宛先へ**：同じ LFO や Mod Env を Amount や極性を変えて複数行に割り当てれば、
一つの動きで複数のパラメータを連動させられます。

---

## 9. COLOR タブ

インパルスレスポンスによる音色加工。**8種の IR タイプ**：Crystal Saw、Shimmer PWM、Harmonic Bell、
Stacked Shimmer、Crystal Pluck、Metallic Bar、Glass Shimmer、Ring Sparkle。

- **MIX / IR VOL / PRE HPF / POST HPF / ATTACK / DECAY** で IR を加工
- **TILT**（暗い⇔明るい）と **SPREAD**（ステレオ幅）は生成される IR そのものの形を変えます
- **LEARN**：和音を弾いた状態で Learn を押し、もう一度押すと、弾いた和音から IR を生成します
- **Sparkle Arp**：上物として重ねる軽量なアルペジエイター（波形・モード・オクターブ・スピード・レベル）

---

## 10. DYN タブ

- **OTT**（3バンドのアップワード/ダウンワード・コンプレッション）：DEPTH / TIME / UPWARD / DOWNWARD / GATE / OUT GAIN、クロスオーバー周波数、バンド毎の UP/DOWN/GAIN。各バンドのレベルと掛かり具合をリアルタイム表示
- **SOOTHE**（12バンドの共鳴抑制）：DEPTH / SELECT / SHARP / FOCUS。周囲の平均から突出した帯域だけを抑え、各バンドの状態をリアルタイム表示
- どちらも COLOR タブとは独立して動作し、個別の **OSC/SUB** ルーティングと **PRESET** メニューを持ちます

---

## 11. FX タブ

4つのエフェクト — **Chorus / Delay / Reverb / Amp**（キャビネットシミュレーター）。
カードのヘッダーをドラッグして順序を入れ替えられます。各カードは効きをビジュアルで表示し
（コーラスの揺れ、ディレイのタップ、リバーブの尾、アンプの周波数特性）、**PRESET** メニューを持ちます。
各エフェクトは個別の **OSC/SUB** ルーティングを持ちます。

---

## 12. CONFIG タブ

- **VELOCITY / VEL>N / TRIG.RAN**：この3つのモジュレーションソースそれぞれのスムージング（Vel>n は閾値も）
- **MASTER PITCH / SCALE QUANTIZE**：オンにして Key と **70種のスケール**（西洋の教会旋法、ペンタトニック、日本・アジア系スケール、対称スケール、コードトーンなど）を選ぶと、Master Pitch と `PRF: M.Pitch` へのモジュレーションが最も近いスケール構成音へスナップされます。現在のスケールの構成音がリアルタイムに表示されます
- **APPEARANCE**：**10種のカラーテーマ**（Midnight / Sakura / Ocean / Forest / Sunset / Mono / Neon / Vaporwave / Amber / Arctic）。表示専用で、完全に反映するにはプラグイン画面を開き直してください
- **SIGNAL FLOW 図**：各段の OSC/SUB ルーティングをリアルタイムに図示します

---

## 13. プリセット

画面上部中央のプリセット名をクリックするとブラウザが開きます。

- **ファクトリー29種**：7カテゴリ（Bass / Bell / Color Presets / Guitar / Lead / PAD / Synth）
- 行をクリックで即ロード、**▲▼** やキーボードで順送り
- **保存**：名前を入力して Save。ユーザープリセットは `ドキュメント\WavetablePresets\` に `.xml` で保存されます

---

## 14. 使いこなしのヒント

- **太いベースにしたい**：Sub Oscillator をオン、Detune Mode を Exp にして Unison 4〜6、遅い MSEG を `FLT A: Cutoff` へ
- **ガラスのようなパッド**：Morph の Spec Gate か Odd/Even に遅い LFO を Amount へ、Color IR は Glass Shimmer
- **金属的・ベルのような音**：Morph の Ring Lock か Harm Shift、Color IR は Metallic Bar か Ring Sparkle
- **波形を変えずになめらかにしたい**：LFO の **SMOOTH** を上げる（波形そのものは変えない）
- **音が落ち着いてから動かしたい**：LFO / MSEG の **DELAY** を上げる
- **調から外れないピッチの動き**：Scale Quantize をオンにし、MSEG や Mod Env を `PRF: M.Pitch` へ
- **サブを濁らせたくない**：ROUTING 表で Reverb / Delay / Color の SUB をオフに

### 音が途切れる・重い

- MAIN タブの **POLY** を下げる（24 → 12 など）
- 使っていない Morph スロット（Amount = 0 ならスペクトル処理ごとスキップされます）や FX スロットをオフに

### カラーテーマを変えても色が変わりきらない

- ノブのアクセント色は起動時にキャッシュされるためです。プラグイン画面を閉じて開き直すと完全に反映されます

---

## ライセンス

本ソフトウェアは **AGPLv3** で配布されています。DSP は BassSynth（同一開発者）からそのまま引き継いでいます。

---

**開発:** @kijyoumusic (OTODESK)
[X (Twitter)](https://x.com/kijyoumusic) | [公式サイト](https://otodesk4193.github.io/OTODESK_SITE/)
