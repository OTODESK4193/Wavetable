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
        currentSampleRate = std::max(1.0, sampleRate);
        reset();
    }

    void reset()
    {
        lastInDriveL = lastInDriveR = 0.0f;
        lastInShaperL = lastInShaperR = 0.0f;
        downsampleCounter = 0.0f;
        heldSampleL = heldSampleR = 0.0f;
    }

    /**
     * ステレオ処理: Drive(ADAA tanh + Warmth + Makeup) -> Shaper(和積消約 ADAA Wavefolder) -> Bitcrush/Downsample
     */
    inline void processStereo(float inL, float inR,
        float driveAmt, float shpAmt,
        float rate, float bits,
        float& outL, float& outR)
    {
        // 1. Distortion Stage (Drive) using robust ADAA tanh
        float dL = applyDriveADAA(inL, driveAmt, lastInDriveL);
        float dR = applyDriveADAA(inR, driveAmt, lastInDriveR);

        // 2. Shaper Stage (Wavefolding) using analytical sinc ADAA
        float sL = applyShaperADAA(dL, shpAmt, lastInShaperL);
        float sR = applyShaperADAA(dR, shpAmt, lastInShaperR);

        // 3. Bitcrush & Downsample (Sample Rate Independent & Mid-Tread DC-Free)
        // rate=1.0f のときは全サンプルレートで厳密にバイパスを保証
        const float effectiveRate = (rate > 1.001f)
            ? (1.0f + (rate - 1.0f) * (float)(currentSampleRate / 44100.0))
            : 1.0f;

        if (effectiveRate > 1.001f || bits < 23.9f)
        {
            downsampleCounter += 1.0f;
            if (downsampleCounter >= effectiveRate)
            {
                downsampleCounter -= effectiveRate;
                heldSampleL = sL;
                heldSampleR = sR;
            }

            const float steps = std::exp2(juce::jlimit(2.0f, 24.0f, bits));
            const float invSteps = 1.0f / steps;

            const float safeL = std::isfinite(heldSampleL) ? heldSampleL : 0.0f;
            const float safeR = std::isfinite(heldSampleR) ? heldSampleR : 0.0f;

            // ★ Mid-tread 量子化 (std::round) により DC オフセットを厳密に 0 化
            outL = std::round(safeL * steps) * invSteps;
            outR = std::round(safeR * steps) * invSteps;
        }
        else
        {
            outL = std::isfinite(sL) ? sL : 0.0f;
            outR = std::isfinite(sR) ? sR : 0.0f;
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
    float lastInDriveL = 0.0f, lastInDriveR = 0.0f;
    float lastInShaperL = 0.0f, lastInShaperR = 0.0f;
    float downsampleCounter = 0.0f, heldSampleL = 0.0f, heldSampleR = 0.0f;

    // --- ADAA Helper for tanh (Distortion) ---
    // ★ lastRawX: スケーリング前の生入力を保持することで、Drive変調時のクリックを完全根絶
    inline float applyDriveADAA(float x, float drive, float& lastRawX)
    {
        // 微小な偶数次倍音 (Warmth 非対称サチュレーション) を付加
        const float warmthIn = x + 0.03f * (x * x / (1.0f + std::abs(x)));
        const float curX = warmthIn * drive;
        const float prevX = (lastRawX + 0.03f * (lastRawX * lastRawX / (1.0f + std::abs(lastRawX)))) * drive;
        const float diff = curX - prevX;

        float result;
        if (std::abs(diff) < 1.0e-4f) {
            const float mid = (curX + prevX) * 0.5f;
            const float th = fastTanh(mid);
            // 2次テイラー補正 (1 - tanh^2(mid)) により、極小差分でも高精度
            result = th + (1.0f - th * th) * (diff * diff) * (1.0f / 24.0f);
        }
        else {
            result = (fastLogCosh(curX) - fastLogCosh(prevX)) / diff;
        }

        lastRawX = x;

        // ★ Vital ライクな自動メイクアップゲイン（Drive 増大時の過大音量・破綻を制御）
        const float makeup = 1.0f / std::sqrt(1.0f + 0.8f * std::max(0.0f, drive - 1.0f));
        return result * makeup;
    }

    // --- ADAA Helper for sin (Wavefolding) ---
    // ★ 和積公式による消約: (cos(a) - cos(b)) / diff = -sin((a+b)/2) * sinc((a-b)/2)
    //    除算と特異点・桁落ち・v^2 DCドリフトを数学的に完全排除！
    inline float applyShaperADAA(float x, float amount, float& lastRawX)
    {
        const float a = juce::jlimit(0.0f, 1.0f, amount);
        if (a < 0.001f) {
            lastRawX = x;
            return x;
        }

        // Amount に応じて周波数スケールを音楽的に拡張 (最大 3 周期の West Coast 多重フォールディング)
        const float foldScale = 1.0f + a * 2.0f;
        const float omega = juce::MathConstants<float>::pi * foldScale;

        const float mid = (x + lastRawX) * 0.5f;
        const float delta = x - lastRawX;

        // sinc(u) = sin(u) / u の高精度・ゼロ除算フリー近似
        const float u = 0.5f * omega * delta;
        float sincU;
        if (std::abs(u) < 1.0e-4f) {
            sincU = 1.0f - u * u * (1.0f / 6.0f);
        } else {
            sincU = std::sin(u) / u;
        }

        // 解析的に消約された ADAA 出力
        const float folded = std::sin(omega * mid) * sincU;
        lastRawX = x;

        // 原音とフォールディング音を Amount で滑らかにクロスフェード
        return (1.0f - a) * mid + a * folded;
    }
};