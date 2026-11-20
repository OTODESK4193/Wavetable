// ==============================================================================
// Source/DSP/AmpSim.h
//
// AmpSim (Tube Modeling Asymmetric Saturation with Exact 1st-Order ADAA & Cab Simulator)
// - Mathematically exact 1st-order ADAA asymmetric tube shaper (double-precision
//   log-cosh antiderivative, zero spikes / zero divergence / zero cancellation noise)
// - Built-in SR-independent 15Hz DC Blocker with NaN/denormal guards
// - Per-sample parameter smoothing for Drive/PostGain/Mix
// - Click-free Tone (Tilt EQ) & Presence (4.5kHz) without resetting cab states or
//   overwriting right-channel filter history
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <algorithm>

class AmpSim
{
public:
    AmpSim() { reset(); }

    void prepare(double sr)
    {
        sampleRate = (sr > 1000.0) ? sr : 44100.0;
        dcCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 15.0f / (float)sampleRate);
        paramSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(sampleRate * 0.005))); // 5ms
        currentType = -1;
        lastAppliedTone = -1.0f;
        lastAppliedPresence = -1.0f;
        eqCounter = 0;
        reset();
        smoothedPreGain = targetPreGain;
        smoothedPostGain = targetPostGain;
        smoothedWetMix = targetWetMix;
        smoothedTone = targetTone;
        smoothedPresence = targetPresence;
    }

    void reset()
    {
        for (auto& f : filtersL) f.reset();
        for (auto& f : filtersR) f.reset();
        toneFilterL.reset(); toneFilterR.reset();
        presenceFilterL.reset(); presenceFilterR.reset();
        dcBlockL = 0.0f; dcBlockR = 0.0f;
        prevRawInL = 0.0f; prevRawInR = 0.0f;
        prevSatL = 0.0f; prevSatR = 0.0f;
        lastAppliedTone = -1.0f;
        lastAppliedPresence = -1.0f;
        eqCounter = 0;
        updateCabCoefficients();
        applyToneImmediate(smoothedTone);
        applyPresenceImmediate(smoothedPresence);
    }

    /**
     * @param type       0 = Off, 1 = Stack, 2 = Modern, 3 = Vintage
     * @param drive      0..1  (0 でクリーン、1 でハイゲインチューブサチュレーション)
     * @param mix        0..1  Dry/Wet
     * @param toneValue  0..1  (0 = Bass Warmth, 1 = Treble Bite, 0.5 = Flat)
     * @param presenceV  0..1  (0 = Dark, 1 = Edge/Bite +6dB @4.5kHz)
     */
    void setParameters(int type, float drive, float mix, float toneValue = 0.5f, float presenceV = 0.5f) noexcept
    {
        const int t = juce::jlimit(0, 3, type);
        const bool typeChanged = (t != currentType);
        currentType = t;

        driveAmt = std::isfinite(drive) ? juce::jlimit(0.0f, 1.0f, drive) : 0.0f;
        targetPreGain  = 1.0f + driveAmt * driveAmt * 12.0f; // 1.0 .. 13.0 (+22dB)
        targetPostGain = 1.0f / (1.0f + driveAmt * 2.5f);
        targetWetMix   = std::isfinite(mix) ? juce::jlimit(0.0f, 1.0f, mix) : 0.0f;
        targetTone     = std::isfinite(toneValue) ? juce::jlimit(0.0f, 1.0f, toneValue) : 0.5f;
        targetPresence = std::isfinite(presenceV) ? juce::jlimit(0.0f, 1.0f, presenceV) : 0.5f;

        if (typeChanged)
        {
            updateCabCoefficients();
        }
        if (lastAppliedTone < 0.0f)
        {
            smoothedTone = targetTone;
            applyToneImmediate(smoothedTone);
        }
        if (lastAppliedPresence < 0.0f)
        {
            smoothedPresence = targetPresence;
            applyPresenceImmediate(smoothedPresence);
        }
    }

    void processBlock(float* left, float* right, int numSamples) noexcept
    {
        if (left == nullptr || right == nullptr || numSamples <= 0) return;
        if (currentType <= 0)
        {
            smoothedWetMix = 0.0f;
            return;
        }
        if (targetWetMix <= 0.0001f && smoothedWetMix <= 0.0001f)
        {
            smoothedWetMix = 0.0f;
            return;
        }

        const float alpha = paramSmoothAlpha;
        const float dcA = dcCoeff;

        for (int i = 0; i < numSamples; ++i)
        {
            smoothedPreGain  += alpha * (targetPreGain  - smoothedPreGain);
            smoothedPostGain += alpha * (targetPostGain - smoothedPostGain);
            smoothedWetMix   += alpha * (targetWetMix   - smoothedWetMix);
            smoothedTone     += alpha * (targetTone     - smoothedTone);
            smoothedPresence += alpha * (targetPresence - smoothedPresence);

            // Tone / Presence 変調時のクリック・ジッパーを完全排除する 16 サンプル係数線形補間
            if ((eqCounter++ & 15) == 0)
            {
                if (std::abs(smoothedTone - lastAppliedTone) > 1.0e-4f)
                {
                    lastAppliedTone = smoothedTone;
                    Biquad targetBq;
                    targetBq.setLowShelf(sampleRate, 400.0f, -(smoothedTone - 0.5f) * 12.0f);
                    toneFilterL.setInterpolationTarget(targetBq, 16);
                    toneFilterR.setInterpolationTarget(targetBq, 16);
                }
                if (std::abs(smoothedPresence - lastAppliedPresence) > 1.0e-4f)
                {
                    lastAppliedPresence = smoothedPresence;
                    Biquad targetBq;
                    targetBq.setPeaking(sampleRate, 4500.0f, 1.0f, (smoothedPresence - 0.5f) * 10.0f);
                    presenceFilterL.setInterpolationTarget(targetBq, 16);
                    presenceFilterR.setInterpolationTarget(targetBq, 16);
                }
            }
            toneFilterL.stepInterp();
            toneFilterR.stepInterp();
            presenceFilterL.stepInterp();
            presenceFilterR.stepInterp();

            const float dryL = std::isfinite(left[i])  ? left[i]  : 0.0f;
            const float dryR = std::isfinite(right[i]) ? right[i] : 0.0f;

            // ★ 厳密 1次 ADAA 非対称チューブサチュレーション
            //   生入力 (prevRawInL/R) を保持し同一の smoothedPreGain でスケールすることで
            //   Drive 操作・変調時の ADAA 差分クリックを完全に根絶
            float satL = processTubeADAA(dryL, smoothedPreGain, prevRawInL);
            float satR = processTubeADAA(dryR, smoothedPreGain, prevRawInR);

            satL *= smoothedPostGain;
            satR *= smoothedPostGain;

            // 15Hz DC Blocker (非対称歪みによる DC 成分を確実に遮断 + NaN/デノーマル保護)
            dcBlockL = satL - prevSatL + dcA * dcBlockL;
            if (!std::isfinite(dcBlockL) || std::abs(dcBlockL) < 1.0e-15f) dcBlockL = 0.0f;
            prevSatL = satL;
            satL = dcBlockL;

            dcBlockR = satR - prevSatR + dcA * dcBlockR;
            if (!std::isfinite(dcBlockR) || std::abs(dcBlockR) < 1.0e-15f) dcBlockR = 0.0f;
            prevSatR = satR;
            satR = dcBlockR;

            // Tone (Tilt EQ) & Presence
            satL = toneFilterL.process(satL);
            satR = toneFilterR.process(satR);
            satL = presenceFilterL.process(satL);
            satR = presenceFilterR.process(satR);

            // キャビネット EQ (3段)
            for (int f = 0; f < 3; ++f)
            {
                satL = filtersL[(size_t)f].process(satL);
                satR = filtersR[(size_t)f].process(satR);
            }

            const float w = smoothedWetMix;
            left[i]  = dryL * (1.0f - w) + satL * w;
            right[i] = dryR * (1.0f - w) + satR * w;
        }
    }

