// ==========================================
// File: Panels.h
// タブごとのパネル群（Granular 風レイアウト / ArcStyle ノブ）
//   MAIN / FILTER / LFO / MSEG / ENV / MATRIX / FX / COLOR / CONFIG
// DSP・パラメータIDは BassSynth のものをそのまま使用（音は完全に同一）。
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "../Logic/ScaleQuantizer.h" // ★Ver2.0
#include "FxPresets.h"               // ★Ver2.0
#include "MsegPresets.h"             // ★Ver2.4
#include "EnvPresets.h"              // ★Ver2.4
#include "PanelBase.h"
#include "ColorPalette.h"
#include "ValueKnob.h"
#include "GlowToggle.h"
#include "ModDestSelector.h" // ★ Ver2.6: MATRIX の宛先ツリー
#include "ScaleSelector.h"   // ★ ツリー型スケールセレクター
#include "ArpPanel.h"        // ★ ARP パネル

// ==========================================
// MAIN : WAVETABLE / MORPH / SUB / PERFORMANCE
// ==========================================
class MainPanel : public WTPanel
{
public:
    explicit MainPanel(juce::AudioProcessorValueTreeState& vts);
    ~MainPanel() override { clearAttachments(); }

    void paint(juce::Graphics& g) override;
    void resized() override;

    // dst インデックスは MatrixPanel の DESTINATION 一覧に対応
    void applyModRings(const float* minD, const float* maxD, const float* live);

private:
    // WAVETABLE
    GlowToggle oscOn { "OSC" };
    ValueKnob levelK, posK, pitchK, pDecayK, pTimeK, driftK, uniK, detuneK, widthK, fmAmtK;
    juce::Label levelL, posL, pitchL, pDecayL, pTimeL, driftL, uniL, detuneL, widthL, fmAmtL;
    juce::ComboBox fmWaveC; juce::Label fmWaveL;
    ValueKnob fmRatioK; juce::Label fmRatioL; // ★ Ver2.2f: CONFIG から移設
    juce::ComboBox detModeC; juce::Label detModeL; // ★Ver2.0 デチューン分散モード

    // MORPH A/B/C
    std::array<juce::ComboBox, 3> morphModeC;
    std::array<juce::Label, 3>    morphModeL;
    std::array<ValueKnob, 3>      morphAmtK, morphShiftK;
    std::array<juce::Label, 3>    morphAmtL, morphShiftL;

    // SUB
    GlowToggle subOn { "SUB" };
    // ★ Ver2.3: "NO FX" は廃止。SUB は常に独立バスで、経路は ROUTING 表で決める。
    juce::ComboBox subWaveC; juce::Label subWaveL;
    ValueKnob subVolK, subPitchK;
    juce::Label subVolL, subPitchL;

    // ★ Ver2.0: DISTORTION / AMP ENVELOPE を FILTER タブから移設（MAIN 3 行目）
    ValueKnob driveK, shaperK, rateK, bitK;
    juce::Label driveL, shaperL, rateL, bitL;
    ValueKnob ampAK, ampDK, ampSK, ampRK;
    juce::Label ampAL, ampDL, ampSL, ampRL;

    // PERFORMANCE
    ValueKnob gainK, mPitchK, vibK, polyK, velSensK, glideK, ceilK;
    juce::Label gainL, mPitchL, vibL, polyL, velSensL, glideL, ceilL;
    GlowToggle legatoOn { "LEGATO" }, limitOn { "LIMITER" };

    // ==========================================================================
    // ★ Ver2.3: ROUTING 表（8 段 x OSC/SUB）
    //   エフェクトの ON / OFF は FX / DYN タブのカード側にしか無い。
    //   ここは「どのバスへ掛けるか」だけを決める。各タブのボタンと同じ
    //   パラメータなので、どちらで操作しても同期する。
    // ==========================================================================
    static constexpr int kNumRoutes = 8;
    std::array<WTPanel::RoutePair, kNumRoutes> routes;
};

