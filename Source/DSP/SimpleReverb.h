#pragma once
#include <JuceHeader.h>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

//==============================================================================
// DattorroPlateReverb (Jon Dattorro, 1997 "Effect Design: Part 1")
// - Figure-eight Tank with LFO modulated all-pass diffusers (eliminates metallic ringing)
// - Pristine silky decay suitable for modern wavetable synths (Vital / Lexicon quality)
// - Phase 2: Fixed inverted/SR-dependent damping polarity, replaced integer delay jumps
//            with smooth fractional interpolation for click-free Size/PreDelay modulation,
//            added pre-prepare guard & NaN/denormal protection, removed dead R-channel AP buffers
//==============================================================================
class SimpleReverb
{
public:
    SimpleReverb() = default;

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        const float scale = (float)currentSampleRate / 29761.0f; // Dattorro の基本レート比

        // プリディレイバッファ (最大250ms)
        const int preDelayMax = (int)(currentSampleRate * 0.25) + 128;
        preDelayBufL.assign((size_t)preDelayMax, 0.0f);
        preDelayBufR.assign((size_t)preDelayMax, 0.0f);
        preDelayWrite = 0;

        // 入力拡散オールパス (4段) ── 短めの互いに素な遅延で即時アタック
        const int inApSizes[4] = {
            std::max(2, (int)(48 * scale)),
            std::max(2, (int)(36 * scale)),
            std::max(2, (int)(127 * scale)),
            std::max(2, (int)(93 * scale))
        };
        for (int i = 0; i < 4; ++i)
        {
            inApBuf[i].assign((size_t)inApSizes[i], 0.0f);
            inApIdx[i] = 0;
            inApLen[i] = inApSizes[i];
        }

        // タンク部ディレイおよびオールパスサイズ (Dattorro 定数)
        dattorroBaseDelA[0] = std::max(2, (int)(672 * scale));  // Modulated AP 1
        dattorroBaseDelA[1] = std::max(2, (int)(4453 * scale)); // Delay 1
        dattorroBaseDelA[2] = std::max(2, (int)(1800 * scale)); // AP 2
        dattorroBaseDelA[3] = std::max(2, (int)(3720 * scale)); // Delay 2

        dattorroBaseDelB[0] = std::max(2, (int)(908 * scale));  // Modulated AP 1
        dattorroBaseDelB[1] = std::max(2, (int)(4217 * scale)); // Delay 1
        dattorroBaseDelB[2] = std::max(2, (int)(2656 * scale)); // AP 2
        dattorroBaseDelB[3] = std::max(2, (int)(3163 * scale)); // Delay 2

        // タンクバッファの確保 (Size で最大 2.0 倍まで伸びるように 2.2 倍で確保)
        for (int i = 0; i < 4; ++i)
        {
            tankBufA[i].assign((size_t)(dattorroBaseDelA[i] * 2.2f + 128), 0.0f);
            tankBufB[i].assign((size_t)(dattorroBaseDelB[i] * 2.2f + 128), 0.0f);
            tankIdxA[i] = 0; tankIdxB[i] = 0;
        }

        paramSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(currentSampleRate * 0.010))); // 10ms
        delaySmoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(currentSampleRate * 0.030))); // 30ms

        tankDampA = 0.0f;
        tankDampB = 0.0f;
        hpfInL = 0.0f;
        hpfInR = 0.0f;
        tankCrossA = 0.0f;
        tankCrossB = 0.0f;

        lfoPhase1 = 0.0f;
        lfoPhase2 = 0.25f;

        updateParametersInternal();
        snapSmoothedState();
    }

    void reset()
    {
        std::fill(preDelayBufL.begin(), preDelayBufL.end(), 0.0f);
        std::fill(preDelayBufR.begin(), preDelayBufR.end(), 0.0f);
        preDelayWrite = 0;

        for (int i = 0; i < 4; ++i)
        {
            std::fill(inApBuf[i].begin(), inApBuf[i].end(), 0.0f);
            std::fill(tankBufA[i].begin(), tankBufA[i].end(), 0.0f);
            std::fill(tankBufB[i].begin(), tankBufB[i].end(), 0.0f);
            inApIdx[i] = 0;
            tankIdxA[i] = 0; tankIdxB[i] = 0;
        }

        tankDampA = 0.0f;
        tankDampB = 0.0f;
        hpfInL = 0.0f;
        hpfInR = 0.0f;
        tankCrossA = 0.0f;
        tankCrossB = 0.0f;
        snapSmoothedState();
    }

    void setParameters(float mixV, float sizeV, float widthV, float decayV, float dampV = 0.3f, float preDelaySec = 0.01f)
    {
        const float sMix   = std::isfinite(mixV)        ? juce::jlimit(0.0f, 1.0f, mixV) : 0.0f;
        const float sSize  = std::isfinite(sizeV)       ? juce::jlimit(0.0f, 1.0f, sizeV) : 0.5f;
        const float sWidth = std::isfinite(widthV)      ? juce::jlimit(0.0f, 1.0f, widthV) : 0.5f;
        const float sDecay = std::isfinite(decayV)      ? juce::jlimit(0.0f, 1.0f, decayV) : 0.4f;
        const float sDamp  = std::isfinite(dampV)       ? juce::jlimit(0.0f, 1.0f, dampV) : 0.3f;
        const float sPre   = std::isfinite(preDelaySec) ? juce::jlimit(0.0f, 0.20f, preDelaySec) : 0.01f;

        targetMix             = sMix;
        size                  = juce::jlimit(0.1f, 1.5f, 0.4f + sSize * 1.1f);
        targetWidth           = sWidth;
        targetDecayFb         = 0.40f + sDecay * 0.575f; // 0.40 .. 0.975
        dampParam             = sDamp;
        targetPreDelaySamples = juce::jlimit(0.0f, (float)(currentSampleRate * 0.20), sPre * (float)currentSampleRate);

        updateParametersInternal();
    }

    void processBlock(float* left, float* right, int numSamples)
    {
        // ★ prepare() 前呼出での % 0 ゼロ除算クラッシュを確実に防止
        if (left == nullptr || numSamples <= 0 || preDelayBufL.size() < 2 || tankBufA[0].size() < 4)
            return;
        if (targetMix <= 0.0001f && smoothedMix <= 0.0001f)
        {
            smoothedMix = 0.0f;
            return;
        }

        const float lfoInc   = 1.0f / (float)(currentSampleRate * 1.5); // 0.67 Hz 変調
        const float modDepth = (float)currentSampleRate / 29761.0f * 16.0f;
        const int pBufSize   = (int)preDelayBufL.size();
        const float pAlpha   = paramSmoothAlpha;
        const float dAlpha   = delaySmoothAlpha;

        for (int n = 0; n < numSamples; ++n)
        {
            // サンプル単位パラメータスムージング（Size / PreDelay / Mix / Decay / Damp / Width）
            smoothedMix             += pAlpha * (targetMix             - smoothedMix);
            smoothedWidth           += pAlpha * (targetWidth           - smoothedWidth);
            smoothedDecayFb         += pAlpha * (targetDecayFb         - smoothedDecayFb);
            smoothedDampCoeff       += pAlpha * (targetDampCoeff       - smoothedDampCoeff);
            smoothedPreDelaySamples += dAlpha * (targetPreDelaySamples - smoothedPreDelaySamples);
            for (int i = 0; i < 4; ++i)
            {
                curDelA[i] += dAlpha * (targetDelA[i] - curDelA[i]);
                curDelB[i] += dAlpha * (targetDelB[i] - curDelB[i]);
            }

            const float inL = std::isfinite(left[n]) ? left[n] : 0.0f;
            const float inR = (right != nullptr && std::isfinite(right[n])) ? right[n] : inL;

            // 80Hz HPF (低域のボコつき・濁りをカット)
            hpfInL += hpfCoeff * (inL - hpfInL);
            hpfInR += hpfCoeff * (inR - hpfInR);
            hpfInL = snapToZero(hpfInL);
            hpfInR = snapToZero(hpfInR);
            const float cleanInL = inL - hpfInL;
            const float cleanInR = inR - hpfInR;

            // プリディレイ（分数サンプル線形補間で PreDelay ノブ操作時のクリックを完全根絶）
            preDelayBufL[(size_t)preDelayWrite] = cleanInL;
            preDelayBufR[(size_t)preDelayWrite] = cleanInR;
            const float pReadPos = (float)preDelayWrite - smoothedPreDelaySamples;
            const float pL = readLinear(preDelayBufL, pReadPos);
            const float pR = readLinear(preDelayBufR, pReadPos);
            if (++preDelayWrite >= pBufSize) preDelayWrite = 0;

            // モノラル入力 + 拡散オールパス 4段
            float diff = (pL + pR) * 0.35f;
            for (int i = 0; i < 4; ++i)
            {
                diff = processFixedAllpass(diff, inApBuf[i], inApIdx[i], inApLen[i], inApGains[i]);
            }

            // LFO 更新
            lfoPhase1 += lfoInc; if (lfoPhase1 >= 1.0f) lfoPhase1 -= 1.0f;
            lfoPhase2 += lfoInc; if (lfoPhase2 >= 1.0f) lfoPhase2 -= 1.0f;
            const float mod1 = std::sin(lfoPhase1 * 6.2831853f) * modDepth;
            const float mod2 = std::cos(lfoPhase2 * 6.2831853f) * modDepth;

            // Tank Left 系 (A) — 全遅延・オールパスを分数補間読み出し (Size 変調クリック完全ゼロ)
            float nodeA = softProtect(diff + tankCrossB * smoothedDecayFb);
            nodeA = processFractionalAllpass(nodeA, tankBufA[0], tankIdxA[0], curDelA[0] + mod1, 0.70f);
            nodeA = processFractionalDelay  (nodeA, tankBufA[1], tankIdxA[1], curDelA[1]);
            tankDampA += smoothedDampCoeff * (nodeA - tankDampA);
            tankDampA = snapToZero(tankDampA);
            nodeA = processFractionalAllpass(tankDampA, tankBufA[2], tankIdxA[2], curDelA[2], -0.60f);
            const float outTankA = processFractionalDelay(nodeA, tankBufA[3], tankIdxA[3], curDelA[3]);
            tankCrossA = snapToZero(outTankA);

            // Tank Right 系 (B)
            float nodeB = softProtect(diff + tankCrossA * smoothedDecayFb);
            nodeB = processFractionalAllpass(nodeB, tankBufB[0], tankIdxB[0], curDelB[0] + mod2, 0.70f);
            nodeB = processFractionalDelay  (nodeB, tankBufB[1], tankIdxB[1], curDelB[1]);
            tankDampB += smoothedDampCoeff * (nodeB - tankDampB);
            tankDampB = snapToZero(tankDampB);
            nodeB = processFractionalAllpass(tankDampB, tankBufB[2], tankIdxB[2], curDelB[2], -0.60f);
            const float outTankB = processFractionalDelay(nodeB, tankBufB[3], tankIdxB[3], curDelB[3]);
            tankCrossB = snapToZero(outTankB);

            // ステレオ出力合成
            float wetL = outTankA - outTankB * 0.5f;
            float wetR = outTankB - outTankA * 0.5f;

            // ステレオ幅調整
            const float wetMid  = (wetL + wetR) * 0.5f;
            const float wetSide = (wetL - wetR) * 0.5f;
            const float sideScale = 0.5f + smoothedWidth * 1.0f;
            wetL = wetMid + wetSide * sideScale;
            wetR = wetMid - wetSide * sideScale;

            // Dry / Wet 合成
            const float m = smoothedMix;
            left[n] = inL * (1.0f - m) + wetL * m;
            if (right != nullptr)
                right[n] = inR * (1.0f - m) + wetR * m;
        }
    }

