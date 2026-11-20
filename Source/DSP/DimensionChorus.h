#pragma once
#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>

//==============================================================================
// DimensionChorus (Roland Dimension D SDD-320 Inspired Topology)
// - Asymmetric cross-coupling (k=0.5) guarantees 50% mono-compatibility (never cancels out)
// - Guaranteed causal delay (10ms center +/- 4ms max mod) prevents negative delay clicks
// - Quadrature sin/cos LFO for smooth, lush spatialization
// - Built-in low-cut filter prevents low-end bass phase cancellation
// - Phase 2: Fixed 0.05 depth discontinuity bug, added per-sample parameter smoothing
//            and O(1) NaN-safe fractional delay interpolation
//==============================================================================
class DimensionChorus
{
public:
    DimensionChorus() = default;

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        int bufferLen = (int)(currentSampleRate * 0.06) + 128;

        delayBufferL.assign((size_t)bufferLen, 0.0f);
        delayBufferR.assign((size_t)bufferLen, 0.0f);

        bufferSize = bufferLen;
        writePos = 0;
        lfoPhase = 0.0f;
        hpfStateL = 0.0f;
        hpfStateR = 0.0f;
        toneStateL = 0.0f;
        toneStateR = 0.0f;

        smoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(currentSampleRate * 0.008))); // 8ms

        updateCoefficients();
        smoothedMix       = targetMix;
        smoothedDepth     = targetDepth;
        smoothedWidth     = targetWidth;
        smoothedToneCoeff = targetToneCoeff;
        smoothedLfoInc    = targetLfoInc;
    }

    void setParameters(float mixValue, float depthValue, float speedValue, float widthValue = 1.0f, float toneValue = 0.5f)
    {
        // mix: 0..1 (万が一 100 等のパーセント値が渡されても安全に正規化)
        const float safeMix = std::isfinite(mixValue) ? mixValue : 0.0f;
        targetMix = (safeMix > 1.0f) ? juce::jlimit(0.0f, 1.0f, safeMix * 0.01f)
                                     : juce::jlimit(0.0f, 1.0f, safeMix);

        // ★ Phase 2: depth 0.05 境界の 20 倍ジャンプバグを完全修正 (0..1 の単調連続カーブ)
        const float safeDepth = std::isfinite(depthValue) ? depthValue : 0.0f;
        targetDepth = (safeDepth > 1.0f) ? juce::jlimit(0.0f, 1.0f, safeDepth * 0.01f)
                                         : juce::jlimit(0.0f, 1.0f, safeDepth);

        speed = std::isfinite(speedValue) ? juce::jlimit(0.05f, 10.0f, speedValue) : 0.5f;
        targetWidth = std::isfinite(widthValue) ? juce::jlimit(0.0f, 1.0f, widthValue) : 1.0f;
        tone = std::isfinite(toneValue) ? juce::jlimit(0.0f, 1.0f, toneValue) : 0.5f;

        updateCoefficients();
    }

    void reset()
    {
        std::fill(delayBufferL.begin(), delayBufferL.end(), 0.0f);
        std::fill(delayBufferR.begin(), delayBufferR.end(), 0.0f);
        writePos = 0;
        lfoPhase = 0.0f;
        hpfStateL = 0.0f;
        hpfStateR = 0.0f;
        toneStateL = 0.0f;
        toneStateR = 0.0f;
        smoothedMix = targetMix;
        smoothedDepth = targetDepth;
        smoothedWidth = targetWidth;
        smoothedToneCoeff = targetToneCoeff;
        smoothedLfoInc = targetLfoInc;
    }

    void processBlock(float* left, float* right, int numSamples)
    {
        if (left == nullptr || right == nullptr || numSamples <= 0 || bufferSize < 2) return;
        if (targetMix <= 0.0001f && smoothedMix <= 0.0001f)
        {
            smoothedMix = 0.0f;
            return;
        }

        const float centerSamples = 0.010f * (float)currentSampleRate; // 10ms center
        const float maxModBase    = 0.004f * (float)currentSampleRate; // 最大 ±4.0ms (6ms..14ms 因果保証)
        const float alpha         = smoothAlpha;

        for (int i = 0; i < numSamples; ++i)
        {
            smoothedMix       += alpha * (targetMix       - smoothedMix);
            smoothedDepth     += alpha * (targetDepth     - smoothedDepth);
            smoothedWidth     += alpha * (targetWidth     - smoothedWidth);
            smoothedToneCoeff += alpha * (targetToneCoeff - smoothedToneCoeff);
            smoothedLfoInc    += alpha * (targetLfoInc    - smoothedLfoInc);

            const float inL = std::isfinite(left[i])  ? left[i]  : 0.0f;
            const float inR = std::isfinite(right[i]) ? right[i] : 0.0f;

            // 100Hz 1次HPF: コーラス遅延線へ送る信号から低域をカットし、低域位相干渉・音痩せを完全防止
            hpfStateL += hpfCoeff * (inL - hpfStateL);
            hpfStateR += hpfCoeff * (inR - hpfStateR);
            if (!std::isfinite(hpfStateL) || std::abs(hpfStateL) < 1.0e-15f) hpfStateL = 0.0f;
            if (!std::isfinite(hpfStateR) || std::abs(hpfStateR) < 1.0e-15f) hpfStateR = 0.0f;

            const float sendL = inL - hpfStateL;
            const float sendR = inR - hpfStateR;

            delayBufferL[(size_t)writePos] = sendL;
            delayBufferR[(size_t)writePos] = sendR;

            // 直交サイン波 (Quadrature LFO): L=sin, R=cos (90度位相差)
            const float lfoAngle = lfoPhase * 6.283185307f;
            const float modL = std::sin(lfoAngle);
            const float modR = std::cos(lfoAngle);

            lfoPhase += smoothedLfoInc;
            if (lfoPhase >= 1.0f) lfoPhase -= std::floor(lfoPhase);

            const float maxModSamples = maxModBase * smoothedDepth;
            const float dTimeL = centerSamples + maxModSamples * modL;
            const float dTimeR = centerSamples + maxModSamples * modR;

            float wetL = readInterpolated(delayBufferL, (float)writePos - dTimeL);
            float wetR = readInterpolated(delayBufferR, (float)writePos - dTimeR);

            // Tone LPフィルタ（コーラス成分の高域ギラつきを調整）
            toneStateL += smoothedToneCoeff * (wetL - toneStateL);
            toneStateR += smoothedToneCoeff * (wetR - toneStateR);
            if (!std::isfinite(toneStateL) || std::abs(toneStateL) < 1.0e-15f) toneStateL = 0.0f;
            if (!std::isfinite(toneStateR) || std::abs(toneStateR) < 1.0e-15f) toneStateR = 0.0f;
            wetL = toneStateL;
            wetR = toneStateR;

            // 非対称クロスカップリング (Dimension D 方式)
            const float crossK = 0.5f * smoothedWidth;
            const float dimL = wetL - crossK * wetR;
            const float dimR = wetR - crossK * wetL;

            // Dry / Wet 合成
            left[i]  = inL + dimL * smoothedMix;
            right[i] = inR + dimR * smoothedMix;

            writePos++;
            if (writePos >= bufferSize) writePos = 0;
        }
    }