// ==========================================
// FILTER : DISTORTION / AMP ENV / ROUTING / FILTER A / FILTER B
// ==========================================
class FilterPanel : public WTPanel
{
public:
    explicit FilterPanel(juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshTheme() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

private:
    // ★ Ver2.0: DISTORTION / AMP ENVELOPE は MAIN タブへ移設

    // ★ Ver2.2: ROUTING の状態を監視してラベル差し替え & 図の再描画を行う
    void panelTimerTick() override;
    void drawRoutingDiagram(juce::Graphics& g, juce::Rectangle<int> area) const;
    void updateControlStates();

    int   lastRouting = -1;
    bool  lastAOn = true, lastBOn = true;
    float lastMix  = -1.0f;
    std::array<int, 2> lastType = { -1, -1 };

    // ROUTING
    juce::ComboBox routingC; juce::Label routingL;
    ValueKnob fltMixK; juce::Label fltMixL;
    WTPanel::RoutePair fltRoute; // ★ Ver2.3: フィルターを OSC / SUB のどちらへ掛けるか

    // FILTER A / B（両方を同時表示）
    std::array<juce::ComboBox, 2> typeC;
    std::array<juce::Label, 2>    typeL;
    std::array<ValueKnob, 2>      cutoffK, resoK, envAmtK, atkK, decK, susK, relK;
    std::array<juce::Label, 2>    cutoffL, resoL, envAmtL, atkL, decL, susL, relL;

    // ★ Ver2.0: Vowel / Comb+ 用の追加ノブとスロープ切替 + 個別バイパス
    std::array<ValueKnob, 2>   vowelK, combMixK;
    std::array<juce::Label, 2> vowelL, combMixL;
    std::array<std::unique_ptr<GlowToggle>, 2> slopeBtn;
    std::array<std::unique_ptr<GlowToggle>, 2> onBtn;
};

// ==========================================
// ★ Ver2.2b: LFO の波形と現在位置を表示する小さなスコープ
//
//   1 周期ぶんの波形を描き、その上を再生ヘッド（縦線 + ドット）が走る。
//   位置は PluginProcessor が公開する位相（発音中はボイス、無音時は
//   グローバル・クロック）を読むだけなので、オーディオ処理には影響しない。
// ==========================================
class LfoCurveDisplay : public juce::Component
{
public:
    LfoCurveDisplay() { setInterceptsMouseClicks(false, false); }

    // waveform: 0=Sine 1=Saw 2=Pulse 3=Random 4=Triangle
    void setState(int waveform, float phase01, float depth, bool isOn);
    void paint(juce::Graphics& g) override;

    // 表示用の波形値（Lfo::getWaveformValue と同じ式。Random だけは
    // 実際の乱数列を持てないので階段状のプレースホルダを描く）
    static float waveValue(int waveform, float p);

private:
    int   wave = 0;
    float phase = 0.0f;
    float amt = 1.0f;
    bool  on = true;
};

// ==========================================
// LFO : 3 基
// ==========================================
class LfoPanel : public WTPanel
{
public:
    explicit LfoPanel(juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

    // ★ Ver2.2b: エディタのタイマーから毎フレーム呼ばれる（表示専用）
    void updateCurves(const float* phases);

private:
    struct LfoUI
    {
        std::unique_ptr<GlowToggle> onBtn, syncBtn;
        juce::ComboBox wave, trig, beat;
        juce::Label    waveL, trigL, beatL;
        ValueKnob      rate, amt, smooth, delay; // ★ Ver2.4: SMOOTH / DELAY を追加
        juce::Label    rateL, amtL, smoothL, delayL;
        LfoCurveDisplay curve; // ★ Ver2.2b
    };
    std::array<LfoUI, 3> lfos;
};

// ==========================================
// MSEG : 2 基（ビジュアルエディタ付き）
// ==========================================
class MsegEditorComponent : public juce::Component
{
public:
    MsegEditorComponent(Mseg& engine, MsegState& linkedState);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void loadState(const MsegState& newState);

    // ★ Ver2.2b: 再生ヘッド（0..1）。変化したときだけ再描画する。
    void setPlayPhase(float p);

    // 現在の位相に対応する Y 値（再生ヘッドのドット位置）
    float valueAtPhase(float p) const;

    // ★ Phase 4: スレッドセーフな MSEG 状態転送コールバック
    std::function<void(const MsegState&)> onStateChanged;

private:
    Mseg& msegEngine;
    MsegState& state;
    int draggingNodeIndex = -1;
    bool draggingCurve = false;
    float playPhase = 0.0f; // ★ Ver2.2b