private:
    static inline float snapToZero(float v) noexcept
    {
        return (!std::isfinite(v) || std::abs(v) < 1.0e-15f) ? 0.0f : v;
    }

    // タンク内フィードバック暴走・NaN 保護（通常音量では線形、+12dB 付近から緩やかに制限）
    static inline float softProtect(float v) noexcept
    {
        if (!std::isfinite(v)) return 0.0f;
        if (std::abs(v) <= 2.0f) return v;
        return 4.0f * std::tanh(v * 0.25f);
    }

    static inline float readLinear(const std::vector<float>& buf, float readPos) noexcept
    {
        const int sz = (int)buf.size();
        if (sz < 2 || !std::isfinite(readPos)) return 0.0f;
        const float fsz = (float)sz;
        readPos -= fsz * std::floor(readPos / fsz);
        int i0 = (int)readPos;
        if (i0 < 0) i0 = 0;
        else if (i0 >= sz) i0 = sz - 1;
        const int i1 = (i0 + 1 < sz) ? (i0 + 1) : 0;
        const float frac = readPos - (float)i0;
        return buf[(size_t)i0] + frac * (buf[(size_t)i1] - buf[(size_t)i0]);
    }

    void snapSmoothedState() noexcept
    {
        smoothedMix             = targetMix;
        smoothedWidth           = targetWidth;
        smoothedDecayFb         = targetDecayFb;
        smoothedDampCoeff       = targetDampCoeff;
        smoothedPreDelaySamples = targetPreDelaySamples;
        for (int i = 0; i < 4; ++i)
        {
            curDelA[i] = targetDelA[i];
            curDelB[i] = targetDelB[i];
        }
    }

    void updateParametersInternal() noexcept
    {
        if (currentSampleRate <= 0.0) return;
        const float sr = (float)currentSampleRate;
        const float fcHpf = std::min(80.0f, sr * 0.45f);
        hpfCoeff = 1.0f - std::exp(-6.2831853f * fcHpf / sr);

        // ★ Phase 2: 正しい極性＆SR独立 1次LPFダンピング係数
        //   dampParam = 0.0 (最小) -> 18kHz (明るく開放的)
        //   dampParam = 1.0 (最大) -> 800Hz (暗くウォームな吸収)
        const float fcDamp = juce::jlimit(200.0f, sr * 0.42f, 18000.0f * std::pow(800.0f / 18000.0f, dampParam));
        targetDampCoeff = 1.0f - std::exp(-6.2831853f * fcDamp / sr);

        for (int i = 0; i < 4; ++i)
        {
            const float maxA = (tankBufA[i].size() > 32) ? (float)(tankBufA[i].size() - 32) : 2.0f;
            const float maxB = (tankBufB[i].size() > 32) ? (float)(tankBufB[i].size() - 32) : 2.0f;
            targetDelA[i] = juce::jlimit(2.0f, maxA, (float)dattorroBaseDelA[i] * size);
            targetDelB[i] = juce::jlimit(2.0f, maxB, (float)dattorroBaseDelB[i] * size);
        }
    }

    inline float processFixedAllpass(float in, std::vector<float>& buf, int& idx, int len, float g) noexcept
    {
        const int sz = (int)buf.size();
        if (sz < 2) return in;
        len = juce::jlimit(1, sz - 1, len);
        int rIdx = idx - len;
        if (rIdx < 0) rIdx += sz;

        const float bufOut = buf[(size_t)rIdx];
        const float v = snapToZero(in - bufOut * g);
        const float out = v * g + bufOut;
        buf[(size_t)idx] = v;

        if (++idx >= sz) idx = 0;
        return out;
    }

    inline float processFractionalAllpass(float in, std::vector<float>& buf, int& idx, float delaySamples, float g) noexcept
    {
        const int sz = (int)buf.size();
        if (sz < 2) return in;
        const float safeDelay = juce::jlimit(1.0f, (float)(sz - 2), delaySamples);
        const float bufOut = readLinear(buf, (float)idx - safeDelay);

        const float v = snapToZero(in - bufOut * g);
        const float out = v * g + bufOut;
        buf[(size_t)idx] = v;

        if (++idx >= sz) idx = 0;
        return out;
    }

    inline float processFractionalDelay(float in, std::vector<float>& buf, int& idx, float delaySamples) noexcept
    {
        const int sz = (int)buf.size();
        if (sz < 2) return in;
        const float safeDelay = juce::jlimit(1.0f, (float)(sz - 2), delaySamples);
        const float out = readLinear(buf, (float)idx - safeDelay);

        buf[(size_t)idx] = snapToZero(in);
        if (++idx >= sz) idx = 0;
        return out;
    }

    double currentSampleRate = 44100.0;
    float size = 1.0f;
    float dampParam = 0.3f;

    float paramSmoothAlpha = 0.0022f;
    float delaySmoothAlpha = 0.00075f;

    float targetMix = 0.0f,             smoothedMix = 0.0f;
    float targetWidth = 1.0f,           smoothedWidth = 1.0f;
    float targetDecayFb = 0.75f,        smoothedDecayFb = 0.75f;
    float targetDampCoeff = 0.5f,       smoothedDampCoeff = 0.5f;
    float targetPreDelaySamples = 0.0f, smoothedPreDelaySamples = 0.0f;

    float hpfCoeff = 0.012f;
    float hpfInL = 0.0f, hpfInR = 0.0f;

    std::vector<float> preDelayBufL, preDelayBufR;
    int preDelayWrite = 0;

    std::array<std::vector<float>, 4> inApBuf;
    std::array<int, 4> inApIdx{};
    std::array<int, 4> inApLen{};
    const float inApGains[4] = { 0.60f, 0.60f, 0.50f, 0.50f };

    int dattorroBaseDelA[4]{};
    int dattorroBaseDelB[4]{};
    float targetDelA[4]{ 2.0f, 2.0f, 2.0f, 2.0f };
    float targetDelB[4]{ 2.0f, 2.0f, 2.0f, 2.0f };
    float curDelA[4]{ 2.0f, 2.0f, 2.0f, 2.0f };
    float curDelB[4]{ 2.0f, 2.0f, 2.0f, 2.0f };

    std::array<std::vector<float>, 4> tankBufA, tankBufB;
    std::array<int, 4> tankIdxA{}, tankIdxB{};
    float tankDampA = 0.0f, tankDampB = 0.0f;
    float tankCrossA = 0.0f, tankCrossB = 0.0f;

    float lfoPhase1 = 0.0f, lfoPhase2 = 0.25f;
};
