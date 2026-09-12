/*
  ==============================================================================
    Source/GUI/OttVisualizerComponent.cpp
    Architecture: 3-Band Interactive OTT Visualizer (Colors style for Wavetable)
  ==============================================================================
*/

#include "OttVisualizerComponent.h"
#include "../PluginProcessor.h"

static const float kMinLog = std::log10(20.0f);
static const float kMaxLog = std::log10(20000.0f);

static float logFreqToNorm(float f)
{
    float clampF = juce::jlimit(20.0f, 20000.0f, f);
    return (std::log10(clampF) - kMinLog) / (kMaxLog - kMinLog);
}

static float normToLogFreq(float n)
{
    return std::pow(10.0f, kMinLog + juce::jlimit(0.0f, 1.0f, n) * (kMaxLog - kMinLog));
}

OttVisualizerComponent::OttVisualizerComponent(WavetableAudioProcessor& p) : proc(p)
{
    auto& apvts = proc.getAPVTS();
    paramXLow  = apvts.getParameter("ott_xlo");
    paramXHigh = apvts.getParameter("ott_xhi");
    paramUp[0] = apvts.getParameter("ott_up_lo");
    paramUp[1] = apvts.getParameter("ott_up_mid");
    paramUp[2] = apvts.getParameter("ott_up_hi");
    paramDown[0] = apvts.getParameter("ott_dn_lo");
    paramDown[1] = apvts.getParameter("ott_dn_mid");
    paramDown[2] = apvts.getParameter("ott_dn_hi");
    paramGain[0] = apvts.getParameter("ott_g_lo");
    paramGain[1] = apvts.getParameter("ott_g_mid");
    paramGain[2] = apvts.getParameter("ott_g_hi");

    startTimerHz(30);
}

OttVisualizerComponent::~OttVisualizerComponent()
{
    stopTimer();
}

float OttVisualizerComponent::getLoFreq() const
{
    if (paramXLow == nullptr) return 140.0f;
    return paramXLow->convertFrom0to1(paramXLow->getValue());
}

float OttVisualizerComponent::getHiFreq() const
{
    if (paramXHigh == nullptr) return 3800.0f;
    return paramXHigh->convertFrom0to1(paramXHigh->getValue());
}

void OttVisualizerComponent::timerCallback()
{
    const auto& ott = proc.getColorEngine().getOtt();
    for (int i = 0; i < 3; ++i)
    {
        float env = ott.getVisEnv(i);
        float gain = ott.getVisGain(i);

        float envDb = (env > 1.0e-5f) ? juce::Decibels::gainToDecibels(env) : -60.0f;
        float gainDb = (gain > 1.0e-5f) ? juce::Decibels::gainToDecibels(gain) : 0.0f;

        smoothEnvDb[i]  += kAlpha * (envDb  - smoothEnvDb[i]);
        smoothGainDb[i] += kAlpha * (gainDb - smoothGainDb[i]);
    }
    repaint();
}

void OttVisualizerComponent::computeBandLayout(juce::Rectangle<int>& areaOut, int bandX[3], int bandW[3]) const
{
    auto area = getLocalBounds().reduced(6, 4);
    area.removeFromTop(18);
    areaOut = area;

    const float normLo = logFreqToNorm(getLoFreq());
    const float normHi = logFreqToNorm(getHiFreq());

    const int gap = 4;
    const int availW = area.getWidth() - gap * 2;
    const int minW = 35;

    bandW[0] = juce::jlimit(minW, availW - minW * 2, (int)(availW * normLo));
    bandW[1] = juce::jlimit(minW, availW - bandW[0] - minW, (int)(availW * (normHi - normLo)));
    bandW[2] = std::max(minW, availW - bandW[0] - bandW[1]);

    bandX[0] = area.getX();
    bandX[1] = bandX[0] + bandW[0] + gap;
    bandX[2] = bandX[1] + bandW[1] + gap;
}