    float getXPos(float x) const;
    float getYPos(float y) const;
    float getXValue(float xPos) const;
    float getYValue(float yPos) const;
    int hitTestNode(const juce::Point<float>& pos) const;
    void updateDSP();
};

class MsegPanel : public WTPanel
{
public:
    MsegPanel(WavetableAudioProcessor& p, juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void updateFromProcessor();
    void applyModRings(const float* minD, const float* maxD, const float* live);

private:
    void panelTimerTick() override; // ★ Ver2.2b: 再生ヘッドの更新
    void applyMsegPreset(int idx, const MsegPresets::Preset& preset); // ★ Ver2.4

    WavetableAudioProcessor& processor;

    struct MsegUI
    {
        std::unique_ptr<GlowToggle> onBtn, syncBtn, loopBtn; // ★ Ver2.2b LOOP
        juce::ComboBox trig, beat;
        juce::Label    trigL, beatL;
        ValueKnob      rate, amt, delay; // ★ Ver2.4: DELAY を追加
        juce::Label    rateL, amtL, delayL;
        juce::TextButton presetBtn { "PRESET" }; // ★ Ver2.4
        std::unique_ptr<MsegEditorComponent> editor;
    };
    std::array<MsegUI, 2> msegs;
};

// ==========================================
// ENV : Mod Envelope 3 基
// ==========================================
// ==========================================
// ★ Ver2.2e: Mod Envelope の ADSR カーブと現在位置を表示する
//
//   LFO のカーブ表示と同じ考え方。エンベロープは位相ではなく「区間 + 値」で
//   進むため、区間（Attack / Decay / Sustain / Release）と現在値から
//   カーブ上の位置を逆算してドットを置く。
//   エンベロープはトリガーでしか動かないので、発音していないときは
//   最後の位置で止まる（＝トリガー毎に一度だけ動く）。
// ==========================================
class EnvCurveDisplay : public juce::Component
{
public:
    EnvCurveDisplay() { setInterceptsMouseClicks(false, false); }

