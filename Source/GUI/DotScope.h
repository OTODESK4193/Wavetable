// ==========================================
// File: DotScope.h
// SOURCE (Wavetable Shape) と OUTPUT (Dynamic Stream) の2画面スコープ。
//  - SOURCE : 単一サイクル波形をライン描画（テーマ色のグラデーション）
//  - OUTPUT : Granular 風のデフォルメされたドットマトリクス表示
//             （縦積みドット × 横方向パステルグラデーション、ピークは減衰保持）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>

class DotScopeComponent : public juce::Component,
                          private juce::Timer
{
public:
    explicit DotScopeComponent(float* outDataPtr);
    ~DotScopeComponent() override;

    // ウェーブテーブルの単一サイクル波形（512点にリサンプルして保持）
    void updateStaticWave(const float* data, int size);

    // ★ Ver2.0: OUTPUT カードの矩形（ローカル座標）。フィルターカーブを重ねる位置に使う。
    juce::Rectangle<int> getOutputAreaBounds() const;

    // ★ Ver2.0: OUTPUT を隠してフィルターカーブに譲る
    void setOutputVisible(bool shouldBeVisible);

    // ★ 追加: Formula Preview Mode 中は SOURCE 波形が「実際に鳴っている音」と
    //   一致しなくなる（プレビュー波形はここに反映されない）ため、
    //   誤解を防ぐためにグレーアウト＋表示更新を止める（フリーズ）。
    void setSourceActive(bool active);

private:
    void timerCallback() override;
    void paint(juce::Graphics& g) override;

    void drawSourceLine(juce::Graphics& g, juce::Rectangle<float> r);
    void drawOutputDots(juce::Graphics& g, juce::Rectangle<float> r);

    static constexpr int kNumPoints = 512;
    static constexpr int kMaxCols   = 256;

    std::array<float, kNumPoints> sourceWave {};
    std::array<float, kMaxCols>   colPeak {};   // 減衰保持されたカラムピーク

    float* outputData = nullptr;
    bool   outputVisible = true; // ★Ver2.0
    bool   sourceActive = true;  // ★追加: false の間は SOURCE 表示をグレーアウト＋フリーズ

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DotScopeComponent)
};