private:
    // ==========================================================================
    // ★ Phase 2: 解析的に厳密一致する非対称チューブサチュレーター (double 精度 ADAA)
    //   f(x) = tanh(aPos * x)  (x >= 0),   tanh(aNeg * x)  (x < 0)
    //   F(x) = ln(cosh(aPos * x)) / aPos   (x >= 0),   ln(cosh(aNeg * x)) / aNeg (x < 0)
    //   ・F'(x) == f(x) が全実数で厳密一致し、F は C^1 連続・発散ゼロ
    //   ・正負の非対称飽和により真空管特有の偶数次・奇数次倍音を自然に生成
    //   ・double 演算により |delta| ≈ 1e-4 付近の単精度桁落ちノイズも完全排除
    // ==========================================================================
    static constexpr double kTubePosGain = 1.18;
    static constexpr double kTubeNegGain = 0.86;

    static inline double safeLogCosh(double u) noexcept
    {
        const double au = std::abs(u);
        if (au > 20.0) return au - 0.6931471805599453;
        return au - 0.6931471805599453 + std::log1p(std::exp(-2.0 * au));
    }

    static inline double tubeAntiderivative(double x) noexcept
    {
        if (x >= 0.0) return safeLogCosh(kTubePosGain * x) / kTubePosGain;
        return safeLogCosh(kTubeNegGain * x) / kTubeNegGain;
    }

    static inline double tubeShaper(double x) noexcept
    {
        return (x >= 0.0) ? std::tanh(kTubePosGain * x) : std::tanh(kTubeNegGain * x);
    }

    static inline float processTubeADAA(float rawX, float gain, float& prevRawX) noexcept
    {
        const double x     = (double)rawX * (double)gain;
        const double prevX = (double)prevRawX * (double)gain;
        const double delta = x - prevX;

        double out;
        if (std::abs(delta) > 1.0e-5)
        {
            out = (tubeAntiderivative(x) - tubeAntiderivative(prevX)) / delta;
        }
        else
        {
            out = tubeShaper(0.5 * (x + prevX));
        }
        prevRawX = rawX;
        return std::isfinite(out) ? (float)out : 0.0f;
    }

    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float db0 = 0.0f, db1 = 0.0f, db2 = 0.0f, da1 = 0.0f, da2 = 0.0f;
        int   interpSteps = 0;
        float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

        void reset() noexcept
        {
            b0 = 1.0f; b1 = 0.0f; b2 = 0.0f; a1 = 0.0f; a2 = 0.0f;
            db0 = db1 = db2 = da1 = da2 = 0.0f;
            interpSteps = 0;
            x1 = x2 = y1 = y2 = 0.0f;
        }

        // ★ 係数のみコピー（右chのフィルタ状態変数 x1,x2,y1,y2 を破壊しない）
        void copyCoefficientsFrom(const Biquad& other) noexcept
        {
            b0 = other.b0; b1 = other.b1; b2 = other.b2;
            a1 = other.a1; a2 = other.a2;
            db0 = db1 = db2 = da1 = da2 = 0.0f;
            interpSteps = 0;
        }

        void setInterpolationTarget(const Biquad& target, int steps) noexcept
        {
            if (steps <= 1) { copyCoefficientsFrom(target); return; }
            const float inv = 1.0f / (float)steps;
            db0 = (target.b0 - b0) * inv;
            db1 = (target.b1 - b1) * inv;
            db2 = (target.b2 - b2) * inv;
            da1 = (target.a1 - a1) * inv;
            da2 = (target.a2 - a2) * inv;
            interpSteps = steps;
        }

        inline void stepInterp() noexcept
        {
            if (interpSteps <= 0) return;
            b0 += db0; b1 += db1; b2 += db2;
            a1 += da1; a2 += da2;
            --interpSteps;
        }

        void setIdentity() noexcept
        {
            b0 = 1.0f; b1 = 0.0f; b2 = 0.0f; a1 = 0.0f; a2 = 0.0f;
            db0 = db1 = db2 = da1 = da2 = 0.0f;
            interpSteps = 0;
        }

        inline float process(float in) noexcept
        {
            if (!std::isfinite(in)) in = 0.0f;
            float out = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            if (!std::isfinite(out)) {
                x1 = x2 = y1 = y2 = 0.0f;
                return 0.0f;
            }
            if (std::abs(out) < 1.0e-15f) out = 0.0f;
            x2 = x1; x1 = in;
            y2 = y1; y1 = out;
            return out;
        }

        static inline float clampFreq(double sr, float f) noexcept
        {
            return juce::jlimit(20.0f, std::max(25.0f, (float)sr * 0.45f), f);
        }

        void setLowPass(double sr, float cutoff, float q) noexcept
        {
            const float fc = clampFreq(sr, cutoff);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * fc / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * std::max(0.1f, q));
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
            const float fc = clampFreq(sr, cutoff);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * fc / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * std::max(0.1f, q));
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
            const float fc = clampFreq(sr, freq);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * fc / (float)sr;
            const float alpha = std::sin(w0) / (2.0f * std::max(0.1f, q));
            const float c = std::cos(w0);
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float a0 = 1.0f + alpha / A;
            b0 = (1.0f + alpha * A) / a0;
            b1 = (-2.0f * c) / a0;
            b2 = (1.0f - alpha * A) / a0;
            a1 = (-2.0f * c) / a0;
            a2 = (1.0f - alpha / A) / a0;
        }

        void setLowShelf(double sr, float freq, float gainDb) noexcept
        {
            const float fc = clampFreq(sr, freq);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * fc / (float)sr;
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float c = std::cos(w0);
            const float s = std::sin(w0);
            const float alpha = s * 0.5f * std::sqrt(std::max(0.0f, (A + 1.0f / A) * (1.0f / 0.707f - 1.0f) + 2.0f));
            const float twoSqrtAAlpha = 2.0f * std::sqrt(A) * alpha;
            const float a0 = (A + 1.0f) + (A - 1.0f) * c + twoSqrtAAlpha;
            b0 = (A * ((A + 1.0f) - (A - 1.0f) * c + twoSqrtAAlpha)) / a0;
            b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * c)) / a0;
            b2 = (A * ((A + 1.0f) - (A - 1.0f) * c - twoSqrtAAlpha)) / a0;
            a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * c)) / a0;
            a2 = ((A + 1.0f) + (A - 1.0f) * c - twoSqrtAAlpha) / a0;
        }
    };

    void updateCabCoefficients() noexcept
    {
        if (currentType == 1)       // Stack (British High-gain)
        {
            filtersL[0].setHighPass(sampleRate, 100.0f, 0.707f);
            filtersL[1].setPeaking (sampleRate, 850.0f, 1.4f, 8.0f);
            filtersL[2].setLowPass (sampleRate, 4800.0f, 1.1f);
        }
        else if (currentType == 2)  // Modern (Scooped Bass/Lead)
        {
            filtersL[0].setPeaking(sampleRate, 450.0f, 1.1f, -4.5f);
            filtersL[1].setPeaking(sampleRate, 7500.0f, 0.8f, 3.5f);
            filtersL[2].setLowPass(sampleRate, 11000.0f, 0.6f);
        }
        else if (currentType == 3)  // Vintage (Warm Tweed)
        {
            filtersL[0].setPeaking(sampleRate, 350.0f, 2.0f, 6.0f);
            filtersL[1].setPeaking(sampleRate, 2200.0f, 1.8f, -3.5f);
            filtersL[2].setLowPass(sampleRate, 3800.0f, 0.8f);
        }
        else
        {
            for (int i = 0; i < 3; ++i) filtersL[(size_t)i].setIdentity();
        }

        // ★ 係数のみコピー（右chの状態変数は完全保持）
        for (int i = 0; i < 3; ++i)
            filtersR[(size_t)i].copyCoefficientsFrom(filtersL[(size_t)i]);
    }

    void applyToneImmediate(float tVal) noexcept
    {
        lastAppliedTone = tVal;
        Biquad bq;
        bq.setLowShelf(sampleRate, 400.0f, -(tVal - 0.5f) * 12.0f);
        toneFilterL.copyCoefficientsFrom(bq);
        toneFilterR.copyCoefficientsFrom(bq);
    }

    void applyPresenceImmediate(float pVal) noexcept
    {
        lastAppliedPresence = pVal;
        Biquad bq;
        bq.setPeaking(sampleRate, 4500.0f, 1.0f, (pVal - 0.5f) * 10.0f);
        presenceFilterL.copyCoefficientsFrom(bq);
        presenceFilterR.copyCoefficientsFrom(bq);
    }

    double sampleRate = 44100.0;
    float  dcCoeff = 0.99786f;
    float  paramSmoothAlpha = 0.0045f;
    int    currentType = 0;
    float  driveAmt = 0.0f;
    float  targetPreGain = 1.0f, targetPostGain = 1.0f, targetWetMix = 0.0f;
    float  smoothedPreGain = 1.0f, smoothedPostGain = 1.0f, smoothedWetMix = 0.0f;
    float  targetTone = 0.5f, targetPresence = 0.5f;
    float  smoothedTone = 0.5f, smoothedPresence = 0.5f;
    float  lastAppliedTone = -1.0f, lastAppliedPresence = -1.0f;
    int    eqCounter = 0;

    float prevRawInL = 0.0f, prevRawInR = 0.0f;
    float prevSatL = 0.0f, prevSatR = 0.0f;
    float dcBlockL = 0.0f, dcBlockR = 0.0f;

    std::array<Biquad, 3> filtersL, filtersR;
    Biquad toneFilterL, toneFilterR;
    Biquad presenceFilterL, presenceFilterR;
};
