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
// SparkleArp (Chiptune Layering & SSAE Hybrid Engine - Ver 2.8 Phase 2)
// ==============================================================================
class SparkleArp
{
public:
    // ★ Phase 2: UI (Panels.cpp) / APVTS (PluginProcessor.cpp) の選択肢順と完全一致化
    enum class PatternMode {
        Up = 0,
        Down = 1,
        UpDown = 2,
        Random = 3,
        Spiral = 4,
        Converge = 5,
        Diverge = 6,
        RandomWalk = 7,
        Strum = 8,
        Flourish = 9
    };

    SparkleArp() = default;

    void prepare(double sr)
    {
        sampleRate = std::max(1000.0, sr);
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
        lastBaseNote = 60;

        for (auto& s : cleanHpStateL) s = 0.0f;
        for (auto& s : cleanHpStateR) s = 0.0f;
        for (auto& s : shelfStateL) s = 0.0f;
        for (auto& s : shelfStateR) s = 0.0f;
        for (auto& s : hpExcStateL) s = 0.0f;
        for (auto& s : hpExcStateR) s = 0.0f;
        dcL = 0.0f; dcR = 0.0f; prevExcL = 0.0f; prevExcR = 0.0f;
        envFast = 0.0f; envSlow = 0.0f; dryHpState = 0.0f;

        for (auto& v : strumVoices) {
            v.active = false;
            v.attackPhase = 1.0f;
        }
    }

    // 既存互換シグネチャ (-2 Oct .. +4 Oct: octIdx 0..6, default 4 = +2 Oct)
    void setParameters(int wave, int mode, float speedHz, int octIdx, float level) noexcept
    {
        currentWave = std::clamp(wave, 0, 4);
        currentMode = std::clamp(mode, 0, 9);
        currentOctave = (octIdx - 2) * 12;
        targetLevel = std::isfinite(level) ? std::max(0.0f, level) : 0.0f;
        speedHz_ = std::isfinite(speedHz) ? std::max(0.5f, speedHz) : 20.0f;
        samplesPerStep = std::max(16, (int)(sampleRate / std::max(0.5, static_cast<double>(speedHz_))));
    }

    // 新規追加表現力コントロール
    void setExtraControls(float strum, float flourish, bool sync, int beat) noexcept
    {
        strumAmt = std::isfinite(strum) ? std::clamp(strum, 0.0f, 1.0f) : 0.0f;
        flourishAmt = std::isfinite(flourish) ? std::clamp(flourish, 0.0f, 1.0f) : 0.0f;
        isSync = sync;
        currentBeatIdx = std::clamp(beat, 0, 8); // ★ APVTS / UI の 9 項目 (0..8) と一致
    }

    // クレッシェンド / デクレッシェンド & ダイナミックレンジ幅
    void setCrescendo(float cresc, float range) noexcept
    {
        crescAmt = std::isfinite(cresc) ? std::clamp(cresc, -1.0f, 1.0f) : 0.0f;
        rangeAmt = std::isfinite(range) ? std::clamp(range, 0.0f, 1.0f) : 0.5f;
    }

    int getCycleSteps(int patternMode, int noteCount) const noexcept
    {
        int N = std::max(1, noteCount);
        switch (static_cast<PatternMode>(patternMode))
        {
            case PatternMode::Up:
            case PatternMode::Down:
            case PatternMode::Flourish:
                return std::max(2, N);
            case PatternMode::UpDown:
                return std::max(2, 2 * N - 2);
            case PatternMode::Spiral:
            case PatternMode::Converge:
            case PatternMode::Diverge:
            case PatternMode::RandomWalk:
            case PatternMode::Random:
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
            float startDb = -maxDbRange * crescAmt;
            float endDb   = 6.0f * crescAmt * rangeAmt;
            dbGain = startDb * (1.0f - p) + endDb * p;
        }
        else
        {
            float absC = -crescAmt;
            float startDb = 6.0f * absC * rangeAmt;
            float endDb   = -maxDbRange * absC;
            dbGain = startDb * (1.0f - p) + endDb * p;
        }
        return std::clamp(std::pow(10.0f, dbGain / 20.0f), 0.001f, 2.5f);
    }

    // ノートオン時のクリーンリセット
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
            sv.attackPhase = 0.0f;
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
        const bool isNotesActive = (!activeNotes.empty() && targetLevel > 0.001f);
        if (!wasActive && isNotesActive)
        {
            resetOnNoteOn();
        }
        wasActive = isNotesActive;

        // ★ Phase 2: ノートオフ時の即時ゼロ切断クリックを防止（5ms で滑らかに減衰して停止）
        if (!isNotesActive && currentLevel <= 1.0e-4f)
        {
            currentLevel = 0.0f;
            return;
        }
        if (isNotesActive)
            lastBaseNote = activeNotes.back();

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

        const int baseNote = lastBaseNote;
        const int numSamples = buffer.getNumSamples();
        if (buffer.getNumChannels() <= 0 || numSamples <= 0) return;
        auto* outL = buffer.getWritePointer(0);
        auto* outR = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : outL;
        const float effTargetLevel = isNotesActive ? targetLevel : 0.0f;

        // Strum モード専用処理
        if (currentMode == (int)PatternMode::Strum) {
            processStrum(outL, outR, numSamples, baseNote, snap, mainAmpEnvBuffer, stepLen, effTargetLevel);
            return;
        }

        const float sr = static_cast<float>(sampleRate);
        const bool isFlourishMode = (currentMode == (int)PatternMode::Flourish);
        const bool isCrash = isFlourishMode || (speedHz_ >= 30.0f && !isSync);
        const float alphaPitch = std::exp(-1.0f / (0.012f * sr)); // 12ms ピッチ減衰
        const float alphaDecay = std::exp(-1.0f / (0.028f * sr)); // 28ms Snap エンベロープ
        const float attackStep = 1.0f / std::max(1.0f, 0.0008f * sr); // 0.8ms アタック
        const float levelAlpha = isNotesActive
            ? std::exp(-1.0f / std::max(1.0f, 0.010f * sr))
            : std::exp(-1.0f / std::max(1.0f, 0.005f * sr)); // ノートオフ時は 5ms クリックレスフェードアウト

        const float alphaFast = 1.0f - std::exp(-1.0f / (0.0015f * sr));
        const float alphaSlow = 1.0f - std::exp(-1.0f / (0.0450f * sr));
        const float dryHpCoeff = std::exp(-6.2831853f * std::min(4500.0f, sr * 0.42f) / sr);
        // ★ Phase 2: 線形近似による SR 依存＆低 SR 発散バグを正確な exp 係数へ修正
        const float dcCoeff = std::exp(-6.2831853f * std::min(5500.0f, sr * 0.42f) / sr);

