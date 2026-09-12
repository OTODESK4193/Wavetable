// ==============================================================================
// Source/DSP/AmpSim.h
//
// AmpSim (Tube Modeling Asymmetric Saturation with 1st order ADAA & Cab Simulator)
// - Non-linear tube shaper generating even/odd harmonics
// - 1st order ADAA (Antiderivative Antialiasing) eliminating harsh digital aliasing
// - Built-in 15Hz DC Blocker
// - Continuous Tone (Tilt EQ) and Presence (4.5kHz) controls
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
        currentType = -1;
        reset();
    }

    void reset()
    {
        for (auto& f : filtersL) f.reset();
        for (auto& f : filtersR) f.reset();
        toneFilterL.reset(); toneFilterR.reset();
        presenceFilterL.reset(); presenceFilterR.reset();
        dcBlockL = 0.0f; dcBlockR = 0.0f;
        prevInL = 0.0f; prevInR = 0.0f;
        prevSatL = 0.0f; prevSatR = 0.0f;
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
        bool needUpdate = (t != currentType);
        currentType = t;

        driveAmt = juce::jlimit(0.0f, 1.0f, drive);
        preGain  = 1.0f + driveAmt * driveAmt * 12.0f; // 1.0 .. 13.0 (+22dB)
        postGain = 1.0f / (1.0f + driveAmt * 2.5f);
        wetMix   = juce::jlimit(0.0f, 1.0f, mix);
        tone     = juce::jlimit(0.0f, 1.0f, toneValue);
        presence = juce::jlimit(0.0f, 1.0f, presenceV);

        if (needUpdate || std::abs(tone - lastTone) > 0.01f || std::abs(presence - lastPresence) > 0.01f)
        {
            lastTone = tone;
            lastPresence = presence;
            updateCoefficients();
        }
    }

    void processBlock(float* left, float* right, int numSamples) noexcept
    {
        if (currentType <= 0 || wetMix <= 0.0001f) return;

        // 15Hz DC blocker 係数
        const float dcCoeff = 1.0f - (15.0f * 6.2831853f / (float)sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = left[i];
            const float dryR = right[i];

            float xL = dryL * preGain;
            float xR = dryR * preGain;

            // 非対称チューブサチュレーション + 1次ADAA
            float satL = processTubeADAA(xL, prevInL);
            float satR = processTubeADAA(xR, prevInR);

            satL *= postGain;
            satR *= postGain;

            // DC Blocker (非対称歪みによるDC成分を完全に遮断)
            dcBlockL = satL - prevSatL + dcCoeff * dcBlockL;
            prevSatL = satL;
            satL = dcBlockL;

            dcBlockR = satR - prevSatR + dcCoeff * dcBlockR;
            prevSatR = satR;
            satR = dcBlockR;

            // Tone (Tilt EQ) & Presence
            satL = toneFilterL.process(satL);
            satR = toneFilterR.process(satR);
            satL = presenceFilterL.process(satL);
            satR = presenceFilterR.process(satR);

            // キャビネットEQ (3段)
            for (int f = 0; f < 3; ++f)
            {
                satL = filtersL[(size_t)f].process(satL);
                satR = filtersR[(size_t)f].process(satR);
            }

            left[i]  = dryL * (1.0f - wetMix) + satL * wetMix;
            right[i] = dryR * (1.0f - wetMix) + satR * wetMix;
        }
    }

private:
    // ADAA 非対称サチュレーション関数
    static inline float tubeAntiderivative(float x) noexcept
    {
        float ax = std::abs(x);
        float base = (ax < 16.0f) ? std::log(std::cosh(ax)) : (ax - 0.69314718f);
        return base + 0.05f * x * x * x / (1.0f + 0.2f * ax);
    }

    static inline float tubeShaper(float x) noexcept
    {
        float asym = x + 0.15f * x * std::abs(x);
        return std::tanh(asym);
    }

    inline float processTubeADAA(float x, float& prevX) noexcept
    {
        float delta = x - prevX;
        float out;
        if (std::abs(delta) > 1.0e-4f)
        {
            out = (tubeAntiderivative(x) - tubeAntiderivative(prevX)) / delta;
        }
        else
        {
            float mid = 0.5f * (x + prevX);
            out = tubeShaper(mid);
        }
        prevX = x;
        return out;
    }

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

        void setLowShelf(double sr, float freq, float gainDb) noexcept
        {
            const float w0 = 2.0f * juce::MathConstants<float>::pi * freq / (float)sr;
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float c = std::cos(w0);
            const float s = std::sin(w0);
            const float alpha = s * 0.5f * std::sqrt((A + 1.0f/A)*(1.0f/0.707f - 1.0f) + 2.0f);
            const float a0 = (A+1.0f) + (A-1.0f)*c + 2.0f*std::sqrt(A)*alpha;
            b0 = (A * ((A+1.0f) - (A-1.0f)*c + 2.0f*std::sqrt(A)*alpha)) / a0;
            b1 = (2.0f*A * ((A-1.0f) - (A+1.0f)*c)) / a0;
            b2 = (A * ((A+1.0f) - (A-1.0f)*c - 2.0f*std::sqrt(A)*alpha)) / a0;
            a1 = (-2.0f * ((A-1.0f) + (A+1.0f)*c)) / a0;
            a2 = ((A+1.0f) + (A-1.0f)*c - 2.0f*std::sqrt(A)*alpha) / a0;
        }
    };

    void updateCoefficients() noexcept
    {
        for (auto& f : filtersL) f.reset();
        for (auto& f : filtersR) f.reset();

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

        for (int i = 0; i < 3; ++i) filtersR[(size_t)i] = filtersL[(size_t)i];

        // Tone: Tilt EQ (LowShelf @ 400Hz, -6dB .. +6dB)
        float toneDb = (tone - 0.5f) * 12.0f;
        toneFilterL.setLowShelf(sampleRate, 400.0f, -toneDb);
        toneFilterR = toneFilterL;

        // Presence: Peaking @ 4.5kHz (-4..+6dB)
        float presDb = (presence - 0.5f) * 10.0f;
        presenceFilterL.setPeaking(sampleRate, 4500.0f, 1.0f, presDb);
        presenceFilterR = presenceFilterL;
    }

    double sampleRate = 44100.0;
    int    currentType = 0;
    float  driveAmt = 0.0f, preGain = 1.0f, postGain = 1.0f, wetMix = 1.0f;
    float  tone = 0.5f, presence = 0.5f;
    float  lastTone = -1.0f, lastPresence = -1.0f;

    float prevInL = 0.0f, prevInR = 0.0f;
    float prevSatL = 0.0f, prevSatR = 0.0f;
    float dcBlockL = 0.0f, dcBlockR = 0.0f;

    std::array<Biquad, 3> filtersL, filtersR;
    Biquad toneFilterL, toneFilterR;
    Biquad presenceFilterL, presenceFilterR;
};

