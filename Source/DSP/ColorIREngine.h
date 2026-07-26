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
// Sparkle Arp Module
// ==============================================================================
class SparkleArp
{
public:
    void prepare(double sr) { sampleRate = sr; }

    void setParameters(int wave, int mode, float speedHz, int octIdx, float level) {
        currentWave = wave; currentMode = mode;
        currentOctave = (octIdx + 2) * 12;
        targetLevel = level;
        samplesPerStep = (int)(sampleRate / std::max(1.0, static_cast<double>(speedHz)));
    }

    void updateChord(const std::vector<int>& learnedNotes) {
        std::lock_guard<std::mutex> lock(arpMutex);
        if (learnedNotes.empty()) { intervals.clear(); return; }
        intervals.clear();
        int root = learnedNotes[0];
        for (int note : learnedNotes) intervals.push_back(note - root);
        std::sort(intervals.begin(), intervals.end());
        intervals.erase(std::unique(intervals.begin(), intervals.end()), intervals.end());
    }

    void process(juce::AudioBuffer<float>& buffer, const std::vector<int>& activeNotes, const float* mainAmpEnvBuffer) {
        if (targetLevel <= 0.001f || activeNotes.empty() || samplesPerStep <= 0) {
            currentLevel = 0.0f; return;
        }

        std::lock_guard<std::mutex> lock(arpMutex);
        if (intervals.empty()) return;

        int baseNote = activeNotes.back();
        const int numSamples = buffer.getNumSamples();
        auto* outL = buffer.getWritePointer(0); auto* outR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i) {
            if (sampleCounter >= samplesPerStep) {
                sampleCounter = 0; advanceStep(); envPhase = 0.0f;
            }

            int note = baseNote + currentOctave + intervals[currentStepIndex];
            float freq = (float)juce::MidiMessage::getMidiNoteInHertz(note);
            float inc = freq / static_cast<float>(sampleRate);

            float sample = generateOscillator(oscPhase, inc, currentWave);
            oscPhase += inc; if (oscPhase >= 1.0f) oscPhase -= 1.0f;

            float env = std::max(0.0f, 1.0f - (envPhase / static_cast<float>(samplesPerStep)));
            float env2 = env * env;
            env = env2 * env2;
            envPhase += 1.0f;

            currentLevel = currentLevel * 0.999f + targetLevel * 0.001f;
            // ★ Ver2.0: Arp が小さすぎたため内部ゲインを 0.24 -> 0.75 に引き上げ
            float val = sample * env * currentLevel * 0.75f * mainAmpEnvBuffer[i];

            outL[i] += val; outR[i] += val;
            sampleCounter++;
        }
    }

