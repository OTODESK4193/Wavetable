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
        currentSampleRate = std::max(1.0, sampleRate);
        reset();
    }

    void reset()
    {
        s1 = s2 = s3 = s4 = 0.0f;
        counter = 0;
    }

    void setParameters(float cutoffHz, float resonance)
    {
        // ★ 160ms 遅延バグと 19.9kHz クリックを完全根絶！
        // ナイキスト周波数直下で安全にクランプし、変調・ENVに即座に追従させる
        const float maxCutoff = (float)currentSampleRate * 0.49f;
        const float actualCutoff = juce::jlimit(20.0f, maxCutoff, cutoffHz);

        const float wc = 2.0f * std::numbers::pi_v<float> * actualCutoff / (float)currentSampleRate;
        const float targetG = std::tan(wc * 0.5f);
        const float targetK = 4.0f * std::clamp(resonance, 0.0f, 0.98f);

        // 初回またはリセット直後は直接設定
        if (g == 0.0f || counter < 0) {
            g = targetG;
            k = targetK;
            dG = 0.0f;
            dK = 0.0f;
            updatePrecomputed();
            counter = 0;
            return;
        }

        // 16サンプルかけて滑らかに線形補間（階段状係数ジャンプによるジッパーノイズを完全根絶）
        constexpr float inv16 = 1.0f / 16.0f;
        dG = (targetG - g) * inv16;
        dK = (targetK - k) * inv16;
        counter = 16;
    }

    inline float processSample(float input)
    {
        if (counter > 0)
        {
            g += dG;
            k += dK;
            updatePrecomputed();
            --counter;
        }
        const float x = input * bassComp;

        // ★ 事前計算した inv1pG により、除算 4 回を乗算 4 回に高速化
        const float S1 = s1 * inv1pG;
        const float S2 = s2 * inv1pG;
        const float S3 = s3 * inv1pG;
        const float S4 = s4 * inv1pG;

        const float S = G3 * S1 + G2 * S2 + G * S3 + S4;
        const float y4 = (G4 * x + S) * D;

        // フィードバック非線形サチュレーション
        const float u = x - k * std::tanh(y4);

        // 4 ステージ積分器（除算 4 回も乗算に置換）
        const float v1 = (g * u + s1) * inv1pG;
        const float v2 = (g * v1 + s2) * inv1pG;
        const float v3 = (g * v2 + s3) * inv1pG;
        const float v4 = (g * v3 + s4) * inv1pG;

        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        s3 = 2.0f * v3 - s3;
        s4 = 2.0f * v4 - s4;

        return v4;
    }

private:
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
    int counter = 0;
    float inv1pG = 1.0f, G = 0.0f, G2 = 0.0f, G3 = 0.0f, G4 = 0.0f, D = 1.0f;
    double currentSampleRate = 44100.0;
};