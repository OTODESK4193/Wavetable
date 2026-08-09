// ==========================================
// File: DynVisual.h
// DYN タブ選択時に OUTPUT 欄へ重ねて表示するダイナミクス可視化。
//   左半分 = OTT   : 3 バンドのレベルとゲイン変化（引き上げ / 引き下げ）
//   右半分 = SOOTHE: 12 バンドのスペクトルと、突出して抑制された量
//
// 数値はすべて DSP 側が std::atomic で公開しているものを読むだけ。
// オーディオ処理には一切影響しない。
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>

#include "../PluginProcessor.h"
#include "../DSP/DynamicsEngine.h"
#include "ColorPalette.h"

class DynVisualComponent : public juce::Component,
                           private juce::Timer
{
public:
    explicit DynVisualComponent(WavetableAudioProcessor& p) : proc(p)
    {
        setInterceptsMouseClicks(false, false);
        smoothedOttGain.fill(1.0f);
        smoothedOttEnv.fill(0.0f);
        smoothedSootheEnv.fill(0.0f);
        smoothedSootheGain.fill(1.0f);
        startTimerHz(20); // ★ Ver2.6 (T1-6): 30Hz -> 20Hz
    }

    ~DynVisualComponent() override { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() < 60.0f || bounds.getHeight() < 40.0f) return;

        // 2 等分（中央に 8px の隙間）
        auto area = bounds.reduced(12.0f, 12.0f);
        const float halfW = (area.getWidth() - 8.0f) * 0.5f;
        auto leftArea  = area.removeFromLeft(halfW);
        area.removeFromLeft(8.0f);
        auto rightArea = area;

        // 区切り線
        g.setColour(WTColors::panelLine);
        g.drawVerticalLine((int)(leftArea.getRight() + 4.0f), area.getY(), area.getBottom());

        drawOtt(g, leftArea);
        drawSoothe(g, rightArea);
    }

