// ==========================================
// File: FilterCurve.h
// FILTER タブ選択時に OUTPUT 欄へ重ねて表示するフィルター応答カーブ。
//   - FILTER A / B の周波数特性をノブと同期して描画
//   - 特性の計算は DualFilterEngine::getMagnitudeForFrequency() を共有するため、
//     実際に鳴っている音と必ず一致する（GUI 用の別式を持たない）
//   - 変調（Matrix）が掛かっている場合は変調後のカットオフで描く
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>

#include "../PluginProcessor.h"
#include "../DSP/DualFilterEngine.h"
#include "ColorPalette.h"

class FilterCurveComponent : public juce::Component,
                             private juce::Timer
{
public:
    explicit FilterCurveComponent(WavetableAudioProcessor& p) : proc(p)
    {
        setInterceptsMouseClicks(false, false);
        startTimerHz(20); // ★ Ver2.6 (T1-6): 30Hz -> 20Hz
    }

    ~FilterCurveComponent() override { stopTimer(); }

    // ★ Ver2.0: フィルター ENV / Matrix 変調をすべて反映した値をエディタから毎フレーム受け取る。
    //   計算式はボイス側 (BassSynthVoice::renderNextBlock) と同一。
    struct Live
    {
        float cutoffA = 20000.0f, resA = 0.0f, vowelA = 0.0f, combMixA = 0.5f;
        float cutoffB = 20000.0f, resB = 0.0f, vowelB = 0.0f, combMixB = 0.5f;
        float mix = 0.5f;
    };

    void setLiveValues(const Live& l) noexcept { live = l; }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() < 40.0f || bounds.getHeight() < 40.0f) return;

        auto area = bounds.reduced(14.0f, 14.0f);
        area.removeFromTop(16.0f); // ラベル分の余白

        drawGrid(g, area);

        auto& apvts = proc.getAPVTS();
        const double sr = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 44100.0;

        // ★ Ver2.0: カットオフ / レゾナンス / Vowel / CombMix はすべて「変調後のライブ値」を使う。
        //   これでフィルター ENV や Matrix の動きにカーブがリアルタイムで追従する。
        auto readParams = [&](bool isA)
        {
            DualFilterEngine::CurveParams cp;
            const char* pre = isA ? "flt_a_" : "flt_b_";
            cp.type    = (int)apvts.getRawParameterValue(juce::String(pre) + "type")->load();
            cp.cutoff  = isA ? live.cutoffA  : live.cutoffB;
            cp.res     = isA ? live.resA     : live.resB;
            cp.formant = isA ? live.vowelA   : live.vowelB;
            cp.combMix = isA ? live.combMixA : live.combMixB;
            cp.slope24 = apvts.getRawParameterValue(juce::String(pre) + "slope")->load() > 0.5f;
            cp.sampleRate = sr;
            return cp;
        };

        const bool onA = apvts.getRawParameterValue("flt_a_on")->load() > 0.5f;
        const bool onB = apvts.getRawParameterValue("flt_b_on")->load() > 0.5f;

        // ★ Ver2.2: ROUTING と MIX を反映した「合成後」の特性を描く。
        //   従来は A と B を別々に描くだけで ROUTING / MIX を見ておらず、
        //   Serial のときに表示と実際に鳴っている音が一致していなかった。
        const bool  parallel = apvts.getRawParameterValue("flt_routing")->load() > 0.5f;
        const float mix = juce::jlimit(0.0f, 1.0f, live.mix);

        if (onA) drawCurve(g, area, readParams(true),  WTColors::accentFilter, 0.58f, true);
        if (onB) drawCurve(g, area, readParams(false), WTColors::accentOsc,    0.58f, false);

        // A / B が両方生きていて初めて「合成」に意味が出る
        const bool showSum = (onA && onB);
        if (showSum)
            drawCombinedCurve(g, area, readParams(true), readParams(false), parallel, mix);

        // 凡例
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        int lx = (int)area.getRight() - 118;
        int ly = (int)area.getY() + 2;
        if (onA)
        {
            g.setColour(WTColors::accentFilter);
            g.drawText("FILTER A", lx, ly, 114, 13, juce::Justification::centredRight);
            ly += 14;
        }
        if (onB)
        {
            g.setColour(WTColors::accentOsc);
            g.drawText("FILTER B", lx, ly, 114, 13, juce::Justification::centredRight);
            ly += 14;
        }
        if (showSum)
        {
            g.setColour(WTColors::text);
            g.drawText(juce::String(parallel ? "SUM (PARALLEL " : "SUM (SERIAL ")
                       + juce::String(juce::roundToInt(mix * 100.0f)) + "%)",
                       lx, ly, 114, 13, juce::Justification::centredRight);
        }
        if (!onA && !onB)
        {
            g.setColour(WTColors::textDim.withAlpha(0.6f));
            g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
            g.drawText("BOTH FILTERS BYPASSED", area, juce::Justification::centred);
        }
    }

