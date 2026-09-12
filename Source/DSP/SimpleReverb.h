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
// - Fully continuous Pre-delay, Size, Decay, Damping, Width, and Equal-Power Mix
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
        int preDelayMax = (int)(currentSampleRate * 0.25) + 128;
        preDelayBufL.assign((size_t)preDelayMax, 0.0f);
        preDelayBufR.assign((size_t)preDelayMax, 0.0f);
        preDelayWrite = 0;

        // 入力拡散オールパス (4段) ── 短めの互いに素な遅延で即時アタック
        // Dattorro原論文値は合計～30ms（29761Hz基準）だが、シンセ用途ではアタック遅れが目立つため
        // 合計～10msに短縮し、拡散品質（互いに素）を維持しつつレスポンスを改善
        const int inApSizes[4] = {
            std::max(2, (int)(48 * scale)),   // 旧142 → 48  (~1.6ms @29761Hz)
            std::max(2, (int)(36 * scale)),   // 旧107 → 36  (~1.2ms)
            std::max(2, (int)(127 * scale)),  // 旧379 → 127 (~4.3ms)
            std::max(2, (int)(93 * scale))    // 旧277 → 93  (~3.1ms)
        };
        for (int i = 0; i < 4; ++i)
        {
            inApBufL[i].assign((size_t)inApSizes[i], 0.0f);
            inApBufR[i].assign((size_t)inApSizes[i], 0.0f);
            inApIdxL[i] = 0; inApIdxR[i] = 0;
            inApLen[i] = inApSizes[i];
        }

        // タンク部ディレイおよびオールパスサイズ (Dattorro 定数)
        // タンク A (Left系)
        dattorroBaseDelA[0] = std::max(2, (int)(672 * scale));  // Modulated AP 1
        dattorroBaseDelA[1] = std::max(2, (int)(4453 * scale)); // Delay 1
        dattorroBaseDelA[2] = std::max(2, (int)(1800 * scale)); // AP 2
        dattorroBaseDelA[3] = std::max(2, (int)(3720 * scale)); // Delay 2

        // タンク B (Right系)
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

        tankDampA = 0.0f;
        tankDampB = 0.0f;
        hpfInL = 0.0f;
        hpfInR = 0.0f;
        tankCrossA = 0.0f;
        tankCrossB = 0.0f;

        lfoPhase1 = 0.0f;
        lfoPhase2 = 0.25f;

        updateParametersInternal();
    }

    void reset()
    {
        std::fill(preDelayBufL.begin(), preDelayBufL.end(), 0.0f);
        std::fill(preDelayBufR.begin(), preDelayBufR.end(), 0.0f);
        preDelayWrite = 0;

        for (int i = 0; i < 4; ++i)
        {
            std::fill(inApBufL[i].begin(), inApBufL[i].end(), 0.0f);
            std::fill(inApBufR[i].begin(), inApBufR[i].end(), 0.0f);
            std::fill(tankBufA[i].begin(), tankBufA[i].end(), 0.0f);
            std::fill(tankBufB[i].begin(), tankBufB[i].end(), 0.0f);
            inApIdxL[i] = 0; inApIdxR[i] = 0;
            tankIdxA[i] = 0; tankIdxB[i] = 0;
        }

        tankDampA = 0.0f;
        tankDampB = 0.0f;
        hpfInL = 0.0f;
        hpfInR = 0.0f;
        tankCrossA = 0.0f;
        tankCrossB = 0.0f;
    }

    void setParameters(float mixV, float sizeV, float widthV, float decayV, float dampV = 0.3f, float preDelaySec = 0.01f)
    {
        this->mix = juce::jlimit(0.0f, 1.0f, mixV);
        this->size = juce::jlimit(0.1f, 1.5f, 0.4f + sizeV * 1.1f);
        this->width = juce::jlimit(0.0f, 1.0f, widthV);
        // decay: 0..1 -> feedback 0.4 .. 0.98
        this->decayFb = 0.40f + juce::jlimit(0.0f, 1.0f, decayV) * 0.575f;
        // damp: 0..1 -> 0.05 .. 0.85
        this->dampFactor = 0.05f + juce::jlimit(0.0f, 1.0f, dampV) * 0.80f;
        this->preDelaySamples = juce::jlimit(0.0f, (float)(currentSampleRate * 0.20), preDelaySec * (float)currentSampleRate);

        updateParametersInternal();
    }

    void processBlock(float* left, float* right, int numSamples)
    {
        if (mix <= 0.0001f || left == nullptr) return;

        const float lfoInc = 1.0f / (float)(currentSampleRate * 1.5); // 0.67 Hz 変調
        const float modDepth = (float)currentSampleRate / 29761.0f * 16.0f; // 約16サンプル幅

        for (int n = 0; n < numSamples; ++n)
        {
            float inL = left[n];
            float inR = (right) ? right[n] : inL;

            // 80Hz HPF (低域のボコつき・濁りをカット)
            hpfInL += hpfCoeff * (inL - hpfInL);
            hpfInR += hpfCoeff * (inR - hpfInR);
            float cleanInL = inL - hpfInL;
            float cleanInR = inR - hpfInR;

            // プリディレイ
            int pBufSize = (int)preDelayBufL.size();
            preDelayBufL[(size_t)preDelayWrite] = cleanInL;
            preDelayBufR[(size_t)preDelayWrite] = cleanInR;
            int pRead = preDelayWrite - (int)preDelaySamples;
            if (pRead < 0) pRead += pBufSize;
            float pL = preDelayBufL[(size_t)pRead];
            float pR = preDelayBufR[(size_t)pRead];
            preDelayWrite = (preDelayWrite + 1) % pBufSize;

            // モノラル入力 + 拡散
            float inMono = (pL + pR) * 0.35f;

            // 入力拡散オールパス 4段
            float diff = inMono;
            for (int i = 0; i < 4; ++i)
            {
                diff = processAllpass(diff, inApBufL[i], inApIdxL[i], inApLen[i], inApGains[i]);
            }

            // LFO更新
            lfoPhase1 += lfoInc; if (lfoPhase1 >= 1.0f) lfoPhase1 -= 1.0f;
            lfoPhase2 += lfoInc; if (lfoPhase2 >= 1.0f) lfoPhase2 -= 1.0f;
            float mod1 = std::sin(lfoPhase1 * 6.2831853f) * modDepth;
            float mod2 = std::cos(lfoPhase2 * 6.2831853f) * modDepth;

            // Tank Left 系 (A)
            float nodeA = diff + tankCrossB * decayFb;
            nodeA = processModulatedAllpass(nodeA, tankBufA[0], tankIdxA[0], curDelA[0], mod1, 0.70f);
            nodeA = processDelay(nodeA, tankBufA[1], tankIdxA[1], curDelA[1]);
            tankDampA += dampFactor * (nodeA - tankDampA);
            nodeA = tankDampA;
            nodeA = processAllpass(nodeA, tankBufA[2], tankIdxA[2], curDelA[2], -0.60f);
            float outTankA = processDelay(nodeA, tankBufA[3], tankIdxA[3], curDelA[3]);
            tankCrossA = outTankA;

            // Tank Right 系 (B)
            float nodeB = diff + tankCrossA * decayFb;
            nodeB = processModulatedAllpass(nodeB, tankBufB[0], tankIdxB[0], curDelB[0], mod2, 0.70f);
            nodeB = processDelay(nodeB, tankBufB[1], tankIdxB[1], curDelB[1]);
            tankDampB += dampFactor * (nodeB - tankDampB);
            nodeB = tankDampB;
            nodeB = processAllpass(nodeB, tankBufB[2], tankIdxB[2], curDelB[2], -0.60f);
            float outTankB = processDelay(nodeB, tankBufB[3], tankIdxB[3], curDelB[3]);
            tankCrossB = outTankB;

            // ステレオ出力合成
            float wetL = outTankA - outTankB * 0.5f;
            float wetR = outTankB - outTankA * 0.5f;

            // ステレオ幅調整
            float wetMid = (wetL + wetR) * 0.5f;
            float wetSide = (wetL - wetR) * 0.5f;
            wetL = wetMid + wetSide * (0.5f + width * 1.0f);
            wetR = wetMid - wetSide * (0.5f + width * 1.0f);

            // 等パワー Dry / Wet 合成
            float dryGain = 1.0f - mix;
            float wetGain = mix;

            left[n] = inL * dryGain + wetL * wetGain;
            if (right)
                right[n] = inR * dryGain + wetR * wetGain;
        }
    }

