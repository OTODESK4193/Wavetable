// ==========================================
// File: DotScope.cpp
// ==========================================
#include "DotScope.h"
#include "ColorPalette.h"
#include <cmath>

namespace
{
    constexpr float kDotSpacingX = 7.0f;   // ドット列の横間隔
    constexpr float kDotSpacingY = 6.0f;   // ドットの縦間隔
    constexpr float kDotRadius   = 2.2f;   // 波形ドット半径
    constexpr float kPeakDecay   = 0.72f;  // ピーク保持の減衰係数（60Hz）

    // ★ Ver2.0: OUTPUT の表示スケール。
    //   下限を -54dB とし、0dBFS でちょうど枠の上端に届くようにする。
    //   これで -20dB 付近の実用音量でも高さ 63% 程度になり、しっかり見える。
    constexpr float kScopeFloorDb = -54.0f;

    inline float linearToNorm(float lin) noexcept
    {
        if (lin <= 1.0e-6f) return 0.0f;
        const float db = juce::Decibels::gainToDecibels(lin, kScopeFloorDb);
        return juce::jlimit(0.0f, 1.0f, (db - kScopeFloorDb) / -kScopeFloorDb);
    }
}

DotScopeComponent::DotScopeComponent(float* outDataPtr) : outputData(outDataPtr)
{
    sourceWave.fill(0.0f);
    colPeak.fill(0.0f);
    setOpaque(false);
    // ★ Ver2.6 (T1-6): 60Hz -> 30Hz。カード全面の再描画なので GUI スレッドで一番重い。
    //   2 コア機ではオーディオスレッドと取り合いになるため半分に落とす。
    startTimerHz(30);
}

DotScopeComponent::~DotScopeComponent() { stopTimer(); }

void DotScopeComponent::updateStaticWave(const float* data, int size)
{
    // ★ 追加: Preview Mode 中（sourceActive == false）は最後の波形のまま固定表示にする。
    //   実際に鳴っている音（プレビュー波形）はここには反映されないため、
    //   更新を止めて「この表示は今の音と無関係」であることを分かりやすくする。
    if (!sourceActive) return;
    if (data == nullptr || size <= 0) return;
    for (int i = 0; i < kNumPoints; ++i)
        sourceWave[(size_t)i] = data[juce::jlimit(0, size - 1, (i * size) / kNumPoints)];
}

void DotScopeComponent::setSourceActive(bool active)
{
    if (sourceActive == active) return;
    sourceActive = active;
    repaint();
}

void DotScopeComponent::timerCallback() { repaint(); }

// ★ Ver2.0: paint() と同じ分割ルールで OUTPUT カードの矩形を返す
juce::Rectangle<int> DotScopeComponent::getOutputAreaBounds() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromLeft(area.getWidth() * 0.34f - 5.0f);
    area.removeFromLeft(10.0f);
    return area.toNearestInt();
}

void DotScopeComponent::setOutputVisible(bool shouldBeVisible)
{
    if (outputVisible == shouldBeVisible) return;
    outputVisible = shouldBeVisible;
    repaint();
}

// ------------------------------------------
void DotScopeComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 40.0f || bounds.getHeight() < 40.0f) return;

    // 左: SOURCE (34%) / 右: OUTPUT (66%)
    auto area = bounds;
    auto left = area.removeFromLeft(bounds.getWidth() * 0.34f - 5.0f);
    area.removeFromLeft(10.0f);
    auto right = area;

    auto drawCard = [&g](juce::Rectangle<float> r)
    {
        g.setColour(WTColors::panel);
        g.fillRoundedRectangle(r, 12.0f);
        g.setColour(WTColors::panelLine);
        g.drawRoundedRectangle(r.reduced(0.75f), 12.0f, 1.5f);
    };

    drawCard(left);
    drawSourceLine(g, left.reduced(14.0f, 14.0f));

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.setColour(sourceActive ? WTColors::textDim : WTColors::textDim.withAlpha(0.5f));
    g.drawText(sourceActive ? "SOURCE   /   WAVETABLE SHAPE" : "SOURCE   /   PREVIEW MODE (FROZEN)",
               (int)left.getX() + 14, (int)left.getY() + 8, (int)left.getWidth() - 28, 14,
               juce::Justification::topLeft);

    // ★ Ver2.0: FILTER タブ選択中は OUTPUT を描かず、フィルターカーブに譲る
    if (!outputVisible) return;

    drawCard(right);
    drawOutputDots(g, right.reduced(14.0f, 14.0f));

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.setColour(WTColors::textDim);
    g.drawText("OUTPUT   /   DYNAMIC STREAM",
               (int)right.getX() + 14, (int)right.getY() + 8, (int)right.getWidth() - 28, 14,
               juce::Justification::topLeft);
}

