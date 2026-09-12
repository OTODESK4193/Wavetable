/*
  ==============================================================================
    Source/GUI/OttVisualizerComponent.h
    Architecture: 3-Band Interactive OTT Visualizer (Colors style for Wavetable)
    Mouse Interactions:
      - Drag boundary left/right: adjust crossover frequency (ott_xlo, ott_xhi)
      - Drag band upper half up/down: adjust UPWARD (ott_up_lo/mid/hi)
      - Drag band lower half up/down: adjust DOWNWARD (ott_dn_lo/mid/hi)
      - Shift/Alt + Drag: adjust BAND GAIN (ott_g_lo/mid/hi)
      - Double-click: reset gain to 0 dB
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ColorPalette.h"

class WavetableAudioProcessor;

class OttVisualizerComponent : public juce::Component,
                               private juce::Timer
{
public:
    explicit OttVisualizerComponent(WavetableAudioProcessor& processor);
    ~OttVisualizerComponent() override;

    void paint(juce::Graphics& g) override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;

    WavetableAudioProcessor& proc;

    juce::RangedAudioParameter* paramGain[3] = { nullptr, nullptr, nullptr };
    juce::RangedAudioParameter* paramUp[3]   = { nullptr, nullptr, nullptr };
    juce::RangedAudioParameter* paramDown[3] = { nullptr, nullptr, nullptr };
    juce::RangedAudioParameter* paramXLow    = nullptr;
    juce::RangedAudioParameter* paramXHigh   = nullptr;

    int hoveredBand = -1;
    int draggedBand = -1;
    int hoveredBoundary = -1;
    int draggedBoundary = -1;

    enum DragTarget { TargetGain, TargetUpward, TargetDownward } dragTarget = TargetGain;
    float dragStartValue = 0.0f;

    float smoothEnvDb[3]  = { -60.0f, -60.0f, -60.0f };
    float smoothGainDb[3] = { 0.0f, 0.0f, 0.0f };

    static constexpr float kAlpha   = 0.45f;
    static constexpr float kMinDb   = -60.0f;
    static constexpr float kMaxDb   =   0.0f;
    static constexpr float kGainMax =  18.0f;
    static constexpr int   kBoundaryGrab = 8;

    float getLoFreq() const;
    float getHiFreq() const;

    void computeBandLayout(juce::Rectangle<int>& areaOut, int bandX[3], int bandW[3]) const;

    int  getBandAtPosition(juce::Point<int> pos) const;
    int  getBoundaryAtPosition(juce::Point<int> pos) const;
    void applyBoundaryDrag(int boundary, int mouseX);

    static float levelToNorm(float db)
    {
        return juce::jlimit(0.0f, 1.0f, (db - kMinDb) / (kMaxDb - kMinDb));
    }
    static float gainToNorm(float db)
    {
        return juce::jlimit(-1.0f, 1.0f, db / kGainMax);
    }
    static juce::String freqToString(float f)
    {
        if (f >= 1000.0f)
            return juce::String(f / 1000.0f, 1) + " kHz";
        return juce::String((int)f) + " Hz";
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OttVisualizerComponent)
};