private:
    double currentSampleRate = 44100.0;
    float mix = 0.0f;
    float size = 1.0f;
    float width = 1.0f;
    float decayFb = 0.75f;
    float dampFactor = 0.3f;
    float preDelaySamples = 0.0f;

    float hpfCoeff = 0.012f;
    float hpfInL = 0.0f, hpfInR = 0.0f;

    std::vector<float> preDelayBufL, preDelayBufR;
    int preDelayWrite = 0;

    std::array<std::vector<float>, 4> inApBufL, inApBufR;
    std::array<int, 4> inApIdxL{}, inApIdxR{};
    std::array<int, 4> inApLen{};
    const float inApGains[4] = { 0.60f, 0.60f, 0.50f, 0.50f };  // 短縮AP用（旧0.75/0.625）

    int dattorroBaseDelA[4]{};
    int dattorroBaseDelB[4]{};
    int curDelA[4]{};
    int curDelB[4]{};

    std::array<std::vector<float>, 4> tankBufA, tankBufB;
    std::array<int, 4> tankIdxA{}, tankIdxB{};
    float tankDampA = 0.0f, tankDampB = 0.0f;
    float tankCrossA = 0.0f, tankCrossB = 0.0f;

    float lfoPhase1 = 0.0f, lfoPhase2 = 0.25f;

    void updateParametersInternal()
    {
        if (currentSampleRate <= 0.0) return;
        hpfCoeff = 1.0f - std::exp(-6.2831853f * 80.0f / (float)currentSampleRate);

        for (int i = 0; i < 4; ++i)
        {
            curDelA[i] = std::max(2, (int)(dattorroBaseDelA[i] * size));
            curDelB[i] = std::max(2, (int)(dattorroBaseDelB[i] * size));
        }
    }

    inline float processAllpass(float in, std::vector<float>& buf, int& idx, int len, float g)
    {
        int size = (int)buf.size();
        len = juce::jlimit(1, size - 1, len);
        int rIdx = idx - len;
        if (rIdx < 0) rIdx += size;

        float bufOut = buf[(size_t)rIdx];
        // 正しい Dattorro 散逸型オールパス: |H(z)| = 1 (ユニタリゲイン)
        float v = in - bufOut * g;
        float out = v * g + bufOut;
        buf[(size_t)idx] = v;

        idx = (idx + 1) % size;
        return out;
    }

    inline float processModulatedAllpass(float in, std::vector<float>& buf, int& idx, int len, float mod, float g)
    {
        int size = (int)buf.size();
        float rPos = (float)idx - (float)len + mod;
        while (rPos < 0.0f) rPos += (float)size;
        while (rPos >= (float)size) rPos -= (float)size;

        int i0 = (int)rPos;
        int i1 = (i0 + 1) % size;
        float frac = rPos - (float)i0;
        float bufOut = buf[(size_t)i0] + frac * (buf[(size_t)i1] - buf[(size_t)i0]);

        // 正しい Dattorro 散逸型オールパス: |H(z)| = 1 (ユニタリゲイン)
        float v = in - bufOut * g;
        float out = v * g + bufOut;
        buf[(size_t)idx] = v;

        idx = (idx + 1) % size;
        return out;
    }

    inline float processDelay(float in, std::vector<float>& buf, int& idx, int len)
    {
        int size = (int)buf.size();
        len = juce::jlimit(1, size - 1, len);
        int rIdx = idx - len;
        if (rIdx < 0) rIdx += size;

        float out = buf[(size_t)rIdx];
        buf[(size_t)idx] = in;
        idx = (idx + 1) % size;
        return out;
    }
};
