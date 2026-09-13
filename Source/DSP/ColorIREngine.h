// ==============================================================================
// Source/DSP/ColorIREngine.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <vector>
#include <array>
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cmath>
#include "DynamicsEngine.h" // ★Ver2.0: OttMultiband / SootheResonance

// ==============================================================================
// True OTT Module (★Ver2.0 で OttMultiband へ置き換え済み。参考用に残置・未使用)
// ==============================================================================
#if 0
class TrueOTT
{
public:
    TrueOTT()
    {
        lp1.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp1.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        lp2.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp2.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        ap2.setType(juce::dsp::LinkwitzRileyFilterType::allpass);
    }

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        lp1.prepare(spec); hp1.prepare(spec);
        lp2.prepare(spec); hp2.prepare(spec);
        ap2.prepare(spec);

        lp1.setCutoffFrequency(150.0f); hp1.setCutoffFrequency(150.0f);
        lp2.setCutoffFrequency(2500.0f); hp2.setCutoffFrequency(2500.0f);
        ap2.setCutoffFrequency(2500.0f);

        envLowL = 1.0f; envLowR = 1.0f; envMidL = 1.0f; envMidR = 1.0f; envHighL = 1.0f; envHighR = 1.0f;
        updateAlphas();
    }

    void setParameters(float depthPct, float timePct, float upPct, float downPct, float outGainDb)
    {
        depth = juce::jlimit(0.0f, 1.0f, depthPct);
        upwardAmount = juce::jlimit(0.0f, 1.0f, upPct);
        downwardAmount = juce::jlimit(0.0f, 1.0f, downPct);
        outGainLinear = juce::Decibels::decibelsToGain(outGainDb);
        attackMs = juce::jmap(timePct, 0.5f, 50.0f);
        releaseMs = juce::jmap(timePct, 10.0f, 500.0f);
        updateAlphas();
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        if (depth <= 0.001f && outGainLinear == 1.0f) return;

        const int numSamples = buffer.getNumSamples();
        auto* outL = buffer.getWritePointer(0); auto* outR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i) {
            float inL = outL[i], inR = outR[i];
            float lowL = lp1.processSample(0, inL), lowR = lp1.processSample(1, inR);
            float midHighL = hp1.processSample(0, inL), midHighR = hp1.processSample(1, inR);
            float midL = lp2.processSample(0, midHighL), midR = lp2.processSample(1, midHighR);
            float highL = hp2.processSample(0, midHighL), highR = hp2.processSample(1, midHighR);

            lowL = ap2.processSample(0, lowL); lowR = ap2.processSample(1, lowR);

            lowL *= calculateGain(lowL, envLowL, 0); lowR *= calculateGain(lowR, envLowR, 0);
            midL *= calculateGain(midL, envMidL, 1); midR *= calculateGain(midR, envMidR, 1);
            highL *= calculateGain(highL, envHighL, 2); highR *= calculateGain(highR, envHighR, 2);

            float processedL = (lowL + midL + highL) * outGainLinear;
            float processedR = (lowR + midR + highR) * outGainLinear;

            outL[i] = inL * (1.0f - depth) + processedL * depth;
            outR[i] = inR * (1.0f - depth) + processedR * depth;
        }
    }

private:
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap2;
    double sampleRate = 44100.0;
    float depth = 1.0f, upwardAmount = 0.5f, downwardAmount = 0.5f, outGainLinear = 1.0f;
    float attackMs = 10.0f, releaseMs = 100.0f;
    float envLowL = 1.0f, envLowR = 1.0f, envMidL = 1.0f, envMidR = 1.0f, envHighL = 1.0f, envHighR = 1.0f;

    float alphaAttack = 0.0f;
    float alphaRelease = 0.0f;

    void updateAlphas() {
        if (sampleRate <= 0.0) return;
        alphaAttack = std::exp(-1.0f / static_cast<float>(sampleRate * attackMs * 0.001));
        alphaRelease = std::exp(-1.0f / static_cast<float>(sampleRate * releaseMs * 0.001));
    }

    inline float calculateGain(float inputAbs, float& envState, int bandIndex)
    {
        float inputDb = juce::Decibels::gainToDecibels(std::abs(inputAbs) + 1e-6f);
        float targetDb = inputDb;

        float threshDown = (bandIndex == 1) ? -5.0f : -20.0f;
        float threshUp = (bandIndex == 1) ? -40.0f : -35.0f;
        float activeRange = -80.0f;

        if (inputDb > threshDown) {
            targetDb = threshDown + (inputDb - threshDown) / (1.0f + 4.0f * downwardAmount);
        }
        else if (inputDb < threshUp && inputDb > activeRange) {
            float upRatio = (bandIndex == 2) ? 0.9f : 0.7f;
            targetDb = threshUp - (threshUp - inputDb) * (1.0f - upRatio * upwardAmount);
        }

        float targetGain = juce::Decibels::decibelsToGain(targetDb - inputDb);
        float alpha = (targetGain < envState) ? alphaAttack : alphaRelease;
        envState = alpha * envState + (1.0f - alpha) * targetGain;

        return envState;
    }
};
#endif // TrueOTT (旧実装)

// ==============================================================================
// SparkleArp (Chiptune Layering & SSAE Hybrid Engine - Ver 2.7)
// ==============================================================================
class SparkleArp
{
public:
    enum class PatternMode {
        Up = 0,
        Down = 1,
        UpDown = 2,
        Random = 3,
        ChiptuneCrash = 4,
        Spiral = 5,
        Converge = 6,
        Diverge = 7,
        RandomWalk = 8,
        Strum = 9
    };

    SparkleArp() = default;

    void prepare(double sr)
    {
        sampleRate = std::max(1.0, sr);
        updateCoefficients();
        reset();
    }

    void reset() noexcept
    {
        oscPhase = 0.0f;
        stepSampleCounter = 0;
        stepElapsedSamples = 0;
        pitchFlourishSemi = 0.0f;
        currentLevel = 0.0f;
        stepCounter = 0;
        currentStepIndex = 0;
        movingUp = true;
        randomWalkState = 0;

        for (auto& s : cleanHpStateL) s = 0.0f;
        for (auto& s : cleanHpStateR) s = 0.0f;
        for (auto& s : shelfStateL) s = 0.0f;
        for (auto& s : shelfStateR) s = 0.0f;
        for (auto& s : hpExcStateL) s = 0.0f;
        for (auto& s : hpExcStateR) s = 0.0f;
        dcL = 0.0f; dcR = 0.0f; prevExcL = 0.0f; prevExcR = 0.0f;
        envFast = 0.0f; envSlow = 0.0f; dryHpState = 0.0f;

        for (auto& v : strumVoices) v.active = false;
    }

    // 既存互換シグネチャ (-2 Oct .. +4 Oct: octIdx 0..6, default 4 = +2 Oct)
    void setParameters(int wave, int mode, float speedHz, int octIdx, float level) noexcept
    {
        currentWave = std::clamp(wave, 0, 4);
        currentMode = std::clamp(mode, 0, 9);
        currentOctave = (octIdx - 2) * 12;
        targetLevel = std::max(0.0f, level);
        speedHz_ = std::max(0.5f, speedHz);
        samplesPerStep = (int)(sampleRate / std::max(1.0, static_cast<double>(speedHz_)));
    }

    // 新規追加表現力コントロール
    void setExtraControls(float strum, float flourish, bool sync, int beat) noexcept
    {
        strumAmt = std::clamp(strum, 0.0f, 1.0f);
        flourishAmt = std::clamp(flourish, 0.0f, 1.0f);
        isSync = sync;
        currentBeatIdx = std::clamp(beat, 0, 9);
    }

    // クレッシェンド / デクレッシェンド & ダイナミックレンジ幅
    void setCrescendo(float cresc, float range) noexcept
    {
        crescAmt = std::clamp(cresc, -1.0f, 1.0f);
        rangeAmt = std::clamp(range, 0.0f, 1.0f);
    }

    int getCycleSteps(int patternMode, int noteCount) const noexcept
    {
        int N = std::max(1, noteCount);
        switch (static_cast<PatternMode>(patternMode))
        {
            case PatternMode::Up:
            case PatternMode::Down:
                return std::max(2, N);
            case PatternMode::UpDown:
                return std::max(2, 2 * N - 2);
            case PatternMode::Spiral:
            case PatternMode::Converge:
            case PatternMode::Diverge:
            case PatternMode::RandomWalk:
            case PatternMode::Random:
            case PatternMode::ChiptuneCrash:
                return std::max(4, N * 2);
            default:
                return std::max(2, N);
        }
    }

    float computeCrescGain(float progressNorm) const noexcept
    {
        if (std::abs(crescAmt) < 0.005f || rangeAmt < 0.005f) return 1.0f;

        float p = std::clamp(progressNorm, 0.0f, 1.0f);
        float maxDbRange = 48.0f * rangeAmt; // 最大 48dB の巨大ダイナミックレンジ

        float dbGain = 0.0f;
        if (crescAmt >= 0.0f)
        {
            // クレッシェンド: 最初が極小音、最後が +6dB
            float startDb = -maxDbRange * crescAmt;
            float endDb   = 6.0f * crescAmt * rangeAmt;
            dbGain = startDb * (1.0f - p) + endDb * p;
        }
        else
        {
            // デクレッシェンド: 最初が +6dB、最後が極小音
            float absC = -crescAmt;
            float startDb = 6.0f * absC * rangeAmt;
            float endDb   = -maxDbRange * absC;
            dbGain = startDb * (1.0f - p) + endDb * p;
        }
        return std::clamp(std::pow(10.0f, dbGain / 20.0f), 0.001f, 2.5f);
    }