private:
    void timerCallback() override
    {
        const auto& ott = proc.getColorEngine().getOtt();
        const auto& soo = proc.getColorEngine().getSoothe();

        // 表示だけ軽く平滑化してちらつきを抑える
        constexpr float a = 0.45f;
        for (int b = 0; b < 3; ++b)
        {
            smoothedOttGain[(size_t)b] += a * (ott.getVisGain(b) - smoothedOttGain[(size_t)b]);
            smoothedOttEnv[(size_t)b]  += a * (ott.getVisEnv(b)  - smoothedOttEnv[(size_t)b]);
        }
        for (int b = 0; b < SootheResonance::kNumBands; ++b)
        {
            smoothedSootheEnv[(size_t)b]  += a * (soo.getVisEnv(b)  - smoothedSootheEnv[(size_t)b]);
            smoothedSootheGain[(size_t)b] += a * (soo.getVisGain(b) - smoothedSootheGain[(size_t)b]);
        }
        sootheActive = soo.isActive();
        repaint();
    }

    static float levelToNorm(float lin) noexcept
    {
        // -60dB .. 0dB を 0..1 へ
        const float db = juce::Decibels::gainToDecibels(juce::jmax(1.0e-5f, lin), -60.0f);
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    void drawTitle(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t, juce::Colour c)
    {
        g.setColour(c);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText(t, (int)r.getX(), (int)r.getY(), (int)r.getWidth(), 13, juce::Justification::topLeft);
    }

    // ------------------------------------------
    // OTT: 3 バンド。レベルバー + ゲイン変化インジケータ
    // ------------------------------------------
    void drawOtt(juce::Graphics& g, juce::Rectangle<float> r)
    {
        drawTitle(g, r, "OTT   /   3-BAND", WTColors::accentFx);

        auto plot = r.withTrimmedTop(18.0f).withTrimmedBottom(14.0f);
        const float cy = plot.getCentreY();

        // 中央（ゲイン 1.0 = 変化なし）の基準線
        g.setColour(WTColors::grid);
        g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());

        static const char* names[3] = { "LOW", "MID", "HIGH" };
        const float slotW = plot.getWidth() / 3.0f;

        for (int b = 0; b < 3; ++b)
        {
            auto slot = plot.withX(plot.getX() + slotW * (float)b).withWidth(slotW).reduced(10.0f, 0.0f);

            // 1) 入力レベル（背景の薄いバー）
            const float lvl = levelToNorm(smoothedOttEnv[(size_t)b]);
            const float lh = plot.getHeight() * lvl;
            g.setColour(WTColors::text.withAlpha(0.07f));
            g.fillRoundedRectangle(slot.getX(), plot.getBottom() - lh, slot.getWidth(), lh, 3.0f);

            // 2) ゲイン変化: 1.0 より上 = 引き上げ / 下 = 引き下げ
            const float gain = juce::jlimit(0.05f, 8.0f, smoothedOttGain[(size_t)b]);
            const float gDb = juce::Decibels::gainToDecibels(gain);
            const float gNorm = juce::jlimit(-1.0f, 1.0f, gDb / 18.0f);
            const float barH = std::abs(gNorm) * (plot.getHeight() * 0.5f - 2.0f);

            const bool boosting = (gNorm >= 0.0f);
            const auto col = boosting ? WTColors::mint : WTColors::pink;

            if (barH > 0.5f)
            {
                const float top = boosting ? (cy - barH) : cy;
                g.setColour(col.withAlpha(0.30f));
                g.fillRoundedRectangle(slot.getX(), top, slot.getWidth(), barH, 3.0f);
                g.setColour(col);
                g.fillRoundedRectangle(slot.getX(), boosting ? top : (cy + barH - 2.0f),
                                       slot.getWidth(), 2.0f, 1.0f);
            }

            // 3) ラベルと dB 値
            g.setColour(WTColors::textDim);
            g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
            g.drawText(names[b], (int)slot.getX(), (int)plot.getBottom() + 1,
                       (int)slot.getWidth(), 12, juce::Justification::centred);

            g.setColour(col.withAlpha(0.9f));
            g.setFont(juce::Font(juce::FontOptions(9.0f)));
            g.drawText(juce::String(gDb, 1) + "dB", (int)slot.getX(), (int)plot.getY(),
                       (int)slot.getWidth(), 12, juce::Justification::centred);
        }

        // クロスオーバー周波数
        const auto& ott = proc.getColorEngine().getOtt();
        g.setColour(WTColors::textDim.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(juce::String((int)ott.getXOverLo()) + " Hz  /  " + juce::String((int)ott.getXOverHi()) + " Hz",
                   (int)r.getX(), (int)r.getBottom() - 12, (int)r.getWidth(), 12,
                   juce::Justification::centredRight);
    }

    // ------------------------------------------
    // SOOTHE: 12 バンドのスペクトルと抑制量
    // ------------------------------------------
    void drawSoothe(juce::Graphics& g, juce::Rectangle<float> r)
    {
        drawTitle(g, r, "SOOTHE   /   12-BAND", WTColors::accentColor);

        auto plot = r.withTrimmedTop(18.0f).withTrimmedBottom(14.0f);

        if (!sootheActive)
        {
            g.setColour(WTColors::textDim.withAlpha(0.45f));
            g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
            g.drawText("BYPASSED  (DEPTH 0)", plot, juce::Justification::centred);
            return;
        }

        constexpr int N = SootheResonance::kNumBands;
        const float slotW = plot.getWidth() / (float)N;

        // 平均線（この高さより突出したバンドが抑制される）
        float mean = 0.0f;
        for (int b = 0; b < N; ++b) mean += smoothedSootheEnv[(size_t)b];
        mean /= (float)N;
        const float meanY = plot.getBottom() - plot.getHeight() * levelToNorm(mean);

        for (int b = 0; b < N; ++b)
        {
            auto slot = plot.withX(plot.getX() + slotW * (float)b).withWidth(slotW).reduced(1.5f, 0.0f);

            const float lvl = levelToNorm(smoothedSootheEnv[(size_t)b]);
            const float h = plot.getHeight() * lvl;
            const float top = plot.getBottom() - h;

            // バンドのレベル
            const auto base = WTColors::waveformGradient((float)b / (float)(N - 1));
            g.setColour(base.withAlpha(0.55f));
            g.fillRoundedRectangle(slot.getX(), top, slot.getWidth(), h, 2.0f);

            // 抑制量（gain < 1 のぶんを赤系で上乗せ）
            const float cut = 1.0f - juce::jlimit(0.0f, 1.0f, smoothedSootheGain[(size_t)b]);
            if (cut > 0.01f)
            {
                const float ch = h * cut;
                g.setColour(WTColors::pink.withAlpha(0.85f));
                g.fillRoundedRectangle(slot.getX(), top, slot.getWidth(), juce::jmax(2.0f, ch), 2.0f);
            }
        }

        // 平均線
        g.setColour(WTColors::text.withAlpha(0.35f));
        g.drawHorizontalLine((int)meanY, plot.getX(), plot.getRight());
        g.setFont(juce::Font(juce::FontOptions(8.5f)));
        g.setColour(WTColors::textDim.withAlpha(0.75f));
        g.drawText("avg", (int)plot.getX() + 2, (int)meanY - 10, 30, 10, juce::Justification::left);

        // 周波数の目安
        const auto& soo = proc.getColorEngine().getSoothe();
        g.setColour(WTColors::textDim.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(juce::String((int)soo.getBandCentre(0)) + " Hz",
                   (int)plot.getX(), (int)plot.getBottom() + 1, 60, 12, juce::Justification::left);
        g.drawText(juce::String(juce::roundToInt(soo.getBandCentre(N - 1) / 100.0f) / 10.0f, 1) + " kHz",
                   (int)plot.getRight() - 60, (int)plot.getBottom() + 1, 60, 12, juce::Justification::right);
    }

    WavetableAudioProcessor& proc;

    std::array<float, 3> smoothedOttGain {}, smoothedOttEnv {};
    std::array<float, SootheResonance::kNumBands> smoothedSootheEnv {}, smoothedSootheGain {};
    bool sootheActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DynVisualComponent)
};