int OttVisualizerComponent::getBandAtPosition(juce::Point<int> pos) const
{
    if (pos.y <= 20) return -1;
    juce::Rectangle<int> area; int bx[3], bw[3];
    computeBandLayout(area, bx, bw);

    for (int b = 0; b < 3; ++b)
        if (pos.x >= bx[b] && pos.x < bx[b] + bw[b]) return b;
    return -1;
}

int OttVisualizerComponent::getBoundaryAtPosition(juce::Point<int> pos) const
{
    if (pos.y <= 20) return -1;
    if (paramXLow == nullptr || paramXHigh == nullptr) return -1;

    juce::Rectangle<int> area; int bx[3], bw[3];
    computeBandLayout(area, bx, bw);

    if (pos.y < area.getY() || pos.y > area.getBottom()) return -1;

    const int boundary0 = (bx[0] + bw[0] + bx[1]) / 2;
    const int boundary1 = (bx[1] + bw[1] + bx[2]) / 2;

    if (std::abs(pos.x - boundary0) <= kBoundaryGrab) return 0;
    if (std::abs(pos.x - boundary1) <= kBoundaryGrab) return 1;
    return -1;
}

void OttVisualizerComponent::applyBoundaryDrag(int boundary, int mouseX)
{
    juce::Rectangle<int> area; int bx[3], bw[3];
    computeBandLayout(area, bx, bw);

    const int gap = 4;
    const int availW = area.getWidth() - gap * 2;
    if (availW <= 0) return;

    const float norm = (float)(mouseX - area.getX()) / (float)availW;
    const float freq = normToLogFreq(norm);

    auto* p = (boundary == 0) ? paramXLow : paramXHigh;
    if (p == nullptr) return;

    const auto& range = p->getNormalisableRange();
    const float clamped = juce::jlimit(range.start, range.end, freq);

    p->setValueNotifyingHost(p->convertTo0to1(clamped));
    repaint();
}

void OttVisualizerComponent::mouseMove(const juce::MouseEvent& e)
{
    const int prevHover = hoveredBand;
    const int prevBoundary = hoveredBoundary;

    hoveredBoundary = getBoundaryAtPosition(e.getPosition());
    hoveredBand     = (hoveredBoundary >= 0) ? -1 : getBandAtPosition(e.getPosition());

    if (hoveredBoundary >= 0)
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    else if (hoveredBand != -1)
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    else
        setMouseCursor(juce::MouseCursor::NormalCursor);

    if (prevHover != hoveredBand || prevBoundary != hoveredBoundary)
        repaint();
}