    // ノートオン時のクリーンリセット (クリック・DCオフセット・突発ノイズ根絶)
    void resetOnNoteOn() noexcept
    {
        stepSampleCounter = samplesPerStep; // 最初のサンプルで即ステップ 0 発火
        stepElapsedSamples = 0;
        stepCounter = 0;
        currentStepIndex = 0;
        movingUp = true;
        randomWalkState = 0;
        oscPhase = 0.0f;
        currentSnapEnv = 0.0f;
        pitchFlourishSemi = 0.0f;

        // フィルター・DCブロッカー・SSAE状態変数を完全初期化
        for (auto& s : cleanHpStateL) s = 0.0f;
        for (auto& s : cleanHpStateR) s = 0.0f;
        for (auto& s : shelfStateL)   s = 0.0f;
        for (auto& s : shelfStateR)   s = 0.0f;
        for (auto& s : hpExcStateL)   s = 0.0f;
        for (auto& s : hpExcStateR)   s = 0.0f;
        dcL = 0.0f; dcR = 0.0f;
        prevExcL = 0.0f; prevExcR = 0.0f;
        dryHpState = 0.0f; envFast = 0.0f; envSlow = 0.0f;

        for (auto& sv : strumVoices) {
            sv.active = false;
            sv.phase = 0.0f;
            sv.env = 0.0f;
            sv.delayLeft = 0;
        }
    }

    void setBpm(double bpm) noexcept
    {
        hostBpm = std::max(20.0, bpm);
    }

    // ロックフリー・ダブルバッファリング和音更新
    void updateChord(const std::vector<int>& learnedNotes)
    {
        if (learnedNotes.empty())
        {
            int nextBuf = 1 - activeSnapshotIndex.load(std::memory_order_relaxed);
            snapshots[nextBuf].count = 0;
            activeSnapshotIndex.store(nextBuf, std::memory_order_release);
            return;
        }

        std::vector<int> sorted = learnedNotes;
        std::sort(sorted.begin(), sorted.end());
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

        int root = sorted[0];
        std::vector<int> intervals;
        for (int note : sorted) intervals.push_back(note - root);

        int nextBuf = 1 - activeSnapshotIndex.load(std::memory_order_relaxed);
        auto& snap = snapshots[nextBuf];
        snap.count = std::min((int)intervals.size(), (int)snap.intervals.size());
        for (int i = 0; i < snap.count; ++i)
            snap.intervals[i] = intervals[i];

        activeSnapshotIndex.store(nextBuf, std::memory_order_release);
    }

    void process(juce::AudioBuffer<float>& buffer, const std::vector<int>& activeNotes,
                 const float* mainAmpEnvBuffer, double currentBpm = 120.0) noexcept
    {
        bool isNotesActive = (!activeNotes.empty() && targetLevel > 0.001f);
        if (!wasActive && isNotesActive)
        {
            resetOnNoteOn();
        }
        wasActive = isNotesActive;

        if (!isNotesActive) {
            currentLevel = 0.0f; return;
        }

        const int snapIdx = activeSnapshotIndex.load(std::memory_order_acquire);
        const auto& snap = snapshots[snapIdx];
        if (snap.count <= 0) return;

        // ステップ長計算 (BPM 同期 vs フリー周波数)
        double effectiveBpm = (currentBpm > 10.0) ? currentBpm : hostBpm;
        int stepLen = samplesPerStep;
        if (isSync && effectiveBpm > 10.0) {
            float beats = getBeatsPerCycle(currentBeatIdx);
            double secPerStep = (60.0 / effectiveBpm) * static_cast<double>(beats);
            stepLen = std::max(16, (int)(sampleRate * secPerStep));
        } else {
            stepLen = std::max(16, (int)(sampleRate / static_cast<double>(speedHz_)));
        }

        const int baseNote = activeNotes.back();
        const int numSamples = buffer.getNumSamples();
        auto* outL = buffer.getWritePointer(0);
        auto* outR = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : outL;

        // Strum モード専用処理
        if (currentMode == (int)PatternMode::Strum) {
            processStrum(outL, outR, numSamples, baseNote, snap, mainAmpEnvBuffer, stepLen);
            return;
        }

        const float sr = static_cast<float>(sampleRate);
        const bool isCrash = (currentMode == (int)PatternMode::ChiptuneCrash) || (speedHz_ >= 30.0f && !isSync);
        const float alphaPitch = std::exp(-1.0f / (0.012f * sr)); // 12ms ピッチ減衰
        const float alphaDecay = std::exp(-1.0f / (0.028f * sr)); // 28ms Snap エンベロープ
        const float attackStep = 1.0f / std::max(1.0f, 0.0004f * sr); // 0.4ms アタック

        const float alphaFast = 1.0f - std::exp(-1.0f / (0.0015f * sr));
        const float alphaSlow = 1.0f - std::exp(-1.0f / (0.0450f * sr));
        const float dryHpCoeff = std::exp(-6.2831853f * 4500.0f / sr);
        const float dcCoeff = 1.0f - (6.2831853f * 5500.0f / sr);

        for (int i = 0; i < numSamples; ++i)
        {
            if (stepSampleCounter >= stepLen)
            {
                stepSampleCounter = 0;
                stepElapsedSamples = 0;
                stepCounter++;
                advanceStepIndex(snap.count);
                currentSnapEnv = 0.0f;
                pitchFlourishSemi = (flourishAmt > 0.01f) ? (12.0f * flourishAmt) : 0.0f;

                // ステレオ・ピンポン定位
                bool isEven = (currentStepIndex % 2 == 0);
                pingPongL = isEven ? 0.95f : 0.40f;
                pingPongR = isEven ? 0.40f : 0.95f;
            }

            float pitchRatio = 1.0f;
            if (pitchFlourishSemi > 0.01f) {
                pitchRatio = std::pow(2.0f, pitchFlourishSemi / 12.0f);
                pitchFlourishSemi *= alphaPitch;
            }

            const int safeIdx = std::clamp(currentStepIndex, 0, snap.count - 1);
            int note = baseNote + currentOctave + snap.intervals[safeIdx];
            float baseFreq = (float)juce::MidiMessage::getMidiNoteInHertz(std::clamp(note, 0, 127));
            float freq = juce::jmin(baseFreq * pitchRatio, sr * 0.45f);
            float dt = freq / sr;

            // PolyBLEP 可変パルス波
            float rawSample = generatePolyBlepOsc(oscPhase, dt, currentWave);
            oscPhase += dt;
            if (oscPhase >= 1.0f) oscPhase -= 1.0f;

            // 独立 Snap エンベロープ (Chiptune Crash 時はサステイン保持)
            if (isCrash) {
                float atkS = std::min(48.0f, (float)stepLen * 0.05f);
                float gateS = (float)stepLen * 0.92f;
                if (stepElapsedSamples < (int)atkS) currentSnapEnv = (float)stepElapsedSamples / atkS;
                else if (stepElapsedSamples < (int)gateS) currentSnapEnv = 1.0f;
                else {
                    float relFrac = (float)(stepElapsedSamples - (int)gateS) / std::max(1.0f, (float)(stepLen - (int)gateS));
                    currentSnapEnv = 0.5f * (1.0f + std::cos(juce::MathConstants<float>::pi * relFrac));
                }
            } else {
                if (stepElapsedSamples < (int)(0.0004f * sr)) {
                    currentSnapEnv = std::min(1.0f, currentSnapEnv + attackStep);
                } else {
                    currentSnapEnv *= alphaDecay;
                }
            }

            // クリック防止フェード
            float gate = 1.0f;
            int samplesLeft = stepLen - stepSampleCounter;
            if (samplesLeft < 32) gate = static_cast<float>(samplesLeft) / 32.0f;

            currentLevel = currentLevel * 0.999f + targetLevel * 0.001f;
            float mainEnv = (mainAmpEnvBuffer != nullptr) ? mainAmpEnvBuffer[i] : 1.0f;

            // クレッシェンド / デクレッシェンド (最初から最後の音まで対数dBで滑らかに変化)
            int cycleSteps = getCycleSteps(currentMode, snap.count);
            int stepInCycle = stepCounter % cycleSteps;
            float progress = (cycleSteps > 1) ? (static_cast<float>(stepInCycle) / static_cast<float>(cycleSteps - 1)) : 0.0f;
            float crescGain = computeCrescGain(progress);
            float voiceAmp = currentSnapEnv * gate * currentLevel * 0.85f * mainEnv * crescGain;

            float drySigL = rawSample * voiceAmp * pingPongL;
            float drySigR = rawSample * voiceAmp * pingPongR;

            // SSAE: 3.5kHz Clean HPF
            float cleanL = processBiquad(drySigL, cleanHpStateL, clnB0, clnB1, clnB2, clnA1, clnA2);
            float cleanR = processBiquad(drySigR, cleanHpStateR, clnB0, clnB1, clnB2, clnA1, clnA2);

            // SSAE: Transient Spike Extraction
            float monoClean = 0.5f * (cleanL + cleanR);
            dryHpState = monoClean - dryHpCoeff * (monoClean - dryHpState);
            float dryHigh = monoClean - dryHpState;
            float absHigh = std::abs(dryHigh);
            envFast += (absHigh - envFast) * alphaFast;
            envSlow += (absHigh - envSlow) * alphaSlow;
            float deltaEnv = std::max(0.0f, envFast - 1.30f * envSlow);
            float transSnap = dryHigh * std::min(2.5f, deltaEnv * 3.5f) * 0.45f;

            // SSAE: Left (11.5kHz Shelf + 7.5kHz 多項式エキサイター)
            float yShelfL = processBiquad(cleanL, shelfStateL, shfB0, shfB1, shfB2, shfA1, shfA2);
            float yHpL    = processBiquad(yShelfL, hpExcStateL, hpB0, hpB1, hpB2, hpA1, hpA2);
            float driveL  = juce::jlimit(-2.0f, 2.0f, yHpL * 1.6f);
            float satL    = driveL + 0.42f * (driveL * driveL) - 0.14f * (driveL * driveL * driveL);
            float rawExcL = satL - driveL;
            dcL = rawExcL - prevExcL + dcCoeff * dcL;
            prevExcL = rawExcL;
            float sparkOutL = yShelfL + dcL * 0.60f + transSnap;

            // SSAE: Right
            float yShelfR = processBiquad(cleanR, shelfStateR, shfB0, shfB1, shfB2, shfA1, shfA2);
            float yHpR    = processBiquad(yShelfR, hpExcStateR, hpB0, hpB1, hpB2, hpA1, hpA2);
            float driveR  = juce::jlimit(-2.0f, 2.0f, yHpR * 1.6f);
            float satR    = driveR + 0.42f * (driveR * driveR) - 0.14f * (driveR * driveR * driveR);
            float rawExcR = satR - driveR;
            dcR = rawExcR - prevExcR + dcCoeff * dcR;
            prevExcR = rawExcR;
            float sparkOutR = yShelfR + dcR * 0.60f + transSnap;

            outL[i] += std::tanh(sparkOutL);
            outR[i] += std::tanh(sparkOutR);

            stepSampleCounter++;
            stepElapsedSamples++;
        }
    }

private:
    struct ChordSnapshot {
        std::array<int, 32> intervals{};
        int count = 0;
    };
    std::array<ChordSnapshot, 2> snapshots;
    std::atomic<int> activeSnapshotIndex{ 0 };