    // a/d/r は秒、s と amount は 0..1、speed は時間の倍率
    void setShape(float a, float d, float s, float r, float speed, float amount, bool isOn);
    // stage: 0=Idle 1=Declick 2=Attack 3=Decay 4=Sustain 5=Release
    void setLive(float value, int stage);
    void paint(juce::Graphics& g) override;

private:
    float atk = 0.01f, dec = 0.2f, sus = 0.5f, rel = 0.3f, spd = 1.0f, amt = 1.0f;
    bool  on = true;
    float liveValue = 0.0f;
    int   liveStage = 0;
};

class EnvPanel : public WTPanel
{
public:
    explicit EnvPanel(juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;

    // ★ Ver2.2e: エディタのタイマーから毎フレーム呼ばれる（表示専用）
    void updateCurves(const float* values, const int* stages);

private:
    struct EnvUI
    {
        std::unique_ptr<GlowToggle> onBtn;
        ValueKnob   a, d, s, r, amt, speed; // ★ Ver2.2e SPEED
        juce::Label aL, dL, sL, rL, amtL, speedL;
        juce::TextButton presetBtn { "PRESET" }; // ★ Ver2.4
        EnvCurveDisplay curve;              // ★ Ver2.2e
    };
    std::array<EnvUI, 3> envs;
};

// ==========================================
// MATRIX : 10 スロット（2 列表示）
// ==========================================
class MatrixPanel : public WTPanel
{
public:
    explicit MatrixPanel(juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshTheme() override;

    static juce::StringArray sourceNames();
    static juce::StringArray destNames();

private:
    // ★ Ver2.6: DESTINATION を系統別のツリー（サブメニュー）で選ばせる
    juce::PopupMenu buildDestMenu(int currentDest) const;

    static constexpr int kNumLanes = 18; // ★Ver2.0
    // 9 行 x 2 列。パネル (1180 x 450) の余白を使い切る寸法
    //   行: 28 + 9*44 = 424 <= 450
    //   列: 24..579 / 602..1157 <= 1180
    static constexpr int kRowTop = 28;
    static constexpr int kRowH   = 44;
    static constexpr int kRowW   = 570;
    static constexpr int kColX[2] = { 24, 602 };

    struct SlotUI
    {
        juce::ComboBox   src;
        ModDestSelector  dest;   // ★ Ver2.6: ComboBox -> ツリー選択へ
        juce::Slider     amt;
        juce::Label      idxL;
        std::unique_ptr<GlowToggle> bip; // ★Ver2.0 レーン毎の Uni/Bip
    };
    std::array<SlotUI, kNumLanes> slots;
};

// ==========================================
// FX : Chorus / Delay / Reverb（▲▼で順序入れ替え）
// ==========================================
class FxPanel : public WTPanel
{
public:
    explicit FxPanel(juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

private:
    // ★ WTPanel が既に juce::Timer を継承しているため、独自の Timer は継承せずフックを使う
    void panelTimerTick() override;
    void readOrder();
    int  slotOfEffect(int effectId) const;
    void moveEffect(int effectId, int dir);
    void layoutCard(int effectId, int yTop);

    static constexpr int kNumFx = 4; // 0=Chorus 1=Delay 2=Reverb 3=Amp

    std::unique_ptr<GlowToggle> choOn, dlyOn, dlyPing, revOn, ampOn;
    std::array<WTPanel::RoutePair, kNumFx> fxRoutes; // ★ Ver2.3 OSC / SUB

    ValueKnob choMixK, choDepthK, choSpeedK, choWidthK, choToneK;
    juce::Label choMixL, choDepthL, choSpeedL, choWidthL, choToneL;

    ValueKnob dlyTimeK, dlyFbK, dlyMixK, dlyDampK, dlyDuckK;
    juce::Label dlyTimeL, dlyFbL, dlyMixL, dlyDampL, dlyDuckL;
    juce::ComboBox dlySyncC; juce::Label dlySyncL;

    ValueKnob revMixK, revSizeK, revDecayK, revWidthK, revDampK, revPreK;
    juce::Label revMixL, revSizeL, revDecayL, revWidthL, revDampL, revPreL;

    // ★ Ver2.0 AMP (LiquidDream 由来)
    juce::ComboBox ampTypeC; juce::Label ampTypeL;
    ValueKnob ampDriveK, ampMixK, ampToneK, ampPresK;
    juce::Label ampDriveL, ampMixL, ampToneL, ampPresL;

    std::array<GlowToggle*, kNumFx> cardOn {};
    juce::TextButton upBtn[kNumFx], downBtn[kNumFx];
    juce::TextButton presetBtn[kNumFx]; // ★Ver2.0 プリセット

    static constexpr int kCardH = 104;
    int curOrder[kNumFx] = { 0, 1, 2, 3 };

    // ==========================================================================
    // ★ Ver2.3: 各 FX の効きを右側の余白へ図示する（表示専用）
    //
    //   Chorus : 2 系統の遅延がうねる様子（DEPTH = 振れ幅 / SPEED = 速さ）
    //   Delay  : タップの減衰列（TIME = 間隔 / FBACK = 残り方 / PING = 左右交互）
    //   Reverb : 密度が上がっていく残響の包絡（SIZE = 長さ / DECAY = 尾の伸び）
    //   Amp    : キャビネットの周波数特性（CABINET の 3 タイプ + DRIVE）
    //
    //   いずれもノブの値から形を描くだけで、音声処理には一切関与しない。
    // ==========================================================================
    void drawFxVisual(juce::Graphics& g, int effectId, juce::Rectangle<int> area) const;
    float visPhase = 0.0f; // Chorus のうねりを動かすための位相（20Hz で進む）
};

// ==========================================
// COLOR : Color IR / Dynamics / Sparkle Arp
// ==========================================
class ColorPanel : public WTPanel
{
public:
    explicit ColorPanel(WavetableAudioProcessor& p);

    void paint(juce::Graphics& g) override;
    void resized() override;

    void updateState(ColorIREngine::LearnState state, const juce::String& chordText, bool blinkFlag);
    void applyModRings(const float* minD, const float* maxD, const float* live);
    void refreshTheme() override;

private:
    WavetableAudioProcessor& processor;

    std::unique_ptr<GlowToggle> colorOn;
    juce::TextButton learnButton { "LEARN CHORD" };
    juce::Label chordLabel;

    juce::ComboBox typeC; juce::Label typeL;
    ValueKnob mixK, irVolK, preHpK, postHpK, atkK, decK;
    juce::Label mixL, irVolL, preHpL, postHpL, atkL, decL;

    // ★ Ver2.0 & Ver2.7: IR の音色整形 & 物理音響
    ValueKnob tiltK, spreadK;
    juce::Label tiltL, spreadL;
    ValueKnob waterK, sizzleK, metalK, cleanUpK;
    juce::Label waterL, sizzleL, metalL, cleanUpL;

