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
| FILTER | DISTORTION・AMP ENV・ROUTING / FILTER A・B（同時表示） |
| LFO | LFO 1–3 |
| MSEG | MSEG 1–2（ダブルクリックで点の追加削除、Alt+ドラッグでカーブ） |
| ENV | Mod Envelope 1–3 |
| MATRIX | 変調マトリクス 10 スロット（2列表示） |
| FX | Chorus / Delay / Reverb（▲▼で順序入れ替え） |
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
