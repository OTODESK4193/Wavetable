// ==========================================
// File: ArcDial.cpp
// ==========================================
#include "ArcDial.h"
#include "ColorPalette.h"
#include <cmath>

ArcDialLookAndFeel::ArcDialLookAndFeel()
{
    refreshColours();
}

void ArcDialLookAndFeel::refreshColours()
{
    setColour(juce::ResizableWindow::backgroundColourId, WTColors::bg);

    setColour(juce::Slider::textBoxTextColourId, WTColors::text);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, WTColors::mint);
    setColour(juce::Slider::rotarySliderOutlineColourId, WTColors::knobTrack);
    setColour(juce::Slider::trackColourId, WTColors::mint);
    setColour(juce::Slider::backgroundColourId, WTColors::knobTrack);
    setColour(juce::Slider::thumbColourId, WTColors::text);

    setColour(juce::ComboBox::backgroundColourId, WTColors::panel);
    setColour(juce::ComboBox::textColourId, WTColors::text);
    setColour(juce::ComboBox::outlineColourId, WTColors::panelLine);
    setColour(juce::ComboBox::arrowColourId, WTColors::textDim);
    setColour(juce::ComboBox::buttonColourId, WTColors::panel);

    setColour(juce::PopupMenu::backgroundColourId, WTColors::panel);
    setColour(juce::PopupMenu::textColourId, WTColors::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,
              WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::lavender.withAlpha(0.30f));
    setColour(juce::PopupMenu::highlightedTextColourId, WTColors::text);

    setColour(juce::ToggleButton::textColourId, WTColors::text);
    setColour(juce::ToggleButton::tickColourId, WTColors::mint);
    setColour(juce::ToggleButton::tickDisabledColourId, WTColors::textDim);

    setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
    setColour(juce::TextButton::buttonOnColourId, WTColors::mint.withAlpha(0.30f));
    setColour(juce::TextButton::textColourOffId, WTColors::text);
    setColour(juce::TextButton::textColourOnId, WTColors::text);

    setColour(juce::Label::textColourId, WTColors::textDim);
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);

    setColour(juce::TextEditor::backgroundColourId, WTColors::panel);
    setColour(juce::TextEditor::textColourId, WTColors::text);
    setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
    setColour(juce::TextEditor::highlightColourId, WTColors::lavender.withAlpha(0.35f));
    setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint.withAlpha(0.7f));
    setColour(juce::CaretComponent::caretColourId, WTColors::text);

    setColour(juce::ListBox::backgroundColourId, WTColors::panel);
    setColour(juce::ListBox::textColourId, WTColors::text);
    setColour(juce::ListBox::outlineColourId, WTColors::panelLine);

    setColour(juce::ScrollBar::thumbColourId, WTColors::textDim.withAlpha(0.55f));
    setColour(juce::ScrollBar::trackColourId, WTColors::knobTrack);

    setColour(juce::GroupComponent::outlineColourId, WTColors::panelLine);
    setColour(juce::GroupComponent::textColourId, WTColors::textDim);

    setColour(juce::TabbedComponent::backgroundColourId, WTColors::bg);
    setColour(juce::TabbedComponent::outlineColourId, WTColors::panelLine);
    setColour(juce::TabbedButtonBar::tabOutlineColourId, WTColors::panelLine);
    setColour(juce::TabbedButtonBar::tabTextColourId, WTColors::textDim);
    setColour(juce::TabbedButtonBar::frontTextColourId, WTColors::text);

    setColour(juce::AlertWindow::backgroundColourId, WTColors::panel);
    setColour(juce::AlertWindow::textColourId, WTColors::text);
    setColour(juce::AlertWindow::outlineColourId, WTColors::panelLine);

    setColour(juce::BubbleComponent::backgroundColourId, WTColors::panel);
    setColour(juce::BubbleComponent::outlineColourId, WTColors::panelLine);
}

juce::Font ArcDialLookAndFeel::getLabelFont(juce::Label& label)
{
    return label.getFont();
}

juce::Font ArcDialLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return juce::Font(juce::FontOptions(12.0f));
}

juce::Font ArcDialLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return juce::Font(juce::FontOptions(juce::jmin(13.0f, (float)buttonHeight * 0.55f), juce::Font::bold));
}