private:
    void timerCallback() override { repaint(); }

    static constexpr float kDbTop = 24.0f;
    static constexpr float kDbBottom = -48.0f;

    static float freqToX(float f, juce::Rectangle<float> r) noexcept
    {
        // 20Hz .. 20kHz を 3 ディケードで対数配置
        const float t = std::log10(juce::jlimit(20.0f, 20000.0f, f) / 20.0f) / 3.0f;
        return r.getX() + t * r.getWidth();
    }

    static float dbToY(float db, juce::Rectangle<float> r) noexcept
    {
        return juce::jmap(juce::jlimit(kDbBottom, kDbTop, db), kDbTop, kDbBottom, r.getY(), r.getBottom());
    }

    void drawGrid(juce::Graphics& g, juce::Rectangle<float> r)
    {
        // ★ V1.1.3: 最も音色の変化が美味しい 200Hz〜4kHz スイートスポット帯域を淡くハイライト
        const float x200 = freqToX(200.0f, r);
        const float x4k  = freqToX(4000.0f, r);
        g.setColour(WTColors::accentFilter.withAlpha(WTColors::isLight ? 0.08f : 0.045f));
        g.fillRect(juce::Rectangle<float>(x200, r.getY(), x4k - x200, r.getHeight()));

        // 0dB ライン
        g.setColour(WTColors::text.withAlpha(0.18f));
        const float y0 = dbToY(0.0f, r);
        g.drawHorizontalLine((int)y0, r.getX(), r.getRight());

        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.setColour(WTColors::textDim.withAlpha(0.8f));
        g.drawText("0dB", (int)r.getX() + 2, (int)y0 - 11, 32, 10, juce::Justification::left);

        static const float dbLines[] = { 12.0f, -12.0f, -24.0f, -36.0f };
        for (float db : dbLines)
        {
            const float y = dbToY(db, r);
            g.setColour(WTColors::grid);
            g.drawHorizontalLine((int)y, r.getX(), r.getRight());
            g.setColour(WTColors::textDim.withAlpha(0.5f));
            g.drawText(juce::String((int)db), (int)r.getX() + 2, (int)y - 11, 32, 10, juce::Justification::left);
        }

        // ★ V1.1.3: 対数軸目盛りを 50Hz〜10kHz の 8 本へ拡張し、200Hz〜4kHz の視認性を強化
        static const float freqs[]  = { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 10000.0f };
        static const char* labels[] = { "50",  "100",  "200",  "500",  "1k",    "2k",    "4k",    "10k" };
        for (int i = 0; i < 8; ++i)
        {
            const float x = freqToX(freqs[i], r);
            const bool isSweetEdge = (freqs[i] >= 200.0f && freqs[i] <= 4000.0f);
            g.setColour(isSweetEdge ? WTColors::grid.brighter(0.35f) : WTColors::grid);
            g.drawVerticalLine((int)x, r.getY(), r.getBottom());
            g.setColour(WTColors::textDim.withAlpha(isSweetEdge ? 0.85f : 0.55f));
            g.drawText(labels[i], (int)x + 2, (int)r.getBottom() - 12, 34, 10, juce::Justification::left);
        }
    }

    static juce::String formatHzShort(float hz)
    {
        if (hz >= 10000.0f) return juce::String(hz * 0.001f, 1) + "k";
        if (hz >= 1000.0f)  return juce::String(hz * 0.001f, 2) + "k";
        return juce::String(juce::roundToInt(hz)) + "Hz";
    }

    // alpha: ★ Ver2.2 合成カーブを主役にするため、A / B 単体は少し控えめに描く
    void drawCurve(juce::Graphics& g, juce::Rectangle<float> r,
                   const DualFilterEngine::CurveParams& cp,
                   juce::Colour colour, float alpha = 1.0f, bool isA = true)
    {
        const int numPoints = juce::jlimit(64, 384, (int)r.getWidth());

        juce::Path curve;
        for (int i = 0; i < numPoints; ++i)
        {
            const float t = (float)i / (float)(numPoints - 1);
            const float freq = 20.0f * std::pow(1000.0f, t);
            const float mag = DualFilterEngine::getMagnitudeForFrequency(freq, cp);
            const float db = juce::Decibels::gainToDecibels(juce::jmax(1.0e-6f, mag), -120.0f);
            const float x = r.getX() + t * r.getWidth();
            const float y = dbToY(db, r);

            if (i == 0) curve.startNewSubPath(x, y);
            else        curve.lineTo(x, y);
        }

        // 下部グラデーション
        juce::Path fill = curve;
        fill.lineTo(r.getRight(), r.getBottom());
        fill.lineTo(r.getX(), r.getBottom());
        fill.closeSubPath();

        juce::ColourGradient grad(colour.withAlpha(0.28f * alpha), 0.0f, r.getY(),
                                  colour.withAlpha(0.02f * alpha), 0.0f, r.getBottom(), false);
        g.setGradientFill(grad);
        g.fillPath(fill);

        // グロー + 本線
        g.setColour(colour.withAlpha(0.20f * alpha));
        g.strokePath(curve, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(colour.withAlpha(alpha));
        g.strokePath(curve, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // カットオフ位置のマーカー + 周波数バッジ（A/B が重ならないよう高さを分ける）
        const float cx = freqToX(cp.cutoff, r);
        const float cutMag = DualFilterEngine::getMagnitudeForFrequency(cp.cutoff, cp);
        const float cutDb  = juce::Decibels::gainToDecibels(juce::jmax(1.0e-6f, cutMag), -120.0f);
        const float cy = dbToY(cutDb, r);

        g.setColour(colour.withAlpha(0.45f * alpha));
        g.drawVerticalLine((int)cx, r.getY(), r.getBottom());

        // 交点ドット
        const auto accentStrong = WTColors::isLight ? colour.darker(0.18f) : colour.brighter(0.2f);
        g.setColour(colour.withAlpha(0.35f));
        g.fillEllipse(cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
        g.setColour(accentStrong);
        g.fillEllipse(cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);

        // 周波数ラベル
        const juce::String badge = (isA ? "A:" : "B:") + formatHzShort(cp.cutoff);
        const float badgeW = 48.0f;
        const float badgeX = juce::jlimit(r.getX() + 26.0f, r.getRight() - badgeW - 2.0f, cx - badgeW * 0.5f);
        const float badgeY = isA ? (r.getY() + 2.0f) : (r.getY() + 14.0f);
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour((WTColors::isLight ? colour.darker(0.22f) : colour.brighter(0.25f)).withAlpha(0.95f));
        g.drawText(badge, (int)badgeX, (int)badgeY, (int)badgeW, 11, juce::Justification::centred);
    }

    // ==========================================================================
    // ★ Ver2.2: ROUTING / MIX を反映した合成特性
    //
    //   DualFilterEngine::processStereo() の式をそのまま振幅に置き換えたもの。
    //     Serial   : out = A*(1-mix) + (A*B)*mix   ... A の出力を B へ通す
    //     Parallel : out = A*(1-mix) +   B  *mix   ... 原音を A / B 双方へ
    //
    //   位相を持たない振幅だけの近似（位相打ち消しは再現しない）だが、
    //   「どちらのフィルターがどれだけ効いているか」は正しく読み取れる。
    //   白い太線で描くので A / B 単体の線と区別しやすい。
    // ==========================================================================
    void drawCombinedCurve(juce::Graphics& g, juce::Rectangle<float> r,
                           const DualFilterEngine::CurveParams& cpA,
                           const DualFilterEngine::CurveParams& cpB,
                           bool parallel, float mix)
    {
        const int numPoints = juce::jlimit(64, 384, (int)r.getWidth());

        juce::Path curve;
        for (int i = 0; i < numPoints; ++i)
        {
            const float t = (float)i / (float)(numPoints - 1);
            const float freq = 20.0f * std::pow(1000.0f, t);

            const float mA = DualFilterEngine::getMagnitudeForFrequency(freq, cpA);
            const float mB = DualFilterEngine::getMagnitudeForFrequency(freq, cpB);

            const float wet = parallel ? mB : (mA * mB);
            const float mag = mA * (1.0f - mix) + wet * mix;

            const float db = juce::Decibels::gainToDecibels(juce::jmax(1.0e-6f, mag), -120.0f);
            const float x = r.getX() + t * r.getWidth();
            const float y = dbToY(db, r);

            if (i == 0) curve.startNewSubPath(x, y);
            else        curve.lineTo(x, y);
        }

        g.setColour(WTColors::text.withAlpha(0.16f));
        g.strokePath(curve, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(WTColors::text.withAlpha(0.92f));
        g.strokePath(curve, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    WavetableAudioProcessor& proc;
    Live live;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FilterCurveComponent)
};
