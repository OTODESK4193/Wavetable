#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <algorithm>

/**
 * ADAA (Antiderivative Anti-Aliasing) 搭載 Distortion & Shaper
 * 積分と微分を用いることで、オーバーサンプリングなしにエイリアシングを抑制します。
 */
class SineShaper
{
public:
    SineShaper() { reset(); }

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        dcCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 15.0f / (float)currentSampleRate);
        reset();
    }

    void setSampleRateNoAlloc(double sampleRate) noexcept
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        dcCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 15.0f / (float)currentSampleRate);
    }

    void reset()
    {
        lastInDriveL = lastInDriveR = 0.0f;
        lastInShaperL = lastInShaperR = 0.0f;
        dcX1L = dcY1L = dcX1R = dcY1R = 0.0f;
        downsampleCounter = 0.0f;
        heldSampleL = heldSampleR = 0.0f;
    }

    /**
     * ステレオ処理: Drive(ADAA tanh + Warmth + DC Block + Makeup) -> Shaper(和積消約 ADAA Wavefolder) -> Bitcrush/Downsample
     */
    inline void processStereo(float inL, float inR,
        float driveAmt, float shpAmt,
        float rate, float bits,
        float& outL, float& outR)
    {
        const float safeInL = std::isfinite(inL) ? inL : 0.0f;
        const float safeInR = std::isfinite(inR) ? inR : 0.0f;
        const float safeDrive = std::isfinite(driveAmt) ? juce::jlimit(1.0f, 10.0f, driveAmt) : 1.0f;

        // 1. Distortion Stage (Drive) using robust ADAA tanh + 15Hz DC Blocker
        float dL = applyDriveADAA(safeInL, safeDrive, lastInDriveL, dcX1L, dcY1L);
        float dR = applyDriveADAA(safeInR, safeDrive, lastInDriveR, dcX1R, dcY1R);

        // 2. Shaper Stage (Wavefolding) using analytical sinc ADAA
        float sL = applyShaperADAA(dL, shpAmt, lastInShaperL);
        float sR = applyShaperADAA(dR, shpAmt, lastInShaperR);

        // 3. Bitcrush & Downsample (Sample Rate Independent & Mid-Tread DC-Free)
        const float safeRate = std::isfinite(rate) ? std::max(1.0f, rate) : 1.0f;
        const float safeBits = std::isfinite(bits) ? juce::jlimit(1.0f, 24.0f, bits) : 24.0f;
        const float effectiveRate = (safeRate > 1.001f)
            ? (1.0f + (safeRate - 1.0f) * (float)(currentSampleRate / 44100.0))
            : 1.0f;

        if (effectiveRate > 1.001f || safeBits < 23.9f)
        {
            downsampleCounter += 1.0f;
            if (downsampleCounter >= effectiveRate)
            {
                // ★ Phase 4: rate 急減時も 1 回で厳密に [0, effectiveRate) へラップ（連続グリッチ防止）
                downsampleCounter -= std::floor(downsampleCounter / effectiveRate) * effectiveRate;
                heldSampleL = sL;
                heldSampleR = sR;
            }

            const float steps = std::exp2(juce::jlimit(2.0f, 24.0f, safeBits));
            const float invSteps = 1.0f / steps;

            const float safeL = std::isfinite(heldSampleL) ? heldSampleL : 0.0f;
            const float safeR = std::isfinite(heldSampleR) ? heldSampleR : 0.0f;

            // ★ Mid-tread 量子化 (std::round) により DC オフセットを厳密に 0 化
            outL = std::round(safeL * steps) * invSteps;
            outR = std::round(safeR * steps) * invSteps;
        }
        else
        {
            // ★ Phase 4: バイパス中も heldSample を最新値へ追従させ、再ON時の古いホールド値ポップを根絶
            const float cleanL = std::isfinite(sL) ? sL : 0.0f;
            const float cleanR = std::isfinite(sR) ? sR : 0.0f;
            heldSampleL = cleanL;
            heldSampleR = cleanR;
            downsampleCounter = 0.0f;
            outL = cleanL;
            outR = cleanR;
        }
    }