    // ★ Ver2.0: MASTER VOL は MAIN タブの GAIN に一本化したため削除
    juce::ComboBox arpWaveC, arpModeC, arpPitchC;
    juce::Label arpWaveL, arpModeL, arpPitchL;
    ValueKnob arpSpeedK, arpLevelK;
    juce::Label arpSpeedL, arpLevelL;
    ValueKnob strumK, flourishK, crescK, rangeK;
    juce::Label strumL, flourishL, crescL, rangeL;
    std::unique_ptr<GlowToggle> arpSync;
    juce::ComboBox arpBeatC; juce::Label arpBeatL;
};

// ==========================================
// DYN : OTT (3バンド) + Soothe  ★Ver2.0 で COLOR から分離
// ==========================================
class DynPanel : public WTPanel
{
public:
    DynPanel(WavetableAudioProcessor& p, juce::AudioProcessorValueTreeState& vts);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

private:
    void panelTimerTick() override;

    WavetableAudioProcessor& processor;

    // OTT グローバル
    ValueKnob ottDepthK, ottTimeK, ottUpK, ottDownK, ottGateK, ottGainK;
    juce::Label ottDepthL, ottTimeL, ottUpL, ottDownL, ottGateL, ottGainL;

    // クロスオーバー
    ValueKnob xLoK, xHiK;
    juce::Label xLoL, xHiL;

    // 3 バンド個別 (Low / Mid / High)
    std::array<ValueKnob, 3>   bandUpK, bandDnK, bandGainK;
    std::array<juce::Label, 3> bandUpL, bandDnL, bandGainL;

    // ★ Ver2.3: OSC / SUB のルーティング（MAIN の ROUTING 表と同期）
    WTPanel::RoutePair ottRoute, sootheRoute;

    // Soothe
    ValueKnob sootheDepthK, sootheSelK, sootheShpK, sootheFocK;
    juce::Label sootheDepthL, sootheSelL, sootheShpL, sootheFocL;

    // ★ Ver2.0: プリセットと個別 ON/OFF（COLOR とは独立して動作する）
    juce::TextButton ottPresetBtn { "PRESET" };
    juce::TextButton soothePresetBtn { "PRESET" };
    std::unique_ptr<GlowToggle> ottOn, sootheOn;
};

// ==========================================
// CONFIG : 変調ソース設定 + FM Ratio + カラーテーマ
// ==========================================
class ConfigPanel : public WTPanel
{
public:
    explicit ConfigPanel(juce::AudioProcessorValueTreeState& vts);
    ~ConfigPanel() override { clearAttachments(); }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshTheme() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

    // ★ GUI スケーリング (SPECTRA8 準拠)
    std::function<void(float scale)> onScaleRequested;

private:
    void drawSignalFlow(juce::Graphics& g, juce::Rectangle<int> area) const; // ★ Ver2.2c

    // ★ Ver2.2f: FM RATIO は MAIN タブ（FM AMT の右隣）へ移設
    ValueKnob velSmoothK, velGateNK, velGateSmoothK, trigRanSmoothK;
    juce::Label velSmoothL, velGateNL, velGateSmoothL, trigRanSmoothL;
    ValueKnob pbUpK, pbDownK; // ★ PITCH BEND UP/DOWN
    juce::Label pbUpL, pbDownL;
    juce::ComboBox oversamplingC; juce::Label oversamplingL; // ★ Phase 3: Oversampling (PitchBend右側)

    // ★ Ver2.0: Master Pitch のスケール量子化 (LIFT-X 移植)
    void panelTimerTick() override; // 構成音表示の更新
    std::unique_ptr<GlowToggle> scaleOn;
    juce::ComboBox scaleKeyC;
    ScaleSelector scaleSelector;
    juce::Label scaleKeyL, scaleTypeL;
    juce::String scaleNotesText;
    int lastScaleKey = -1, lastScaleType = -1;
    int lastFlowBits = -1; // ★ Ver2.2e フロー図の再描画判定
    juce::ComboBox themeC; juce::Label themeL;

    // ★ GUI スケーリング (SPECTRA8 準拠)
    std::array<juce::TextButton, 5> scaleButtons {
        juce::TextButton{ "75%" },
        juce::TextButton{ "100%" },
        juce::TextButton{ "125%" },
        juce::TextButton{ "150%" },
        juce::TextButton{ "200%" }
    };
    juce::Label scaleLabel;
};
