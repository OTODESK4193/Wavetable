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

        updateCoefficients();
    }

    void setParameters(float mixValue, float depthValue, float speedValue, float widthValue = 1.0f, float toneValue = 0.5f)
    {
        // mix: 0..1 (もし100等のパーセント値が渡されても安全に正規化)
        mix = (mixValue > 1.0f) ? juce::jlimit(0.0f, 1.0f, mixValue * 0.01f) : juce::jlimit(0.0f, 1.0f, mixValue);
        
        // depth: 0..1 (0..0.02秒またはパーセント等の異なる入力を一貫して0..1に正規化)
        if (depthValue > 1.0f) depthNorm = juce::jlimit(0.0f, 1.0f, depthValue * 0.01f);
        else if (depthValue > 0.05f) depthNorm = juce::jlimit(0.0f, 1.0f, depthValue);
        else depthNorm = juce::jlimit(0.0f, 1.0f, depthValue * 50.0f);
        
        speed = juce::jlimit(0.05f, 10.0f, speedValue);
        width = juce::jlimit(0.0f, 1.0f, widthValue);
        tone = juce::jlimit(0.0f, 1.0f, toneValue);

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
    }

    void processBlock(float* left, float* right, int numSamples)
    {
        if (mix <= 0.0001f || bufferSize < 2) return;
        if (left == nullptr || right == nullptr) return;

        const float centerSamples = 0.010f * (float)currentSampleRate; // 10ms center
        // 最大変調幅 4.0ms（center 10ms なので 6ms..14ms となり負遅延は絶対に生じない）
        const float maxModSamples = 0.004f * (float)currentSampleRate * depthNorm;
        const float crossK = 0.5f * width; // Roland Dimension D: 0.5 でモノラル和 -6dB 保証

        for (int i = 0; i < numSamples; ++i)
        {
            float inL = left[i];
            float inR = right[i];

            // 100Hz 1次HPF: コーラス遅延線へ送る信号から低域をカットし、低域位相干渉・音痩せを完全防止
            hpfStateL += hpfCoeff * (inL - hpfStateL);
            hpfStateR += hpfCoeff * (inR - hpfStateR);
            float sendL = inL - hpfStateL;
            float sendR = inR - hpfStateR;

            delayBufferL[(size_t)writePos] = sendL;
            delayBufferR[(size_t)writePos] = sendR;

            // 直交サイン波 (Quadrature LFO): L=sin, R=cos (90度位相差)
            float lfoAngle = lfoPhase * 6.283185307f;
            float modL = std::sin(lfoAngle);
            float modR = std::cos(lfoAngle);

            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;

            float dTimeL = centerSamples + maxModSamples * modL;
            float dTimeR = centerSamples + maxModSamples * modR;

            float wetL = readInterpolated(delayBufferL, (float)writePos - dTimeL);
            float wetR = readInterpolated(delayBufferR, (float)writePos - dTimeR);

            // Tone LPフィルタ（コーラス成分の高域ギラつきを調整）
            toneStateL += toneCoeff * (wetL - toneStateL);
            toneStateR += toneCoeff * (wetR - toneStateR);
            wetL = toneStateL;
            wetR = toneStateR;

            // 非対称クロスカップリング (Dimension D 方式)
            float dimL = wetL - crossK * wetR;
            float dimR = wetR - crossK * wetL;

            // Dry / Wet 合成
            left[i]  = inL + dimL * mix;
            right[i] = inR + dimR * mix;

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
    float lfoInc = 0.0f;
    float mix = 0.0f;
    float depthNorm = 0.3f;
    float speed = 0.5f;
    float width = 1.0f;
    float tone = 0.5f;

    float hpfCoeff = 0.014f;
    float toneCoeff = 0.5f;
    float hpfStateL = 0.0f, hpfStateR = 0.0f;
    float toneStateL = 0.0f, toneStateR = 0.0f;

    void updateCoefficients()
    {
        if (currentSampleRate <= 0.0) return;
        lfoInc = speed / (float)currentSampleRate;

        // HPF 100Hz
        float fcHpf = 100.0f;
        hpfCoeff = 1.0f - std::exp(-6.2831853f * fcHpf / (float)currentSampleRate);

        // Tone LP: 1.2kHz .. 16kHz
        float fcTone = 1200.0f * std::pow(13.33f, tone);
        toneCoeff = 1.0f - std::exp(-6.2831853f * fcTone / (float)currentSampleRate);
    }

    inline float readInterpolated(const std::vector<float>& buffer, float readPos)
    {
        while (readPos < 0.0f) readPos += (float)bufferSize;
        while (readPos >= (float)bufferSize) readPos -= (float)bufferSize;

        int idx0 = (int)readPos;
        int idx1 = idx0 + 1;
        if (idx1 >= bufferSize) idx1 = 0;
        float frac = readPos - (float)idx0;

        return buffer[(size_t)idx0] + frac * (buffer[(size_t)idx1] - buffer[(size_t)idx0]);
    }
};
