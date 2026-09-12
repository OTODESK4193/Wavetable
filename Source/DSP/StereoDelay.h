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
        smoothedDelaySamples = 0.001f * (float)currentSampleRate;
        targetDelaySamples = smoothedDelaySamples;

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
        float actualTime = getSyncTimeSeconds(syncMode, timeSec, hostBpm);
        actualTime = juce::jlimit(0.005f, 2.0f, actualTime);
        targetDelaySamples = actualTime * (float)currentSampleRate;

        this->feedback = juce::jlimit(0.0f, 0.95f, fb);
        this->mix = juce::jlimit(0.0f, 1.0f, mixV);
        this->dampingCoeff = 1.0f - (juce::jlimit(0.0f, 1.0f, damping) * 0.85f);
        this->isPingPong = pingPong;
        this->duckAmount = juce::jlimit(0.0f, 1.0f, duckAmt);
    }

    void processBlock(float* leftChannel, float* rightChannel, int numSamples)
    {
        if (bufferSize < 2 || leftChannel == nullptr) return;
        if (mix <= 0.0001f) return;

        // SR非依存ダッキング時定数 (Attack 12ms, Release 180ms)
        const float duckAttCoeff = 1.0f - std::exp(-1.0f / (0.012f * (float)currentSampleRate));
        const float duckRelCoeff = 1.0f - std::exp(-1.0f / (0.180f * (float)currentSampleRate));
        // 80Hz HPF (フィードバックループ内)
        const float hpfCoeff = 1.0f - std::exp(-6.2831853f * 80.0f / (float)currentSampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            float inL = leftChannel[i];
            float inR = (rightChannel) ? rightChannel[i] : inL;

            // Varispeed Doppler 平滑化（タイム変更時のジッパーノイズ解消）
            smoothedDelaySamples += delaySmoothCoeff * (targetDelaySamples - smoothedDelaySamples);

            // 適応型ダッキング（入力大のときディレイ音量を抑制し原音をクリアに保つ）
            float inputMag = std::max(std::abs(inL), std::abs(inR));
            if (inputMag > envelopeFollower)
                envelopeFollower += duckAttCoeff * (inputMag - envelopeFollower);
            else
                envelopeFollower += duckRelCoeff * (inputMag - envelopeFollower);

            float duckGain = 1.0f - (std::min(envelopeFollower, 1.0f) * duckAmount * 0.8f);
            float currentMix = mix * duckGain;

            // ディレイ読み出し
            float readPos = (float)writePos - smoothedDelaySamples;
            while (readPos < 0.0f) readPos += (float)bufferSize;
            while (readPos >= (float)bufferSize) readPos -= (float)bufferSize;

            int rIndex = (int)readPos;
            int rNext = rIndex + 1;
            if (rNext >= bufferSize) rNext = 0;
            float frac = readPos - (float)rIndex;

            float delayL = delayBufferL[(size_t)rIndex] + frac * (delayBufferL[(size_t)rNext] - delayBufferL[(size_t)rIndex]);
            float delayR = delayBufferR[(size_t)rIndex] + frac * (delayBufferR[(size_t)rNext] - delayBufferR[(size_t)rIndex]);

            // 等パワーDry/Wetブレンド（100% Wetで原音が完全に消える）
            float dryGain = 1.0f - currentMix;
            float wetGain = currentMix;

            leftChannel[i] = inL * dryGain + delayL * wetGain;
            if (rightChannel)
                rightChannel[i] = inR * dryGain + delayR * wetGain;

            // ダンピングLPF
            lpfStateL += dampingCoeff * (delayL - lpfStateL);
            lpfStateR += dampingCoeff * (delayR - lpfStateR);

            // HPF 80Hz (ループ内DC・超低域蓄積防止)
            hpfStateL += hpfCoeff * (lpfStateL - hpfStateL);
            hpfStateR += hpfCoeff * (lpfStateR - hpfStateR);
            float filteredL = lpfStateL - hpfStateL;
            float filteredR = lpfStateR - hpfStateR;

            // Soft saturation (アナログテープの暖かみ・過大入力での破綻防止)
            filteredL = std::tanh(filteredL * 1.05f);
            filteredR = std::tanh(filteredR * 1.05f);

            // フィードバック合成
            float fbInL, fbInR;
            if (isPingPong)
            {
                fbInL = inL + filteredR * feedback;
                fbInR = inR + filteredL * feedback;
            }
            else
            {
                fbInL = inL + filteredL * feedback;
                fbInR = inR + filteredR * feedback;
            }

            delayBufferL[(size_t)writePos] = fbInL;
            delayBufferR[(size_t)writePos] = fbInR;

            writePos++;
            if (writePos >= bufferSize) writePos = 0;
        }
    }

private:
    double currentSampleRate = 44100.0;
    std::vector<float> delayBufferL, delayBufferR;
    int bufferSize = 0;
    int writePos = 0;

    float targetDelaySamples = 0.0f;
    float smoothedDelaySamples = 0.0f;
    float delaySmoothCoeff = 0.001f;

    float feedback = 0.0f;
    float mix = 0.0f;
    float dampingCoeff = 1.0f;
    bool isPingPong = false;
    float duckAmount = 0.5f;

    float lpfStateL = 0.0f, lpfStateR = 0.0f;
    float hpfStateL = 0.0f, hpfStateR = 0.0f;
    float envelopeFollower = 0.0f;

    void updateTimeSmoothing()
    {
        if (currentSampleRate <= 0.0) return;
        // 時定数 約60ms でドップラーピッチ平滑
        delaySmoothCoeff = 1.0f - std::exp(-1.0f / (0.060f * (float)currentSampleRate));
    }
};
