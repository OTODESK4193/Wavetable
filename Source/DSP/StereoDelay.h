#pragma once
#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>

//==============================================================================
// StereoDelay (Analog Tape Doppler Varispeed, BPM Sync, Adaptive Ducking)
//==============================================================================
class StereoDelay
{
public:
    StereoDelay() = default;

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1000.0, sampleRate);
        int maxDelaySamples = (int)(currentSampleRate * 2.5) + 128; // 最大2.5秒

        delayBufferL.assign((size_t)maxDelaySamples, 0.0f);
        delayBufferR.assign((size_t)maxDelaySamples, 0.0f);

        bufferSize = maxDelaySamples;
        writePos = 0;
        lpfStateL = 0.0f; lpfStateR = 0.0f;
        hpfStateL = 0.0f; hpfStateR = 0.0f;
        envelopeFollower = 0.0f;
        smoothedDelaySamples = std::max(1.0f, targetDelaySamples > 1.0f ? targetDelaySamples : 0.25f * (float)currentSampleRate);
        targetDelaySamples = smoothedDelaySamples;
        smMix = targetMix;
        smFeedback = targetFeedback;
        smDampCoeff = targetDampCoeff;
        smDuckAmount = targetDuckAmount;
        wasRunning = false;

        updateTimeSmoothing();
    }

    void reset()
    {
        std::fill(delayBufferL.begin(), delayBufferL.end(), 0.0f);
        std::fill(delayBufferR.begin(), delayBufferR.end(), 0.0f);
        writePos = 0;
        lpfStateL = 0.0f; lpfStateR = 0.0f;
        hpfStateL = 0.0f; hpfStateR = 0.0f;
        envelopeFollower = 0.0f;
    }

    // ★ Phase 4: FX バイパス中に呼ばれた際に残響バッファと遅延長をクリーンにリセット（再ON時フラッシュバック＆ドップラー飛び根絶）
    void notifyBypassed() noexcept
    {
        if (wasRunning) {
            reset();
            wasRunning = false;
        }
        smoothedDelaySamples = targetDelaySamples;
        smMix = 0.0f;
    }

    // テンポシンク比率テーブル (4分音符基準)
    // 0: Free ms, 1: 1/16, 2: 1/16T, 3: 1/16D, 4: 1/8, 5: 1/8T, 6: 1/8D, 7: 1/4, 8: 1/4T, 9: 1/4D, 10: 1/2
    static float getSyncTimeSeconds(int syncMode, float freeTimeSec, float bpm)
    {
        if (syncMode <= 0 || bpm < 20.0f) return freeTimeSec;
        const float beatSec = 60.0f / bpm;
        switch (syncMode)
        {
            case 1: return beatSec * 0.25f;               // 1/16
            case 2: return beatSec * 0.25f * (2.0f/3.0f); // 1/16T
            case 3: return beatSec * 0.25f * 1.5f;        // 1/16D
            case 4: return beatSec * 0.5f;                // 1/8
            case 5: return beatSec * 0.5f * (2.0f/3.0f);  // 1/8T
            case 6: return beatSec * 0.5f * 1.5f;         // 1/8D
            case 7: return beatSec * 1.0f;                // 1/4
            case 8: return beatSec * 1.0f * (2.0f/3.0f);  // 1/4T
            case 9: return beatSec * 1.0f * 1.5f;         // 1/4D
            case 10: return beatSec * 2.0f;               // 1/2
            default: return freeTimeSec;
        }
    }

    void setParameters(float timeSec, float fb, float mixV, float damping, bool pingPong,
                       float duckAmt = 0.5f, int syncMode = 0, float hostBpm = 120.0f)
    {
        const float safeTime = std::isfinite(timeSec) ? timeSec : 0.25f;
        const float safeBpm  = std::isfinite(hostBpm) ? hostBpm : 120.0f;
        float actualTime = getSyncTimeSeconds(syncMode, safeTime, safeBpm);
        actualTime = juce::jlimit(0.005f, 2.0f, actualTime);
        targetDelaySamples = actualTime * (float)currentSampleRate;

        targetFeedback   = std::isfinite(fb)      ? juce::jlimit(0.0f, 0.95f, fb)      : 0.0f;
        targetMix        = std::isfinite(mixV)    ? juce::jlimit(0.0f, 1.0f, mixV)     : 0.0f;
        targetDuckAmount = std::isfinite(duckAmt) ? juce::jlimit(0.0f, 1.0f, duckAmt)  : 0.0f;
        isPingPong       = pingPong;

        // ★ Phase 4: SR 非依存ダンピング LPF (damping=0 -> 18kHz 明るい, damping=1 -> 800Hz 暗い)
        const float d = std::isfinite(damping) ? juce::jlimit(0.0f, 1.0f, damping) : 0.3f;
        const float dampFc = std::min(18000.0f * std::pow(800.0f / 18000.0f, d), (float)currentSampleRate * 0.45f);
        targetDampCoeff = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * dampFc / (float)currentSampleRate);
    }

    void processBlock(float* leftChannel, float* rightChannel, int numSamples)
    {
        if (bufferSize < 2 || leftChannel == nullptr || numSamples <= 0) return;
        if (targetMix <= 0.0001f && smMix <= 0.0001f) {
            notifyBypassed();
            return;
        }
        if (!wasRunning) {
            smoothedDelaySamples = targetDelaySamples;
            wasRunning = true;
        }

        const float sr = (float)currentSampleRate;
        const float duckAttCoeff = 1.0f - std::exp(-1.0f / (0.012f * sr));
        const float duckRelCoeff = 1.0f - std::exp(-1.0f / (0.180f * sr));
        const float hpfCoeff     = 1.0f - std::exp(-6.2831853f * 80.0f / sr);
        const float fBufSize     = (float)bufferSize;
        const float pAlpha       = paramSmoothCoeff;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = std::isfinite(leftChannel[i]) ? leftChannel[i] : 0.0f;
            const float inR = (rightChannel && std::isfinite(rightChannel[i])) ? rightChannel[i] : inL;

            // ★ Phase 4: 全パラメータを毎サンプル平滑化
            smoothedDelaySamples += delaySmoothCoeff * (targetDelaySamples - smoothedDelaySamples);
            smMix        += pAlpha * (targetMix        - smMix);
            smFeedback   += pAlpha * (targetFeedback   - smFeedback);
            smDampCoeff  += pAlpha * (targetDampCoeff  - smDampCoeff);
            smDuckAmount += pAlpha * (targetDuckAmount - smDuckAmount);

            // 適応型ダッキング（Wet ディレイ音量のみを抑制し、Dry 原音のポンピングを完全排除）
            const float inputMag = std::max(std::abs(inL), std::abs(inR));
            if (inputMag > envelopeFollower)
                envelopeFollower += duckAttCoeff * (inputMag - envelopeFollower);
            else
                envelopeFollower += duckRelCoeff * (inputMag - envelopeFollower);
            if (envelopeFollower < 1.0e-15f) envelopeFollower = 0.0f;

            const float duckGain = 1.0f - (std::min(envelopeFollower, 1.0f) * smDuckAmount * 0.8f);

            // O(1) ラップ付きディレイ読み出し
            const float safeDelay = juce::jlimit(1.0f, fBufSize - 2.0f, smoothedDelaySamples);
            float readPos = (float)writePos - safeDelay;
            readPos -= std::floor(readPos / fBufSize) * fBufSize;

            int rIndex = (int)readPos;
            if (rIndex < 0) rIndex = 0;
            if (rIndex >= bufferSize) rIndex = bufferSize - 1;
            int rNext = (rIndex + 1 < bufferSize) ? (rIndex + 1) : 0;
            const float frac = readPos - (float)rIndex;

            const float delayL = delayBufferL[(size_t)rIndex] + frac * (delayBufferL[(size_t)rNext] - delayBufferL[(size_t)rIndex]);
            const float delayR = delayBufferR[(size_t)rIndex] + frac * (delayBufferR[(size_t)rNext] - delayBufferR[(size_t)rIndex]);

            // ★ Phase 4: ダッキングは Wet のみに適用（mix=1.0 で Dry が 80% 浮き上がるバグを根絶）
            const float dryGain = 1.0f - smMix;
            const float wetGain = smMix * duckGain;

            leftChannel[i] = inL * dryGain + delayL * wetGain;
            if (rightChannel)
                rightChannel[i] = inR * dryGain + delayR * wetGain;

            // SR 非依存ダンピング LPF
            lpfStateL += smDampCoeff * (delayL - lpfStateL);
            lpfStateR += smDampCoeff * (delayR - lpfStateR);
            if (!std::isfinite(lpfStateL) || std::abs(lpfStateL) < 1.0e-15f) lpfStateL = 0.0f;
            if (!std::isfinite(lpfStateR) || std::abs(lpfStateR) < 1.0e-15f) lpfStateR = 0.0f;

            // HPF 80Hz (ループ内 DC・超低域蓄積防止)
            hpfStateL += hpfCoeff * (lpfStateL - hpfStateL);
            hpfStateR += hpfCoeff * (lpfStateR - hpfStateR);
            if (!std::isfinite(hpfStateL) || std::abs(hpfStateL) < 1.0e-15f) hpfStateL = 0.0f;
            if (!std::isfinite(hpfStateR) || std::abs(hpfStateR) < 1.0e-15f) hpfStateR = 0.0f;
            float filteredL = lpfStateL - hpfStateL;
            float filteredR = lpfStateR - hpfStateR;

            // Soft saturation
            filteredL = std::tanh(filteredL * 1.05f);
            filteredR = std::tanh(filteredR * 1.05f);

            // ★ Phase 4: 真のステレオ Ping-Pong（センター音源も L -> R -> L -> R へ明確にバウンス）
            float fbInL, fbInR;
            if (isPingPong)
            {
                const float monoIn = 0.5f * (inL + inR);
                fbInL = monoIn + filteredR * smFeedback;
                fbInR = filteredL * smFeedback;
            }
            else
            {
                fbInL = inL + filteredL * smFeedback;
                fbInR = inR + filteredR * smFeedback;
            }

            delayBufferL[(size_t)writePos] = std::isfinite(fbInL) ? fbInL : 0.0f;
            delayBufferR[(size_t)writePos] = std::isfinite(fbInR) ? fbInR : 0.0f;

            writePos++;
            if (writePos >= bufferSize) writePos = 0;
        }
    }

private:
    double currentSampleRate = 44100.0;
    std::vector<float> delayBufferL, delayBufferR;
    int bufferSize = 0;
    int writePos = 0;

    float targetDelaySamples = 11025.0f;
    float smoothedDelaySamples = 11025.0f;
    float delaySmoothCoeff = 0.001f;
    float paramSmoothCoeff = 0.0028f;

    float targetFeedback = 0.0f, smFeedback = 0.0f;
    float targetMix = 0.0f, smMix = 0.0f;
    float targetDampCoeff = 0.5f, smDampCoeff = 0.5f;
    bool  isPingPong = false;
    float targetDuckAmount = 0.5f, smDuckAmount = 0.5f;
    bool  wasRunning = false;

    float lpfStateL = 0.0f, lpfStateR = 0.0f;
    float hpfStateL = 0.0f, hpfStateR = 0.0f;
    float envelopeFollower = 0.0f;

    void updateTimeSmoothing()
    {
        if (currentSampleRate <= 0.0) return;
        delaySmoothCoeff = 1.0f - std::exp(-1.0f / (0.060f * (float)currentSampleRate));
        paramSmoothCoeff = 1.0f - std::exp(-1.0f / (0.008f * (float)currentSampleRate));
    }
};