// ------------------------------------------
// SOURCE: ライン波形（横方向パステルグラデーション）
// ------------------------------------------
void DotScopeComponent::drawSourceLine(juce::Graphics& g, juce::Rectangle<float> r)
{
    if (r.getWidth() < 8.0f || r.getHeight() < 8.0f) return;

    const float cy = r.getCentreY();

    g.setColour(WTColors::grid);
    g.drawHorizontalLine((int)cy, r.getX(), r.getRight());

    juce::Path p;
    const float xStep = r.getWidth() / (float)kNumPoints;
    const float halfH = r.getHeight() * 0.44f;

    for (int i = 0; i < kNumPoints; ++i)
    {
        const float x = r.getX() + (float)i * xStep;
        const float v = juce::jlimit(-1.1f, 1.1f, sourceWave[(size_t)i]);
        const float y = cy - v * halfH;
        if (i == 0) p.startNewSubPath(x, y);
        else        p.lineTo(x, y);
    }

    // ★ 追加: Preview Mode 中は彩度を落としたグレーでフリーズ表示する
    juce::Colour colA = sourceActive ? WTColors::mint     : juce::Colours::grey;
    juce::Colour colB = sourceActive ? WTColors::pink     : juce::Colours::grey.darker(0.2f);
    juce::Colour colC = sourceActive ? WTColors::lavender : juce::Colours::grey.brighter(0.1f);
    const float lineAlpha = sourceActive ? 1.0f : 0.45f;
    const float glowAlpha = sourceActive ? 0.18f : 0.08f;

    juce::ColourGradient grad(colA, r.getX(), cy,
                              colB, r.getRight(), cy, false);
    grad.addColour(0.5, colC);

    // グロー → 本線の2段描き
    g.setGradientFill(grad);
    g.setOpacity(glowAlpha);
    g.strokePath(p, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setGradientFill(grad);
    g.setOpacity(lineAlpha);
    g.strokePath(p, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------
// OUTPUT: デフォルメされたドットマトリクス（Granular 風）
// ------------------------------------------
void DotScopeComponent::drawOutputDots(juce::Graphics& g, juce::Rectangle<float> r)
{
    if (outputData == nullptr || r.getWidth() < 8.0f || r.getHeight() < 8.0f) return;

    const float cy = r.getCentreY();

    g.setColour(WTColors::grid);
    g.drawHorizontalLine((int)cy, r.getX(), r.getRight());

    const int numCols = juce::jlimit(1, kMaxCols, (int)(r.getWidth() / kDotSpacingX));
    const float maxHalfH = r.getHeight() * 0.5f - 6.0f;

    for (int col = 0; col < numCols; ++col)
    {
        // このカラムが担当するサンプル範囲のピークを取る
        const int binStart = (col * kNumPoints) / numCols;
        const int binEnd   = juce::jmin(kNumPoints - 1, ((col + 1) * kNumPoints) / numCols - 1);

        float peak = 0.0f;
        for (int b = binStart; b <= binEnd; ++b)
            peak = juce::jmax(peak, std::abs(outputData[b]));

        // ★ Ver2.0: リニアのままだと -20dB(=0.1) で高さが 10% しかなく、
        //   実用音量帯でほとんど描画されなかった。dB スケールへ変換する。
        //   kScopeFloorDb .. 0dB を 0..1 にマップし、0dB でちょうど枠いっぱいになる。
        peak = juce::jlimit(0.0f, 1.0f, linearToNorm(peak));

        // ピークホールド＋減衰（カクつきを抑え、Granular 風の残像感を出す）
        float& held = colPeak[(size_t)col];
        held = (peak > held) ? peak : held * kPeakDecay + peak * (1.0f - kPeakDecay);

        const float ampH = juce::jlimit(0.0f, maxHalfH, held * maxHalfH);
        const int dotCount = juce::jmax(1, (int)(ampH / kDotSpacingY));

        const float x = r.getX() + kDotSpacingX * 0.5f + (float)col * kDotSpacingX;
        const float colNorm = (float)col / (float)juce::jmax(1, numCols - 1);

        // 横方向のパステルグラデーション × 振幅による明暗
        auto base = WTColors::waveformGradient(colNorm);
        base = base.withMultipliedBrightness(0.55f + 0.75f * juce::jlimit(0.0f, 1.0f, held));

        for (int k = 0; k < dotCount; ++k)
        {
            const float fade = 1.0f - 0.38f * ((float)k / (float)juce::jmax(1, dotCount - 1));
            g.setColour(base.withMultipliedAlpha(fade));

            const float dy = (float)k * kDotSpacingY;
            g.fillEllipse(x - kDotRadius, cy - dy - kDotRadius, kDotRadius * 2.0f, kDotRadius * 2.0f);
            if (k > 0)
                g.fillEllipse(x - kDotRadius, cy + dy - kDotRadius, kDotRadius * 2.0f, kDotRadius * 2.0f);
        }
    }
}