private:
    double currentSampleRate = 44100.0;
    std::vector<float> delayBufferL, delayBufferR;
    int bufferSize = 0;
    int writePos = 0;

    float lfoPhase = 0.0f;
    float speed = 0.5f;
    float tone = 0.5f;

    float smoothAlpha = 0.0028f;
    float targetMix = 0.0f,        smoothedMix = 0.0f;
    float targetDepth = 0.3f,      smoothedDepth = 0.3f;
    float targetWidth = 1.0f,      smoothedWidth = 1.0f;
    float targetToneCoeff = 0.5f,  smoothedToneCoeff = 0.5f;
    float targetLfoInc = 0.0f,     smoothedLfoInc = 0.0f;

    float hpfCoeff = 0.014f;
    float hpfStateL = 0.0f, hpfStateR = 0.0f;
    float toneStateL = 0.0f, toneStateR = 0.0f;

    void updateCoefficients()
    {
        if (currentSampleRate <= 0.0) return;
        targetLfoInc = speed / (float)currentSampleRate;

        // HPF 100Hz
        const float fcHpf = std::min(100.0f, (float)currentSampleRate * 0.45f);
        hpfCoeff = 1.0f - std::exp(-6.2831853f * fcHpf / (float)currentSampleRate);

        // Tone LP: 1.2kHz .. 16kHz (Nyquist安全クランプ付き)
        const float fcTone = std::min(1200.0f * std::pow(13.33f, tone), (float)currentSampleRate * 0.45f);
        targetToneCoeff = 1.0f - std::exp(-6.2831853f * fcTone / (float)currentSampleRate);
    }

    // ★ O(1) ラップ＋NaN耐性線形補間読み出し
    inline float readInterpolated(const std::vector<float>& buffer, float readPos) const noexcept
    {
        if (!std::isfinite(readPos) || bufferSize < 2) return 0.0f;
        const float sz = (float)bufferSize;
        readPos -= sz * std::floor(readPos / sz);

        int idx0 = (int)readPos;
        if (idx0 < 0) idx0 = 0;
        else if (idx0 >= bufferSize) idx0 = bufferSize - 1;
        const int idx1 = (idx0 + 1 < bufferSize) ? (idx0 + 1) : 0;
        const float frac = readPos - (float)idx0;

        return buffer[(size_t)idx0] + frac * (buffer[(size_t)idx1] - buffer[(size_t)idx0]);
    }
};