    struct StrumVoice {
        float phase = 0.0f;
        float inc = 0.0f;
        float env = 0.0f;
        int delayLeft = 0;
        bool active = false;
    };
    std::array<StrumVoice, 8> strumVoices;

    double sampleRate = 44100.0;
    double hostBpm = 120.0;
    int currentWave = 2, currentMode = 0, currentOctave = 12, samplesPerStep = 10000;
    int stepSampleCounter = 0, stepElapsedSamples = 0, stepCounter = 0, currentStepIndex = 0;
    float targetLevel = 0.0f, currentLevel = 0.0f;
    float speedHz_ = 20.0f;
    float oscPhase = 0.0f, currentSnapEnv = 0.0f, pitchFlourishSemi = 0.0f;
    float pingPongL = 1.0f, pingPongR = 1.0f;
    bool movingUp = true;
    int randomWalkState = 0;

    float strumAmt = 0.0f;
    float flourishAmt = 0.0f;
    float crescAmt = 0.0f;
    float rangeAmt = 0.50f;
    bool wasActive = false;
    bool isSync = false;
    int currentBeatIdx = 3;

    // SSAE フィルター係数 & 状態変数
    float clnB0 = 1.0f, clnB1 = 0.0f, clnB2 = 0.0f, clnA1 = 0.0f, clnA2 = 0.0f;
    float shfB0 = 1.0f, shfB1 = 0.0f, shfB2 = 0.0f, shfA1 = 0.0f, shfA2 = 0.0f;
    float hpB0  = 1.0f, hpB1  = 0.0f, hpB2  = 0.0f, hpA1  = 0.0f, hpA2  = 0.0f;

    std::array<float, 4> cleanHpStateL{ 0.0f }, cleanHpStateR{ 0.0f };
    std::array<float, 4> shelfStateL{ 0.0f },   shelfStateR{ 0.0f };
    std::array<float, 4> hpExcStateL{ 0.0f },   hpExcStateR{ 0.0f };
    float dcL = 0.0f, dcR = 0.0f, prevExcL = 0.0f, prevExcR = 0.0f;
    float dryHpState = 0.0f, envFast = 0.0f, envSlow = 0.0f;

    static inline float polyBlep(float p, float dt) noexcept
    {
        if (p < dt) { float t = p / dt; return t + t - t * t - 1.0f; }
        if (p > 1.0f - dt) { float t = (p - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    static inline float generatePolyBlepOsc(float phase, float dt, int wave) noexcept
    {
        if (wave == 0) return std::sin(phase * 6.28318530718f); // Sine
        if (wave == 1) { // Saw
            float naive = 2.0f * phase - 1.0f;
            return naive - polyBlep(phase, dt);
        }
        // Pulse波 (2: 50%, 3: 25%, 4: 12.5%)
        const float duty = (wave == 2) ? 0.5f : ((wave == 3) ? 0.25f : 0.125f);
        float naive = (phase < duty) ? 1.0f : -1.0f;
        naive += polyBlep(phase, dt);
        float pShift = phase - duty;
        if (pShift < 0.0f) pShift += 1.0f;
        naive -= polyBlep(pShift, dt);
        return naive - (2.0f * duty - 1.0f);
    }

    static inline float processBiquad(float in, std::array<float, 4>& s,
                                      float b0, float b1, float b2, float a1, float a2) noexcept
    {
        float out = b0 * in + b1 * s[0] + b2 * s[1] - a1 * s[2] - a2 * s[3];
        s[1] = s[0]; s[0] = in;
        s[3] = s[2]; s[2] = out;
        return out;
    }

    static float getBeatsPerCycle(int beatIdx) noexcept
    {
        switch (beatIdx) {
            case 0: return 0.015625f;    // 1/64
            case 1: return 0.03125f;     // 1/32
            case 2: return 0.04166667f;  // 1/16T
            case 3: return 0.0625f;      // 1/16
            case 4: return 0.08333333f;  // 1/8T
            case 5: return 0.125f;       // 1/8
            case 6: return 0.16666667f;  // 1/4T
            case 7: return 0.25f;        // 1/4
            case 8: return 0.5f;         // 1/2
            case 9: return 1.0f;         // 1/1
            default: return 0.0625f;
        }
    }

    void advanceStepIndex(int N) noexcept
    {
        if (N <= 1) { currentStepIndex = 0; return; }

        switch ((PatternMode)currentMode)
        {
            case PatternMode::Up:
            case PatternMode::ChiptuneCrash:
                currentStepIndex = stepCounter % N;
                break;
            case PatternMode::Down:
                currentStepIndex = (N - 1) - (stepCounter % N);
                break;
            case PatternMode::UpDown: {
                int P = 2 * N - 2;
                int m = stepCounter % P;
                currentStepIndex = (m < N) ? m : (2 * N - 2 - m);
                break;
            }
            case PatternMode::Random: {
                int nextIdx = currentStepIndex;
                while (nextIdx == currentStepIndex)
                    nextIdx = juce::Random::getSystemRandom().nextInt(N);
                currentStepIndex = nextIdx;
                break;
            }
            case PatternMode::Spiral: {
                int M = std::max(1, std::min(N, 3));
                int O = std::max(1, N / M);
                int c = stepCounter % M;
                int o = ((stepCounter / M) + stepCounter) % O;
                currentStepIndex = std::min(N - 1, c + M * o);
                break;
            }
            case PatternMode::Converge: {
                int m = stepCounter % N;
                currentStepIndex = (m % 2 == 0) ? (m / 2) : (N - 1 - (m - 1) / 2);
                break;
            }
            case PatternMode::Diverge: {
                int c = (N - 1) / 2;
                int m = stepCounter % N;
                currentStepIndex = (m % 2 == 0) ? (c - m / 2) : (c + 1 + (m - 1) / 2);
                currentStepIndex = std::clamp(currentStepIndex, 0, N - 1);
                break;
            }
            case PatternMode::RandomWalk: {
                static const int deltaOptions[4] = { -1, 1, -2, 2 };
                int d = deltaOptions[juce::Random::getSystemRandom().nextInt(4)];
                randomWalkState += d;
                if (randomWalkState < 0) randomWalkState = -randomWalkState;
                if (randomWalkState >= N) randomWalkState = 2 * (N - 1) - randomWalkState;
                currentStepIndex = std::clamp(randomWalkState, 0, N - 1);
                break;
            }
            default:
                currentStepIndex = stepCounter % N;
                break;
        }
    }

    void processStrum(float* outL, float* outR, int numSamples, int baseNote,
                      const ChordSnapshot& snap, const float* ampEnv, int stepLen) noexcept
    {
        const int strumDelaySamples = std::max(16, (int)(sampleRate * (0.005 + 0.035 * strumAmt)));
        const int voiceCount = std::min(snap.count, (int)strumVoices.size());

        if (stepSampleCounter >= stepLen) {
            stepSampleCounter = 0;
            for (int v = 0; v < voiceCount; ++v) {
                auto& sv = strumVoices[v];
                sv.active = true;
                sv.phase = 0.0f;
                sv.env = 1.0f;
                sv.delayLeft = v * strumDelaySamples;
                int noteMidi = baseNote + currentOctave + snap.intervals[v];
                float freq = (float)juce::MidiMessage::getMidiNoteInHertz(std::clamp(noteMidi, 0, 127));
                sv.inc = freq / static_cast<float>(sampleRate);
            }
        }

        const float decayFactor = std::exp(-1.0f / (static_cast<float>(stepLen) * 0.45f));

        for (int i = 0; i < numSamples; ++i) {
            float sumSigL = 0.0f, sumSigR = 0.0f;
            for (int v = 0; v < voiceCount; ++v) {
                auto& sv = strumVoices[v];
                if (!sv.active) continue;
                if (sv.delayLeft > 0) { sv.delayLeft--; continue; }

                float sample = generatePolyBlepOsc(sv.phase, sv.inc, currentWave);
                sv.phase += sv.inc;
                if (sv.phase >= 1.0f) sv.phase -= 1.0f;

                float sig = sample * sv.env;
                sv.env *= decayFactor;
                if (sv.env < 0.001f) sv.active = false;

                // Strum クレッシェンド / デクレッシェンド (最初から最後の弦まで対数dBで滑らかに変化)
                if (voiceCount > 1) {
                    float vNorm = static_cast<float>(v) / static_cast<float>(voiceCount - 1);
                    sig *= computeCrescGain(vNorm);
                }

                float pan = 0.5f + (v - voiceCount / 2.0f) * (0.5f / (float)voiceCount);
                sumSigL += sig * (1.0f - pan);
                sumSigR += sig * pan;
            }

            currentLevel = currentLevel * 0.999f + targetLevel * 0.001f;
            float masterAmp = (ampEnv != nullptr) ? ampEnv[i] : 1.0f;
            float gain = currentLevel * 0.55f * masterAmp;

            outL[i] += std::tanh(sumSigL * gain);
            outR[i] += std::tanh(sumSigR * gain);
            stepSampleCounter++;
        }
    }

    void updateCoefficients()
    {
        const float sr = static_cast<float>(sampleRate);

        // 1. Clean HPF: 3500 Hz, Q = 0.707
        {
            float w0 = 6.2831853f * 3500.0f / sr;
            float cosw = std::cos(w0);
            float alpha = std::sin(w0) / (2.0f * 0.7071f);
            float a0 = 1.0f + alpha;
            clnB0 = ((1.0f + cosw) / 2.0f) / a0;
            clnB1 = (-(1.0f + cosw)) / a0;
            clnB2 = ((1.0f + cosw) / 2.0f) / a0;
            clnA1 = (-2.0f * cosw) / a0;
            clnA2 = (1.0f - alpha) / a0;
        }
        // 2. Air High-Shelf: 11500 Hz, Q = 0.58, Boost = +8dB
        {
            float A = std::pow(10.0f, 8.0f / 40.0f);
            float w0 = 6.2831853f * 11500.0f / sr;
            float cosw = std::cos(w0);
            float sinw = std::sin(w0);
            float alpha = (sinw / 2.0f) * std::sqrt((A + 1.0f / A) * (1.0f / 0.58f - 1.0f) + 2.0f);
            float sqrtA2Alpha = 2.0f * std::sqrt(A) * alpha;
            float a0 = (A + 1.0f) + (A - 1.0f) * cosw + sqrtA2Alpha;
            shfB0 = (A * ((A + 1.0f) - (A - 1.0f) * cosw + sqrtA2Alpha)) / a0;
            shfB1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw)) / a0;
            shfB2 = (A * ((A + 1.0f) - (A - 1.0f) * cosw - sqrtA2Alpha)) / a0;
            shfA1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosw)) / a0;
            shfA2 = ((A + 1.0f) + (A - 1.0f) * cosw - sqrtA2Alpha) / a0;
        }
        // 3. Exciter HPF: 7500 Hz, Q = 0.707
        {
            float w0 = 6.2831853f * 7500.0f / sr;
            float cosw = std::cos(w0);
            float alpha = std::sin(w0) / (2.0f * 0.7071f);
            float a0 = 1.0f + alpha;
            hpB0 = ((1.0f + cosw) / 2.0f) / a0;
            hpB1 = (-(1.0f + cosw)) / a0;
            hpB2 = ((1.0f + cosw) / 2.0f) / a0;
            hpA1 = (-2.0f * cosw) / a0;
            hpA2 = (1.0f - alpha) / a0;
        }
    }
};

