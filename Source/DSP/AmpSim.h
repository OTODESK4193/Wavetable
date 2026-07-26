// ==============================================================================
// Source/DSP/AmpSim.h
//
// LiquidDream の SineShaper に内蔵されていた AMP 1/2/3（キャビネット・シミュレーション）
// を独立した FX として移植したもの。
//
//   AMP 1 = Stack   : HPF 120Hz -> 900Hz を +9dB ブースト -> LPF 4.5kHz
//   AMP 2 = Modern  : 400Hz を -5dB -> 8kHz を +4dB -> LPF 12kHz
//   AMP 3 = Vintage : 400Hz を +8dB -> 2kHz を -4dB -> LPF 3.5kHz
//
// LiquidDream ではボイス毎に処理していたが、ここではマスター段で 1 回だけ処理するため
// ポリフォニック時の CPU 負荷が発音数に比例しない。
// Drive（プリゲイン + tanh 飽和）と Dry/Wet Mix を追加している。
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>

class AmpSim
{
public:
    AmpSim() { reset(); }

    void prepare(double sr)
    {
        sampleRate = (sr > 1000.0) ? sr : 44100.0;
        currentType = -1;              // 次回 setParameters で必ず係数を作り直す
        reset();
    }

    void reset()
    {
        for (auto& f : filtersL) f.reset();
        for (auto& f : filtersR) f.reset();
    }

    /**
     * @param type   0 = Off, 1 = Stack, 2 = Modern, 3 = Vintage
     * @param drive  0..1  (0 でユニティ、1 で約 +18dB プリゲイン + tanh 飽和)
     * @param mix    0..1  Dry/Wet
     */
    void setParameters(int type, float drive, float mix) noexcept
    {
        const int t = juce::jlimit(0, 3, type);
        if (t != currentType)
        {
            currentType = t;
            updateCoefficients();
        }

        driveAmt   = juce::jlimit(0.0f, 1.0f, drive);
        preGain    = 1.0f + driveAmt * 7.0f;                 // 1.0 .. 8.0 (約 +18dB)
        postGain   = 1.0f / (1.0f + driveAmt * 2.2f);         // 飽和による音量増を補正
        wetMix     = juce::jlimit(0.0f, 1.0f, mix);
    }

    void processBlock(float* left, float* right, int numSamples) noexcept
    {
        if (currentType <= 0 || wetMix <= 0.0001f) return;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = left[i];
            const float dryR = right[i];

            float wL = dryL, wR = dryR;

            if (driveAmt > 0.0001f)
            {
                wL = std::tanh(wL * preGain) * postGain;
                wR = std::tanh(wR * preGain) * postGain;
            }

            for (int f = 0; f < 3; ++f)
            {
                wL = filtersL[(size_t)f].process(wL);
                wR = filtersR[(size_t)f].process(wR);
            }

            left[i]  = dryL * (1.0f - wetMix) + wL * wetMix;
            right[i] = dryR * (1.0f - wetMix) + wR * wetMix;
        }
    }

private:
    // --- Direct Form 1 バイクアッド（LiquidDream からそのまま移植）---
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

        void reset() noexcept
        {
            b0 = 1.0f; b1 = 0.0f; b2 = 0.0f; a1 = 0.0f; a2 = 0.0f;
            x1 = x2 = y1 = y2 = 0.0f;
        }

        inline float process(float in) noexcept
        {
            float out = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;

            if (!std::isfinite(out)) out = 0.0f;
            if (std::abs(out) < 1.0e-15f) out = 0.0f;

            x2 = x1; x1 = in;
            y2 = y1; y1 = out;
            return out;
        }

        void setLowPass(double sr, float cutoff, float q) noexcept
        {
            const float w0 = 2.0f * juce::MathConstants<float>::pi * cutoff / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * q);
            const float c = std::cos(w0);
            const float a0 = 1.0f + alpha;
            b0 = ((1.0f - c) * 0.5f) / a0;
            b1 = (1.0f - c) / a0;
            b2 = ((1.0f - c) * 0.5f) / a0;
            a1 = (-2.0f * c) / a0;
            a2 = (1.0f - alpha) / a0;
        }

        void setHighPass(double sr, float cutoff, float q) noexcept
        {
            const float w0 = 2.0f * juce::MathConstants<float>::pi * cutoff / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * q);
            const float c = std::cos(w0);
            const float a0 = 1.0f + alpha;
            b0 = ((1.0f + c) * 0.5f) / a0;
            b1 = -(1.0f + c) / a0;
            b2 = ((1.0f + c) * 0.5f) / a0;
            a1 = (-2.0f * c) / a0;
            a2 = (1.0f - alpha) / a0;
        }

        void setPeaking(double sr, float freq, float q, float gainDb) noexcept
        {
            const float w0 = 2.0f * juce::MathConstants<float>::pi * freq / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * q);
            const float c = std::cos(w0);
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float a0 = 1.0f + alpha / A;
            b0 = (1.0f + alpha * A) / a0;
            b1 = (-2.0f * c) / a0;
            b2 = (1.0f - alpha * A) / a0;
            a1 = (-2.0f * c) / a0;
            a2 = (1.0f - alpha / A) / a0;
        }
    };

    void updateCoefficients() noexcept
    {
        for (auto& f : filtersL) f.reset();
        for (auto& f : filtersR) f.reset();

        if (currentType == 1)       // Stack
        {
            filtersL[0].setHighPass(sampleRate, 120.0f, 0.707f);
            filtersL[1].setPeaking (sampleRate, 900.0f, 1.5f, 9.0f);
            filtersL[2].setLowPass (sampleRate, 4500.0f, 1.2f);
        }
        else if (currentType == 2)  // Modern
        {
            filtersL[0].setPeaking(sampleRate, 400.0f, 1.0f, -5.0f);
            filtersL[1].setPeaking(sampleRate, 8000.0f, 0.7f, 4.0f);
            filtersL[2].setLowPass(sampleRate, 12000.0f, 0.5f);
        }
        else if (currentType == 3)  // Vintage
        {
            filtersL[0].setPeaking(sampleRate, 400.0f, 3.0f, 8.0f);
            filtersL[1].setPeaking(sampleRate, 2000.0f, 2.0f, -4.0f);
            filtersL[2].setLowPass(sampleRate, 3500.0f, 0.8f);
        }

        for (int i = 0; i < 3; ++i) filtersR[(size_t)i] = filtersL[(size_t)i];
    }

    double sampleRate = 44100.0;
    int    currentType = 0;
    float  driveAmt = 0.0f, preGain = 1.0f, postGain = 1.0f, wetMix = 1.0f;

    std::array<Biquad, 3> filtersL, filtersR;
};
