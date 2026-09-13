// ==============================================================================
// Source/GUI/ArpPanel.h
//
// ARP パネル : 最強アルペジエイター UI
// - 左: BASIC CONTROLS & PATTERN (13パターン, Sync, Gate, Swing, Octaves, Repeat, Accent)
// - 中央: EUCLIDEAN RHYTHM & SCALE (Euclid Generator, Humanize, ScaleSelector)
// - 右: 16-STEP SEQUENCER (Velocity / Gate / Tie / Rest バーグラフエディタ)
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "../DSP/Arpeggiator.h"
#include "PanelBase.h"
#include "ColorPalette.h"
#include "ValueKnob.h"
#include "GlowToggle.h"
#include "ScaleSelector.h"

class ArpPanel : public WTPanel
{
public:
    explicit ArpPanel(juce::AudioProcessorValueTreeState& vts);
    ~ArpPanel() override { clearAttachments(); }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void panelTimerTick() override;
    void refreshTheme() override;
    void applyModRings(const float* minD, const float* maxD, const float* live);

    void setStepGetter(std::function<int()> getter) { stepGetter = std::move(getter); }
    void setOffsetRndGetter(std::function<int()> getter) { offsetRndGetter = std::move(getter); }
    void setStepPatternConsumer(std::function<bool(WavetableAudioProcessor::StepSeqRndPattern&)> consumer) { stepPatternConsumer = std::move(consumer); }

private:
    void drawEuclideanCircle(juce::Graphics& g, juce::Rectangle<float> area) const;
    void drawStepSequencer(juce::Graphics& g, juce::Rectangle<float> area);

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    juce::AudioProcessorValueTreeState& vtsRef;
    std::function<int()> stepGetter;
    std::function<int()> offsetRndGetter;
    std::function<bool(WavetableAudioProcessor::StepSeqRndPattern&)> stepPatternConsumer;

    // --- 左セクション: BASIC CONTROLS ---
    GlowToggle arpOn { "ARP ON" }, arpLatch { "LATCH" }, arpSync { "SYNC" };
    juce::ComboBox patternC, beatC;
    juce::Label patternL, beatL;

    ValueKnob rateHzK, gateK, swingK, octavesK, offsetK, repeatK, accentK;
    juce::Label rateHzL, gateL, swingL, octavesL, offsetL, repeatL, accentL;

    // --- 中央セクション: EUCLIDEAN RHYTHM & HUMANIZE ---
    GlowToggle euclidOn { "EUCLID" };
    GlowToggle euclidSyncRnd { "SYNC RND" };
    juce::ComboBox euclidSyncRateC;
    ValueKnob euclidStepsK, euclidHitsK, euclidOffsetK;
    juce::Label euclidStepsL, euclidHitsL, euclidOffsetL;

    ValueKnob humanVelK, humanTimeK;
    juce::Label humanVelL, humanTimeL;

    // --- 下部セクション: SCALE QUANTIZE (Configと完全同期) ---
    GlowToggle scaleOn { "SCALE QUANTIZE" };
    juce::ComboBox scaleKeyC;
    juce::Label scaleKeyL, scaleTypeL;
    ScaleSelector scaleSelector;
    juce::String scaleNotesText;

    // --- 右セクション: 16-STEP SEQUENCER (5段構成) ---
    GlowToggle stepSeqOn { "STEP SEQ" };
    GlowToggle stepSyncRnd { "SYNC RND" };
    juce::ComboBox stepSyncRateC;
    juce::Rectangle<int> stepSeqBounds;

    enum class DragRow { None, Loop, Velocity, Duration, Octave, StepToggle };
    DragRow currentDragRow = DragRow::None;
    int dragStep = -1;
    bool isDraggingLoopStart = false;
    bool isDraggingLoopEnd = false;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> euclidSyncRndAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> euclidSyncRateAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> stepSyncRndAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> stepSyncRateAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> loopStartAtt, loopEndAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 16> stepVelAtts;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 16> stepGateAtts;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 16> stepOctAtts;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 16> stepActiveAtts;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 16> stepTieAtts;

    // 非表示スライダー/トグル（バーグラフUIとAPVTSを双方向バインドするためのバックエンド）
    juce::Slider dummyLoopStartSlider, dummyLoopEndSlider;
    std::array<juce::Slider, 16> dummyVelSliders;
    std::array<juce::Slider, 16> dummyGateSliders;
    std::array<juce::Slider, 16> dummyOctSliders;
    std::array<juce::ToggleButton, 16> dummyActiveBtns;
    std::array<juce::ToggleButton, 16> dummyTieBtns;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ArpPanel)
};