public:
    // ==========================================================================
    // ★ fastLogCosh, fastTanh (高精度・高速多項式近似)
    // ==========================================================================
    static inline float fastLogCosh(float x) noexcept
    {
        const float ax = std::abs(x);
        if (ax < 1.0f) {
            const float u = ax * ax;
            return u * (4.999999963e-01f + u * (-8.333297334e-02f + u * (2.221635522e-02f
                     + u * (-6.709512069e-03f + u * (2.075578429e-03f + u * (-5.546654947e-04f
                     + u * (8.605410182e-05f)))))));
        }
        if (ax > 20.0f) return ax - 0.69314718f; // ln(2)

        const float t = std::exp(-2.0f * ax); // 0 .. 0.1353
        const float l = t * (1.0f - t * (0.5f - t * (0.3333333333f - t * (0.25f
                          - t * (0.2f - t * (0.1666666667f - t * 0.1428571429f))))));
        return ax - 0.69314718f + l;
    }

    static inline float fastTanh(float x) noexcept
    {
        const float ax = std::abs(x);
        if (ax < 1.0f) {
            const float u = ax * ax;
            return x * (9.999999956e-01f + u * (-3.333327738e-01f + u * (1.333213931e-01f
                     + u * (-5.386970672e-02f + u * (2.146141015e-02f + u * (-7.912485055e-03f
                     + u * (2.278647662e-03f + u * (-3.523280935e-04f))))))));
        }
        if (ax > 9.0f) return (x > 0.0f) ? 1.0f : -1.0f;

        const float t = std::exp(-2.0f * ax);
        const float r = (1.0f - t) / (1.0f + t);
        return (x > 0.0f) ? r : -r;
    }

private:
    double currentSampleRate = 44100.0;
    float dcCoeff = 0.99786f;
    float lastInDriveL = 0.0f, lastInDriveR = 0.0f;
    float lastInShaperL = 0.0f, lastInShaperR = 0.0f;
    float dcX1L = 0.0f, dcY1L = 0.0f, dcX1R = 0.0f, dcY1R = 0.0f;
    float downsampleCounter = 0.0f, heldSampleL = 0.0f, heldSampleR = 0.0f;

    // --- ADAA Helper for tanh (Distortion) ---
    // ★ Phase 4: Warmth 非対称項を (drive - 1.0) に比例させて Drive=1.0 のクリーン時 DC をゼロ化し、
    //   さらに 15Hz SR連動 DC ブロッカーで全ドライブ域の DC オフセットを完全除去。
    inline float applyDriveADAA(float x, float drive, float& lastRawX, float& dcX1, float& dcY1) noexcept
    {
        const float driveExcess = std::max(0.0f, drive - 1.0f);
        const float warmthAmt = 0.03f * std::min(1.0f, driveExcess * 0.5f);

        const float warmthIn = (warmthAmt > 0.0f) ? (x + warmthAmt * (x * x / (1.0f + std::abs(x)))) : x;
        const float prevWarmth = (warmthAmt > 0.0f) ? (lastRawX + warmthAmt * (lastRawX * lastRawX / (1.0f + std::abs(lastRawX)))) : lastRawX;
        const float curX = warmthIn * drive;
        const float prevX = prevWarmth * drive;
        const float diff = curX - prevX;

        float result;
        if (std::abs(diff) < 1.0e-4f) {
            const float mid = (curX + prevX) * 0.5f;
            const float th = fastTanh(mid);
            result = th + (1.0f - th * th) * (diff * diff) * (1.0f / 24.0f);
        }
        else {
            result = (fastLogCosh(curX) - fastLogCosh(prevX)) / diff;
        }

        lastRawX = x;

        const float makeup = 1.0f / std::sqrt(1.0f + 0.8f * driveExcess);
        float out = result * makeup;

        // 15Hz DC ブロッカー（Warmth による正極性 DC を完全除去＋デノーマル保護）
        float y = out - dcX1 + dcCoeff * dcY1;
        if (!std::isfinite(y) || std::abs(y) < 1.0e-15f) y = 0.0f;
        dcX1 = out;
        dcY1 = y;
        return y;
    }

    // --- ADAA Helper for sin (Wavefolding) ---
    // ★ Phase 4: a=0.001 での 0 サンプル遅延 (x) ↔ 0.5 サンプル遅延 (mid) ハード切替クリックを解消。
    //   a ∈ [0, 0.02] の区間で x -> mid を滑らかに連続ブレンドし、全領域 C^0 連続を保証。
    inline float applyShaperADAA(float x, float amount, float& lastRawX) noexcept
    {
        const float a = std::isfinite(amount) ? juce::jlimit(0.0f, 1.0f, amount) : 0.0f;
        if (a <= 1.0e-6f) {
            lastRawX = x;
            return x;
        }

        const float foldScale = 1.0f + a * 2.0f;
        const float omega = juce::MathConstants<float>::pi * foldScale;

        const float mid = (x + lastRawX) * 0.5f;
        const float delta = x - lastRawX;

        const float u = 0.5f * omega * delta;
        float sincU;
        if (std::abs(u) < 1.0e-4f) {
            sincU = 1.0f - u * u * (1.0f / 6.0f);
        } else {
            sincU = std::sin(u) / u;
        }

        const float folded = std::sin(omega * mid) * sincU;
        lastRawX = x;

        const float midBlend = std::min(1.0f, a * 50.0f); // a=0..0.02 で x -> mid を滑らかに接続
        const float dryRef = x + (mid - x) * midBlend;
        return (1.0f - a) * dryRef + a * folded;
    }
};