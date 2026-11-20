#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <numbers>
#include <algorithm>

class LadderFilter
{
public:
    LadderFilter() = default;

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        reset();
    }

    void reset()
    {
        s1 = s2 = s3 = s4 = 0.0f;
        g = 0.0f;
        k = 0.0f;
        dG = 0.0f;
        dK = 0.0f;
        counter = -1; // ★ 次回の setParameters で即座に係数スナップさせる
    }

    void setParameters(float cutoffHz, float resonance)
    {
        // ★ 安全なナイキストマージン (0.45 * sr) で g の極端発散を防止
        const float maxCutoff = (float)currentSampleRate * 0.45f;
        const float safeCutoff = std::isfinite(cutoffHz) ? cutoffHz : 1000.0f;
        const float safeRes    = std::isfinite(resonance) ? resonance : 0.0f;
        const float actualCutoff = juce::jlimit(20.0f, maxCutoff, safeCutoff);

        const float wc = 2.0f * std::numbers::pi_v<float> * actualCutoff / (float)currentSampleRate;
        const float targetG = std::tan(wc * 0.5f);
        const float targetK = 4.0f * std::clamp(safeRes, 0.0f, 0.98f);

        // 初回またはリセット直後は直接設定（古い係数からの急スイープクリックを防止）
        if (g <= 0.0f || counter < 0) {
            g = targetG;
            k = targetK;
            dG = 0.0f;
            dK = 0.0f;
            updatePrecomputed();
            counter = 0;
            return;
        }

        // 16サンプルかけて滑らかに線形補間
        constexpr float inv16 = 1.0f / 16.0f;
        dG = (targetG - g) * inv16;
        dK = (targetK - k) * inv16;
        counter = 16;
    }

    inline float processSample(float input) noexcept
    {
        if (!std::isfinite(input)) input = 0.0f;

        if (counter > 0)
        {
            g = std::max(1.0e-5f, g + dG);
            k = std::clamp(k + dK, 0.0f, 3.92f);
            updatePrecomputed();
            --counter;
        }

        // 大信号時の +14dB 暴走を防ぐ緩やかなソフト保護 (通常域ではほぼ線形)
        const float xRaw = input * bassComp;
        const float x = (std::abs(xRaw) <= 1.5f) ? xRaw : (3.0f * std::tanh(xRaw * (1.0f / 3.0f)));

        const float S1 = s1 * inv1pG;
        const float S2 = s2 * inv1pG;
        const float S3 = s3 * inv1pG;
        const float S4 = s4 * inv1pG;

        const float S = G3 * S1 + G2 * S2 + G * S3 + S4;
        const float y4 = (G4 * x + S) * D;

        // フィードバック非線形サチュレーション
        const float u = x - k * std::tanh(y4);

        // 4 ステージ積分器
        const float v1 = (g * u  + s1) * inv1pG;
        const float v2 = (g * v1 + s2) * inv1pG;
        const float v3 = (g * v2 + s3) * inv1pG;
        const float v4 = (g * v3 + s4) * inv1pG;

        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        s3 = 2.0f * v3 - s3;
        s4 = 2.0f * v4 - s4;

        // NaN / 過渡発散 / デノーマル完全防御
        if (!std::isfinite(v4) || !std::isfinite(s1) || !std::isfinite(s2)
            || !std::isfinite(s3) || !std::isfinite(s4)
            || std::abs(s1) > 100.0f || std::abs(s2) > 100.0f
            || std::abs(s3) > 100.0f || std::abs(s4) > 100.0f)
        {
            s1 = s2 = s3 = s4 = 0.0f;
            return 0.0f;
        }

        s1 = snapToZero(s1);
        s2 = snapToZero(s2);
        s3 = snapToZero(s3);
        s4 = snapToZero(s4);

        return v4;
    }

private:
    static inline float snapToZero(float v) noexcept
    {
        return (std::abs(v) < 1.0e-15f) ? 0.0f : v;
    }

    inline void updatePrecomputed() noexcept
    {
        bassComp = 1.0f + (k * 0.35f);
        inv1pG = 1.0f / (1.0f + g);
        G  = g * inv1pG;
        G2 = G * G;
        G3 = G2 * G;
        G4 = G3 * G;
        D  = 1.0f / (1.0f + k * G4);
    }

    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;
    float g = 0.0f, k = 0.0f, bassComp = 1.0f;
    float dG = 0.0f, dK = 0.0f;
    int counter = -1;
    float inv1pG = 1.0f, G = 0.0f, G2 = 0.0f, G3 = 0.0f, G4 = 0.0f, D = 1.0f;
    double currentSampleRate = 44100.0;
};