void OttVisualizerComponent::mouseExit(const juce::MouseEvent&)
{
    if (hoveredBand != -1 || hoveredBoundary != -1)
    {
        hoveredBand = -1;
        hoveredBoundary = -1;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void OttVisualizerComponent::mouseDown(const juce::MouseEvent& e)
{
    draggedBand = -1;
    draggedBoundary = -1;

    const int boundary = getBoundaryAtPosition(e.getPosition());
    if (boundary >= 0)
    {
        draggedBoundary = boundary;
        if (auto* p = (boundary == 0) ? paramXLow : paramXHigh)
            p->beginChangeGesture();
        return;
    }

    const int band = getBandAtPosition(e.getPosition());
    if (band >= 0)
    {
        draggedBand = band;
        juce::Rectangle<int> area; int bx[3], bw[3];
        computeBandLayout(area, bx, bw);

        const float midY = area.getY() + area.getHeight() * 0.5f;
        if (e.mods.isShiftDown() || e.mods.isAltDown())
        {
            dragTarget = TargetGain;
            if (auto* p = paramGain[draggedBand]) { p->beginChangeGesture(); dragStartValue = p->getValue(); }
        }
        else if (e.getPosition().y < midY)
        {
            dragTarget = TargetUpward;
            if (auto* p = paramUp[draggedBand]) { p->beginChangeGesture(); dragStartValue = p->getValue(); }
        }
        else
        {
            dragTarget = TargetDownward;
            if (auto* p = paramDown[draggedBand]) { p->beginChangeGesture(); dragStartValue = p->getValue(); }
        }
    }
}

void OttVisualizerComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (draggedBoundary >= 0)
    {
        applyBoundaryDrag(draggedBoundary, e.getPosition().x);
        return;
    }

    if (draggedBand >= 0)
    {
        const float dy = (float)e.getDistanceFromDragStartY();
        const float sensitivity = 0.005f;
        const float delta = -dy * sensitivity;

        juce::RangedAudioParameter* p = (dragTarget == TargetGain) ? paramGain[draggedBand]
                                     : ((dragTarget == TargetUpward) ? paramUp[draggedBand] : paramDown[draggedBand]);
        if (p != nullptr)
        {
            float newVal = juce::jlimit(0.0f, 1.0f, dragStartValue + delta);
            p->setValueNotifyingHost(newVal);
            repaint();
        }
    }
}

void OttVisualizerComponent::mouseUp(const juce::MouseEvent&)
{
    if (draggedBoundary >= 0)
    {
        if (auto* p = (draggedBoundary == 0) ? paramXLow : paramXHigh)
            p->endChangeGesture();
        draggedBoundary = -1;
    }
    if (draggedBand >= 0)
    {
        juce::RangedAudioParameter* p = (dragTarget == TargetGain) ? paramGain[draggedBand]
                                     : ((dragTarget == TargetUpward) ? paramUp[draggedBand] : paramDown[draggedBand]);
        if (p != nullptr) p->endChangeGesture();
        draggedBand = -1;
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void OttVisualizerComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int band = getBandAtPosition(e.getPosition());
    if (band >= 0)
    {
        if (auto* p = paramGain[band])
            p->setValueNotifyingHost(p->convertTo0to1(0.0f));
        repaint();
    }
}

void OttVisualizerComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(WTColors::panel.withAlpha(0.7f));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(WTColors::panelLine.withAlpha(0.4f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    juce::Rectangle<int> area; int bandX[3], bandW[3];
    computeBandLayout(area, bandX, bandW);

    const juce::Colour bandColors[3] = {
        WTColors::rose,
        WTColors::peach,
        WTColors::babyBlue
    };
    const char* bandNames[3] = { "LOW", "MID", "HIGH" };
    const int bandH = area.getHeight();
    const float midY = area.getY() + bandH * 0.5f;

    for (int b = 0; b < 3; ++b)
    {
        const int bx = bandX[b];
        const int bw = bandW[b];
        auto bandRect = juce::Rectangle<int>(bx, area.getY(), bw, bandH);

        juce::Colour bg = WTColors::knobTrack.withAlpha(0.6f);
        if (b == hoveredBand || b == draggedBand) bg = bg.brighter(0.12f);
        g.setColour(bg);
        g.fillRoundedRectangle(bandRect.toFloat(), 5.0f);

        // Level meter fill
        float envNorm = levelToNorm(smoothEnvDb[b]);
        if (envNorm > 0.001f)
        {
            const int envH = (int)(bandH * envNorm);
            auto envRect = juce::Rectangle<int>(bx + 2, area.getY() + bandH - envH, bw - 4, envH);
            g.setColour(WTColors::text.withAlpha(0.08f));
            g.fillRoundedRectangle(envRect.toFloat(), 3.0f);
        }

        // Upward / Downward 設定値シェードガイド
        const float upPct   = (paramUp[b]   != nullptr) ? paramUp[b]->getValue()   : 1.0f;
        const float downPct = (paramDown[b] != nullptr) ? paramDown[b]->getValue() : 1.0f;

        const float maxUpH = (bandH * 0.42f) * upPct;
        if (maxUpH > 1.0f)
        {
            auto upGuide = juce::Rectangle<float>((float)bx + 2, midY - maxUpH, (float)bw - 4, maxUpH);
            g.setColour(bandColors[b].withAlpha(0.08f));
            g.fillRoundedRectangle(upGuide, 2.0f);
            g.setColour(bandColors[b].withAlpha(0.25f));
            g.drawHorizontalLine((int)(midY - maxUpH), (float)bx + 3, (float)(bx + bw - 3));
        }

        const float maxDnH = (bandH * 0.42f) * downPct;
        if (maxDnH > 1.0f)
        {
            auto dnGuide = juce::Rectangle<float>((float)bx + 2, midY, (float)bw - 4, maxDnH);
            g.setColour(bandColors[b].withAlpha(0.08f));
            g.fillRoundedRectangle(dnGuide, 2.0f);
            g.setColour(bandColors[b].withAlpha(0.25f));
            g.drawHorizontalLine((int)(midY + maxDnH), (float)bx + 3, (float)(bx + bw - 3));
        }

        // 中央基準線 (0 dB)
        g.setColour(WTColors::grid.withAlpha(0.25f));
        g.drawHorizontalLine((int)midY, (float)bx + 2, (float)(bx + bw - 2));

        // Gain reduction / upward bar
        float gainNorm = gainToNorm(smoothGainDb[b]);
        if (gainNorm > 0.01f)
        {
            const float barH = gainNorm * (bandH * 0.42f);
            auto upRect = juce::Rectangle<float>((float)bx + 4, midY - barH, (float)bw - 8, barH);
            g.setColour(bandColors[b].withAlpha(0.45f));
            g.fillRoundedRectangle(upRect, 2.0f);
            g.setColour(bandColors[b]);
            g.fillRect(upRect.getX(), upRect.getY(), upRect.getWidth(), 2.0f);
        }
        else if (gainNorm < -0.01f)
        {
            const float barH = -gainNorm * (bandH * 0.42f);
            auto dnRect = juce::Rectangle<float>((float)bx + 4, midY, (float)bw - 8, barH);
            g.setColour(bandColors[b].withAlpha(0.45f));
            g.fillRoundedRectangle(dnRect, 2.0f);
            g.setColour(bandColors[b]);
            g.fillRect(dnRect.getX(), dnRect.getBottom() - 2.0f, dnRect.getWidth(), 2.0f);
        }

        // ゲイン数値 (dB)
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        juce::String dbStr;
        if (smoothGainDb[b] > 0.05f)       dbStr = "+" + juce::String(smoothGainDb[b], 1) + "dB";
        else if (smoothGainDb[b] < -0.05f) dbStr = juce::String(smoothGainDb[b], 1) + "dB";
        else                               dbStr = "0.0dB";

        g.setColour(smoothGainDb[b] > 0.05f ? bandColors[b] : (smoothGainDb[b] < -0.05f ? bandColors[b] : WTColors::textDim));
        g.drawText(dbStr, bx, area.getY() + 2, bw, 15, juce::Justification::centred);

        g.setColour(WTColors::text);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(bandNames[b], bx, (int)(bandRect.getBottom() - 16.0f), bw, 15, juce::Justification::centred);
    }

    // Draw Crossover Frequency Handles
    g.setColour(WTColors::accentFx.withAlpha(0.85f));
    const int x0 = (bandX[0] + bandW[0] + bandX[1]) / 2;
    const int x1 = (bandX[1] + bandW[1] + bandX[2]) / 2;

    const float dashLen[2] = { 4.0f, 4.0f };
    g.drawDashedLine(juce::Line<float>((float)x0, (float)area.getY(), (float)x0, (float)area.getBottom()), dashLen, 2, 1.5f);
    g.drawDashedLine(juce::Line<float>((float)x1, (float)area.getY(), (float)x1, (float)area.getBottom()), dashLen, 2, 1.5f);

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText(freqToString(getLoFreq()), x0 - 35, area.getY() - 16, 70, 15, juce::Justification::centred);
    g.drawText(freqToString(getHiFreq()), x1 - 35, area.getY() - 16, 70, 15, juce::Justification::centred);
}