        for (int i = 0; i < numSamples; ++i)
        {
            if (stepSampleCounter >= stepLen)
            {
                stepSampleCounter = 0;
                stepElapsedSamples = 0;
                stepCounter++;
                advanceStepIndex(snap.count);
                currentSnapEnv = 0.0f;
                const float effFlourish = isFlourishMode ? std::max(0.35f, flourishAmt) : flourishAmt;
                pitchFlourishSemi = (effFlourish > 0.01f) ? (12.0f * effFlourish) : 0.0f;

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

            // 独立 Snap エンベロープ
            if (isCrash) {
                float atkS = std::max(1.0f, std::min(48.0f, (float)stepLen * 0.05f));
                float gateS = (float)stepLen * 0.92f;
                if (stepElapsedSamples < (int)atkS) currentSnapEnv = (float)stepElapsedSamples / atkS;
                else if (stepElapsedSamples < (int)gateS) currentSnapEnv = 1.0f;
                else {
                    float relFrac = (float)(stepElapsedSamples - (int)gateS) / std::max(1.0f, (float)(stepLen - (int)gateS));
                    currentSnapEnv = 0.5f * (1.0f + std::cos(juce::MathConstants<float>::pi * relFrac));
                }
            } else {
                if (stepElapsedSamples < (int)(0.0008f * sr)) {
                    currentSnapEnv = std::min(1.0f, currentSnapEnv + attackStep);
                } else {
                    currentSnapEnv *= alphaDecay;
                }
            }

            // クリック防止フェード
            float gate = 1.0f;
            int samplesLeft = stepLen - stepSampleCounter;
            if (samplesLeft < 32) gate = static_cast<float>(samplesLeft) / 32.0f;

            currentLevel = currentLevel * levelAlpha + effTargetLevel * (1.0f - levelAlpha);
            if (currentLevel < 1.0e-6f) currentLevel = 0.0f;
            float mainEnv = (mainAmpEnvBuffer != nullptr) ? mainAmpEnvBuffer[i] : 1.0f;

            // クレッシェンド / デクレッシェンド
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
            if (!std::isfinite(dryHpState) || std::abs(dryHpState) < 1.0e-15f) dryHpState = 0.0f;
            float dryHigh = monoClean - dryHpState;
            float absHigh = std::abs(dryHigh);
            envFast += (absHigh - envFast) * alphaFast;
            envSlow += (absHigh - envSlow) * alphaSlow;
            float deltaEnv = std::max(0.0f, envFast - 1.30f * envSlow);
            float transSnap = dryHigh * std::min(2.5f, deltaEnv * 3.5f) * 0.45f;

            // SSAE: Left (11.5kHz High-Shelf + 7.5kHz 多項式エキサイター)
            float yShelfL = processBiquad(cleanL, shelfStateL, shfB0, shfB1, shfB2, shfA1, shfA2);
            float yHpL    = processBiquad(yShelfL, hpExcStateL, hpB0, hpB1, hpB2, hpA1, hpA2);
            float driveL  = juce::jlimit(-2.0f, 2.0f, yHpL * 1.6f);
            float satL    = driveL + 0.42f * (driveL * driveL) - 0.14f * (driveL * driveL * driveL);
            float rawExcL = satL - driveL;
            dcL = rawExcL - prevExcL + dcCoeff * dcL;
            if (!std::isfinite(dcL) || std::abs(dcL) < 1.0e-15f) dcL = 0.0f;
            prevExcL = rawExcL;
            float sparkOutL = yShelfL + dcL * 0.60f + transSnap;

            // SSAE: Right
            float yShelfR = processBiquad(cleanR, shelfStateR, shfB0, shfB1, shfB2, shfA1, shfA2);
            float yHpR    = processBiquad(yShelfR, hpExcStateR, hpB0, hpB1, hpB2, hpA1, hpA2);
            float driveR  = juce::jlimit(-2.0f, 2.0f, yHpR * 1.6f);
            float satR    = driveR + 0.42f * (driveR * driveR) - 0.14f * (driveR * driveR * driveR);
            float rawExcR = satR - driveR;
            dcR = rawExcR - prevExcR + dcCoeff * dcR;
            if (!std::isfinite(dcR) || std::abs(dcR) < 1.0e-15f) dcR = 0.0f;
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
        float attackPhase = 0.0f;
        int delayLeft = 0;
        bool active = false;
    };
    std::array<StrumVoice, 8> strumVoices;

    double sampleRate = 44100.0;
    double hostBpm = 120.0;
    int currentWave = 2, currentMode = 0, currentOctave = 12, samplesPerStep = 10000;
    int stepSampleCounter = 0, stepElapsedSamples = 0, stepCounter = 0, currentStepIndex = 0;
    int lastBaseNote = 60;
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
    int currentBeatIdx = 2;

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
        if (dt <= 1.0e-7f) return 0.0f;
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
        if (!std::isfinite(in)) in = 0.0f;
        float out = b0 * in + b1 * s[0] + b2 * s[1] - a1 * s[2] - a2 * s[3];
        if (!std::isfinite(out)) {
            s.fill(0.0f);
            return 0.0f;
        }
        if (std::abs(out) < 1.0e-15f) out = 0.0f;
        s[1] = s[0]; s[0] = in;
        s[3] = s[2]; s[2] = out;
        return out;
    }

    // ★ Phase 2: UI/APVTS の 9 項目 { "1/32", "1/16T", "1/16", "1/16D", "1/8", "1/8D", "1/4", "1/2", "1/1" }
    //   に対し、1 拍 (quarter note = 1/4) = 1.0 beat 基準で正確に一致化
    static float getBeatsPerCycle(int beatIdx) noexcept
    {
        switch (beatIdx) {
            case 0: return 0.125f;      // 1/32
            case 1: return 0.16666667f; // 1/16T
            case 2: return 0.25f;       // 1/16
            case 3: return 0.375f;      // 1/16D
            case 4: return 0.5f;        // 1/8
            case 5: return 0.75f;       // 1/8D
            case 6: return 1.0f;        // 1/4 (1 beat)
            case 7: return 2.0f;        // 1/2 (2 beats)
            case 8: return 4.0f;        // 1/1 (4 beats)
            default: return 0.25f;
        }
    }

