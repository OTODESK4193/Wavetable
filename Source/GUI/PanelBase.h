// ==========================================
// File: PanelBase.h
// 各タブパネル共通のヘルパー（ノブ/コンボ/セクション見出しの生成と配置）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

#include "ColorPalette.h"
#include "ValueKnob.h"
#include "GlowToggle.h"

namespace WTUI
{
    // ノブ1つ分のグリッド寸法（Granular 準拠）
    constexpr int kKnobW  = 78;   // 列ピッチ
    constexpr int kKnobH  = 66;   // ノブ本体の高さ
    constexpr int kLabelH = 15;   // ラベル高さ
    constexpr int kCellH  = kKnobH + kLabelH; // 1セルの総高さ

    inline void placeKnob(juce::Slider& s, juce::Label& l, int x, int y)
    {
        s.setBounds(x, y, kKnobW - 8, kKnobH);
        l.setBounds(x, y + kKnobH, kKnobW - 8, kLabelH);
    }

    inline void placeCombo(juce::Label& l, juce::ComboBox& c, int x, int y, int w)
    {
        l.setBounds(x, y, w, 14);
        c.setBounds(x, y + 16, w, 24);
    }

    inline void drawSection(juce::Graphics& g, const juce::String& name,
                            int x, int y, int w, juce::Colour accent)
    {
        g.setColour(accent);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(name, x, y, w, 14, juce::Justification::centredLeft);
        g.setColour(accent.withAlpha(0.35f));
        g.fillRect(x, y + 16, w, 1);
    }

    // 薄いカード背景（FX / MSEG など、まとまりを見せたいところで使う）
    inline void drawCard(juce::Graphics& g, juce::Rectangle<int> r, float radius = 8.0f)
    {
        g.setColour(WTColors::text.withAlpha(0.035f));
        g.fillRoundedRectangle(r.toFloat(), radius);
        g.setColour(WTColors::panelLine);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), radius, 1.0f);
    }
}

// ------------------------------------------
// 全パネルの基底: APVTS へのアタッチをまとめて保持する
// ------------------------------------------
class WTPanel : public juce::Component
{
public:
    explicit WTPanel(juce::AudioProcessorValueTreeState& vts) : apvts(vts) {}

protected:
    juce::AudioProcessorValueTreeState& apvts;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>>   sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>>   btnAtts;

    void addKnob(juce::Slider& s, juce::Label& l, const juce::String& text,
                 const juce::String& paramID, std::function<juce::Colour()> accent)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setColour(juce::Slider::rotarySliderFillColourId, accent ? accent() : WTColors::mint);
        s.setPopupDisplayEnabled(true, true, this);
        addAndMakeVisible(s);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        l.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(l);

        if (paramID.isNotEmpty())
            sliderAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramID, s));

        knobAccents.push_back({ &s, accent });
    }

    void addCombo(juce::ComboBox& c, juce::Label& l, const juce::String& text,
                  const juce::StringArray& items, const juce::String& paramID)
    {
        c.addItemList(items, 1);
        c.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(c);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centredLeft);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        l.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(l);

        if (paramID.isNotEmpty())
            comboAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, paramID, c));
    }

    void addToggle(GlowToggle& b, const juce::String& paramID, std::function<juce::Colour()> accent)
    {
        if (accent) b.setAccentProvider(accent);
        addAndMakeVisible(b);
        if (paramID.isNotEmpty())
            btnAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, paramID, b));
    }

public:
    // テーマ切替後、ノブのアクセント色を再取得して塗り直す
    virtual void refreshTheme()
    {
        for (auto& ka : knobAccents)
            if (ka.slider != nullptr && ka.getter)
                ka.slider->setColour(juce::Slider::rotarySliderFillColourId, ka.getter());

        for (auto* child : getChildren())
            if (auto* lbl = dynamic_cast<juce::Label*>(child))
                lbl->setColour(juce::Label::textColourId, WTColors::textDim);

        repaint();
        for (auto* child : getChildren()) child->repaint();
    }

private:
    struct KnobAccent { juce::Slider* slider; std::function<juce::Colour()> getter; };
    std::vector<KnobAccent> knobAccents;
};

// ------------------------------------------
// MOD Arc ヘルパー: 変調レンジ帯をノブへ書き込む
// （BassSynth のマトリクス深度計算に合わせた 0..1 正規化差分を渡す）
// ------------------------------------------
namespace WTUI
{
    inline void applyModRing(juce::Slider& s, float minDepth, float maxDepth)
    {
        auto& props = s.getProperties();
        const bool shouldBeActive = (maxDepth - minDepth > 0.001f);
        const bool currentlyActive = props.getWithDefault("mod_active", false);
        bool changed = (currentlyActive != shouldBeActive);

        if (shouldBeActive)
        {
            const auto range = s.getNormalisableRange();
            const float pNorm = range.convertTo0to1((float)s.getValue());
            const float newMin = juce::jlimit(0.0f, 1.0f, pNorm + minDepth);
            const float newMax = juce::jlimit(0.0f, 1.0f, pNorm + maxDepth);
            const float oldMin = props.getWithDefault("mod_min", 0.0f);
            const float oldMax = props.getWithDefault("mod_max", 1.0f);

            if (std::abs(newMin - oldMin) > 0.001f || std::abs(newMax - oldMax) > 0.001f)
            {
                props.set("mod_min", newMin);
                props.set("mod_max", newMax);
                changed = true;
            }
            props.set("mod_active", true);
        }
        else
        {
            props.set("mod_active", false);
        }

        if (changed) s.repaint();
    }
}