private:
    double sampleRate = 44100.0;
    int currentWave = 0, currentMode = 0, currentOctave = 12, samplesPerStep = 10000, sampleCounter = 0;
    float targetLevel = 0.0f, currentLevel = 0.0f, oscPhase = 0.0f, envPhase = 0.0f;

    std::vector<int> intervals;
    int currentStepIndex = 0;
    bool movingUp = true;
    std::mutex arpMutex;

    void advanceStep() {
        if (intervals.empty()) return;
        if (currentMode == 0) { // Up
            currentStepIndex = (currentStepIndex + 1) % intervals.size();
        }
        else if (currentMode == 1) { // Down
            currentStepIndex = (currentStepIndex - 1 + intervals.size()) % intervals.size();
        }
        else if (currentMode == 2) { // Up/Down
            if (movingUp) {
                currentStepIndex++;
                if (currentStepIndex >= intervals.size()) { currentStepIndex = std::max(0, (int)intervals.size() - 2); movingUp = false; }
            }
            else {
                currentStepIndex--;
                if (currentStepIndex < 0) { currentStepIndex = std::min(1, (int)intervals.size() - 1); movingUp = true; }
            }
        }
        else if (currentMode == 3) { // Random
            currentStepIndex = juce::Random::getSystemRandom().nextInt((int)intervals.size());
        }
    }

    // ★ Ver2.0 CPU: 加算合成の std::sin/std::cos を 40 回/サンプル呼んでいたのを、
    //   チェビシェフの漸化式  s(n+1) = 2cos(x)s(n) - s(n-1)  に置き換え。
    //   sin/cos の呼び出しは 1 サンプルあたり 1 回ずつだけになる（出力は数値誤差の範囲で同一）。
    float generateOscillator(float phase, float inc, int wave) const {
        const float pPi = phase * juce::MathConstants<float>::twoPi;

        if (wave == 0) return std::sin(pPi);

        int maxHarmonic = (int)(0.5f / juce::jmax(1.0e-6f, inc));
        if (maxHarmonic > 40) maxHarmonic = 40;
        if (maxHarmonic < 1)  maxHarmonic = 1;

        const float s1 = std::sin(pPi);
        const float c1 = std::cos(pPi);
        const float twoC = 2.0f * c1;

        float out = 0.0f;

        if (wave == 1 || wave == 2) {
            // Saw = 全次数 / Square = 奇数次のみ
            float sPrev = 0.0f;   // sin(0*x)
            float sCurr = s1;     // sin(1*x)
            const int step = (wave == 1) ? 1 : 2;

            for (int h = 1; h <= maxHarmonic; ++h) {
                if (((h - 1) % step) == 0)
                    out += sCurr / static_cast<float>(h);

                const float sNext = twoC * sCurr - sPrev;
                sPrev = sCurr;
                sCurr = sNext;
            }
            out *= (wave == 1) ? 0.6366f : 1.273f;
        }
        else { // wave == 3 (Pulse 25%) / wave == 4 (Pulse 12.5%)
            // sin(h*duty*pi) は位相に依存しないため静的テーブル化
            static const std::array<float, 41> dutyTable25  = makeDutyTable(0.25f);
            static const std::array<float, 41> dutyTable125 = makeDutyTable(0.125f);
            const auto& dt = (wave == 3) ? dutyTable25 : dutyTable125;

            float cPrev = 1.0f;   // cos(0*x)
            float cCurr = c1;     // cos(1*x)

            for (int h = 1; h <= maxHarmonic; ++h) {
                out += dt[(size_t)h] * cCurr / static_cast<float>(h);

                const float cNext = twoC * cCurr - cPrev;
                cPrev = cCurr;
                cCurr = cNext;
            }
            out *= 1.273f;
        }

        return out;
    }

    static std::array<float, 41> makeDutyTable(float duty) {
        std::array<float, 41> t{};
        for (int h = 0; h <= 40; ++h)
            t[(size_t)h] = std::sin(static_cast<float>(h) * duty * juce::MathConstants<float>::pi);
        return t;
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

        preFilterL.setType(juce::dsp::StateVariableTPTFilterType::highpass); preFilterR.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        postFilterL.setType(juce::dsp::StateVariableTPTFilterType::highpass); postFilterR.setType(juce::dsp::StateVariableTPTFilterType::highpass);
    }

    ~ColorIREngine() {
        irGenJobId++;
        threadPool.removeAllJobs(true, 1000); // ★ 修正
    }

    void prepare(double sampleRate, int samplesPerBlock)
    {
        currentSampleRate = std::max(1.0, sampleRate);
        juce::dsp::ProcessSpec spec{ currentSampleRate, (juce::uint32)samplesPerBlock, 2 };
        convEngineA.prepare(spec); convEngineB.prepare(spec);
        preFilterL.prepare(spec); preFilterR.prepare(spec);
        postFilterL.prepare(spec); postFilterR.prepare(spec);
        ott.prepare(spec);          // ★Ver2.0
        soothe.prepare(sampleRate); // ★Ver2.0
        sparkleArp.prepare(sampleRate);
        wetBufferA.setSize(2, samplesPerBlock); wetBufferB.setSize(2, samplesPerBlock);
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

    void finishLearningAndGenerate(float attackMs, float decayMs, int irType)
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

        // ★ Ver2.0: TILT / SPREAD は生成時に確定させる（生成中に変わらないよう値をコピー）
        const float tiltAmt = tiltParam.load();
        const float spreadAmt = spreadParam.load();

        threadPool.removeAllJobs(true, 10); // ★ 修正: 専用プールから安全にキル

        threadPool.addJob([this, optimizedNotes, attackMs, decayMs, irType, sr, myJobId, tiltAmt, spreadAmt]() {
            if (myJobId != irGenJobId.load()) return;

            float actualDecayMs = std::max(100.0f, decayMs);
            int numSamples = (int)(sr * (actualDecayMs + attackMs) / 1000.0);
            if (numSamples < 2048) numSamples = 2048;

            juce::AudioBuffer<float> tempIR(2, numSamples); tempIR.clear();
            std::vector<float> phases(optimizedNotes.size(), 0.0f), incs(optimizedNotes.size(), 0.0f);

            for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                float freq = (float)juce::MidiMessage::getMidiNoteInHertz(optimizedNotes[n]);
                incs[n] = freq / static_cast<float>(sr);
                phases[n] = 0.0f;
            }

            float atkSamples = std::max(1.0f, (attackMs / 1000.0f) * static_cast<float>(sr));
            float decSamples = (actualDecayMs / 1000.0f) * static_cast<float>(sr);
            auto* outL = tempIR.getWritePointer(0); auto* outR = tempIR.getWritePointer(1);
            float norm = 1.0f / static_cast<float>(optimizedNotes.size());

            for (int i = 0; i < numSamples; ++i) {
                if ((i & 255) == 0 && myJobId != irGenJobId.load()) return;

                float timeRatio = static_cast<float>(i) / static_cast<float>(numSamples);
                float sampleL = 0.0f, sampleR = 0.0f;

                if (irType == 0) {
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);

                        float sawL = 2.0f * phL - 1.0f;
                        float sawR = 2.0f * phR - 1.0f;

                        float ph2L = phL * 2.0f; ph2L -= static_cast<int>(ph2L);
                        float ph2R = phR * 2.0f; ph2R -= static_cast<int>(ph2R);

                        float octSawL = (2.0f * ph2L - 1.0f) * 0.35f;
                        float octSawR = (2.0f * ph2R - 1.0f) * 0.35f;

                        sampleL += (sawL + octSawL);
                        sampleR += (sawR + octSawR);

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.75f;
                    sampleR *= norm * 0.75f;
                }
                else if (irType == 1) {
                    float duty = 0.5f - 0.2f * timeRatio;
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);

                        float pwmL = (phL < duty) ? 1.0f : -1.0f;
                        float pwmR = (phR < duty) ? 1.0f : -1.0f;

                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;
                        float shimmerL = std::sin(pPiL * 5.0f) * 0.15f + std::sin(pPiL * 7.0f) * 0.10f + std::sin(pPiL * 9.0f) * 0.07f;
                        float shimmerR = std::sin(pPiR * 5.0f) * 0.15f + std::sin(pPiR * 7.0f) * 0.10f + std::sin(pPiR * 9.0f) * 0.07f;

                        float shimmerMix = 0.3f + 0.5f * timeRatio;

                        sampleL += pwmL * (1.0f - shimmerMix) + shimmerL * shimmerMix;
                        sampleR += pwmR * (1.0f - shimmerMix) + shimmerR * shimmerMix;

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm;
                    sampleR *= norm;
                }
                else if (irType == 2) {
                    float modDepth = 1.5f * (1.0f - timeRatio * 0.7f);
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float valL = std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.50f + std::sin(pPiL * 3.0f) * 0.30f + std::sin(pPiL * 4.0f) * 0.20f + std::sin(pPiL * 6.0f) * 0.10f;
                        float valR = std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.50f + std::sin(pPiR * 3.0f) * 0.30f + std::sin(pPiR * 4.0f) * 0.20f + std::sin(pPiR * 6.0f) * 0.10f;

                        float fmL = std::sin(pPiL + modDepth * std::sin(pPiL * 2.0f));
                        float fmR = std::sin(pPiR + modDepth * std::sin(pPiR * 2.0f));

                        sampleL += valL * 0.7f + fmL * 0.3f;
                        sampleR += valR * 0.7f + fmR * 0.3f;

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.55f;
                    sampleR *= norm * 0.55f;
                }
                else if (irType == 3) {
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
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

                        sampleL += baseL + fifthL + octL + shimL;
                        sampleR += baseR + fifthR + octR + shimR;

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.5f;
                    sampleR *= norm * 0.5f;
                }
                else if (irType == 4) {
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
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

                        sampleL += valL;
                        sampleR += valR;

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                }
                // ==================================================================
                // ★ Ver2.0: 煌びやか / メタリック系アルゴリズムを追加
                // ==================================================================
                else if (irType == 5) {
                    // --- Metallic Bar: 金属棒の非整数倍音モード（強いメタリック感）---
                    // 自由振動する棒の理論モード比。整数倍音でないため「鐘・金属」の質感になる。
                    static const float barModes[6]   = { 1.0f, 2.756f, 5.404f, 8.933f, 13.34f, 18.64f };
                    static const float barAmps[6]    = { 1.0f, 0.62f,  0.40f,  0.26f,  0.16f,  0.10f  };
                    // 高次モードほど速く減衰させると、打撃直後だけ金属的に輝く
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        float vL = 0.0f, vR = 0.0f;
                        for (int m = 0; m < 6; ++m) {
                            const float md = std::exp(-timeRatio * (1.2f + (float)m * 2.4f));
                            const float a = barAmps[m] * md;
                            vL += std::sin(pPiL * barModes[m]) * a;
                            vR += std::sin(pPiR * barModes[m]) * a;
                        }
                        sampleL += vL;
                        sampleR += vR;
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.62f;
                    sampleR *= norm * 0.62f;
                }
                else if (irType == 6) {
                    // --- Glass Shimmer: 上方倍音が時間とともに立ち上がる「きらめき」---
                    // 基音は速く減衰し、+1oct / +2oct / +2oct+5th が遅れて開いてくる。
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        // 基音: 速く減衰
                        const float baseAmp = std::exp(-timeRatio * 5.0f);
                        // 上方成分: 遅れて立ち上がり、ゆっくり減衰
                        const float riseAmp = (1.0f - std::exp(-timeRatio * 6.0f)) * std::exp(-timeRatio * 1.4f);

                        float vL = std::sin(pPiL) * baseAmp;
                        float vR = std::sin(pPiR) * baseAmp;

                        vL += (std::sin(pPiL * 2.0f) * 0.55f
                             + std::sin(pPiL * 3.0f) * 0.34f
                             + std::sin(pPiL * 4.0f) * 0.42f
                             + std::sin(pPiL * 6.0f) * 0.22f
                             + std::sin(pPiL * 8.0f) * 0.16f) * riseAmp;
                        vR += (std::sin(pPiR * 2.0f) * 0.55f
                             + std::sin(pPiR * 3.0f) * 0.34f
                             + std::sin(pPiR * 4.0f) * 0.42f
                             + std::sin(pPiR * 6.0f) * 0.22f
                             + std::sin(pPiR * 8.0f) * 0.16f) * riseAmp;

                        sampleL += vL;
                        sampleR += vR;
                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.58f;
                    sampleR *= norm * 0.58f;
                }
                else if (irType == 7) {
                    // --- Ring Sparkle: リングモジュレーションで和音同士の和音/差音を作る ---
                    // 学習した和音の音程差そのものが非整数の輝きになるため、
                    // コードごとに違うメタリックな色が出る。
                    for (size_t n = 0; n < optimizedNotes.size(); ++n) {
                        float phL = phases[n];
                        float phR = phases[n] + getPhaseOffset(n, 1, spreadAmt); phR -= static_cast<int>(phR);
                        float pPiL = phL * juce::MathConstants<float>::twoPi;
                        float pPiR = phR * juce::MathConstants<float>::twoPi;

                        // キャリア (基音 + 2倍) × モジュレータ (3.7 倍 = 非整数)
                        const float carL = std::sin(pPiL) + std::sin(pPiL * 2.0f) * 0.5f;
                        const float carR = std::sin(pPiR) + std::sin(pPiR * 2.0f) * 0.5f;
                        const float modL = std::sin(pPiL * 3.7f);
                        const float modR = std::sin(pPiR * 3.7f);

                        // リング成分は時間とともに増え、最後に消える
                        const float ringAmt = std::min(1.0f, timeRatio * 3.0f) * std::exp(-timeRatio * 2.0f);
                        const float dryAmt = std::exp(-timeRatio * 4.0f);

                        sampleL += carL * dryAmt + (carL * modL) * ringAmt * 1.3f;
                        sampleR += carR * dryAmt + (carR * modR) * ringAmt * 1.3f;

                        phases[n] += incs[n]; if (phases[n] >= 1.0f) phases[n] -= 1.0f;
                    }
                    sampleL *= norm * 0.6f;
                    sampleR *= norm * 0.6f;
                }

                float clippedL = std::tanh(sampleL * 4.0f);
                float clippedR = std::tanh(sampleR * 4.0f);

                float atkFade = (i < (int)atkSamples) ? (static_cast<float>(i) / atkSamples) : 1.0f;
                float baseDec = std::max(0.0f, 1.0f - (static_cast<float>(i - (int)atkSamples) / decSamples));
                float decFade = (i < (int)atkSamples) ? 1.0f : ((baseDec * baseDec) * (baseDec * baseDec));

                outL[i] = clippedL * atkFade * decFade * 0.025f;
                outR[i] = clippedR * atkFade * decFade * 0.025f;
            }

            // ★ Ver2.0: TILT — IR 全体の明暗を 1 次シェルビングで傾ける。
            //   +1 で高域が持ち上がり「煌びやか」に、-1 で丸く太くなる。
            if (std::abs(tiltAmt) > 0.01f)
            {
                const float cutoffHz = 900.0f;
                const float a = std::exp(-2.0f * juce::MathConstants<float>::pi * cutoffHz / (float)sr);
                float lpL = 0.0f, lpR = 0.0f;
                const float t = juce::jlimit(-1.0f, 1.0f, tiltAmt);
                // t>0: 高域(=入力-LP)を強調 / t<0: 低域(=LP)を強調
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

            if (activeEngineIsA.load()) convEngineB.loadImpulseResponse(std::move(tempIR), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
            else convEngineA.loadImpulseResponse(std::move(tempIR), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);

            triggerCrossfade();
            state.store(LearnState::Active);
            });
    }

    // ★ Ver2.0: IR の音色整形。値を変えたら IR を作り直す必要があるため、
    //   GUI 側は Attack/Decay/Type と同じく変更時に finishLearningAndGenerate を呼ぶ。
    void setToneShaping(float tilt, float spread) noexcept
    {
        tiltParam.store(juce::jlimit(-1.0f, 1.0f, tilt));
        spreadParam.store(juce::jlimit(0.0f, 2.0f, spread));
    }

    // ★ Ver2.0: NextGenKick2 相当の 3 バンド OTT
    void setOttParameters(const OttMultiband::Params& p) { ott.setParameters(p); }

    // ★ Ver2.0: 実装済みのレゾナンス抑制へ接続（従来は値を保持するだけで音に影響しなかった）
    void setSootheParameters(float depth, float selectivity, float sharpness, float focus) {
        soothe.setParameters(depth, selectivity, sharpness, focus);
    }

    void setArpParameters(int wave, int mode, float speedHz, int pitch, float level) { sparkleArp.setParameters(wave, mode, speedHz, pitch, level); }

    void setParameters(float preCutoffHz, float postCutoffHz, float mixVal, float irVolDb)
    {
        preFilterL.setCutoffFrequency(std::clamp(preCutoffHz, 20.0f, 2000.0f)); preFilterR.setCutoffFrequency(std::clamp(preCutoffHz, 20.0f, 2000.0f));
        postFilterL.setCutoffFrequency(std::clamp(postCutoffHz, 20.0f, 2000.0f)); postFilterR.setCutoffFrequency(std::clamp(postCutoffHz, 20.0f, 2000.0f));
        mix = std::clamp(mixVal, 0.0f, 1.0f);
        irVolumeLinear = juce::Decibels::decibelsToGain(irVolDb);
    }

    void processIR(juce::AudioBuffer<float>& buffer)
    {
        if (mix <= 0.001f || state.load() != LearnState::Active) return;

        const int numSamples = buffer.getNumSamples();
        if (wetBufferA.getNumSamples() < numSamples) {
            wetBufferA.setSize(2, numSamples, false, false, true); wetBufferB.setSize(2, numSamples, false, false, true);
        }

        for (int ch = 0; ch < 2; ++ch) wetBufferA.copyFrom(ch, 0, buffer, ch, 0, numSamples);

        auto* wAL = wetBufferA.getWritePointer(0); auto* wAR = wetBufferA.getWritePointer(1);
        for (int i = 0; i < numSamples; ++i) {
            wAL[i] = preFilterL.processSample(0, wAL[i]); wAR[i] = preFilterR.processSample(1, wAR[i]);
        }

        for (int ch = 0; ch < 2; ++ch) wetBufferB.copyFrom(ch, 0, wetBufferA, ch, 0, numSamples);

        // ★ Ver2.0 CPU: クロスフェードが終わって音量 0 になっている側の畳み込みは実行しない。
        //   従来は常に A/B 両方を走らせており、畳み込みコストが常時 2 倍になっていた。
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

        auto* inL = buffer.getReadPointer(0); auto* inR = buffer.getReadPointer(1);
        auto* outL = buffer.getWritePointer(0); auto* outR = buffer.getWritePointer(1);
        auto* wBL = wetBufferB.getReadPointer(0); auto* wBR = wetBufferB.getReadPointer(1);

        float fadeInc = 1.0f / static_cast<float>(currentSampleRate * 0.05);
        for (int i = 0; i < numSamples; ++i) {
            if (fadeVolA < fadeTargetA) fadeVolA = std::min(fadeVolA + fadeInc, fadeTargetA); else if (fadeVolA > fadeTargetA) fadeVolA = std::max(fadeVolA - fadeInc, fadeTargetA);
            if (fadeVolB < fadeTargetB) fadeVolB = std::min(fadeVolB + fadeInc, fadeTargetB); else if (fadeVolB > fadeTargetB) fadeVolB = std::max(fadeVolB - fadeInc, fadeTargetB);

            float currentWetL = std::tanh(wAL[i] * fadeVolA + wBL[i] * fadeVolB);
            float currentWetR = std::tanh(wAR[i] * fadeVolA + wBR[i] * fadeVolB);

            currentWetL = postFilterL.processSample(0, currentWetL); currentWetR = postFilterR.processSample(1, currentWetR);

            currentWetL *= irVolumeLinear; currentWetR *= irVolumeLinear;

            outL[i] = inL[i] * (1.0f - mix) + currentWetL * mix; outR[i] = inR[i] * (1.0f - mix) + currentWetR * mix;
        }
    }

    void processArp(juce::AudioBuffer<float>& masterBuffer, const std::vector<int>& activeNotes, const float* mainAmpEnvBuffer) {
        if (state.load() == LearnState::Active) sparkleArp.process(masterBuffer, activeNotes, mainAmpEnvBuffer);
    }

    // ★ Ver2.0: COLOR とは独立して呼べる。ott が OFF のときは Soothe だけ動く。
    void processDynamics(juce::AudioBuffer<float>& buffer, bool runOtt = true) {
        if (runOtt) ott.process(buffer);
        soothe.process(buffer);
    }

    // ★ Ver2.0: GUI のダイナミクス表示用（読み出し専用）
    const OttMultiband&    getOtt()    const noexcept { return ott; }
    const SootheResonance& getSoothe() const noexcept { return soothe; }

