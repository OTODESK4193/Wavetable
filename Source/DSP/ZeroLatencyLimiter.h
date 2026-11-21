// ==============================================================================
// Source/DSP/ZeroLatencyLimiter.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <algorithm>

class ZeroLatencyLimiter
{
public:
    void prepare(double sr) noexcept
    {
        sampleRate = std::max(1000.0, sr);
        // リリース時間を 50ms に設定（自然なゲイン復帰のため）
        releaseCoef = std::exp(-1.0f / static_cast<float>(0.05 * sampleRate));
        ceilSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(0.005 * sampleRate)));
        reset();
    }

    void reset() noexcept
    {
        currentGain = 1.0f;
        lastBlockMinGain = 1.0f;
        smoothedCeiling = targetCeiling;
    }

    float getLastMinGain() const noexcept { return lastBlockMinGain; }

    void setCeiling(float ceilDb) noexcept
    {
        const float safeDb = std::isfinite(ceilDb) ? juce::jlimit(-24.0f, 0.0f, ceilDb) : -0.3f;
        targetCeiling = juce::Decibels::decibelsToGain(safeDb);
    }

    void process(juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numCh = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        if (numCh <= 0 || numSamples <= 0) return;

        float* chPtr0 = buffer.getWritePointer(0);
        float* chPtr1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
        const float cAlpha = ceilSmoothAlpha;
        const float relC = releaseCoef;
        float blockMinGain = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            smoothedCeiling += cAlpha * (targetCeiling - smoothedCeiling);
            const float ceilVal = std::max(1.0e-4f, smoothedCeiling);

            // ★ Phase 2: NaN / ±Inf を完全防御（NaN 素通りおよび Inf * 0.0f = NaN 生成を根絶）
            float sL = std::isfinite(chPtr0[i]) ? chPtr0[i] : 0.0f;
            float sR = (chPtr1 != nullptr && std::isfinite(chPtr1[i])) ? chPtr1[i] : 0.0f;

            float peak = std::max(std::abs(sL), std::abs(sR));
            for (int ch = 2; ch < numCh; ++ch)
            {
                float* p = buffer.getWritePointer(ch);
                const float s = std::isfinite(p[i]) ? p[i] : 0.0f;
                p[i] = s;
                peak = std::max(peak, std::abs(s));
            }

            float targetGain = 1.0f;
            if (peak > ceilVal)
            {
                targetGain = ceilVal / peak;
            }
            else if (peak > ceilVal * 0.94f)
            {
                // 上限 -0.5dB 手前からごく緩やかにソフトニー導入して角折れ歪みを軽減
                const float kneeStart = ceilVal * 0.94f;
                const float t = (peak - kneeStart) / (ceilVal - kneeStart); // 0..1
                const float softCeil = peak - 0.03f * (ceilVal - kneeStart) * t * t;
                targetGain = std::min(1.0f, softCeil / std::max(1.0e-6f, peak));
            }

            // アタックは即時（ゼロレイテンシー保護）、リリースは 50ms で滑らかに復帰
            if (targetGain < currentGain)
                currentGain = targetGain;
            else
                currentGain = relC * currentGain + (1.0f - relC) * targetGain;

            if (!std::isfinite(currentGain)) currentGain = 1.0f;
            blockMinGain = std::min(blockMinGain, currentGain);

            chPtr0[i] = juce::jlimit(-ceilVal, ceilVal, sL * currentGain);
            if (chPtr1 != nullptr)
                chPtr1[i] = juce::jlimit(-ceilVal, ceilVal, sR * currentGain);
            for (int ch = 2; ch < numCh; ++ch)
            {
                float* p = buffer.getWritePointer(ch);
                p[i] = juce::jlimit(-ceilVal, ceilVal, p[i] * currentGain);
            }
        }
        lastBlockMinGain = blockMinGain;
    }

private:
    double sampleRate = 44100.0;
    float targetCeiling = 1.0f;
    float smoothedCeiling = 1.0f;
    float ceilSmoothAlpha = 0.0045f;
    float currentGain = 1.0f;
    float lastBlockMinGain = 1.0f;
    float releaseCoef = 0.999546f; // ★ prepare() 前でも 50ms @44.1kHz の安全な既定値
};