// ==============================================================================
// ColorIREngine Main Class
// ==============================================================================
class ColorIREngine
{
public:
    enum class LearnState { Idle, Learning, Active };

    ColorIREngine()
    {
        juce::AudioBuffer<float> emptyA(2, 256); emptyA.clear();
        juce::AudioBuffer<float> emptyB(2, 256); emptyB.clear();

        convEngineA.loadImpulseResponse(std::move(emptyA), 44100.0, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        convEngineB.loadImpulseResponse(std::move(emptyB), 44100.0, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);

        preFilterL1.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        preFilterL2.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        preFilterR1.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        preFilterR2.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        postFilterL.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        postFilterR.setType(juce::dsp::StateVariableTPTFilterType::highpass);
    }

    ~ColorIREngine() {
        irGenJobId++;
        threadPool.removeAllJobs(true, 1000);
    }

    void prepare(double sampleRate, int samplesPerBlock)
    {
        currentSampleRate = std::max(1.0, sampleRate);
        juce::dsp::ProcessSpec spec{ currentSampleRate, (juce::uint32)samplesPerBlock, 2 };
        convEngineA.prepare(spec); convEngineB.prepare(spec);
        preFilterL1.prepare(spec); preFilterL2.prepare(spec);
        preFilterR1.prepare(spec); preFilterR2.prepare(spec);
        postFilterL.prepare(spec); postFilterR.prepare(spec);
        ott.prepare(spec);
        soothe.prepare(sampleRate);
        sparkleArp.prepare(sampleRate);
        wetBufferA.setSize(2, samplesPerBlock);
        wetBufferB.setSize(2, samplesPerBlock);
        dryBuffer.setSize(2, samplesPerBlock);
    }

    LearnState getLearnState() const { return state.load(); }
    void setLearnState(LearnState newState) {
        if (newState == LearnState::Learning) { std::lock_guard<std::mutex> lock(chordMutex); learnedNotes.clear(); }
        state.store(newState);
    }

    void addNote(int note) {
        std::lock_guard<std::mutex> lock(chordMutex);
        if (learnedNotes.size() < 7 && std::find(learnedNotes.begin(), learnedNotes.end(), note) == learnedNotes.end()) learnedNotes.push_back(note);
    }

    juce::String getLearnedChordNames() const {
        std::lock_guard<std::mutex> lock(chordMutex);
        if (learnedNotes.empty()) return "NO CHORD";
        juce::StringArray names;
        for (int note : learnedNotes) names.add(juce::MidiMessage::getMidiNoteName(note, true, true, 4));
        return names.joinIntoString(", ");
    }

    std::vector<int> getLearnedNotes() const {
        std::lock_guard<std::mutex> lock(chordMutex);
        return learnedNotes;
    }

    void setLearnedNotes(const std::vector<int>& notes) {
        std::lock_guard<std::mutex> lock(chordMutex);
        learnedNotes = notes;
    }

    void finishLearningAndGenerate(float attackMs, float decayMs, int irType, bool isNonRealtime = false)
    {
        std::vector<int> currentNotes;
        {
            std::lock_guard<std::mutex> lock(chordMutex);
            if (learnedNotes.empty()) { state.store(LearnState::Idle); return; }
            currentNotes = learnedNotes;
        }

        std::sort(currentNotes.begin(), currentNotes.end());
        sparkleArp.updateChord(currentNotes);

        std::vector<int> optimizedNotes;
        int root = currentNotes[0];
        int shift = ((root % 12) + 60) - root;
        for (int note : currentNotes) {
            optimizedNotes.push_back(std::clamp(note + shift, 0, 127));
        }

        const int myJobId = ++irGenJobId;
        const double sr = currentSampleRate;

        const float tiltAmt = tiltParam.load();
        const float spreadAmt = spreadParam.load();
        const float waterAmt = waterParam.load();
        const float sizzleAmt = sizzleParam.load();
        const float metalAmt = metalParam.load();
        const float cleanUpAmt = cleanUpParam.load();

        auto generateJob = [this, optimizedNotes, attackMs, decayMs, irType, sr, myJobId,
                            tiltAmt, spreadAmt, waterAmt, sizzleAmt, metalAmt, cleanUpAmt]()
        {
            if (myJobId != irGenJobId.load()) return;
            juce::AudioBuffer<float> tempIR = buildImpulseResponseBuffer(
                optimizedNotes, attackMs, decayMs, irType, sr, myJobId,
                tiltAmt, spreadAmt, waterAmt, sizzleAmt, metalAmt, cleanUpAmt);

            if (myJobId != irGenJobId.load() || tempIR.getNumSamples() == 0) return;

            if (activeEngineIsA.load())
                convEngineB.loadImpulseResponse(std::move(tempIR), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
            else
                convEngineA.loadImpulseResponse(std::move(tempIR), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);

            triggerCrossfade();
            state.store(LearnState::Active);
        };

        if (isNonRealtime)
        {
            threadPool.removeAllJobs(true, 50);
            generateJob();
            if (activeEngineIsA.load()) {
                fadeVolA = 0.0f; fadeVolB = 1.0f;
                fadeTargetA = 0.0f; fadeTargetB = 1.0f;
                activeEngineIsA.store(false);
            } else {
                fadeVolA = 1.0f; fadeVolB = 0.0f;
                fadeTargetA = 1.0f; fadeTargetB = 0.0f;
                activeEngineIsA.store(true);
            }
        }
        else
        {
            threadPool.removeAllJobs(true, 10);
            threadPool.addJob(std::move(generateJob));
        }
    }

    void setToneShaping(float tilt, float spread) noexcept
    {
        tiltParam.store(juce::jlimit(-1.0f, 1.0f, tilt));
        spreadParam.store(juce::jlimit(0.0f, 2.0f, spread));
    }

    void setPhysicalAcoustics(float water, float sizzle, float metal, float cleanUp) noexcept
    {
        waterParam.store(juce::jlimit(0.0f, 1.0f, water));
        sizzleParam.store(juce::jlimit(0.0f, 1.0f, sizzle));
        metalParam.store(juce::jlimit(0.0f, 1.0f, metal));
        cleanUpParam.store(juce::jlimit(0.0f, 1.0f, cleanUp));
    }

    void setArpExtraControls(float strum, float flourish, bool tempoSync, int beatDiv) noexcept
    {
        sparkleArp.setExtraControls(strum, flourish, tempoSync, beatDiv);
    }

    void setSparkleCrescendo(float cresc, float range) noexcept
    {
        sparkleArp.setCrescendo(cresc, range);
    }

    void setBpm(double bpm) noexcept
    {
        sparkleArp.setBpm(bpm);
    }

    void setOttParameters(const OttMultiband::Params& p) { ott.setParameters(p); }

    void setSootheParameters(float depth, float selectivity, float sharpness, float focus) {
        soothe.setParameters(depth, selectivity, sharpness, focus);
    }

    void setArpParameters(int wave, int mode, float speedHz, int pitch, float level) {
        sparkleArp.setParameters(wave, mode, speedHz, pitch, level);
    }

    void setParameters(float preCutoffHz, float postCutoffHz, float mixVal, float irVolDb)
    {
        const float safePre = std::clamp(preCutoffHz, 20.0f, 2000.0f);
        preFilterL1.setCutoffFrequency(safePre); preFilterL2.setCutoffFrequency(safePre);
        preFilterR1.setCutoffFrequency(safePre); preFilterR2.setCutoffFrequency(safePre);
        preFilterL1.setResonance(0.7071f); preFilterL2.setResonance(0.7071f);
        preFilterR1.setResonance(0.7071f); preFilterR2.setResonance(0.7071f);

        const float safePost = std::clamp(postCutoffHz, 20.0f, 2000.0f);
        postFilterL.setCutoffFrequency(safePost); postFilterR.setCutoffFrequency(safePost);
        mix = std::clamp(mixVal, 0.0f, 1.0f);
        irVolumeLinear = juce::Decibels::decibelsToGain(irVolDb);
    }

    void processIR(juce::AudioBuffer<float>& buffer)
    {
        if (mix <= 0.001f || state.load() != LearnState::Active) return;

        const int numSamples = buffer.getNumSamples();
        if (wetBufferA.getNumSamples() < numSamples) {
            wetBufferA.setSize(2, numSamples, false, false, true);
            wetBufferB.setSize(2, numSamples, false, false, true);
            dryBuffer.setSize(2, numSamples, false, false, true);
        }

        auto* inL = buffer.getReadPointer(0);
        auto* inR = buffer.getReadPointer(1);
        auto* dryL = dryBuffer.getWritePointer(0);
        auto* dryR = dryBuffer.getWritePointer(1);
        auto* wAL = wetBufferA.getWritePointer(0);
        auto* wAR = wetBufferA.getWritePointer(1);

        // ★ 24dB/oct (4次) 急峻ハイパスを入力（DryおよびWet両方）に適用
        //   これにより、PreHPF を上げた際に元音の低域が確実に遮断され、
        //   Wobble 等の強烈な低音によるコード感のマスキングを完全解消！
        for (int i = 0; i < numSamples; ++i) {
            float sL = preFilterL1.processSample(0, inL[i]);
            sL = preFilterL2.processSample(0, sL);
            float sR = preFilterR1.processSample(1, inR[i]);
            sR = preFilterR2.processSample(1, sR);

            dryL[i] = sL;
            dryR[i] = sR;
            wAL[i] = sL;
            wAR[i] = sR;
        }

        for (int ch = 0; ch < 2; ++ch) wetBufferB.copyFrom(ch, 0, wetBufferA, ch, 0, numSamples);

        const bool needA = (fadeVolA > 1.0e-4f) || (fadeTargetA > 1.0e-4f);
        const bool needB = (fadeVolB > 1.0e-4f) || (fadeTargetB > 1.0e-4f);

        if (needA) {
            juce::dsp::AudioBlock<float> blockA(wetBufferA);
            juce::dsp::ProcessContextReplacing<float> contextA(blockA);
            convEngineA.process(contextA);
        }
        else {
            wetBufferA.clear();
        }

        if (needB) {
            juce::dsp::AudioBlock<float> blockB(wetBufferB);
            juce::dsp::ProcessContextReplacing<float> contextB(blockB);
            convEngineB.process(contextB);
        }
        else {
            wetBufferB.clear();
        }

        auto* outL = buffer.getWritePointer(0);
        auto* outR = buffer.getWritePointer(1);
        auto* wBL = wetBufferB.getReadPointer(0);
        auto* wBR = wetBufferB.getReadPointer(1);

        float fadeInc = 1.0f / static_cast<float>(currentSampleRate * 0.05);
        for (int i = 0; i < numSamples; ++i) {
            if (fadeVolA < fadeTargetA) fadeVolA = std::min(fadeVolA + fadeInc, fadeTargetA); else if (fadeVolA > fadeTargetA) fadeVolA = std::max(fadeVolA - fadeInc, fadeTargetA);
            if (fadeVolB < fadeTargetB) fadeVolB = std::min(fadeVolB + fadeInc, fadeTargetB); else if (fadeVolB > fadeTargetB) fadeVolB = std::max(fadeVolB - fadeInc, fadeTargetB);

            // ★ 和音共鳴の倍音ピークが潰れず鮮明に響くよう、適度なヘッドルームを確保しつつ
            //   コードの存在感を高めるソフトサチュレーション
            float rawL = (wAL[i] * fadeVolA + wBL[i] * fadeVolB) * 1.5f;
            float rawR = (wAR[i] * fadeVolA + wBR[i] * fadeVolB) * 1.5f;

            float currentWetL = std::tanh(rawL * 0.75f) * 1.33f;
            float currentWetR = std::tanh(rawR * 0.75f) * 1.33f;

            currentWetL = postFilterL.processSample(0, currentWetL);
            currentWetR = postFilterR.processSample(1, currentWetR);

            currentWetL *= irVolumeLinear;
            currentWetR *= irVolumeLinear;

            outL[i] = dryL[i] * (1.0f - mix) + currentWetL * mix;
            outR[i] = dryR[i] * (1.0f - mix) + currentWetR * mix;
        }
    }

    void processArp(juce::AudioBuffer<float>& masterBuffer, const std::vector<int>& activeNotes, const float* mainAmpEnvBuffer) {
        if (state.load() == LearnState::Active) sparkleArp.process(masterBuffer, activeNotes, mainAmpEnvBuffer);
    }

    void processDynamics(juce::AudioBuffer<float>& buffer, bool runOtt = true) {
        if (runOtt) ott.process(buffer);
        soothe.process(buffer);
    }

    const OttMultiband&    getOtt()    const noexcept { return ott; }
    const SootheResonance& getSoothe() const noexcept { return soothe; }

private:
    double currentSampleRate = 44100.0;
    std::atomic<LearnState> state{ LearnState::Idle };
    std::vector<int> learnedNotes;
    mutable std::mutex chordMutex;

    juce::dsp::Convolution convEngineA, convEngineB;
    juce::ThreadPool threadPool{ 1 };
    std::atomic<int> irGenJobId{ 0 };

    juce::AudioBuffer<float> wetBufferA, wetBufferB, dryBuffer;
    juce::dsp::StateVariableTPTFilter<float> preFilterL1, preFilterL2, preFilterR1, preFilterR2;
    juce::dsp::StateVariableTPTFilter<float> postFilterL, postFilterR;
    OttMultiband ott;
    SootheResonance soothe;
    SparkleArp sparkleArp;

    std::atomic<float> tiltParam{ 0.0f };
    std::atomic<float> spreadParam{ 1.0f };
    std::atomic<float> waterParam{ 0.0f };
    std::atomic<float> sizzleParam{ 0.0f };
    std::atomic<float> metalParam{ 0.0f };
    std::atomic<float> cleanUpParam{ 0.0f };

    std::atomic<bool> activeEngineIsA{ true };
    float fadeVolA = 1.0f, fadeVolB = 0.0f, fadeTargetA = 1.0f, fadeTargetB = 0.0f, mix = 0.0f;
    float irVolumeLinear = 1.0f;

    static inline float getPhaseOffset(size_t noteIndex, int channel, float spreadAmt)
    {
        const float spread = 0.07f * juce::jlimit(0.0f, 2.0f, spreadAmt);
        float base = static_cast<float>(noteIndex) * spread;
        return (channel == 0) ? base : (1.0f - base);
    }

    void triggerCrossfade() {
        if (activeEngineIsA.load()) { activeEngineIsA.store(false); fadeTargetA = 0.0f; fadeTargetB = 1.0f; }
        else { activeEngineIsA.store(true); fadeTargetA = 1.0f; fadeTargetB = 0.0f; }
    }

    // ==============================================================================
    // Comprehensive IR Builder with 21 Physical Acoustic Models & Parseval Hybrid Norm
    // ==============================================================================
    juce::AudioBuffer<float> buildImpulseResponseBuffer(
        const std::vector<int>& notes, float attackMs, float decayMs, int irType,
        double sr, int jobId, float tiltAmt, float spreadAmt,
        float waterAmt, float sizzleAmt, float metalAmt, float cleanUpAmt)
    {
        static constexpr float kAllModelTrims[21] = {
            0.75f, // 0: Saw Stack
            1.00f, // 1: PWM Shimmer
            0.55f, // 2: Warm FM Pad
            0.50f, // 3: Fifths & Octaves
            0.60f, // 4: Harmonic Series
            0.62f, // 5: Metallic Bar
            0.58f, // 6: Glass Shimmer
            0.60f, // 7: Ring Sparkle
            0.65f, // 8: Liquid Bubble
            0.68f, // 9: Slime Squelch
            0.55f, // 10: Crystal Prism
            0.58f, // 11: Metallic Ring
            0.62f, // 12: Vocal Mouth
            0.60f, // 13: Hyper Disperser
            0.52f, // 14: Space Reverb IR
            0.70f, // 15: Sub Resonator
            0.58f, // 16: Granular Cloud
            0.55f, // 17: Comb Multi-tap
            0.50f, // 18: Noise Shaper
            0.60f, // 19: Ether Breeze
            0.56f  // 20: Cyber Chime
        };

        const int safeModel = std::clamp(irType, 0, 20);
        float actualDecayMs = std::max(100.0f, decayMs);
        int numSamples = (int)(sr * (actualDecayMs + attackMs) / 1000.0);
        if (numSamples < 2048) numSamples = 2048;

        juce::AudioBuffer<float> tempIR(2, numSamples);
        tempIR.clear();

        const size_t noteCount = notes.size();
        if (noteCount == 0) return tempIR;

        std::vector<float> phases(noteCount, 0.0f), incs(noteCount, 0.0f);
        std::vector<float> noteWeights(noteCount, 1.0f);

        int rootMidi = notes[0];
        float totalWeight = 0.0f;
        for (size_t n = 0; n < noteCount; ++n) {
            float freq = (float)juce::MidiMessage::getMidiNoteInHertz(notes[n]);
            incs[n] = freq / static_cast<float>(sr);
            phases[n] = 0.0f;

            // Clutter Masking (CleanUp): Root, 5th, Octave 以外の濁り音をインテリジェントに抑制
            int semitonesFromRoot = std::abs(notes[n] - rootMidi) % 12;
            bool isConsonant = (semitonesFromRoot == 0 || semitonesFromRoot == 7 || semitonesFromRoot == 4 || semitonesFromRoot == 3);
            if (!isConsonant && cleanUpAmt > 0.01f) {
                noteWeights[n] = 1.0f - (cleanUpAmt * 0.65f);
            } else {
                noteWeights[n] = 1.0f;
            }
            totalWeight += noteWeights[n];
        }
        if (totalWeight < 1.0e-4f) totalWeight = 1.0f;
        float norm = 1.0f / totalWeight;

        float atkSamples = std::max(1.0f, (attackMs / 1000.0f) * static_cast<float>(sr));
        float decSamples = (actualDecayMs / 1000.0f) * static_cast<float>(sr);
        auto* outL = tempIR.getWritePointer(0);
        auto* outR = tempIR.getWritePointer(1);

        juce::Random randGen(12345);

        for (int i = 0; i < numSamples; ++i) {
            if ((i & 255) == 0 && jobId != irGenJobId.load())
                return juce::AudioBuffer<float>(); // キャンセル検知

            float timeRatio = static_cast<float>(i) / static_cast<float>(numSamples);
            float sampleL = 0.0f, sampleR = 0.0f;

            switch (safeModel)
            {
                case 0: // Sawtooth Stack
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);

                        float sawL = 2.0f * phL - 1.0f;
                        float sawR = 2.0f * phR - 1.0f;

                        float ph2L = phL * 2.0f; ph2L -= static_cast<int>(ph2L);
                        float ph2R = phR * 2.0f; ph2R -= static_cast<int>(ph2R);

                        float octSawL = (2.0f * ph2L - 1.0f) * 0.35f;
                        float octSawR = (2.0f * ph2R - 1.0f) * 0.35f;

                        sampleL += (sawL + octSawL) * noteWeights[n];
                        sampleR += (sawR + octSawR) * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.75f;
                    sampleR *= norm * 0.75f;
                    break;
                }
                case 1: // PWM Shimmer
                {
                    float duty = 0.5f - 0.2f * timeRatio;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);

                        float pwmL = (phL < duty) ? 1.0f : -1.0f;
                        float pwmR = (phR < duty) ? 1.0f : -1.0f;

                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;
                        float shimmerL = std::sin(pPiL * 5.0f) * 0.15f + std::sin(pPiL * 7.0f) * 0.10f + std::sin(pPiL * 9.0f) * 0.07f;
                        float shimmerR = std::sin(pPiR * 5.0f) * 0.15f + std::sin(pPiR * 7.0f) * 0.10f + std::sin(pPiR * 9.0f) * 0.07f;

                        float shimmerMix = 0.3f + 0.5f * timeRatio;

                        sampleL += (pwmL * (1.0f - shimmerMix) + shimmerL * shimmerMix) * noteWeights[n];
                        sampleR += (pwmR * (1.0f - shimmerMix) + shimmerR * shimmerMix) * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm;
                    sampleR *= norm;
                    break;
                }
                case 2: // Warm FM Pad
                {
                    float modDepth = 1.5f * (1.0f - timeRatio * 0.7f);
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float valL = std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.50f + std::sin(pPiL * 3.0f) * 0.30f + std::sin(pPiL * 4.0f) * 0.20f + std::sin(pPiL * 6.0f) * 0.10f;
                        float valR = std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.50f + std::sin(pPiR * 3.0f) * 0.30f + std::sin(pPiR * 4.0f) * 0.20f + std::sin(pPiR * 6.0f) * 0.10f;

                        float fmL = std::sin(pPiL + modDepth * std::sin(pPiL * 2.0f));
                        float fmR = std::sin(pPiR + modDepth * std::sin(pPiR * 2.0f));

                        sampleL += (valL * 0.7f + fmL * 0.3f) * noteWeights[n];
                        sampleR += (valR * 0.7f + fmR * 0.3f) * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 3: // Fifths & Octaves
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float baseL = std::sin(pPiL);
                        float baseR = std::sin(pPiR);

                        float fifth_phL = phL * 1.5f; fifth_phL -= static_cast<int>(fifth_phL);
                        float fifth_phR = phR * 1.5f; fifth_phR -= static_cast<int>(fifth_phR);
                        float fifthL = std::sin(fifth_phL * juce::MathConstants<float>::twoPi) * 0.45f;
                        float fifthR = std::sin(fifth_phR * juce::MathConstants<float>::twoPi) * 0.45f;

                        float oct_phL = phL * 2.0f; oct_phL -= static_cast<int>(oct_phL);
                        float oct_phR = phR * 2.0f; oct_phR -= static_cast<int>(oct_phR);
                        float octL = std::sin(oct_phL * juce::MathConstants<float>::twoPi) * 0.35f;
                        float octR = std::sin(oct_phR * juce::MathConstants<float>::twoPi) * 0.35f;

                        float shimmerAmt = std::min(1.0f, timeRatio * 2.5f);
                        float shimL = std::sin(pPiL * 4.0f) * 0.20f * shimmerAmt;
                        float shimR = std::sin(pPiR * 4.0f) * 0.20f * shimmerAmt;

                        sampleL += (baseL + fifthL + octL + shimL) * noteWeights[n];
                        sampleR += (baseR + fifthR + octR + shimR) * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.5f;
                    sampleR *= norm * 0.5f;
                    break;
                }
                case 4: // Harmonic Series
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float valL = 0.0f, valR = 0.0f;
                        for (int h = 1; h <= 8; ++h) {
                            float hf = static_cast<float>(h);
                            float harmonicDecay = std::exp(-(hf * hf) * timeRatio * 3.0f);
                            float amplitude = 1.0f / hf * harmonicDecay;
                            valL += std::sin(pPiL * hf) * amplitude;
                            valR += std::sin(pPiR * hf) * amplitude;
                        }

                        sampleL += valL * noteWeights[n];
                        sampleR += valR * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                    break;
                }
                case 5: // Metallic Bar
                {
                    static const float barModes[6] = { 1.0f, 2.756f, 5.404f, 8.933f, 13.34f, 18.64f };
                    static const float barAmps[6]  = { 1.0f, 0.62f,  0.40f,  0.26f,  0.16f,  0.10f  };
                    const float metalScale = 1.0f + metalAmt * 1.5f;

                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float vL = 0.0f, vR = 0.0f;
                        for (int m = 0; m < 6; ++m) {
                            const float md = std::exp(-timeRatio * (1.2f + (float)m * 2.4f));
                            const float a = barAmps[m] * md * ((m > 0) ? metalScale : 1.0f);
                            vL += std::sin(pPiL * barModes[m]) * a;
                            vR += std::sin(pPiR * barModes[m]) * a;
                        }
                        sampleL += vL * noteWeights[n];
                        sampleR += vR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.62f;
                    sampleR *= norm * 0.62f;
                    break;
                }
                case 6: // Glass Shimmer
                {
                    const float sizzleBoost = 1.0f + sizzleAmt * 1.8f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        const float baseAmp = std::exp(-timeRatio * 5.0f);
                        const float riseAmp = (1.0f - std::exp(-timeRatio * 6.0f)) * std::exp(-timeRatio * 1.4f);

                        float vL = std::sin(pPiL) * baseAmp;
                        float vR = std::sin(pPiR) * baseAmp;

                        vL += (std::sin(pPiL * 2.0f) * 0.55f
                             + std::sin(pPiL * 3.0f) * 0.34f
                             + std::sin(pPiL * 4.0f) * 0.42f
                             + std::sin(pPiL * 6.0f) * 0.22f
                             + std::sin(pPiL * 8.0f) * 0.16f * sizzleBoost) * riseAmp;
                        vR += (std::sin(pPiR * 2.0f) * 0.55f
                             + std::sin(pPiR * 3.0f) * 0.34f
                             + std::sin(pPiR * 4.0f) * 0.42f
                             + std::sin(pPiR * 6.0f) * 0.22f
                             + std::sin(pPiR * 8.0f) * 0.16f * sizzleBoost) * riseAmp;

                        sampleL += vL * noteWeights[n];
                        sampleR += vR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 7: // Ring Sparkle
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        const float carL = std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.5f;
                        const float carR = std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.5f;
                        const float modL = std::sin(pPiL * (3.7f + metalAmt * 1.5f));
                        const float modR = std::sin(pPiR * (3.7f + metalAmt * 1.5f));

                        const float ringAmt = std::min(1.0f, timeRatio * 3.0f) * std::exp(-timeRatio * 2.0f);
                        const float dryAmt = std::exp(-timeRatio * 4.0f);

                        sampleL += (carL * dryAmt + (carL * modL) * ringAmt * 1.3f) * noteWeights[n];
                        sampleR += (carR * dryAmt + (carR * modR) * ringAmt * 1.3f) * noteWeights[n];

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                    break;
                }
                case 8: // Liquid Bubble (気泡・液体ランダムポッピング変調)
                {
                    float bubbleSpeed = 40.0f + waterAmt * 60.0f;
                    float bubbleDepth = 0.08f + waterAmt * 0.25f;
                    float popPhase = std::fmod(static_cast<float>(i) * (bubbleSpeed / static_cast<float>(sr)), 1.0f);
                    float popEnv = (popPhase < 0.2f) ? (popPhase * 5.0f) : std::exp(-(popPhase - 0.2f) * 8.0f);

                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = (phL + popEnv * bubbleDepth * ((n % 2 == 0) ? 1.0f : -1.0f)) * juce::MathConstants<float>::twoPi;
                        float pPiR = (phR + popEnv * bubbleDepth * ((n % 2 == 1) ? 1.0f : -1.0f)) * juce::MathConstants<float>::twoPi;

                        float sL = std::sin(pPiL) + std::sin(pPiL * 2.5f) * 0.4f * popEnv;
                        float sR = std::sin(pPiR) + std::sin(pPiR * 2.5f) * 0.4f * popEnv;

                        sampleL += sL * noteWeights[n];
                        sampleR += sR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.65f;
                    sampleR *= norm * 0.65f;
                    break;
                }
                case 9: // Slime Squelch (粘性流体・下方フォルマントスウィープ)
                {
                    float sweep = std::exp(-timeRatio * (3.5f + waterAmt * 4.0f));
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float f1L = std::sin(pPiL * (1.0f + sweep * 2.0f));
                        float f1R = std::sin(pPiR * (1.0f + sweep * 2.0f));
                        float f2L = std::sin(pPiL * (2.2f + sweep * 3.5f)) * 0.6f;
                        float f2R = std::sin(pPiR * (2.2f + sweep * 3.5f)) * 0.6f;

                        sampleL += (f1L + f2L) * noteWeights[n];
                        sampleR += (f1R + f2R) * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.68f;
                    sampleR *= norm * 0.68f;
                    break;
                }
                case 10: // Crystal Prism (プリズム分散・超高域ガラス反射)
                {
                    static const float prismRatios[5] = { 1.0f, 3.14f, 5.82f, 8.41f, 11.75f };
                    float sizzleMul = 1.0f + sizzleAmt * 2.0f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float vL = 0.0f, vR = 0.0f;
                        for (int k = 0; k < 5; ++k) {
                            float amp = (1.0f / (1.0f + k * 0.8f)) * std::exp(-timeRatio * (1.5f + k * 1.8f));
                            if (k >= 2) amp *= sizzleMul;
                            vL += std::sin(pPiL * prismRatios[k]) * amp;
                            vR += std::sin(pPiR * prismRatios[k]) * amp;
                        }
                        sampleL += vL * noteWeights[n];
                        sampleR += vR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 11: // Metallic Ring (ベッセル関数モード比ベル共振)
                {
                    static const float bellModes[6] = { 1.0f, 1.593f, 2.135f, 2.917f, 3.598f, 4.25f };
                    float mDepth = 1.0f + metalAmt * 1.6f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float vL = 0.0f, vR = 0.0f;
                        for (int m = 0; m < 6; ++m) {
                            float dec = std::exp(-timeRatio * (1.0f + (float)m * 2.0f));
                            float amp = (m == 0 ? 1.0f : (0.5f / (float)m)) * dec * (m > 0 ? mDepth : 1.0f);
                            vL += std::sin(pPiL * bellModes[m]) * amp;
                            vR += std::sin(pPiR * bellModes[m]) * amp;
                        }
                        sampleL += vL * noteWeights[n];
                        sampleR += vR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 12: // Vocal Mouth (母音フォルマントモーフィング A-E-O)
                {
                    float morph = std::fmod(timeRatio * 3.0f, 1.0f);
                    float f1Mul = 1.8f + 1.2f * std::sin(morph * juce::MathConstants<float>::twoPi);
                    float f2Mul = 3.5f + 1.5f * std::cos(morph * juce::MathConstants<float>::twoPi);
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float sL = std::sin(pPiL) + std::sin(pPiL * f1Mul) * 0.7f + std::sin(pPiL * f2Mul) * 0.4f;
                        float sR = std::sin(pPiR) + std::sin(pPiR * f1Mul) * 0.7f + std::sin(pPiR * f2Mul) * 0.4f;

                        sampleL += sL * noteWeights[n];
                        sampleR += sR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.62f;
                    sampleR *= norm * 0.62f;
                    break;
                }
                case 13: // Hyper Disperser (チャープ分散群遅延)
                {
                    float chirp = 1.0f + (1.0f - timeRatio) * (1.0f - timeRatio) * 4.0f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * chirp * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * chirp * juce::MathConstants<float>::twoPi;

                        sampleL += std::sin(pPiL) * noteWeights[n];
                        sampleR += std::sin(pPiR) * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.60f;
                    sampleR *= norm * 0.60f;
                    break;
                }
                case 14: // Space Reverb IR (高密度空間ディフュージョン)
                {
                    float decayEnv = std::exp(-timeRatio * 2.8f);
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float sL = std::sin(pPiL) + std::sin(pPiL * 1.5f) * 0.4f + std::sin(pPiL * 2.01f) * 0.3f;
                        float sR = std::sin(pPiR) + std::sin(pPiR * 1.51f) * 0.4f + std::sin(pPiR * 1.99f) * 0.3f;

                        sampleL += sL * decayEnv * noteWeights[n];
                        sampleR += sR * decayEnv * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.52f;
                    sampleR *= norm * 0.52f;
                    break;
                }
                case 15: // Sub Resonator (サブオクターブ調波・ウォーム共振)
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float subPhL = phL * 0.5f; subPhL -= static_cast<int>(subPhL);
                        float subPhR = phR * 0.5f; subPhR -= static_cast<int>(subPhR);
                        float subL = std::sin(subPhL * juce::MathConstants<float>::twoPi) * 0.8f;
                        float subR = std::sin(subPhR * juce::MathConstants<float>::twoPi) * 0.8f;

                        float fundamentalL = std::sin(pPiL);
                        float fundamentalR = std::sin(pPiR);

                        sampleL += (subL + fundamentalL) * noteWeights[n];
                        sampleR += (subR + fundamentalR) * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.70f;
                    sampleR *= norm * 0.70f;
                    break;
                }
                case 16: // Granular Cloud (微小粒子グレイン群・ランダムジッター)
                {
                    float jitterL = (randGen.nextFloat() - 0.5f) * 0.15f;
                    float jitterR = (randGen.nextFloat() - 0.5f) * 0.15f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n] + jitterL; phL -= static_cast<int>(phL);
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt) + jitterR; phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        sampleL += (std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.4f) * noteWeights[n];
                        sampleR += (std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.4f) * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 17: // Comb Multi-tap (分数遅延コムフィルタ列)
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float cL = std::sin(pPiL) + std::sin(pPiL * 1.333f) * 0.45f + std::sin(pPiL * 1.666f) * 0.35f;
                        float cR = std::sin(pPiR) + std::sin(pPiR * 1.333f) * 0.45f + std::sin(pPiR * 1.666f) * 0.35f;

                        sampleL += cL * noteWeights[n];
                        sampleR += cR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 18: // Noise Shaper (レゾナントカラーノイズ)
                {
                    float noiseL = randGen.nextFloat() * 2.0f - 1.0f;
                    float noiseR = randGen.nextFloat() * 2.0f - 1.0f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float sL = std::sin(pPiL) * (1.0f + noiseL * 0.35f);
                        float sR = std::sin(pPiR) * (1.0f + noiseR * 0.35f);

                        sampleL += sL * noteWeights[n];
                        sampleR += sR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.50f;
                    sampleR *= norm * 0.50f;
                    break;
                }
                case 19: // Ether Breeze (低速回転フェーズ・アンビエンス)
                {
                    float breezePhase = std::sin(timeRatio * juce::MathConstants<float>::twoPi * 1.5f);
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n] + breezePhase * 0.05f; phL -= static_cast<int>(phL);
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt) - breezePhase * 0.05f; phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        sampleL += (std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.5f) * noteWeights[n];
                        sampleR += (std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.5f) * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.60f;
                    sampleR *= norm * 0.60f;
                    break;
                }
                case 20: // Cyber Chime (FM比 1:3.56 未来派デジタルベル)
                {
                    float chimeDecay = std::exp(-timeRatio * 4.0f);
                    for (size_t n = 0; n < noteCount; ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float modL = std::sin(pPiL * 3.56f) * chimeDecay * 1.8f;
                        float modR = std::sin(pPiR * 3.56f) * chimeDecay * 1.8f;

                        float cL = std::sin(pPiL + modL);
                        float cR = std::sin(pPiR + modR);

                        sampleL += cL * noteWeights[n];
                        sampleR += cR * noteWeights[n];
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.56f;
                    sampleR *= norm * 0.56f;
                    break;
                }
            }

            // ★ 全モデル普遍適用: WATER (流体バブル揺らぎ・液体ドップラー変調)
            if (waterAmt > 0.001f)
            {
                float bubbleSpeed = 25.0f + waterAmt * 50.0f;
                float popPhase = std::fmod(static_cast<float>(i) * (bubbleSpeed / static_cast<float>(sr)), 1.0f);
                float popEnv = (popPhase < 0.2f) ? (popPhase * 5.0f) : std::exp(-(popPhase - 0.2f) * 7.0f);
                float waterMod = std::sin(timeRatio * 40.0f * juce::MathConstants<float>::twoPi + popEnv * 2.5f);
                sampleL *= (1.0f + waterAmt * 0.38f * waterMod * popEnv);
                sampleR *= (1.0f + waterAmt * 0.38f * -waterMod * popEnv);
            }

            // ★ 全モデル普遍適用: METAL (非整数倍音・平板ベルリング共振)
            if (metalAmt > 0.001f && noteCount > 0)
            {
                float metalDecay = std::exp(-timeRatio * (2.2f + (1.0f - metalAmt) * 2.8f));
                float rootInc = incs[0];
                float mSin1 = std::sin(static_cast<float>(i) * (rootInc * 1.4142f) * juce::MathConstants<float>::twoPi);
                float mSin2 = std::sin(static_cast<float>(i) * (rootInc * 2.7320f) * juce::MathConstants<float>::twoPi);
                float mMod = (mSin1 * 0.6f + mSin2 * 0.4f) * metalDecay * metalAmt * 0.50f;
                sampleL += sampleL * mMod;
                sampleR += sampleR * ((mSin1 * 0.4f + mSin2 * 0.6f) * metalDecay * metalAmt * 0.50f);
            }

            float clippedL = std::tanh(sampleL * 4.0f);
            float clippedR = std::tanh(sampleR * 4.0f);

            float atkFade = (i < (int)atkSamples) ? (static_cast<float>(i) / atkSamples) : 1.0f;
            float baseDec = std::max(0.0f, 1.0f - (static_cast<float>(i - (int)atkSamples) / decSamples));
            float decFade = (i < (int)atkSamples) ? 1.0f : ((baseDec * baseDec) * (baseDec * baseDec));

            outL[i] = clippedL * atkFade * decFade * 0.025f;
            outR[i] = clippedR * atkFade * decFade * 0.025f;
        }

        // TILT シェルビングイコライザー
        if (std::abs(tiltAmt) > 0.01f)
        {
            const float cutoffHz = 900.0f;
            const float a = std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / (float)sr);
            float lpL = 0.0f, lpR = 0.0f;
            const float t = juce::jlimit(-1.0f, 1.0f, tiltAmt);
            const float hiGain = 1.0f + juce::jmax(0.0f, t) * 2.2f;
            const float loGain = 1.0f + juce::jmax(0.0f, -t) * 1.6f;
            const float hiCut  = 1.0f - juce::jmax(0.0f, -t) * 0.55f;
            const float loCut  = 1.0f - juce::jmax(0.0f, t) * 0.45f;

            for (int i = 0; i < numSamples; ++i)
            {
                lpL = a * lpL + (1.0f - a) * outL[i];
                lpR = a * lpR + (1.0f - a) * outR[i];
                const float hiL = outL[i] - lpL;
                const float hiR = outR[i] - lpR;
                outL[i] = lpL * loGain * loCut + hiL * hiGain * hiCut;
                outR[i] = lpR * loGain * loCut + hiR * hiGain * hiCut;
            }
        }

        // ★ 全モデル普遍適用: CLEAN UP (低中域 220Hz 濁り除去ディップフィルター)
        if (cleanUpAmt > 0.001f)
        {
            const float f0 = 220.0f;
            const float Q = 1.2f;
            const float w0 = 2.0f * juce::MathConstants<float>::pi * f0 / static_cast<float>(sr);
            const float alpha = std::sin(w0) / (2.0f * Q);
            const float A = std::pow(10.0f, (-12.0f * cleanUpAmt) / 40.0f); // 最大 -12dB ディップ

            const float b0 = 1.0f + alpha * A;
            const float b1 = -2.0f * std::cos(w0);
            const float b2 = 1.0f - alpha * A;
            const float a0 = 1.0f + alpha / A;
            const float a1 = -2.0f * std::cos(w0);
            const float a2 = 1.0f - alpha / A;

            const float invA0 = 1.0f / a0;
            const float nb0 = b0 * invA0, nb1 = b1 * invA0, nb2 = b2 * invA0;
            const float na1 = a1 * invA0, na2 = a2 * invA0;

            float d1L = 0.0f, d2L = 0.0f, d1R = 0.0f, d2R = 0.0f;
            for (int i = 0; i < numSamples; ++i)
            {
                float inL = outL[i];
                float outValL = nb0 * inL + d1L;
                d1L = nb1 * inL - na1 * outValL + d2L;
                d2L = nb2 * inL - na2 * outValL;
                outL[i] = outValL;

                float inR = outR[i];
                float outValR = nb0 * inR + d1R;
                d1R = nb1 * inR - na1 * outValR + d2R;
                d2R = nb2 * inR - na2 * outValR;
                outR[i] = outValR;
            }
        }

        // ★ 全モデル普遍適用: SIZZLE (超高域 7kHz+ エアー倍音ブースト・シェルビング)
        if (sizzleAmt > 0.001f)
        {
            const float airCutoff = 7000.0f;
            const float aAir = std::exp(-2.0f * juce::MathConstants<float>::pi * airCutoff / static_cast<float>(sr));
            float lpAirL = 0.0f, lpAirR = 0.0f;
            const float sizzleBoost = 1.0f + sizzleAmt * 3.5f;

            for (int i = 0; i < numSamples; ++i)
            {
                lpAirL = aAir * lpAirL + (1.0f - aAir) * outL[i];
                lpAirR = aAir * lpAirR + (1.0f - aAir) * outR[i];
                const float hiAirL = outL[i] - lpAirL;
                const float hiAirR = outR[i] - lpAirR;
                outL[i] = lpAirL + hiAirL * sizzleBoost;
                outR[i] = lpAirR + hiAirR * sizzleBoost;
            }
        }

        // Parseval ハイブリッド正規化 & モデル別トリム
        float sumSqL = 0.0f, sumSqR = 0.0f;
        float peakVal = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            float aL = std::abs(outL[i]);
            float aR = std::abs(outR[i]);
            sumSqL += outL[i] * outL[i];
            sumSqR += outR[i] * outR[i];
            if (aL > peakVal) peakVal = aL;
            if (aR > peakVal) peakVal = aR;
        }

        float rms = std::sqrt(std::max(sumSqL, sumSqR) / static_cast<float>(numSamples));
        if (rms > 1.0e-5f) {
            const float kTargetRms = 0.045f * kAllModelTrims[safeModel];
            float scale = kTargetRms / rms;
            if (peakVal * scale > 0.95f) {
                scale = 0.95f / peakVal;
            }
            for (int i = 0; i < numSamples; ++i) {
                outL[i] *= scale;
                outR[i] *= scale;
            }
        }

        return tempIR;
    }
};