// ==============================================================================
// Source/PluginEditor.h
// Granular 風レイアウト（ヘッダー + ドットスコープ + タブ + パネル）
// DSP / パラメータは BassSynth をそのまま引き継いでいるため音は同一。
// ==============================================================================
#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"
#include "GUI/ColorPalette.h"
#include "GUI/ArcDial.h"
#include "GUI/GlowToggle.h"
#include "GUI/DotScope.h"
#include "GUI/FilterCurve.h" // ★Ver2.0
#include "GUI/DynVisual.h"   // ★Ver2.0
#include "GUI/Panels.h"
#include "UI/WavetableBrowser.h"
#include "UI/PresetBrowser.h"

class WavetableAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit WavetableAudioProcessorEditor(WavetableAudioProcessor&);
    ~WavetableAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    // ★ Ver2.2c: 信号の流れ (… -> COLOR -> DYN -> FX -> Gain) に合わせてタブを並べ替えた
    enum class Tab { Main, Filter, Lfo, Mseg, Env, Matrix, Color, Dyn, Fx, Arp, Config };
    static constexpr int kNumTabs = 11;

    void timerCallback() override;
    void setActiveTab(Tab t);
    void styleTabButton(juce::TextButton& b, bool active);
    void applyTheme(int themeIndex, bool showBanner);
    void refreshAllChildren(juce::Component* c);
    void toggleWavetableBrowser();
    void togglePresetBrowser();
    void openGuide();
    juce::String currentWavetableName() const;
    juce::File   presetDirectory() const;

    WavetableAudioProcessor& audioProcessor;

    // ---- リサイズ対応 (SPECTRA8 準拠: アスペクト比固定スケーリング) ----
    static constexpr int kBaseW = 1180;
    static constexpr int kBaseH = 800;

    struct ContentComponent : public juce::Component
    {
        std::function<void(juce::Graphics&)> onPaint;
        std::function<void()> onLayout;
        void paint(juce::Graphics& g) override { if (onPaint) onPaint(g); }
        void resized() override { if (onLayout) onLayout(); }
    };

    ContentComponent content;
    juce::ComponentBoundsConstrainer constrainer;

    void paintContent(juce::Graphics& g);
    void layoutContent();

    ArcDialLookAndFeel lnf;

    // --- ヘッダー ---
    struct HeaderLogoButton : public juce::Button
    {
        HeaderLogoButton() : juce::Button("LogoGuideButton")
        {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            setTooltip("Click to open WAVETABLE Guide");
        }

        void clicked() override
        {
            if (onClick) onClick();
        }

        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
        {
            if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
            {
                auto r = getLocalBounds().toFloat().reduced(1.0f);
                g.setColour(WTColors::mint.withAlpha(shouldDrawButtonAsDown ? 0.12f : 0.06f));
                g.fillRoundedRectangle(r, 6.0f);
                g.setColour(WTColors::mint.withAlpha(shouldDrawButtonAsDown ? 0.35f : 0.22f));
                g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);

                g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
                g.setColour(WTColors::mint);
                g.drawText("GUIDE " + juce::String::fromUTF8("\xe2\x86\x97"), getWidth() - 56, 4, 50, 14, juce::Justification::centredRight);
            }
        }
    };
    HeaderLogoButton logoBtn;

    class GenerateButton : public juce::TextButton
    {
    public:
        GenerateButton(const juce::String& text) : juce::TextButton(text) {}
        std::function<void(const juce::MouseEvent&)> onRightClick;

        void mouseDown(const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onRightClick)
                    onRightClick(e);
                return;
            }
            juce::TextButton::mouseDown(e);
        }
    };
    GenerateButton   generateBtn     { "GENERATE" };
    juce::TextButton presetBrowseBtn { "PRESET" };
    juce::TextButton prevPresetBtn   { juce::String::fromUTF8("\xe2\x97\x80") };
    juce::Label      presetNameLabel;
    juce::TextButton nextPresetBtn   { juce::String::fromUTF8("\xe2\x96\xb6") };
    juce::TextButton panicBtn        { "PANIC" };
    juce::TextButton wtBrowseBtn     { "WT BROWSE" };
    juce::TextButton prevWaveBtn     { juce::String::fromUTF8("\xe2\x97\x80") };
    juce::TextButton nextWaveBtn     { juce::String::fromUTF8("\xe2\x96\xb6") };
    juce::TextButton rndWaveBtn      { "RND" };

    // --- スコープ ---
    DotScopeComponent scope;
    FilterCurveComponent filterCurve; // ★Ver2.0 (FILTER タブ選択時に OUTPUT 欄へ表示)
    DynVisualComponent   dynVisual;   // ★Ver2.0 (DYN タブ選択時に OUTPUT 欄へ表示)

    // --- タブ ---
    std::array<juce::TextButton, kNumTabs> tabButtons;
    Tab activeTab = Tab::Main;

    // --- パネル ---
    MainPanel   mainPanel;
    FilterPanel filterPanel;
    LfoPanel    lfoPanel;
    MsegPanel   msegPanel;
    EnvPanel    envPanel;
    MatrixPanel matrixPanel;
    FxPanel     fxPanel;
    ArpPanel    arpPanel; // ★新設 ARP パネル
    ColorPanel  colorPanel;
    DynPanel    dynPanel;   // ★Ver2.0
    ConfigPanel configPanel;

    // --- オーバーレイ ---
    WavetableBrowser browser;
    PresetBrowser    presetBrowser;

    // --- テーマ ---
    juce::Label themeBanner;
    int lastThemeIndex = -1;
    int themeMsgFrames = 0;

    int blinkCounter = 0;
    juce::String lastWtName;

    // ==========================================================================
    // ★ Ver2.5 (G3) GUI 負荷: 60Hz のタイマー内で毎回
    //     apvts.getRawParameterValue("matrix_src_" + juce::String(slot))
    //   のように juce::String を組み立てて文字列検索していた。
    //   18 レーン x 4 種 x 60Hz = 毎秒 4,320 回の文字列生成 + ハッシュ検索。
    //   ポインタはずっと変わらないので、コンストラクタで 1 度だけ引いておく。
    // ==========================================================================
    struct MatrixParamPtrs {
        std::atomic<float>* src = nullptr;
        std::atomic<float>* dest = nullptr;
        std::atomic<float>* amt = nullptr;
        std::atomic<float>* bip = nullptr;
    };
    std::array<MatrixParamPtrs, WavetableAudioProcessor::kNumMatrixSlots> matrixPtrs;

    // ★ Ver2.5 (G2): SOURCE 波形の更新は重い（512点 Morph + 1024点 FFT）ため
    //   60Hz -> 20Hz に間引く。見た目の滑らかさは十分保たれる。
    int scopeUpdateCounter = 0;

    // ★ V1.1.0B045: ヘッダー最終 OUT ステレオレベルメーター & Limiter GR メーター状態
    float meterLevelL = 0.0f;
    float meterLevelR = 0.0f;
    float meterHoldL  = 0.0f;
    float meterHoldR  = 0.0f;
    int   meterHoldFramesL = 0;
    int   meterHoldFramesR = 0;
    float meterReadoutPeak = 0.0f;
    int   meterReadoutHoldFrames = 0;
    float meterGrDb = 0.0f;
    int   meterGrHoldFrames = 0;
    bool  meterLimiterOn = true;

    void drawHeaderOutputMeter(juce::Graphics& g);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavetableAudioProcessorEditor)
};