    void advanceStepIndex(int N) noexcept
    {
        if (N <= 1) { currentStepIndex = 0; return; }

        switch ((PatternMode)currentMode)
        {
            case PatternMode::Up:
            case PatternMode::Flourish:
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
                      const ChordSnapshot& snap, const float* ampEnv, int stepLen, float effTargetLevel) noexcept
    {
        const float sr = static_cast<float>(sampleRate);
        const int strumDelaySamples = std::max(16, (int)(sampleRate * (0.005 + 0.035 * strumAmt)));
        const int voiceCount = std::min(snap.count, (int)strumVoices.size());
        const float decayFactor = std::exp(-1.0f / std::max(1.0f, static_cast<float>(stepLen) * 0.45f));
        const float atkInc = 1.0f / std::max(1.0f, 0.001f * sr); // 1ms クリックレスアタック
        const float levelAlpha = (effTargetLevel > 0.0f)
            ? std::exp(-1.0f / std::max(1.0f, 0.010f * sr))
            : std::exp(-1.0f / std::max(1.0f, 0.005f * sr));

        for (int i = 0; i < numSamples; ++i)
        {
            // ★ Phase 2: ブロック先頭限定ではなくサンプル精度でストラム発火（ジッター根絶）
            if (effTargetLevel > 0.0f && stepSampleCounter >= stepLen)
            {
                stepSampleCounter = 0;
                for (int v = 0; v < voiceCount; ++v)
                {
                    auto& sv = strumVoices[(size_t)v];
                    sv.active = true;
                    sv.phase = 0.0f;
                    sv.env = 1.0f;
                    sv.attackPhase = 0.0f;
                    sv.delayLeft = v * strumDelaySamples;
                    const int noteMidi = baseNote + currentOctave + snap.intervals[(size_t)v];
                    const float freq = juce::jmin((float)juce::MidiMessage::getMidiNoteInHertz(std::clamp(noteMidi, 0, 127)), sr * 0.45f);
                    sv.inc = freq / sr;
                }
            }

            float sumSigL = 0.0f, sumSigR = 0.0f;
            for (int v = 0; v < voiceCount; ++v)
            {
                auto& sv = strumVoices[(size_t)v];
                if (!sv.active) continue;
                if (sv.delayLeft > 0) { sv.delayLeft--; continue; }

                const float sample = generatePolyBlepOsc(sv.phase, sv.inc, currentWave);
                sv.phase += sv.inc;
                if (sv.phase >= 1.0f) sv.phase -= 1.0f;

                if (sv.attackPhase < 1.0f) sv.attackPhase = std::min(1.0f, sv.attackPhase + atkInc);
                float sig = sample * sv.env * sv.attackPhase;
                sv.env *= decayFactor;
                if (sv.env < 0.001f) sv.active = false;

                if (voiceCount > 1) {
                    const float vNorm = static_cast<float>(v) / static_cast<float>(voiceCount - 1);
                    sig *= computeCrescGain(vNorm);
                }

                const float pan = 0.5f + ((float)v - (float)voiceCount * 0.5f) * (0.5f / (float)voiceCount);
                sumSigL += sig * (1.0f - pan);
                sumSigR += sig * pan;
            }

            currentLevel = currentLevel * levelAlpha + effTargetLevel * (1.0f - levelAlpha);
            if (currentLevel < 1.0e-6f) currentLevel = 0.0f;
            const float masterAmp = (ampEnv != nullptr) ? ampEnv[i] : 1.0f;
            const float gain = currentLevel * 0.55f * masterAmp;

            outL[i] += std::tanh(sumSigL * gain);
            outR[i] += std::tanh(sumSigR * gain);
            stepSampleCounter++;
        }
    }

    void updateCoefficients()
    {
        const float sr = static_cast<float>(sampleRate);
        const float maxFc = sr * 0.45f;

        // 1. Clean HPF: 3500 Hz, Q = 0.707
        {
            const float fc = juce::jlimit(20.0f, maxFc, 3500.0f);
            const float w0 = 6.2831853f * fc / sr;
            const float cosw = std::cos(w0);
            const float alpha = std::sin(w0) / (2.0f * 0.7071f);
            const float a0 = 1.0f + alpha;
            clnB0 = ((1.0f + cosw) * 0.5f) / a0;
            clnB1 = (-(1.0f + cosw)) / a0;
            clnB2 = ((1.0f + cosw) * 0.5f) / a0;
            clnA1 = (-2.0f * cosw) / a0;
            clnA2 = (1.0f - alpha) / a0;
        }
        // 2. Air High-Shelf: 11500 Hz, S = 0.58, Boost = +8dB
        // ★ Phase 2: 誤って Low-Shelf 式になっていた係数を正しい RBJ High-Shelf 係数へ修正
        {
            const float fc = juce::jlimit(20.0f, maxFc, 11500.0f);
            const float A = std::pow(10.0f, 8.0f / 40.0f);
            const float w0 = 6.2831853f * fc / sr;
            const float cosw = std::cos(w0);
            const float sinw = std::sin(w0);
            const float alpha = (sinw * 0.5f) * std::sqrt(std::max(0.0f, (A + 1.0f / A) * (1.0f / 0.58f - 1.0f) + 2.0f));
            const float sqrtA2Alpha = 2.0f * std::sqrt(A) * alpha;
            const float a0 = (A + 1.0f) - (A - 1.0f) * cosw + sqrtA2Alpha;
            shfB0 = (A * ((A + 1.0f) + (A - 1.0f) * cosw + sqrtA2Alpha)) / a0;
            shfB1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw)) / a0;
            shfB2 = (A * ((A + 1.0f) + (A - 1.0f) * cosw - sqrtA2Alpha)) / a0;
            shfA1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosw)) / a0;
            shfA2 = ((A + 1.0f) - (A - 1.0f) * cosw - sqrtA2Alpha) / a0;
        }
        // 3. Exciter HPF: 7500 Hz, Q = 0.707
        {
            const float fc = juce::jlimit(20.0f, maxFc, 7500.0f);
            const float w0 = 6.2831853f * fc / sr;
            const float cosw = std::cos(w0);
            const float alpha = std::sin(w0) / (2.0f * 0.7071f);
            const float a0 = 1.0f + alpha;
            hpB0 = ((1.0f + cosw) * 0.5f) / a0;
            hpB1 = (-(1.0f + cosw)) / a0;
            hpB2 = ((1.0f + cosw) * 0.5f) / a0;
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
        currentSampleRate = std::max(1000.0, sampleRate);
        const int allocBlock = std::max(64, samplesPerBlock) * 2;
        juce::dsp::ProcessSpec spec{ currentSampleRate, (juce::uint32)allocBlock, 2 };
        convEngineA.prepare(spec); convEngineB.prepare(spec);
        preFilterL1.prepare(spec); preFilterL2.prepare(spec);
        preFilterR1.prepare(spec); preFilterR2.prepare(spec);
        postFilterL.prepare(spec); postFilterR.prepare(spec);
        ott.prepare(spec);
        soothe.prepare(currentSampleRate);
        sparkleArp.prepare(currentSampleRate);
        wetBufferA.setSize(2, allocBlock); wetBufferA.clear();
        wetBufferB.setSize(2, allocBlock); wetBufferB.clear();
        dryBuffer.setSize(2, allocBlock);  dryBuffer.clear();
        paramSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(currentSampleRate * 0.008))); // 8ms
        smoothedMix   = targetMix.load(std::memory_order_relaxed);
        smoothedIrVol = targetIrVol.load(std::memory_order_relaxed);
    }

    // ★ Panic 時用: 学習済みコードや生成済みIR本体は保持したまま、残響テールとフィルター・ダイナミクス内部状態を完全クリア
    void reset() noexcept
    {
        convEngineA.reset();
        convEngineB.reset();
        preFilterL1.reset(); preFilterL2.reset();
        preFilterR1.reset(); preFilterR2.reset();
        postFilterL.reset(); postFilterR.reset();
        ott.reset();
        soothe.reset();
        sparkleArp.reset();
        wetBufferA.clear();
        wetBufferB.clear();
        dryBuffer.clear();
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
                            tiltAmt, spreadAmt, waterAmt, sizzleAmt, metalAmt, cleanUpAmt, isNonRealtime]()
        {
            if (myJobId != irGenJobId.load(std::memory_order_acquire)) return;
            juce::AudioBuffer<float> tempIR = buildImpulseResponseBuffer(
                optimizedNotes, attackMs, decayMs, irType, sr, myJobId,
                tiltAmt, spreadAmt, waterAmt, sizzleAmt, metalAmt, cleanUpAmt);

            if (myJobId != irGenJobId.load(std::memory_order_acquire) || tempIR.getNumSamples() == 0) return;

            // ★ Phase 4: 生成済み IR をステージングスロットへ渡し、オーディオスレッド側で単一スレッドから
            //   convEngineA/B.loadImpulseResponse() を実行（juce::dsp::Convolution 内部 pendingCommand の競合を完全根絶）
            {
                std::lock_guard<std::mutex> lock(pendingIrMutex);
                stagedIR = std::move(tempIR);
                stagedIrSr = sr;
                stagedIrInstant = isNonRealtime;
                hasStagedIR.store(true, std::memory_order_release);
            }
            state.store(LearnState::Active, std::memory_order_release);
        };

        if (isNonRealtime)
        {
            threadPool.removeAllJobs(true, 50);
            generateJob();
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
        const float maxFc = std::min(2000.0f, (float)currentSampleRate * 0.45f);
        const float safePre = std::isfinite(preCutoffHz) ? std::clamp(preCutoffHz, 20.0f, maxFc) : 20.0f;
        preFilterL1.setCutoffFrequency(safePre); preFilterL2.setCutoffFrequency(safePre);
        preFilterR1.setCutoffFrequency(safePre); preFilterR2.setCutoffFrequency(safePre);
        preFilterL1.setResonance(0.7071f); preFilterL2.setResonance(0.7071f);
        preFilterR1.setResonance(0.7071f); preFilterR2.setResonance(0.7071f);

        const float safePost = std::isfinite(postCutoffHz) ? std::clamp(postCutoffHz, 20.0f, maxFc) : 20.0f;
        postFilterL.setCutoffFrequency(safePost); postFilterR.setCutoffFrequency(safePost);

        const float sMix = std::isfinite(mixVal) ? std::clamp(mixVal, 0.0f, 1.0f) : 0.0f;
        const float sVol = std::isfinite(irVolDb) ? juce::Decibels::decibelsToGain(std::clamp(irVolDb, -60.0f, 24.0f)) : 1.0f;
        targetMix.store(sMix, std::memory_order_relaxed);
        targetIrVol.store(sVol, std::memory_order_relaxed);
    }

    void processIR(juce::AudioBuffer<float>& buffer)
    {
        const int numSamples = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2 || numSamples <= 0) return;
        if (state.load(std::memory_order_acquire) != LearnState::Active) return;

        // ★ Phase 4: バックグラウンドで生成完了した IR をオーディオスレッドで非ブロッキング (try_lock) 取り込み
        if (hasStagedIR.load(std::memory_order_acquire))
        {
            std::unique_lock<std::mutex> lk(pendingIrMutex, std::try_to_lock);
            if (lk.owns_lock() && hasStagedIR.load(std::memory_order_relaxed))
            {
                juce::AudioBuffer<float> readyIR = std::move(stagedIR);
                const double readySr = stagedIrSr;
                const bool readyInstant = stagedIrInstant;
                hasStagedIR.store(false, std::memory_order_release);
                lk.unlock();

                if (readyIR.getNumSamples() > 0)
                {
                    const bool curA = activeEngineIsA.load(std::memory_order_relaxed);
                    if (curA)
                        convEngineB.loadImpulseResponse(std::move(readyIR), readySr,
                            juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
                    else
                        convEngineA.loadImpulseResponse(std::move(readyIR), readySr,
                            juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
                    triggerCrossfade(readyInstant);
                }
            }
        }

        const float tgtMix = targetMix.load(std::memory_order_relaxed);
        const float tgtVol = targetIrVol.load(std::memory_order_relaxed);
        if (tgtMix <= 0.0001f && smoothedMix <= 0.0001f)
        {
            smoothedMix = 0.0f;
            return;
        }

        if (wetBufferA.getNumSamples() < numSamples) {
            wetBufferA.setSize(2, numSamples, false, false, true);
            wetBufferB.setSize(2, numSamples, false, false, true);
            dryBuffer.setSize(2, numSamples, false, false, true);
        }

        auto* inL  = buffer.getReadPointer(0);
        auto* inR  = buffer.getReadPointer(1);
        auto* dryL = dryBuffer.getWritePointer(0);
        auto* dryR = dryBuffer.getWritePointer(1);
        auto* wAL  = wetBufferA.getWritePointer(0);
        auto* wAR  = wetBufferA.getWritePointer(1);
        auto* wBL  = wetBufferB.getWritePointer(0);
        auto* wBR  = wetBufferB.getWritePointer(1);

        // ★ 24dB/oct (4次) 急峻ハイパスを入力へ適用
        for (int i = 0; i < numSamples; ++i) {
            const float rawInL = std::isfinite(inL[i]) ? inL[i] : 0.0f;
            const float rawInR = std::isfinite(inR[i]) ? inR[i] : 0.0f;
            float sL = preFilterL1.processSample(0, rawInL);
            sL = preFilterL2.processSample(0, sL);
            float sR = preFilterR1.processSample(1, rawInR);
            sR = preFilterR2.processSample(1, sR);

            dryL[i] = sL;
            dryR[i] = sR;
            wAL[i]  = sL;
            wAR[i]  = sR;
            wBL[i]  = sL;
            wBR[i]  = sR;
        }

        const float fTargetA = fadeTargetA.load(std::memory_order_acquire);
        const float fTargetB = fadeTargetB.load(std::memory_order_acquire);
        if (snapFadeInstant.exchange(false, std::memory_order_acq_rel)) {
            fadeVolA = fTargetA;
            fadeVolB = fTargetB;
        }

        const bool needA = (fadeVolA > 1.0e-4f) || (fTargetA > 1.0e-4f);
        const bool needB = (fadeVolB > 1.0e-4f) || (fTargetB > 1.0e-4f);

        // ★ Phase 2 致命バグ修正: getSubBlock(0, numSamples) を必ず指定し、
        //   可変ブロックサイズ DAW で確保サイズ末尾のゴミが再畳み込みされる破綻を完全根絶
        if (needA) {
            auto blockA = juce::dsp::AudioBlock<float>(wetBufferA).getSubBlock(0, (size_t)numSamples);
            juce::dsp::ProcessContextReplacing<float> contextA(blockA);
            convEngineA.process(contextA);
        } else {
            wetBufferA.clear(0, numSamples);
        }

        if (needB) {
            auto blockB = juce::dsp::AudioBlock<float>(wetBufferB).getSubBlock(0, (size_t)numSamples);
            juce::dsp::ProcessContextReplacing<float> contextB(blockB);
            convEngineB.process(contextB);
        } else {
            wetBufferB.clear(0, numSamples);
        }

        auto* outL = buffer.getWritePointer(0);
        auto* outR = buffer.getWritePointer(1);
        const float* rAL = wetBufferA.getReadPointer(0);
        const float* rAR = wetBufferA.getReadPointer(1);
        const float* rBL = wetBufferB.getReadPointer(0);
        const float* rBR = wetBufferB.getReadPointer(1);

        const float fadeInc = 1.0f / std::max(1.0f, static_cast<float>(currentSampleRate * 0.05));
        const float pAlpha = paramSmoothAlpha;

        for (int i = 0; i < numSamples; ++i) {
            if (fadeVolA < fTargetA) fadeVolA = std::min(fadeVolA + fadeInc, fTargetA);
            else if (fadeVolA > fTargetA) fadeVolA = std::max(fadeVolA - fadeInc, fTargetA);

            if (fadeVolB < fTargetB) fadeVolB = std::min(fadeVolB + fadeInc, fTargetB);
            else if (fadeVolB > fTargetB) fadeVolB = std::max(fadeVolB - fadeInc, fTargetB);

            smoothedMix   += pAlpha * (tgtMix - smoothedMix);
            smoothedIrVol += pAlpha * (tgtVol - smoothedIrVol);

            const float rawL = (rAL[i] * fadeVolA + rBL[i] * fadeVolB) * 1.5f;
            const float rawR = (rAR[i] * fadeVolA + rBR[i] * fadeVolB) * 1.5f;

            float currentWetL = std::tanh(rawL * 0.75f) * 1.33f;
            float currentWetR = std::tanh(rawR * 0.75f) * 1.33f;

            currentWetL = postFilterL.processSample(0, currentWetL);
            currentWetR = postFilterR.processSample(1, currentWetR);

            currentWetL *= smoothedIrVol;
            currentWetR *= smoothedIrVol;

            // ★ mix = 0 付近で Pre-HPF 済みの dryL/R と生入力が突然切り替わるポップノイズを完全防止
            const float curMix = smoothedMix;
            const float preHpBlend = std::min(1.0f, curMix * 10.0f);
            const float effDryL = inL[i] * (1.0f - preHpBlend) + dryL[i] * preHpBlend;
            const float effDryR = inR[i] * (1.0f - preHpBlend) + dryR[i] * preHpBlend;

            outL[i] = effDryL * (1.0f - curMix) + currentWetL * curMix;
            outR[i] = effDryR * (1.0f - curMix) + currentWetR * curMix;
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
    std::mutex pendingIrMutex;
    juce::AudioBuffer<float> stagedIR;
    double stagedIrSr = 44100.0;
    bool   stagedIrInstant = false;
    std::atomic<bool> hasStagedIR{ false };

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
    std::atomic<float> fadeTargetA{ 1.0f }, fadeTargetB{ 0.0f };
    std::atomic<bool> snapFadeInstant{ false };
    std::atomic<float> targetMix{ 0.0f }, targetIrVol{ 1.0f };
    float fadeVolA = 1.0f, fadeVolB = 0.0f;
    float smoothedMix = 0.0f, smoothedIrVol = 1.0f;
    float paramSmoothAlpha = 0.0028f;

    static inline float getPhaseOffset(size_t noteIndex, int channel, float spreadAmt)
    {
        const float spread = 0.07f * juce::jlimit(0.0f, 2.0f, spreadAmt);
        float base = static_cast<float>(noteIndex) * spread;
        return (channel == 0) ? base : (1.0f - base);
    }

    static inline float irPolyBlep(float t, float dt) noexcept
    {
        if (dt <= 1.0e-7f) return 0.0f;
        if (t < dt) { const float u = t / dt; return u + u - u * u - 1.0f; }
        if (t > 1.0f - dt) { const float u = (t - 1.0f) / dt; return u * u + u + u + 1.0f; }
        return 0.0f;
    }

    void triggerCrossfade(bool instantSnap = false) noexcept
    {
        const bool wasA = activeEngineIsA.load(std::memory_order_acquire);
        if (wasA) {
            fadeTargetA.store(0.0f, std::memory_order_release);
            fadeTargetB.store(1.0f, std::memory_order_release);
            activeEngineIsA.store(false, std::memory_order_release);
        } else {
            fadeTargetA.store(1.0f, std::memory_order_release);
            fadeTargetB.store(0.0f, std::memory_order_release);
            activeEngineIsA.store(true, std::memory_order_release);
        }
        if (instantSnap) snapFadeInstant.store(true, std::memory_order_release);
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

        // ★ Phase 2: 非ラップ倍精度累積位相 (unwrapped double phase) を採用し、
        //   全 21 モデルの非整数倍音 (0.5x, 1.5x, 2.756x, 3.14x, 3.56x 等) で毎周期発生していた
        //   位相リセット・バズノイズを数学的に完全根絶。
        std::vector<double> phases(noteCount, 0.0), incs(noteCount, 0.0);
        std::vector<double> auxPhase1(noteCount, 0.0), auxPhase2(noteCount, 0.0);
        std::vector<float> noteWeights(noteCount, 1.0f);

        int rootMidi = notes[0];
        float totalWeight = 0.0f;
        for (size_t n = 0; n < noteCount; ++n) {
            double freq = juce::MidiMessage::getMidiNoteInHertz(notes[n]);
            incs[n] = freq / sr;
            phases[n] = 0.0;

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
        constexpr double kTwoPiD = juce::MathConstants<double>::twoPi;
        auto wrap01 = [](double p) noexcept -> float {
            const double w = p - std::floor(p);
            return (float)w;
        };

        for (int i = 0; i < numSamples; ++i) {
            if ((i & 255) == 0 && jobId != irGenJobId.load(std::memory_order_acquire))
                return juce::AudioBuffer<float>(); // キャンセル検知

            float timeRatio = static_cast<float>(i) / static_cast<float>(numSamples);
            float sampleL = 0.0f, sampleR = 0.0f;

            switch (safeModel)
            {
                case 0: // Sawtooth Stack (PolyBLEP 帯域制限)
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        const float dt1 = (float)incs[n];
                        const float dt2 = std::min(0.49f, dt1 * 2.0f);
                        const float phL = wrap01(phases[n]);
                        const float phR = wrap01(phases[n] + (double)getPhaseOffset(n, 1, spreadAmt));

                        const float sawL = (2.0f * phL - 1.0f) - irPolyBlep(phL, dt1);
                        const float sawR = (2.0f * phR - 1.0f) - irPolyBlep(phR, dt1);

                        const float ph2L = wrap01(phases[n] * 2.0);
                        const float ph2R = wrap01((phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * 2.0);
                        const float octSawL = ((2.0f * ph2L - 1.0f) - irPolyBlep(ph2L, dt2)) * 0.35f;
                        const float octSawR = ((2.0f * ph2R - 1.0f) - irPolyBlep(ph2R, dt2)) * 0.35f;

                        sampleL += (sawL + octSawL) * noteWeights[n];
                        sampleR += (sawR + octSawR) * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.75f;
                    sampleR *= norm * 0.75f;
                    break;
                }
                case 1: // PWM Shimmer (PolyBLEP + DC 補償)
                {
                    const float duty = 0.5f - 0.2f * timeRatio;
                    const float dcOff = 2.0f * duty - 1.0f;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const float dt = (float)incs[n];
                        const float phL = wrap01(phases[n]);
                        const float phR = wrap01(phases[n] + (double)getPhaseOffset(n, 1, spreadAmt));

                        float pwmL = (phL < duty) ? 1.0f : -1.0f;
                        pwmL += irPolyBlep(phL, dt);
                        float pSL = phL - duty; if (pSL < 0.0f) pSL += 1.0f;
                        pwmL -= irPolyBlep(pSL, dt);
                        pwmL -= dcOff;

                        float pwmR = (phR < duty) ? 1.0f : -1.0f;
                        pwmR += irPolyBlep(phR, dt);
                        float pSR = phR - duty; if (pSR < 0.0f) pSR += 1.0f;
                        pwmR -= irPolyBlep(pSR, dt);
                        pwmR -= dcOff;

                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;
                        const float shimmerL = (float)(std::sin(pPiL * 5.0) * 0.15 + std::sin(pPiL * 7.0) * 0.10 + std::sin(pPiL * 9.0) * 0.07);
                        const float shimmerR = (float)(std::sin(pPiR * 5.0) * 0.15 + std::sin(pPiR * 7.0) * 0.10 + std::sin(pPiR * 9.0) * 0.07);

                        const float shimmerMix = 0.3f + 0.5f * timeRatio;

                        sampleL += (pwmL * (1.0f - shimmerMix) + shimmerL * shimmerMix) * noteWeights[n];
                        sampleR += (pwmR * (1.0f - shimmerMix) + shimmerR * shimmerMix) * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm;
                    sampleR *= norm;
                    break;
                }
                case 2: // Warm FM Pad
                {
                    const double modDepth = 1.5 * (1.0 - (double)timeRatio * 0.7);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double valL = std::sin(pPiL) + std::sin(pPiL * 2.0) * 0.50 + std::sin(pPiL * 3.0) * 0.30 + std::sin(pPiL * 4.0) * 0.20 + std::sin(pPiL * 6.0) * 0.10;
                        const double valR = std::sin(pPiR) + std::sin(pPiR * 2.0) * 0.50 + std::sin(pPiR * 3.0) * 0.30 + std::sin(pPiR * 4.0) * 0.20 + std::sin(pPiR * 6.0) * 0.10;

                        const double fmL = std::sin(pPiL + modDepth * std::sin(pPiL * 2.0));
                        const double fmR = std::sin(pPiR + modDepth * std::sin(pPiR * 2.0));

                        sampleL += (float)(valL * 0.7 + fmL * 0.3) * noteWeights[n];
                        sampleR += (float)(valR * 0.7 + fmR * 0.3) * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 3: // Fifths & Octaves (非ラップ位相で 1.5x 完全連続)
                {
                    const float shimmerAmt = std::min(1.0f, timeRatio * 2.5f);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const float vL = (float)(std::sin(pPiL)
                                               + std::sin(pPiL * 1.5) * 0.45
                                               + std::sin(pPiL * 2.0) * 0.35
                                               + std::sin(pPiL * 4.0) * 0.20 * (double)shimmerAmt);
                        const float vR = (float)(std::sin(pPiR)
                                               + std::sin(pPiR * 1.5) * 0.45
                                               + std::sin(pPiR * 2.0) * 0.35
                                               + std::sin(pPiR * 4.0) * 0.20 * (double)shimmerAmt);

                        sampleL += vL * noteWeights[n];
                        sampleR += vR * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.5f;
                    sampleR *= norm * 0.5f;
                    break;
                }
                case 4: // Harmonic Series
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        double valL = 0.0, valR = 0.0;
                        for (int h = 1; h <= 8; ++h) {
                            const double hf = static_cast<double>(h);
                            const double harmonicDecay = std::exp(-(hf * hf) * (double)timeRatio * 3.0);
                            const double amplitude = (1.0 / hf) * harmonicDecay;
                            valL += std::sin(pPiL * hf) * amplitude;
                            valR += std::sin(pPiR * hf) * amplitude;
                        }

                        sampleL += (float)valL * noteWeights[n];
                        sampleR += (float)valR * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                    break;
                }
                case 5: // Metallic Bar (非ラップ位相で非整数モード比 2.756..18.64 完全連続)
                {
                    static const double barModes[6] = { 1.0, 2.756, 5.404, 8.933, 13.34, 18.64 };
                    static const double barAmps[6]  = { 1.0, 0.62,  0.40,  0.26,  0.16,  0.10  };
                    const double metalScale = 1.0 + (double)metalAmt * 1.5;

                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        double vL = 0.0, vR = 0.0;
                        for (int m = 0; m < 6; ++m) {
                            if (incs[n] * barModes[m] >= 0.45) continue; // ナイキスト超過エイリアシング防止
                            const double md = std::exp(-(double)timeRatio * (1.2 + (double)m * 2.4));
                            const double a = barAmps[m] * md * ((m > 0) ? metalScale : 1.0);
                            vL += std::sin(pPiL * barModes[m]) * a;
                            vR += std::sin(pPiR * barModes[m]) * a;
                        }
                        sampleL += (float)vL * noteWeights[n];
                        sampleR += (float)vR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.62f;
                    sampleR *= norm * 0.62f;
                    break;
                }
                case 6: // Glass Shimmer
                {
                    const double sizzleBoost = 1.0 + (double)sizzleAmt * 1.8;
                    const double baseAmp = std::exp(-(double)timeRatio * 5.0);
                    const double riseAmp = (1.0 - std::exp(-(double)timeRatio * 6.0)) * std::exp(-(double)timeRatio * 1.4);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        double vL = std::sin(pPiL) * baseAmp;
                        double vR = std::sin(pPiR) * baseAmp;

                        vL += (std::sin(pPiL * 2.0) * 0.55
                             + std::sin(pPiL * 3.0) * 0.34
                             + std::sin(pPiL * 4.0) * 0.42
                             + std::sin(pPiL * 6.0) * 0.22
                             + std::sin(pPiL * 8.0) * 0.16 * sizzleBoost) * riseAmp;
                        vR += (std::sin(pPiR * 2.0) * 0.55
                             + std::sin(pPiR * 3.0) * 0.34
                             + std::sin(pPiR * 4.0) * 0.42
                             + std::sin(pPiR * 6.0) * 0.22
                             + std::sin(pPiR * 8.0) * 0.16 * sizzleBoost) * riseAmp;

                        sampleL += (float)vL * noteWeights[n];
                        sampleR += (float)vR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 7: // Ring Sparkle (非ラップ位相で非整数モジュレータ完全連続)
                {
                    const double modRatio = 3.7 + (double)metalAmt * 1.5;
                    const double ringAmt = std::min(1.0, (double)timeRatio * 3.0) * std::exp(-(double)timeRatio * 2.0);
                    const double dryAmt = std::exp(-(double)timeRatio * 4.0);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double carL = std::sin(pPiL) + std::sin(pPiL * 2.0) * 0.5;
                        const double carR = std::sin(pPiR) + std::sin(pPiR * 2.0) * 0.5;
                        const double modL = std::sin(pPiL * modRatio);
                        const double modR = std::sin(pPiR * modRatio);

                        sampleL += (float)(carL * dryAmt + (carL * modL) * ringAmt * 1.3) * noteWeights[n];
                        sampleR += (float)(carR * dryAmt + (carR * modR) * ringAmt * 1.3) * noteWeights[n];

                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                    break;
                }
                case 8: // Liquid Bubble (非ラップ位相で 2.5x 完全連続)
                {
                    const double bubbleSpeed = 40.0 + (double)waterAmt * 60.0;
                    const double bubbleDepth = 0.08 + (double)waterAmt * 0.25;
                    const double popPhase = std::fmod((double)i * (bubbleSpeed / sr), 1.0);
                    const double popEnv = (popPhase < 0.2) ? (popPhase * 5.0) : std::exp(-(popPhase - 0.2) * 8.0);

                    for (size_t n = 0; n < noteCount; ++n) {
                        const double offR = (double)getPhaseOffset(n, 1, spreadAmt);
                        const double pPiL = (phases[n] + popEnv * bubbleDepth * ((n % 2 == 0) ? 1.0 : -1.0)) * kTwoPiD;
                        const double pPiR = (phases[n] + offR + popEnv * bubbleDepth * ((n % 2 == 1) ? 1.0 : -1.0)) * kTwoPiD;

                        const double sL = std::sin(pPiL) + std::sin(pPiL * 2.5) * 0.4 * popEnv;
                        const double sR = std::sin(pPiR) + std::sin(pPiR * 2.5) * 0.4 * popEnv;

                        sampleL += (float)sL * noteWeights[n];
                        sampleR += (float)sR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.65f;
                    sampleR *= norm * 0.65f;
                    break;
                }
                case 9: // Slime Squelch (瞬時周波数連続積分でクリックゼロの下方スウィープ)
                {
                    const double sweep = std::exp(-(double)timeRatio * (3.5 + (double)waterAmt * 4.0));
                    const double r1 = 1.0 + sweep * 2.0;
                    const double r2 = 2.2 + sweep * 3.5;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double offR = (double)getPhaseOffset(n, 1, spreadAmt);
                        const double f1L = std::sin(auxPhase1[n] * kTwoPiD);
                        const double f1R = std::sin((auxPhase1[n] + offR) * kTwoPiD);
                        const double f2L = std::sin(auxPhase2[n] * kTwoPiD) * 0.6;
                        const double f2R = std::sin((auxPhase2[n] + offR) * kTwoPiD) * 0.6;

                        sampleL += (float)(f1L + f2L) * noteWeights[n];
                        sampleR += (float)(f1R + f2R) * noteWeights[n];

                        auxPhase1[n] += std::min(0.45, incs[n] * r1);
                        auxPhase2[n] += std::min(0.45, incs[n] * r2);
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.68f;
                    sampleR *= norm * 0.68f;
                    break;
                }
                case 10: // Crystal Prism (非ラップ位相 + ナイキスト保護)
                {
                    static const double prismRatios[5] = { 1.0, 3.14, 5.82, 8.41, 11.75 };
                    const double sizzleMul = 1.0 + (double)sizzleAmt * 2.0;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        double vL = 0.0, vR = 0.0;
                        for (int k = 0; k < 5; ++k) {
                            if (incs[n] * prismRatios[k] >= 0.45) continue;
                            double amp = (1.0 / (1.0 + (double)k * 0.8)) * std::exp(-(double)timeRatio * (1.5 + (double)k * 1.8));
                            if (k >= 2) amp *= sizzleMul;
                            vL += std::sin(pPiL * prismRatios[k]) * amp;
                            vR += std::sin(pPiR * prismRatios[k]) * amp;
                        }
                        sampleL += (float)vL * noteWeights[n];
                        sampleR += (float)vR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 11: // Metallic Ring (非ラップ位相 + ナイキスト保護)
                {
                    static const double bellModes[6] = { 1.0, 1.593, 2.135, 2.917, 3.598, 4.25 };
                    const double mDepth = 1.0 + (double)metalAmt * 1.6;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        double vL = 0.0, vR = 0.0;
                        for (int m = 0; m < 6; ++m) {
                            if (incs[n] * bellModes[m] >= 0.45) continue;
                            const double dec = std::exp(-(double)timeRatio * (1.0 + (double)m * 2.0));
                            const double amp = (m == 0 ? 1.0 : (0.5 / (double)m)) * dec * (m > 0 ? mDepth : 1.0);
                            vL += std::sin(pPiL * bellModes[m]) * amp;
                            vR += std::sin(pPiR * bellModes[m]) * amp;
                        }
                        sampleL += (float)vL * noteWeights[n];
                        sampleR += (float)vR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 12: // Vocal Mouth (瞬時周波数連続積分)
                {
                    const double morph = std::fmod((double)timeRatio * 3.0, 1.0);
                    const double f1Mul = 1.8 + 1.2 * std::sin(morph * kTwoPiD);
                    const double f2Mul = 3.5 + 1.5 * std::cos(morph * kTwoPiD);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double offR = (double)getPhaseOffset(n, 1, spreadAmt);
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + offR) * kTwoPiD;

                        const double sL = std::sin(pPiL) + std::sin(auxPhase1[n] * kTwoPiD) * 0.7 + std::sin(auxPhase2[n] * kTwoPiD) * 0.4;
                        const double sR = std::sin(pPiR) + std::sin((auxPhase1[n] + offR) * kTwoPiD) * 0.7 + std::sin((auxPhase2[n] + offR) * kTwoPiD) * 0.4;

                        sampleL += (float)sL * noteWeights[n];
                        sampleR += (float)sR * noteWeights[n];
                        auxPhase1[n] += std::min(0.45, incs[n] * f1Mul);
                        auxPhase2[n] += std::min(0.45, incs[n] * f2Mul);
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.62f;
                    sampleR *= norm * 0.62f;
                    break;
                }
                case 13: // Hyper Disperser (瞬時周波数連続積分チャープ)
                {
                    const double oneMinusT = 1.0 - (double)timeRatio;
                    const double chirp = 1.0 + oneMinusT * oneMinusT * 4.0;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double offR = (double)getPhaseOffset(n, 1, spreadAmt);
                        sampleL += (float)std::sin(auxPhase1[n] * kTwoPiD) * noteWeights[n];
                        sampleR += (float)std::sin((auxPhase1[n] + offR) * kTwoPiD) * noteWeights[n];
                        auxPhase1[n] += std::min(0.45, incs[n] * chirp);
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.60f;
                    sampleR *= norm * 0.60f;
                    break;
                }
                case 14: // Space Reverb IR (非ラップ位相で 1.5 / 2.01 / 1.51 / 1.99 完全連続)
                {
                    const double decayEnv = std::exp(-(double)timeRatio * 2.8);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double sL = std::sin(pPiL) + std::sin(pPiL * 1.5) * 0.4 + std::sin(pPiL * 2.01) * 0.3;
                        const double sR = std::sin(pPiR) + std::sin(pPiR * 1.51) * 0.4 + std::sin(pPiR * 1.99) * 0.3;

                        sampleL += (float)(sL * decayEnv) * noteWeights[n];
                        sampleR += (float)(sR * decayEnv) * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.52f;
                    sampleR *= norm * 0.52f;
                    break;
                }
                case 15: // Sub Resonator (非ラップ位相で 0.5x サブオクターブ完全連続)
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double subL = std::sin(pPiL * 0.5) * 0.8;
                        const double subR = std::sin(pPiR * 0.5) * 0.8;

                        sampleL += (float)(subL + std::sin(pPiL)) * noteWeights[n];
                        sampleR += (float)(subR + std::sin(pPiR)) * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.70f;
                    sampleR *= norm * 0.70f;
                    break;
                }
                case 16: // Granular Cloud
                {
                    const double jitterL = ((double)randGen.nextFloat() - 0.5) * 0.15;
                    const double jitterR = ((double)randGen.nextFloat() - 0.5) * 0.15;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = (phases[n] + jitterL) * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt) + jitterR) * kTwoPiD;

                        sampleL += (float)(std::sin(pPiL) + std::sin(pPiL * 2.0) * 0.4) * noteWeights[n];
                        sampleR += (float)(std::sin(pPiR) + std::sin(pPiR * 2.0) * 0.4) * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                    break;
                }
                case 17: // Comb Multi-tap (非ラップ位相で 1.333 / 1.666 完全連続)
                {
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double cL = std::sin(pPiL) + std::sin(pPiL * 1.333333) * 0.45 + std::sin(pPiL * 1.666667) * 0.35;
                        const double cR = std::sin(pPiR) + std::sin(pPiR * 1.333333) * 0.45 + std::sin(pPiR * 1.666667) * 0.35;

                        sampleL += (float)cL * noteWeights[n];
                        sampleR += (float)cR * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                    break;
                }
                case 18: // Noise Shaper
                {
                    const double noiseL = (double)randGen.nextFloat() * 2.0 - 1.0;
                    const double noiseR = (double)randGen.nextFloat() * 2.0 - 1.0;
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        sampleL += (float)(std::sin(pPiL) * (1.0 + noiseL * 0.35)) * noteWeights[n];
                        sampleR += (float)(std::sin(pPiR) * (1.0 + noiseR * 0.35)) * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.50f;
                    sampleR *= norm * 0.50f;
                    break;
                }
                case 19: // Ether Breeze
                {
                    const double breezePhase = std::sin((double)timeRatio * kTwoPiD * 1.5);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = (phases[n] + breezePhase * 0.05) * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt) - breezePhase * 0.05) * kTwoPiD;

                        sampleL += (float)(std::sin(pPiL) + std::sin(pPiL * 2.0) * 0.5) * noteWeights[n];
                        sampleR += (float)(std::sin(pPiR) + std::sin(pPiR * 2.0) * 0.5) * noteWeights[n];
                        phases[n] += incs[n];
                    }
                    sampleL *= norm * 0.60f;
                    sampleR *= norm * 0.60f;
                    break;
                }
                case 20: // Cyber Chime (非ラップ位相で FM 比 1:3.56 完全連続)
                {
                    const double chimeDecay = std::exp(-(double)timeRatio * 4.0);
                    for (size_t n = 0; n < noteCount; ++n) {
                        const double pPiL = phases[n] * kTwoPiD;
                        const double pPiR = (phases[n] + (double)getPhaseOffset(n, 1, spreadAmt)) * kTwoPiD;

                        const double modL = std::sin(pPiL * 3.56) * chimeDecay * 1.8;
                        const double modR = std::sin(pPiR * 3.56) * chimeDecay * 1.8;

                        sampleL += (float)std::sin(pPiL + modL) * noteWeights[n];
                        sampleR += (float)std::sin(pPiR + modR) * noteWeights[n];
                        phases[n] += incs[n];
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
                double rootInc = incs[0];
                float mSin1 = (float)std::sin((double)i * (rootInc * 1.41421356) * kTwoPiD);
                float mSin2 = (float)std::sin((double)i * (rootInc * 2.73205081) * kTwoPiD);
                float mMod = (mSin1 * 0.6f + mSin2 * 0.4f) * metalDecay * metalAmt * 0.50f;
                sampleL += sampleL * mMod;
                sampleR += sampleR * ((mSin1 * 0.4f + mSin2 * 0.6f) * metalDecay * metalAmt * 0.50f);
            }

            // ★ 4.0倍過剰クリップを抑え、穏やかな 1.8倍ソフト飽和でエイリアシングを大幅低減
            float clippedL = std::tanh(sampleL * 1.8f);
            float clippedR = std::tanh(sampleR * 1.8f);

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

        // ★ DC 成分の完全除去 (Hann 窓重み付き平均減算により始端・終端の段差ゼロかつ H(0)=0 を保証)
        if (numSamples > 2)
        {
            double sumL = 0.0, sumR = 0.0, sumW = 0.0;
            const double invNm1 = 1.0 / static_cast<double>(numSamples - 1);
            for (int i = 0; i < numSamples; ++i)
            {
                if (!std::isfinite(outL[i])) outL[i] = 0.0f;
                if (!std::isfinite(outR[i])) outR[i] = 0.0f;
                const double w = 0.5 * (1.0 - std::cos(kTwoPiD * static_cast<double>(i) * invNm1));
                sumL += static_cast<double>(outL[i]);
                sumR += static_cast<double>(outR[i]);
                sumW += w;
            }
            if (sumW > 1.0e-12)
            {
                const double corrL = sumL / sumW;
                const double corrR = sumR / sumW;
                for (int i = 0; i < numSamples; ++i)
                {
                    const double w = 0.5 * (1.0 - std::cos(kTwoPiD * static_cast<double>(i) * invNm1));
                    outL[i] -= static_cast<float>(corrL * w);
                    outR[i] -= static_cast<float>(corrR * w);
                }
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