// ------------------------------------------
// ロータリー（アークダイアル本体）
// ------------------------------------------
void ArcDialLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float rotaryStartAngle,
                                          float rotaryEndAngle, juce::Slider& slider)
{
    const auto radius = (float)juce::jmin(width / 2, height / 2) - 4.0f;
    if (radius <= 2.0f) return;

    const auto centreX = (float)x + (float)width * 0.5f;
    const auto centreY = (float)y + (float)height * 0.5f;
    const auto rx = centreX - radius;
    const auto ry = centreY - radius;
    const auto rw = radius * 2.0f;
    const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const auto arcThickness = 5.0f;

    // 1. 背景トラック
    g.setColour(WTColors::knobTrack);
    g.drawEllipse(rx, ry, rw, rw, arcThickness);

    // 1.5 モジュレーション・レンジ帯（値アークの下に白のハロー）
    //     エディタ側が mod_active / mod_min / mod_max / mod_live プロパティを毎フレーム更新
    const auto& props = slider.getProperties();
    const bool enabled = slider.isEnabled();
    const bool modActive = enabled && props.getWithDefault("mod_active", false);
    if (modActive)
    {
        const float mMin = juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("mod_min", 0.0f));
        const float mMax = juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("mod_max", 1.0f));
        const auto aLo = rotaryStartAngle + juce::jmin(mMin, mMax) * (rotaryEndAngle - rotaryStartAngle);
        const auto aHi = rotaryStartAngle + juce::jmax(mMin, mMax) * (rotaryEndAngle - rotaryStartAngle);

        if (std::abs(aHi - aLo) > 0.001f)
        {
            juce::Path band;
            band.addArc(rx, ry, rw, rw, aLo, aHi, true);
            const auto modCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
            g.setColour(modCol.withAlpha(WTColors::isLight ? 0.42f : 0.5f));
            g.strokePath(band, juce::PathStrokeType(arcThickness + 3.0f,
                         juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // 2. 値アーク（セクション色ベースのグラデーション / ライトテーマ時は白飛びを防ぎ高コントラストに）
    juce::Path p;
    p.addArc(rx, ry, rw, rw, rotaryStartAngle, angle, true);

    const auto baseColour = slider.findColour(juce::Slider::rotarySliderFillColourId);
    if (enabled)
    {
        const float drawThick = WTColors::isLight ? (arcThickness + 0.6f) : arcThickness;
        const auto lightColour = WTColors::isLight ? baseColour.brighter(0.14f) : baseColour.brighter(0.6f);
        const auto darkColour  = WTColors::isLight ? baseColour.darker(0.14f)   : baseColour.darker(0.35f);

        juce::ColourGradient gradient(darkColour, rx, centreY, lightColour, rx + rw, centreY, false);
        g.setGradientFill(gradient);
        g.strokePath(p, juce::PathStrokeType(drawThick, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // 3. ソフトグロー（ライトテーマ時は控えめにしてエッジをクッキリ）
        g.setColour(baseColour.withAlpha(WTColors::isLight ? 0.10f : 0.15f));
        g.strokePath(p, juce::PathStrokeType(drawThick + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour(WTColors::textDim.withAlpha(0.22f));
        g.strokePath(p, juce::PathStrokeType(arcThickness, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }

    // 4. ポインター（中央の数値表示と干渉しないよう外周寄りに短く）
    juce::Path p2;
    const auto pointerLength = radius * 0.32f;
    p2.addRoundedRectangle(-1.5f, -radius + 1.5f, 3.0f, pointerLength, 1.5f);
    p2.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));
    g.setColour(enabled ? WTColors::text : WTColors::textDim.withAlpha(0.28f));
    g.fillPath(p2);

    // 4.5 ★Ver2.0: ノブ中央に現在値を常時表示。
    //     テキストはパネル側のタイマーが "disp_text" プロパティへ書き込む。
    {
        const juce::String txt = enabled
            ? props.getWithDefault("disp_text", juce::String()).toString()
            : juce::String("--");
        if (txt.isNotEmpty() && radius > 12.0f)
        {
            const float boxW = radius * 1.5f;
            const float boxH = juce::jmin(14.0f, radius * 0.55f);
            const float fontH = juce::jlimit(8.0f, 11.0f, radius * 0.34f);

            g.setFont(juce::Font(juce::FontOptions(fontH, juce::Font::bold)));
            g.setColour(enabled ? WTColors::text.withAlpha(0.92f) : WTColors::textDim.withAlpha(0.32f));
            g.drawText(txt,
                       juce::Rectangle<float>(centreX - boxW * 0.5f, centreY - boxH * 0.5f, boxW, boxH),
                       juce::Justification::centred, false);
        }
    }

    // 5. ライブ変調ドット
    if (modActive && props.contains("mod_live"))
    {
        const float live = juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("mod_live", sliderPos));
        const auto aLive = rotaryStartAngle + live * (rotaryEndAngle - rotaryStartAngle);
        const float dotX = centreX + std::sin(aLive) * radius;
        const float dotY = centreY - std::cos(aLive) * radius;
        const auto dotCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
        g.setColour(dotCol.withAlpha(0.30f));
        g.fillEllipse(dotX - 5.0f, dotY - 5.0f, 10.0f, 10.0f);
        g.setColour(dotCol);
        g.fillEllipse(dotX - 2.6f, dotY - 2.6f, 5.2f, 5.2f);
    }
}

// ------------------------------------------
// 横スライダー（Matrix の Amount 用）
// ------------------------------------------
void ArcDialLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                                          juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                               0.0f, 0.0f, style, slider);
        return;
    }

    const float cy = (float)y + (float)height * 0.5f;
    const float trackH = 4.0f;
    const auto track = juce::Rectangle<float>((float)x, cy - trackH * 0.5f, (float)width, trackH);

    g.setColour(WTColors::knobTrack);
    g.fillRoundedRectangle(track, trackH * 0.5f);

    // 中央（0）からの双方向バー
    const auto range = slider.getNormalisableRange();
    const bool bipolar = (range.start < 0.0 && range.end > 0.0);
    const float zeroX = bipolar
        ? (float)x + (float)width * (float)range.convertTo0to1(0.0)
        : (float)x;

    const auto fill = slider.findColour(juce::Slider::trackColourId);
    const float lo = juce::jmin(zeroX, sliderPos);
    const float hi = juce::jmax(zeroX, sliderPos);
    if (hi - lo > 0.5f)
    {
        g.setColour(fill);
        g.fillRoundedRectangle(juce::Rectangle<float>(lo, cy - trackH * 0.5f, hi - lo, trackH), trackH * 0.5f);
    }

    // つまみ
    g.setColour(fill.brighter(0.4f));
    g.fillEllipse(sliderPos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
    g.setColour(WTColors::bg.withAlpha(0.8f));
    g.drawEllipse(sliderPos - 5.0f, cy - 5.0f, 10.0f, 10.0f, 1.0f);
}

// ------------------------------------------
// トグル（GlowToggle を使わない素の ToggleButton 用）
// ------------------------------------------
void ArcDialLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                          bool shouldDrawButtonAsHighlighted, bool /*down*/)
{
    const auto r = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool on = button.getToggleState();
    const auto accent = button.findColour(juce::ToggleButton::tickColourId);

    g.setColour(on ? accent.withAlpha(0.16f)
                   : (shouldDrawButtonAsHighlighted
                          ? (WTColors::isLight ? WTColors::knobTrack.darker(0.08f) : WTColors::knobTrack.brighter(0.15f))
                          : WTColors::knobTrack));
    g.fillRoundedRectangle(r, 6.0f);

    g.setColour(on ? accent.withAlpha(0.9f) : WTColors::panelLine);
    g.drawRoundedRectangle(r, 6.0f, on ? 1.5f : 1.0f);

    const float ledX = r.getX() + 10.0f;
    const float ledY = r.getCentreY();
    if (on)
    {
        g.setColour(accent.withAlpha(0.35f));
        g.fillEllipse(ledX - 6.0f, ledY - 6.0f, 12.0f, 12.0f);
    }
    g.setColour(on ? accent : WTColors::textDim.withAlpha(0.45f));
    g.fillEllipse(ledX - 2.8f, ledY - 2.8f, 5.6f, 5.6f);

    g.setColour(on ? WTColors::text : WTColors::textDim);
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText(button.getButtonText(), (int)ledX + 8, 0,
               button.getWidth() - (int)ledX - 10, button.getHeight(),
               juce::Justification::centredLeft);
}

// ------------------------------------------
// テキストボタン
// ------------------------------------------
void ArcDialLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                              const juce::Colour& backgroundColour,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    const auto r = button.getLocalBounds().toFloat().reduced(0.5f);
    auto c = backgroundColour;
    if (WTColors::isLight)
    {
        if (shouldDrawButtonAsDown)             c = c.darker(0.16f);
        else if (shouldDrawButtonAsHighlighted) c = c.darker(0.07f);
    }
    else
    {
        if (shouldDrawButtonAsDown)             c = c.brighter(0.25f);
        else if (shouldDrawButtonAsHighlighted) c = c.brighter(0.12f);
    }

    g.setColour(c);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(button.getToggleState() ? WTColors::mint.withAlpha(0.75f) : WTColors::panelLine);
    g.drawRoundedRectangle(r, 6.0f, 1.0f);
}

// ------------------------------------------
// コンボボックス
// ------------------------------------------
void ArcDialLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                      int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                      juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float)width, (float)height).reduced(0.5f);

    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(r, 6.0f, 1.0f);

    juce::Path arrow;
    const float cx = (float)width - 13.0f;
    const float cy = (float)height * 0.5f;
    arrow.addTriangle(cx - 4.5f, cy - 2.0f, cx + 4.5f, cy - 2.0f, cx, cy + 3.5f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.fillPath(arrow);
}