private:
    double currentSampleRate = 44100.0;
    std::atomic<LearnState> state{ LearnState::Idle };
    std::vector<int> learnedNotes;
    mutable std::mutex chordMutex;

    juce::dsp::Convolution convEngineA, convEngineB;
    juce::ThreadPool threadPool{ 1 }; // ★ 修正: 共有プールから各インスタンス専用スレッドに変更
    std::atomic<int> irGenJobId{ 0 };

    juce::AudioBuffer<float> wetBufferA, wetBufferB;
    juce::dsp::StateVariableTPTFilter<float> preFilterL, preFilterR, postFilterL, postFilterR;
    OttMultiband ott;        // ★Ver2.0
    SootheResonance soothe;  // ★Ver2.0
    SparkleArp sparkleArp;

    // ★ Ver2.0: IR 生成時の音色整形パラメータ
    std::atomic<float> tiltParam{ 0.0f };
    std::atomic<float> spreadParam{ 1.0f };

    std::atomic<bool> activeEngineIsA{ true };
    float fadeVolA = 1.0f, fadeVolB = 0.0f, fadeTargetA = 1.0f, fadeTargetB = 0.0f, mix = 0.0f;
    float irVolumeLinear = 1.0f;

    // ★ Ver2.0: SPREAD ノブでステレオの広がり量を可変に（0 = モノラル寄り、1 = 従来の約2倍）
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
};