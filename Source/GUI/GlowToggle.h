// ==========================================
// File: GlowToggle.h
// LED点灯式トグルボタン（ON時にアクセント色でグロー）Granular から移植
// アクセント色はテーマ切替に追従できるよう、遅延取得ラムダも受け付ける。
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <functional>
#include "ColorPalette.h"

class GlowToggle : public juce::ToggleButton
{
public:
    // 固定色版
    GlowToggle(const juce::String& text, juce::Colour accentColour)
        : juce::ToggleButton(text), fixedAccent(accentColour) {}

    // テーマ追従版（例: GlowToggle{"ON", [] { return WTColors::accentOsc; }}）
    GlowToggle(const juce::String& text, std::function<juce::Colour()> accentGetter)
        : juce::ToggleButton(text), getAccent(std::move(accentGetter)) {}

    explicit GlowToggle(const juce::String& text)
        : juce::ToggleButton(text), getAccent([] { return WTColors::mint; }) {}

    void setAccentProvider(std::function<juce::Colour()> f) { getAccent = std::move(f); }

    void paintButton(juce::Graphics& g, bool highlighted, bool /*down*/) override
    {
        const auto r = getLocalBounds().toFloat().reduced(1.0f);
        const bool enabled = isEnabled();
        const bool on = enabled && getToggleState();
        const auto accent = getAccent ? getAccent() : fixedAccent;

        // 背景
        g.setColour(!enabled ? WTColors::knobTrack.withAlpha(0.45f)
                             : (on ? accent.withAlpha(0.16f)
                                   : (highlighted ? WTColors::knobTrack.brighter(0.15f) : WTColors::knobTrack)));
        g.fillRoundedRectangle(r, 6.0f);

        // 枠
        g.setColour(!enabled ? WTColors::panelLine.withAlpha(0.45f)
                             : (on ? accent.withAlpha(0.9f) : WTColors::panelLine));
        g.drawRoundedRectangle(r, 6.0f, on ? 1.5f : 1.0f);

        // LEDインジケーター
        const float ledX = r.getX() + 10.0f;
        const float ledY = r.getCentreY();
        if (on)
        {
            g.setColour(accent.withAlpha(0.35f)); // グロー
            g.fillEllipse(ledX - 6.0f, ledY - 6.0f, 12.0f, 12.0f);
        }
        g.setColour(!enabled ? WTColors::textDim.withAlpha(0.18f)
                             : (on ? accent : WTColors::textDim.withAlpha(0.45f)));
        g.fillEllipse(ledX - 2.8f, ledY - 2.8f, 5.6f, 5.6f);

        // テキスト
        g.setColour(!enabled ? WTColors::textDim.withAlpha(0.32f)
                             : (on ? WTColors::text : WTColors::textDim));
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(getButtonText(), (int)ledX + 8, 0, getWidth() - (int)ledX - 10, getHeight(),
                   juce::Justification::centredLeft);
    }

private:
    juce::Colour fixedAccent { 0xffb5ead7 };
    std::function<juce::Colour()> getAccent;
};
