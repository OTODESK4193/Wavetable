// ==============================================================================
// Source/DSP/WavetableOscillator.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include <complex>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include "SineShaper.h"  // ★ Ver2.6: fastTanh を共有
#if defined(__AVX2__)
  #include <immintrin.h>   // ★ Ver2.5 (A): ユニゾン声の同時処理
#endif

class WavetableOscillator
{
public:
    using SIMDFloat = juce::dsp::SIMDRegister<float>;
    static constexpr int MaxVoices = 12;
    static constexpr int SimdWidth = SIMDFloat::size();
    static constexpr int MaxBlocks = (MaxVoices + SimdWidth - 1) / SimdWidth;
    // ★ Ver2.5 (A): SIMD では未使用レーンも一緒に流すため、
    //   ボイス毎の配列は MaxVoices ではなく「レーン総数」で確保する。
    //   (AVX2 なら MaxBlocks*SimdWidth = 16 > MaxVoices = 12)
    static constexpr int MaxLanes = MaxBlocks * SimdWidth;
    static constexpr int NumLevels = 10;
    // ★ Ver2.6 (T2-4): 帯域制限レベルを選び直す間隔（サンプル）。
    //   8 -> 16 にすると選択コストが半分になる。レベルは階段状にしか
    //   変わらないので、通常の音程変化なら 16 でも追従できる。
    //   （音を厳密に元へ戻したいときはここを 8 に戻すだけ）
    static constexpr int kMipInterval = 16;

    struct WavetableSet : public juce::ReferenceCountedObject {
        using Ptr = juce::ReferenceCountedObjectPtr<WavetableSet>;
        std::array<juce::AudioBuffer<float>, NumLevels> levels;
        int frameSize = 2048;
        int numFrames = 0;
        int totalSamples = 0;
        WavetableSet() = default;
    };

    // ==========================================================================
    // ★ Ver2.5 CPU/メモリ: 帯域制限タスク用のスレッドプールをプロセス全体で 1 本にする。
    //
    //   従来は `juce::ThreadPool backgroundPool{1};` をインスタンスのメンバーに
    //   していたため、ボイス 32 個ぶん = スレッド 32 本が起動時に作られていた。
    //   実際にテーブルを生成するのは voices[0] だけ（PolyVoiceManager が
    //   結果を共有する）なので、31 本は最初から最後まで何もしない。
    //   関数内 static にすることで、必要になった時点で 1 本だけ作られる。
    // ==========================================================================
    static juce::ThreadPool& sharedPool() {
        static juce::ThreadPool pool{ 1 };
        return pool;
    }

    WavetableOscillator() {
        // ★ Ver2.5: formatManager / ファクトリー波形の生成はコンストラクタでは行わない。
        //   従来はここで loadFactoryWavetable(0) を呼んでいたため、
        //   ボイス 32 個ぶん = 5.24MB x 32 = 約 168MB の確保と
        //   帯域制限 FFT 18,432 回がプラグイン起動時に走っていた。
        //   実際に使うのは PolyVoiceManager が共有する 1 セットだけなので、
        //   ここでは「無音の空セット」を持たせるだけにする。
        auto* emptySet = new WavetableSet();
        for (int i = 0; i < NumLevels; ++i) {
            emptySet->levels[i].setSize(1, 2048);
            emptySet->levels[i].clear();
        }
        emptySet->totalSamples = 2048;
        emptySet->frameSize = 2048;
        emptySet->numFrames = 1;
        currentWavetableSet = emptySet;

        for (int i = 0; i < MaxLanes; ++i) {
            laneSlowScale[i] = 0.85f + 0.30f * driftRng.nextFloat();
            laneFastScale[i] = 0.85f + 0.30f * driftRng.nextFloat();
            driftSlow[i] = driftRng.nextGaussian() * 0.5f;
            driftFast[i] = driftRng.nextGaussian() * 0.5f;
            currentDrift[i] = 0.0f;
            driftSlope[i] = 0.0f;
        }

        prepareDrift();
        resetPhase();
        // ★ Ver2.5: setUnison* 系に「値が変わったときだけ」ガードを付けたため、
        //   初期状態のテーブル（detuneRatio / panL / panR / amp / increments）は
        //   ここで必ず一度作っておく。
        recalculate();
    }

    ~WavetableOscillator() {
        (*loadJobId)++;
    }

    // ★ Ver2.5: ファイル読み込みを行うインスタンスだけがフォーマットを登録すればよい
    void ensureFormatManager() {
        if (!formatsRegistered) { formatManager.registerBasicFormats(); formatsRegistered = true; }
    }

    // ★候補B: SR変更時に再計算を強制
    // ★ Ver2.5: サンプルレートは increments に直接効くので、ここで全テーブルを作り直す
    void prepare(double sr) {
        sampleRate = std::max(1.0, sr);
        // ★ DCブロッキング係数をSR連動化 (10Hzカットオフ: 96k/192kでの低域減衰を防止)
        dcFilterCoeff = (float)std::exp(-2.0 * juce::MathConstants<double>::pi * 10.0 / sampleRate);
        prepareDrift();
        lastCalcFreq = -1.0f;
        lastPitchDecayTimeMs = -1.0f;  // ★ Ver2.5: exp キャッシュも無効化
        lastPitchMultInput = -999999.0f;
        recalculate();
    }

    void loadFactoryWavetable(int index) {
        const int myJobId = ++(*loadJobId);
        WavetableSet::Ptr newSet = new WavetableSet();
        int numFrames = 64;
        newSet->totalSamples = 2048 * numFrames;
        newSet->frameSize = 2048;
        newSet->numFrames = numFrames;

        juce::AudioBuffer<float> tempRaw(1, newSet->totalSamples);
        auto* w = tempRaw.getWritePointer(0);

        for (int f = 0; f < numFrames; ++f) {
            float posMod = f / (float)(numFrames - 1);
            for (int i = 0; i < 2048; ++i) {
                float p = i / 2048.0f;
                float val = 0.0f;
                switch (index) {
                case 0:
                    if (posMod < 0.333f) {
                        float mix = posMod * 3.0f;
                        val = std::sin(p * 6.2831853f) * (1.0f - mix) + (4.0f * std::abs(p - 0.5f) - 1.0f) * mix;
                    }
                    else if (posMod < 0.666f) {
                        float mix = (posMod - 0.333f) * 3.0f;
                        val = (4.0f * std::abs(p - 0.5f) - 1.0f) * (1.0f - mix) + (1.0f - 2.0f * p) * mix;
                    }
                    else {
                        float mix = (posMod - 0.666f) * 3.0f;
                        val = (1.0f - 2.0f * p) * (1.0f - mix) + (p < 0.5f ? 1.0f : -1.0f) * mix;
                    }
                    break;
                case 1:
                    val = p < (0.5f - posMod * 0.45f) ? 1.0f : -1.0f;
                    break;
                case 2:
                    val = std::sin(std::fmod(p * (1.0f + posMod * 7.0f), 1.0f) * 6.2831853f) * (1.0f - p);
                    break;
                case 3:
                    for (int h = 1; h <= 1 + (int)(posMod * 15.0f); ++h) val += std::sin(p * h * 6.2831853f) / (float)h;
                    break;
                case 4:
                    val = std::sin(p * 6.2831853f + std::sin(p * 6.2831853f) * (posMod * 5.0f));
                    break;
                case 5:
                    val = 1.0f - 2.0f * std::fmod(p * (1.0f + posMod * 3.0f), 1.0f);
                    break;
                case 6:
                    for (int h = 1; h <= 12; ++h) {
                        float amp = std::exp(-std::pow(std::abs((float)h - (2.0f + posMod * 10.0f)), 2.0f) * 0.5f);
                        val += std::sin(p * h * 6.2831853f) * amp;
                    }
                    break;
                case 7:
                    val = std::sin(p * 6.2831853f) + posMod * std::sin(p * 3.14159265f);
                    break;
                case 8:
                    val = std::sin(p * 6.2831853f) + posMod * std::sin(p * 3.0f * 6.2831853f) * 0.5f + posMod * posMod * std::sin(p * 5.0f * 6.2831853f) * 0.25f;
                    break;
                case 9:
                    val = std::sin(p * 6.2831853f) * (1.0f - posMod) + (juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f) * posMod;
                    break;
                case 10: // Drawbar Organ (888000000 to 888888888 morph)
                    {
                        static const float harmonics[9] = { 0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f };
                        float d1 = 1.0f; // 16'
                        float d2 = 1.0f; // 5-1/3'
                        float d3 = 1.0f; // 8'
                        float d4 = posMod;
                        float d5 = posMod * 0.9f;
                        float d6 = posMod * 0.8f;
                        float d7 = posMod * posMod * 0.7f;
                        float d8 = posMod * posMod * 0.6f;
                        float d9 = posMod * posMod * posMod * 0.5f;
                        float amps[9] = { d1, d2, d3, d4, d5, d6, d7, d8, d9 };
                        val = 0.0f;
                        for (int h = 0; h < 9; ++h)
                            val += amps[h] * std::sin(p * harmonics[h] * 6.2831853f);
                    }
                    break;
                case 11: // Brass Horns (lip reed & bell resonance formant morph)
                    {
                        val = 0.0f;
                        float centerHarm = 1.0f + posMod * 14.0f;
                        for (int h = 1; h <= 24; ++h) {
                            float dist = std::abs((float)h - centerHarm);
                            float bellWeight = std::exp(-dist * dist * 0.08f) * 1.5f;
                            float baseWeight = 1.0f / (float)h;
                            val += (baseWeight + bellWeight * posMod) * std::sin(p * h * 6.2831853f);
                        }
                    }
                    break;
                case 12: // Metallic Mallet (harmonic overtone modes for clean cyclic wavetable)
                    {
                        val = std::sin(p * 6.2831853f) * (1.0f - posMod * 0.3f);
                        val += std::sin(p * 3.0f * 6.2831853f) * (0.6f * posMod);
                        val += std::sin(p * 5.0f * 6.2831853f) * (0.35f * posMod * posMod);
                        val += std::sin(p * 9.0f * 6.2831853f) * (0.2f * posMod * posMod * posMod);
                    }
                    break;
                case 13: // Electric Piano (Sine base + tine strike 7th/14th harmonics + reed warmth)
                    {
                        float tineMix = posMod * 0.7f;
                        val = std::sin(p * 6.2831853f) * (1.0f - posMod * 0.2f);
                        val += std::sin(p * 2.0f * 6.2831853f) * (0.35f * posMod);
                        val += std::sin(p * 3.0f * 6.2831853f) * (0.25f * posMod);
                        val += std::sin(p * 7.0f * 6.2831853f) * (0.55f * tineMix);
                        val += std::sin(p * 14.0f * 6.2831853f) * (0.30f * tineMix * tineMix);
                    }
                    break;
                }
                w[f * 2048 + i] = val;
            }
            float peak = 1e-9f;
            for (int i = 0; i < 2048; ++i) peak = std::max(peak, std::abs(w[f * 2048 + i]));
            for (int i = 0; i < 2048; ++i) w[f * 2048 + i] /= peak;
        }

        for (int lvl = 0; lvl < NumLevels; ++lvl) {
            newSet->levels[lvl].setSize(1, newSet->totalSamples);
            newSet->levels[lvl].makeCopyOf(tempRaw);
        }
        currentWavetableSet = newSet;
        runBandlimitingTask(myJobId, newSet, tempRaw);
    }

    void loadCustomWavetableFile(const juce::File& file) {
        const int myJobId = ++(*loadJobId);
        if (!file.existsAsFile()) return;

        ensureFormatManager(); // ★ Ver2.5
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr) return;

        WavetableSet::Ptr newSet = new WavetableSet();
        juce::AudioBuffer<float> tempRaw(1, (int)reader->lengthInSamples);
        reader->read(&tempRaw, 0, (int)reader->lengthInSamples, 0, true, false);

        newSet->totalSamples = tempRaw.getNumSamples();
        newSet->frameSize = (newSet->totalSamples >= 2048) ? 2048 : newSet->totalSamples;
        newSet->numFrames = std::max(1, newSet->totalSamples / newSet->frameSize);

        for (int lvl = 0; lvl < NumLevels; ++lvl) {
            newSet->levels[lvl].setSize(1, newSet->totalSamples);
            newSet->levels[lvl].makeCopyOf(tempRaw);
        }
        currentWavetableSet = newSet;
        runBandlimitingTask(myJobId, newSet, tempRaw);
    }

    void loadPreviewWavetableFile(const juce::File& file) {
        if (!file.existsAsFile()) return;
        ensureFormatManager();
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr) return;

        WavetableSet::Ptr newSet = new WavetableSet();
        juce::AudioBuffer<float> tempRaw(1, (int)reader->lengthInSamples);
        reader->read(&tempRaw, 0, (int)reader->lengthInSamples, 0, true, false);

        newSet->totalSamples = tempRaw.getNumSamples();
        newSet->frameSize = (newSet->totalSamples >= 2048) ? 2048 : newSet->totalSamples;
        newSet->numFrames = std::max(1, newSet->totalSamples / newSet->frameSize);

        for (int lvl = 0; lvl < NumLevels; ++lvl) {
            newSet->levels[lvl].setSize(1, newSet->totalSamples);
            newSet->levels[lvl].makeCopyOf(tempRaw);
        }
        previewWavetableSet = newSet;
    }

    void setFormulaPreviewActive(bool active) {
        formulaPreviewActive.store(active, std::memory_order_relaxed);
    }

    void loadEmbeddedWavetableData(const void* data, size_t size) {
        const int myJobId = ++(*loadJobId);
        if (data == nullptr || size == 0) return;

        auto stream = std::make_unique<juce::MemoryInputStream>(data, size, false);
        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::AudioFormatReader> reader(wavFormat.createReaderFor(stream.release(), true));
        if (reader == nullptr) return;

        WavetableSet::Ptr newSet = new WavetableSet();
        juce::AudioBuffer<float> tempRaw(1, (int)reader->lengthInSamples);
        reader->read(&tempRaw, 0, (int)reader->lengthInSamples, 0, true, false);

        newSet->totalSamples = tempRaw.getNumSamples();
        newSet->frameSize = (newSet->totalSamples >= 2048) ? 2048 : newSet->totalSamples;
        newSet->numFrames = std::max(1, newSet->totalSamples / newSet->frameSize);

        for (int lvl = 0; lvl < NumLevels; ++lvl) {
            newSet->levels[lvl].setSize(1, newSet->totalSamples);
            newSet->levels[lvl].makeCopyOf(tempRaw);
        }
        currentWavetableSet = newSet;
        runBandlimitingTask(myJobId, newSet, tempRaw);
    }

    void runBandlimitingTask(int myJobId, WavetableSet::Ptr newSet, juce::AudioBuffer<float> tempRaw) {
        // ★ Ver2.5: removeAllJobs(true, 10) は「最大 10ms のブロッキング待ち」で、
        //   これがオーディオスレッドから呼ばれるとドロップアウトの直接原因になる。
        //   loadJobId を進めるだけで古いジョブは自分で早期 return するので、
        //   ここで待つ必要はまったくない。
        // ★ Ver2.5: loadJobId は shared_ptr で持つ。こうしておくと、
        //   オシレーターが先に破棄されてもバックグラウンドのジョブが
        //   安全にキャンセル判定を続けられる（デストラクタで待つ必要がない）。
        sharedPool().addJob([myJobId, newSet, tempRaw, jobId = loadJobId]() { // ★ 共有プールを利用
            juce::dsp::FFT fft(11);
            juce::AudioBuffer<float> workBuf(1, 4096);
            for (int lvl = 1; lvl < NumLevels; ++lvl) {
                if (myJobId != jobId->load()) return;
                for (int f = 0; f < newSet->numFrames; ++f) {
                    if (myJobId != jobId->load()) return;
                    workBuf.clear();
                    auto* workPtr = workBuf.getWritePointer(0);
                    for (int i = 0; i < 2048; ++i) {
                        size_t srcIdx = static_cast<size_t>(f) * 2048 + static_cast<size_t>(i);
                        workPtr[i] = (srcIdx < static_cast<size_t>(newSet->totalSamples)) ? tempRaw.getSample(0, static_cast<int>(srcIdx)) : 0.0f;
                    }
                    fft.performRealOnlyForwardTransform(workPtr);
                    int harmonicLimit = std::max(2, 1024 >> lvl);
                    int transitionStart = (int)(harmonicLimit * 0.8f);
                    for (int k = transitionStart; k <= 1024; ++k) {
                        float multiplier = 0.0f;
                        if (k < harmonicLimit) {
                            float fraction = (float)(k - transitionStart) / (float)(harmonicLimit - transitionStart);
                            multiplier = 0.5f * (1.0f + std::cos(fraction * juce::MathConstants<float>::pi));
                        }
                        if (k == 1024) workPtr[1] *= multiplier;
                        else { workPtr[2 * k] *= multiplier; workPtr[2 * k + 1] *= multiplier; }
                    }
                    workPtr[0] = 0.0f;
                    fft.performRealOnlyInverseTransform(workPtr);
                    float peak = 1e-9f;
                    for (int i = 0; i < 2048; ++i) peak = std::max(peak, std::abs(workPtr[i]));
                    const float normalizeScale = (peak > 1e-9f) ? (1.0f / peak) : 1.0f;
                    auto* destPtr = newSet->levels[lvl].getWritePointer(0);
                    for (int i = 0; i < 2048; ++i) {
                        size_t dstIdx = static_cast<size_t>(f) * 2048 + static_cast<size_t>(i);
                        if (dstIdx < static_cast<size_t>(newSet->totalSamples)) {
                            destPtr[dstIdx] = juce::jlimit(-1.0f, 1.0f, workPtr[i] * normalizeScale);
                        }
                    }
                }
            }
            });
    }

    void generateSingleCycle(std::array<float, 512>& displayBuffer) {
        WavetableSet::Ptr set = currentWavetableSet.get();
        if (set == nullptr || set->totalSamples == 0) { displayBuffer.fill(0.0f); return; }
        auto* ptr = set->levels[0].getReadPointer(0);
        float framePos = wtPosition * (float)std::max(0, set->numFrames - 1);
        int frameIdx = (int)framePos;
        float frameFrac = framePos - (float)frameIdx;

        size_t f0_base = static_cast<size_t>(frameIdx) * static_cast<size_t>(set->frameSize);
        size_t f1_base = static_cast<size_t>(std::min(frameIdx + 1, set->numFrames - 1)) * static_cast<size_t>(set->frameSize);

        for (int i = 0; i < 512; ++i) {
            float originalPhase = i / 512.0f;
            float phase = originalPhase;
            float mphase = phase * fmRatio; mphase -= std::floor(mphase); // ★FM比率(表示)
            float mod = 0.0f;
            if (fmWaveform == 0) mod = std::sin(mphase * juce::MathConstants<float>::twoPi);
            else if (fmWaveform == 1) mod = mphase * 2.0f - 1.0f;
            else if (fmWaveform == 2) mod = mphase < 0.5f ? 1.0f : -1.0f;
            else if (fmWaveform == 3) mod = 4.0f * std::abs(mphase - 0.5f) - 1.0f;

            float tp = phase + mod * fmAmount * 0.1f;
            tp -= std::floor(tp);

            float syncA = 1.0f, syncB = 1.0f, syncC = 1.0f;
            float fadeWidth = juce::jlimit(0.001f, 0.03f, baseFreq * 0.00001f);
            tp = applyPhaseWarp(tp, morphAMode, warpA, syncA, originalPhase, fadeWidth);
            tp = applyPhaseWarp(tp, morphBMode, warpB, syncB, originalPhase, fadeWidth);
            tp = applyPhaseWarp(tp, morphCMode, warpC, syncC, originalPhase, fadeWidth);

            tp -= std::floor(tp);
            if (!std::isfinite(tp)) tp = 0.0f;

            float floatPos = tp * set->frameSize;
            int pos = (int)floatPos;
            float frac = floatPos - (float)pos;
            float val = (getHermiteSample(ptr, f0_base, set->frameSize, pos, frac) * (1.0f - frameFrac) +
                getHermiteSample(ptr, f1_base, set->frameSize, pos, frac) * frameFrac);
            val *= (syncA * syncB * syncC);

            // ★ Ver2.2: Odd/Even（表示用。レベル 0 のテーブルを半周期ずらして読む）
            auto oeDisp = [&](float in, int mode, const WarpPrecomputed& w)
            {
                if (mode != 14) return in;
                float ph2 = tp + w.oe_offset;
                ph2 -= std::floor(ph2);
                const float fp2 = ph2 * set->frameSize;
                const int   p2  = (int)fp2;
                const float fr2 = fp2 - (float)p2;
                const float v2 = getHermiteSample(ptr, f0_base, set->frameSize, p2, fr2) * (1.0f - frameFrac)
                               + getHermiteSample(ptr, f1_base, set->frameSize, p2, fr2) * frameFrac;
                return (in + v2 * w.oe_amt) * w.oe_norm;
            };
            val = oeDisp(val, morphAMode, warpA);
            val = oeDisp(val, morphBMode, warpB);
            val = oeDisp(val, morphCMode, warpC);

            val = applyAmpWarp(val, morphAMode, warpA, originalPhase);
            val = applyAmpWarp(val, morphBMode, warpB, originalPhase);
            val = applyAmpWarp(val, morphCMode, warpC, originalPhase);
            displayBuffer[i] = val;
        }
    }

    // ★候補B: 周波数が前回と同じならパン/増分テーブルの再計算をスキップ（グライド中以外で効く。結果は同一）
    // ★ Ver2.5: 周波数変更時は「重い部分（exp2 / cos / sin）」を通らない軽量版を呼ぶ
    void setFrequency(float freqHz) { if (freqHz == lastCalcFreq) return; baseFreq = freqHz; lastCalcFreq = freqHz; recalcForFrequency(); }
    // ★ Ver2.5: 値が変わっていないときは再計算しない（毎ブロック無条件に呼ばれるため）
    void setUnisonCount(int c) {
        const int nc = juce::jlimit(1, MaxVoices, c);
        if (nc == unisonCount) return;
        unisonCount = nc; recalculate();
    }
    void setUnisonDetune(float d) {
        if (d == detuneAmount) return;
        detuneAmount = d; recalcRatios(); updateIncrements();
    }
    void setStereoWidth(float w) {
        const float nw = juce::jlimit(0.0f, 1.0f, w);
        if (nw == stereoWidth) return;
        stereoWidth = nw; recalcPan();
    }
    // ★ Ver2.0: SPECTRA8 ExcitationEngine のデチューン分散アルゴリズム
    //   0=Classic 1=Linear 2=Exp 3=Drift 4=Chorus
    void setDetuneMode(int m) {
        const int nm = juce::jlimit(0, 4, m);
        if (nm == detuneMode) return;
        detuneMode = nm;
        recalculate();
    }
    void setWavetablePosition(float pos) { wtPosition = pos; }
    float getWavetablePosition() const { return wtPosition; }
    WavetableSet::Ptr getWavetableSet() const { return currentWavetableSet; }
    void setWavetableSet(WavetableSet::Ptr newSet) { currentWavetableSet = newSet; }
    float getMorphAAmount() const { return morphAAmount; }
    float getMorphAShift() const { return morphAShift; }
    float getMorphBAmount() const { return morphBAmount; }
    float getMorphBShift() const { return morphBShift; }
    float getMorphCAmount() const { return morphCAmount; }
    float getMorphCShift() const { return morphCShift; }
    float getFMAmount() const { return fmAmount; }
    void setFMAmount(float amt) { fmAmount = amt; }
    void setFMWaveform(int shape) { fmWaveform = juce::jlimit(0, 3, shape); }
    void setFMRatio(float r) { fmRatio = juce::jlimit(0.25f, 16.0f, r); } // ★FM比率(位相同期)
    void setDriftAmount(float amt) { driftAmount = amt; }
    // ★候補A: 値が変化したときだけ、しかも該当系統のみ前計算する（出力は従来と完全に同一）
    void setMorphA(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphAMode && amt == morphAAmount && shift == morphAShift) return;
        morphAMode = mode; morphAAmount = amt; morphAShift = shift;
        precomputeWarp(warpA, morphAMode, morphAAmount, morphAShift);
    }
    void setMorphB(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphBMode && amt == morphBAmount && shift == morphBShift) return;
        morphBMode = mode; morphBAmount = amt; morphBShift = shift;
        precomputeWarp(warpB, morphBMode, morphBAmount, morphBShift);
    }
    void setMorphC(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphCMode && amt == morphCAmount && shift == morphCShift) return;
        morphCMode = mode; morphCAmount = amt; morphCShift = shift;
        precomputeWarp(warpC, morphCMode, morphCAmount, morphCShift);
    }
    void setOscOn(bool on) { oscOn = on; }
    void setWavetableLevel(float level) { wtLevel = level; }
    void setWavetablePitchOffset(float semitones) { wtPitchOffset = semitones; }
    // ★ Ver2.5 CPU: これは毎サンプル呼ばれる。P.Time が動いていないときは
    //   std::exp を計算し直す意味がないのでキャッシュする（結果はビット一致）。
    void setPitchDecay(float amount, float timeMs) {
        pitchDecayAmt = amount;
        if (timeMs != lastPitchDecayTimeMs) {
            lastPitchDecayTimeMs = timeMs;
            pitchDecayCoef = (timeMs <= 0.001f) ? 0.0f : std::exp(-6.9077f / (timeMs * 0.001f * (float)sampleRate));
        }
    }
    void setSubOn(bool on) { subOn = on; }
    void setSubWaveform(int shape) { subWaveform = juce::jlimit(0, 3, shape); }
    void setSubVolume(float vol) { subVolume = vol; }
    void setSubPitchOffset(float semitones) { subPitchOffset = semitones; }

    // ★ P.Decay (ピッチエンベロープ) をノートオン時に確実にトリガー
    void triggerPitchDecay() noexcept {
        pitchEnvState = 1.0f;
        lastPitchMultInput = -999999.0f; // キャッシュ強制更新
    }

    void resetPhase() {
        // 黄金比（共役黄金比: (sqrt(5) - 1) / 2）
        // 低食い違い数列（Weyl sequence）により、円周 [0, 1) 上に最も均等に位相を決定論的分散
        constexpr float kGoldenRatio = 0.618033988749895f;
        const bool hasCenter = (unisonCount % 2 == 1);

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                if (vIdx >= unisonCount) {
                    phases[b][i] = 0.0f;
                    modPhases[b][i] = 0.0f;
                    continue;
                }

                if (hasCenter && vIdx == 0) {
                    // 【ハイブリッド初期位相モデル】
                    // センターボイスは常に位相 0.0f（波形先頭）。
                    // 打撃感（アタックのトランジェント）と低音の芯を 100% 死守する。
                    phases[b][i] = 0.0f;
                    modPhases[b][i] = 0.0f;
                }
                else {
                    // 外側ペアは黄金比オフセットで決定論的に分散。
                    // 乱数呼び出しを完全排除し、ノートオンごとの音色再現性を 100% 保証。
                    // 位相の重複が数学的に最小化され、アタック過大クリップと直後のコム消滅を防止。
                    const int offsetIdx = hasCenter ? vIdx : (vIdx + 1);
                    const float p = static_cast<float>(offsetIdx) * kGoldenRatio;
                    const float ph = p - std::floor(p);
                    phases[b][i] = ph;
                    modPhases[b][i] = ph;
                }
            }
        }
        subPhase = 0.0f;
        subDeclickPhase = 0.0f; // ★ ノートオン・再トリガー時に直前出力からのマイクロ・クロスフェードを開始
        triggerPitchDecay();

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                fold_x1[b][i] = 0.0f;
            }
        }

        // ★ ノートオン時のDCステップ応答クリックを完全根絶するためDCフィルター状態を初期化
        dcFilterL_x1 = 0.0f; dcFilterL_y1 = 0.0f;
        dcFilterR_x1 = 0.0f; dcFilterR_y1 = 0.0f;

        // ★ 完全フリーラン設計:
        // ドリフト状態変数はノートオン時にリセットせず継続させ、
        // アナログVCO特有の自然な彷徨いを維持（レガート演奏でのピッチ息継ぎ・ブツ切りを防止）
        for (int i = 0; i < MaxLanes; ++i) {
            cachedLvl0[i] = -1; // 帯域制限レベルのみノート開始時に再計算
        }
    }

    void getSampleStereo(float& outL, float& outR, float& subL, float& subR) {
        sampleCounter++;
        outL = 0.0f; outR = 0.0f; subL = 0.0f; subR = 0.0f;
        WavetableSet::Ptr set = (formulaPreviewActive.load(std::memory_order_relaxed) && previewWavetableSet != nullptr) 
                                ? previewWavetableSet.get() 
                                : currentWavetableSet.get();
        if (set == nullptr || set->totalSamples == 0) return;

        pitchEnvState = (pitchEnvState < 0.0001f) ? 0.0f : pitchEnvState * pitchDecayCoef;
        // ★候補C: pow(2,x)→exp2 (同値・高速)
        // ★ Ver2.5 CPU: WT Pitch もピッチエンベロープも動いていない定常状態では
        //   入力が毎サンプル同じ値になる。そのときは exp2 をスキップする（ビット一致）。
        const float pitchMultInput = (wtPitchOffset + (pitchDecayAmt * pitchEnvState)) * 0.083333f;
        if (pitchMultInput != lastPitchMultInput) {
            lastPitchMultInput = pitchMultInput;
            cachedPitchMult = std::exp2(pitchMultInput);
        }
        const float dynamicPitchMult = cachedPitchMult;

        float framePos = wtPosition * (float)std::max(0, set->numFrames - 1);
        int frameIdx = (int)framePos;
        float frameFrac = framePos - (float)frameIdx;

        size_t f0_base = static_cast<size_t>(frameIdx) * static_cast<size_t>(set->frameSize);
        size_t f1_base = static_cast<size_t>(std::min(frameIdx + 1, set->numFrames - 1)) * static_cast<size_t>(set->frameSize);

        // ==================================================================
        // ★ Ver2.5 CPU: 帯域制限レベルの読み出しポインタを 1 回だけ解決する。
        //
        //   従来は `set->levels[lvl0].getReadPointer(0)` を
        //   【ユニゾン声ごと・毎サンプル】に呼んでいた。中身は
        //     1) AudioBuffer オブジェクト (levels[lvl0]) を読む
        //     2) そこから channels ポインタを読む
        //     3) さらに channels[0] を読む
        //   という依存ロードの連鎖で、ユニゾン 7・2 レベル補間なら
        //   1 サンプルあたり最大 14 回発生していた。
        //   ポインタはこの呼び出しの間ずっと変わらないので、先に配列へ取っておく。
        //   読む値はまったく同じなので出力はビット一致。
        // ==================================================================
        const float* levelPtr[NumLevels];
        for (int lv = 0; lv < NumLevels; ++lv) levelPtr[lv] = set->levels[lv].getReadPointer(0);
        const int frameSizeL = set->frameSize;   // ループ内で毎回読まないよう控えておく

        // ★ Ver2.5: 合算だけは従来どおり本物の SIMD 命令で行う。
        //
        //   ここをスカラーの `acc[i] += vAmp[i] * pan[i]` に書き換えると、
        //   コンパイラが積和を FMA 命令に融合してしまい（GCC の -ffp-contract=fast /
        //   MSVC の /fp:fast は既定で融合する）、途中の丸めが 1 回減って
        //   結果が元と変わってしまう。実測でユニゾン 9 以上のときだけ
        //   最大 4.8e-07 ずれることを確認した（ブロックが 2 つになり、
        //   加算の相手が 0 でなくなるため）。
        //   JUCE の SIMDRegister は intrinsics なので融合されない。
        //   よって「スカラー処理は素の配列 / 合算は SIMD」が正解になる。
        SIMDFloat outL_simd(0.0f), outR_simd(0.0f);
        int numBlocks = (unisonCount + SimdWidth - 1) / SimdWidth;

        float fadeWidth = juce::jlimit(0.001f, 0.03f, baseFreq * 0.00001f);
        bool hasMorph = (morphAMode != 0 || morphBMode != 0 || morphCMode != 0);
        // ==================================================================
        // ★ Ver2.6 (T1-2): 実際に効くスロットだけを詰めておく。
        //
        //   従来は applyPhaseWarp / applyAmpWarp をユニゾン声ごとに 3 回ずつ、
        //   合計 6 回呼んでいた。使っていないスロットは中で即 return するだけだが、
        //   呼び出しと分岐のコストは残る（ユニゾン 7 なら毎サンプル 42 回）。
        //
        //   ★ 位相ワープは mode 1..13 すべてが対象。
        //     5..13 は変形こそしないが「フレーム端のクロスフェード」を通るため、
        //     FM が掛かっていると値が変わる。ここを外すと音が変わるので必ず含める。
        //   ★ 振幅ワープは mode 5/6/7/15 のみ。
        //
        //   スキップするのは「元々そのまま返っていた」呼び出しだけなのでビット一致。
        // ==================================================================
        const int   morphModes[3] = { morphAMode, morphBMode, morphCMode };
        const WarpPrecomputed* const morphWarps[3] = { &warpA, &warpB, &warpC };
        int pwIdx[3]; int numPhaseWarps = 0;   // 位相ワープが要るスロット
        int awIdx[3]; int numAmpWarps   = 0;   // 振幅ワープが要るスロット
        if (hasMorph) {   // ★ Morph 未使用時はこの準備自体も不要
            for (int k = 0; k < 3; ++k) {
                const int md = morphModes[k];
                if (md >= 1 && md <= 13)              pwIdx[numPhaseWarps++] = k;
                if ((md >= 5 && md <= 7) || md == 15) awIdx[numAmpWarps++]   = k;
            }
        }
        float warpSlope = 1.0f;
        if (hasMorph) {
            for (int k = 0; k < 3; ++k) {
                if (morphModes[k] > 0) warpSlope *= morphWarps[k]->max_slope;
            }
            warpSlope = std::clamp(warpSlope, 1.0f, 8.0f);
        }

        // ★ Ver2.2: Odd/Even を使っているスロットがあるときだけ 2 回目のテーブル読みを行う
        const bool oeActive = (morphAMode == 14 || morphBMode == 14 || morphCMode == 14);

        bool fmActive = (std::abs(fmAmount) > 1.0e-6f); // ★候補D: FMオフ時はFM変調の計算を丸ごとスキップ(出力は完全一致)

#if defined(__AVX2__)
        // ==================================================================
        // ★ Ver2.5 (A): 8 レーンぶんのテーブル読み出しを 1 回で行う共通ルーチン。
        //   Morph あり / なしの両方の経路から呼ぶ（実体を 1 つにして食い違いを防ぐ）。
        //   前提: 全レーンの帯域制限レベルが同じであること（呼ぶ側で確認する）。
        // ==================================================================
        auto simdReadLanes = [&](const float* tpArr, int lvlB, const float* lvlFracArr,
                                 bool anyLvlFrac, float* outVal) noexcept
        {
            __m256 tpv = _mm256_load_ps(tpArr);
            tpv = _mm256_sub_ps(tpv, _mm256_floor_ps(tpv));
            // 浮動小数点丸め誤差による 1.0f 到達を確実に 0.0f にラップ
            const __m256 oneF = _mm256_set1_ps(1.0f);
            const __m256 cmpGeOne = _mm256_cmp_ps(tpv, oneF, _CMP_GE_OQ);
            tpv = _mm256_blendv_ps(tpv, _mm256_setzero_ps(), cmpGeOne);
            // NaN / Inf は 0 にする（スカラー版の isfinite ガードと同じ意図）
            tpv = _mm256_and_ps(tpv, _mm256_cmp_ps(tpv, tpv, _CMP_ORD_Q));

            const __m256  fPos = _mm256_mul_ps(tpv, _mm256_set1_ps((float)frameSizeL));
            const __m256  fl   = _mm256_floor_ps(fPos);
            const __m256i pos  = _mm256_cvttps_epi32(fl);
            const __m256  frv  = _mm256_sub_ps(fPos, fl);

            const __m256i mk  = _mm256_set1_epi32(frameSizeL - 1);
            const __m256i one = _mm256_set1_epi32(1);
            const __m256i two = _mm256_set1_epi32(2);
            const __m256i i0 = _mm256_and_si256(_mm256_sub_epi32(pos, one), mk);
            const __m256i i1 = _mm256_and_si256(pos, mk);
            const __m256i i2 = _mm256_and_si256(_mm256_add_epi32(pos, one), mk);
            const __m256i i3 = _mm256_and_si256(_mm256_add_epi32(pos, two), mk);

            const __m256 ffv  = _mm256_set1_ps(frameFrac);
            const __m256 iffv = _mm256_set1_ps(1.0f - frameFrac);
            auto readLevel8 = [&](const float* B) -> __m256 {
                const __m256 a = herm8(B + f0_base, i0, i1, i2, i3, frv);
                if (frameFrac <= 0.0f) return a;   // スカラー版 sampleLevel と同じ早期打ち切り
                const __m256 bb = herm8(B + f1_base, i0, i1, i2, i3, frv);
                return _mm256_add_ps(_mm256_mul_ps(a, iffv), _mm256_mul_ps(bb, ffv));
            };

            __m256 v = readLevel8(levelPtr[lvlB]);
            if (anyLvlFrac) {
                const __m256 v1 = readLevel8(levelPtr[lvlB + 1]);
                const __m256 lf = _mm256_load_ps(lvlFracArr);
                v = _mm256_add_ps(_mm256_mul_ps(v, _mm256_sub_ps(_mm256_set1_ps(1.0f), lf)),
                                  _mm256_mul_ps(v1, lf));
            }
            _mm256_store_ps(outVal, v);
        };

        // 全レーンのレベルが揃っているか（揃っていれば SIMD が使える）
        auto lanesShareLevel = [&](int blk, int nLanes) noexcept -> int {
            static constexpr int kSimdMinLanes = 3; // 実測の分岐点（uni<=2 では逆効果）
            if (nLanes < kSimdMinLanes) return -1;
            const int lvlB = cachedLvl0[blk * SimdWidth];
            if (lvlB < 0) return -1;
            for (int i = 1; i < nLanes; ++i)
                if (cachedLvl0[blk * SimdWidth + i] != lvlB) return -1;
            return lvlB;
        };
#endif

        // ★ Carson's Rule に基づく FM 帯域拡大係数の算出
        float fmExpansionFactor = 1.0f;
        if (fmActive) {
            float waveSlopeFactor = 1.0f;
            if (fmWaveform == 1)      waveSlopeFactor = 1.25f; // Saw: 高調波マージン
            else if (fmWaveform == 2) waveSlopeFactor = 1.5f;  // Square: 矩形波マージン
            else if (fmWaveform == 3) waveSlopeFactor = 1.0f;  // Triangle
            
            // I = 2 * pi * (fmAmount * 0.1) ≈ 0.62831853 * fmAmount
            const float modIndex = 0.62831853f * std::abs(fmAmount) * waveSlopeFactor;
            fmExpansionFactor = 1.0f + modIndex * fmRatio;
        }
        const float totalSlope = warpSlope * fmExpansionFactor;

        // ★ 32サンプル毎の Dual-Band OU ドリフト目標値更新 & 線形補間スロープ算出
        if ((sampleCounter & 31) == 0) {
            for (int vIdx = 0; vIdx < unisonCount; ++vIdx) {
                if (driftAmount > 0.0001f) {
                    // Dual-Band OU 過程の厳密離散化漸化式
                    driftSlow[vIdx] = ou_a_slow * driftSlow[vIdx] + ou_b_slow * driftRng.nextGaussian();
                    driftFast[vIdx] = ou_a_fast * driftFast[vIdx] + ou_b_fast * driftRng.nextGaussian();

                    // 熱彷徨 75% + 回路フリッカ 25%
                    const float combined = (driftSlow[vIdx] * laneSlowScale[vIdx] * 0.75f)
                                         + (driftFast[vIdx] * laneFastScale[vIdx] * 0.25f);

                    const float cents = combined * driftAmount * kDriftMaxCents;
                    float targetDrift = std::exp2(cents * (1.0f / 1200.0f)) - 1.0f;
                    targetDrift += detuneModeDeviation(vIdx);

                    driftSlope[vIdx] = (targetDrift - currentDrift[vIdx]) * (1.0f / 32.0f);
                } else {
                    float targetDrift = detuneModeDeviation(vIdx);
                    driftSlope[vIdx] = (targetDrift - currentDrift[vIdx]) * (1.0f / 32.0f);
                }
            }
        }

        for (int b = 0; b < numBlocks; ++b) {
            const float* p = phases[b];
            const int lanes = juce::jlimit(0, SimdWidth, unisonCount - b * SimdWidth);
            alignas(32) float tp_simd[SimdWidth];
            for (int i = 0; i < SimdWidth; ++i) tp_simd[i] = p[i];

            if (fmActive) {
                const float safeFmAmt = std::isfinite(fmAmount) ? juce::jlimit(0.0f, 20.0f, fmAmount) : 0.0f;
                const float fmScale = safeFmAmt * 0.1f;
                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const float step_c = increments[b][i] * dynamicPitchMult * (1.0f + currentDrift[vIdx]);
                    const float dt_m = juce::jlimit(0.00001f, 0.49f, step_c * fmRatio);

                    float pVal = modPhases[b][i];
                    float mVal = 0.0f;

                    if (fmWaveform == 0) {
                        // [Sine] 四分周期対称ミニマックス多項式 (端点段差ゼロ, THD < -130dB)
                        float pv = pVal;
                        float sign = 1.0f;
                        if (pv >= 0.5f) { pv -= 0.5f; sign = -1.0f; }
                        if (pv > 0.25f) { pv = 0.5f - pv; }
                        const float x = pv * 6.28318530718f;
                        const float x2 = x * x;
                        mVal = sign * (x * (1.0f - x2 * (0.16666657f - x2 * (0.00833308f - x2 * 0.0001984f))));
                    }
                    else if (fmWaveform == 1) {
                        // [Saw] PolyBLEP 帯域制限鋸歯状波
                        mVal = pVal * 2.0f - 1.0f;
                        mVal -= polyBlep(pVal, dt_m);
                    }
                    else if (fmWaveform == 2) {
                        // [Square] PolyBLEP 帯域制限矩形波
                        mVal = (pVal < 0.5f) ? 1.0f : -1.0f;
                        mVal += polyBlep(pVal, dt_m);
                        float p2 = pVal + 0.5f;
                        if (p2 >= 1.0f) p2 -= 1.0f;
                        mVal -= polyBlep(p2, dt_m);
                    }
                    else if (fmWaveform == 3) {
                        // [Triangle] C1 平滑化三角波
                        float tri = 4.0f * std::abs(pVal - 0.5f) - 1.0f;
                        float dMid = std::abs(pVal - 0.5f);
                        if (dMid < dt_m) {
                            float u = dMid / dt_m;
                            tri += dt_m * (1.0f - u) * (1.0f - u) * 2.0f;
                        }
                        float dEdge = (pVal > 0.5f) ? (1.0f - pVal) : pVal;
                        if (dEdge < dt_m) {
                            float u = dEdge / dt_m;
                            tri -= dt_m * (1.0f - u) * (1.0f - u) * 2.0f;
                        }
                        mVal = tri;
                    }

                    tp_simd[i] = p[i] + mVal * fmScale;

                    pVal += dt_m;
                    pVal -= std::floor(pVal);
                    modPhases[b][i] = pVal;
                }
            }

            alignas(32) float vAmp[SimdWidth] = {};
            alignas(32) float nextP[SimdWidth] = {};

            if (hasMorph) {
                alignas(32) float stepA[SimdWidth] = {};
                alignas(32) float wTp[SimdWidth]   = {};
                alignas(32) float lvlFracA[SimdWidth] = {};
                float sgain[SimdWidth]  = {};
                float origPh[SimdWidth] = {};

                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const float originalPhase = p[i];

                    // 毎サンプル滑らかに線形遷移 (Jitter Free)
                    currentDrift[vIdx] += driftSlope[vIdx];

                    const float step = increments[b][i] * dynamicPitchMult * (1.0f + currentDrift[vIdx]);
                    stepA[i] = step;
                    int lvl0 = cachedLvl0[vIdx]; float lvlFrac = cachedLvlFrac[vIdx];
                    if ((sampleCounter & (kMipInterval - 1)) == 0 || lvl0 < 0) {
                        // ★ Warp位相傾斜とFM Carson帯域拡大を掛け合わせた真の実効ステップ
                        const float effectiveStep = juce::jlimit(1.0e-6f, 0.499f, step * totalSlope);
                        float maxH = (float)sampleRate / (2.0f * std::max(1.0f, effectiveStep * (float)sampleRate));
                        if (!std::isfinite(maxH)) maxH = 1.0f;

                        lvl0 = 0; float hL = 1024.0f;
                        while (lvl0 < NumLevels - 2 && (hL * 0.5f) > maxH) { lvl0++; hL *= 0.5f; }
                        lvlFrac = (hL > maxH) ? juce::jlimit(0.0f, 1.0f, (hL - maxH) / (hL * 0.5f)) : 0.0f;
                        cachedLvl0[vIdx] = lvl0; cachedLvlFrac[vIdx] = lvlFrac;
                    }
                    lvlFracA[i] = lvlFrac;

                    float tp = tp_simd[i];
                    tp -= std::floor(tp);
                    if (tp >= 1.0f) tp = 0.0f;
                    if (!std::isfinite(tp)) tp = 0.0f;

                    // ★ Ver2.6 (T1-2): 効くスロットだけ呼ぶ（順序は A -> B -> C のまま）
                    float sg = 1.0f;
                    for (int k = 0; k < numPhaseWarps; ++k) {
                        const int m = pwIdx[k];
                        tp = applyPhaseWarp(tp, morphModes[m], *morphWarps[m], sg, originalPhase, fadeWidth);
                    }

                    tp -= std::floor(tp);
                    if (tp >= 1.0f) tp = 0.0f;
                    if (!std::isfinite(tp)) tp = 0.0f;

                    wTp[i]   = tp;
                    sgain[i] = sg;
                    origPh[i] = originalPhase;
                }

                // --- (2) テーブル読み出し ---
                alignas(32) float valA[SimdWidth] = {};
                bool readDone = false;
#if defined(__AVX2__)
                {
                    const int lvlB = lanesShareLevel(b, lanes);
                    if (lvlB >= 0) {
                        bool anyLvlFrac = false;
                        for (int i = 0; i < lanes; ++i) if (lvlFracA[i] > 0.0f) anyLvlFrac = true;
                        simdReadLanes(wTp, lvlB, lvlFracA, anyLvlFrac, valA);
                        readDone = true;
                    }
                }
#endif
                if (!readDone) {
                    for (int i = 0; i < lanes; ++i) {
                        const int vIdx = b * SimdWidth + i;
                        const int lvl0 = cachedLvl0[vIdx]; const float lvlFrac = lvlFracA[i];
                        const float tp = wTp[i];
                        float fPos = tp * frameSizeL; int pos = (int)fPos; float frac = fPos - (float)pos;
                        const float* p0 = levelPtr[lvl0];
                        float v0 = sampleLevel(p0, f0_base, f1_base, frameSizeL, pos, frac, frameFrac);
                        if (lvlFrac > 0.0f) { // ★候補E: 第2ミップレベルは必要なときだけ補間
                            const float* p1 = levelPtr[lvl0 + 1];
                            float v1 = sampleLevel(p1, f0_base, f1_base, frameSizeL, pos, frac, frameFrac);
                            valA[i] = v0 * (1.0f - lvlFrac) + v1 * lvlFrac;
                        } else {
                            valA[i] = v0;
                        }
                    }
                }

                // --- (3) 振幅系 ---
                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const int lvl0 = cachedLvl0[vIdx];
                    const float originalPhase = origPh[i];
                    const float tp = wTp[i];
                    float val = valA[i] * sgain[i];

                    // ★ Ver2.2: Odd/Even はテーブルをもう一度読む必要があるため
                    //   振幅ワープより先に適用する（使っていなければ読みは発生しない）
                    if (oeActive) {
                        val = applyOddEven(val, morphAMode, warpA, levelPtr, frameSizeL, f0_base, f1_base, frameFrac, lvl0, lvlFracA[i], tp);
                        val = applyOddEven(val, morphBMode, warpB, levelPtr, frameSizeL, f0_base, f1_base, frameFrac, lvl0, lvlFracA[i], tp);
                        val = applyOddEven(val, morphCMode, warpC, levelPtr, frameSizeL, f0_base, f1_base, frameFrac, lvl0, lvlFracA[i], tp);
                    }

                    // ★ Ver2.6 (T1-2): 効くスロットだけ呼ぶ（順序は A -> B -> C のまま）
                    for (int k = 0; k < numAmpWarps; ++k) {
                        const int m = awIdx[k];
                        val = applyAmpWarp(val, morphModes[m], *morphWarps[m], originalPhase, &fold_x1[b][i]);
                    }

                    vAmp[i] = oscOn ? val * amp[b][i] : 0.0f;
                    float pNext = p[i] + stepA[i];
                    pNext -= std::floor(pNext);
                    nextP[i] = pNext;
                }
            } else {
                // ★ Ver2.5 (A): ドリフトと帯域制限レベルの更新は従来どおりスカラーで先に済ませ、
                //   そのあとの「テーブル読み出し」だけを SIMD にできるようにする。
                alignas(32) float stepA[SimdWidth] = {};
                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;

                    // 毎サンプル滑らかに線形遷移 (Jitter Free)
                    currentDrift[vIdx] += driftSlope[vIdx];

                    const float step = increments[b][i] * dynamicPitchMult * (1.0f + currentDrift[vIdx]);
                    stepA[i] = step;
                    int lvl0 = cachedLvl0[vIdx]; float lvlFrac = cachedLvlFrac[vIdx];
                    if ((sampleCounter & (kMipInterval - 1)) == 0 || lvl0 < 0) {
                        // ★ Warp位相傾斜とFM Carson帯域拡大を掛け合わせた真の実効ステップ
                        const float effectiveStep = juce::jlimit(1.0e-6f, 0.499f, step * totalSlope);
                        float maxH = (float)sampleRate / (2.0f * std::max(1.0f, effectiveStep * (float)sampleRate));
                        if (!std::isfinite(maxH)) maxH = 1.0f;

                        lvl0 = 0; float hL = 1024.0f;
                        while (lvl0 < NumLevels - 2 && (hL * 0.5f) > maxH) { lvl0++; hL *= 0.5f; }
                        lvlFrac = (hL > maxH) ? juce::jlimit(0.0f, 1.0f, (hL - maxH) / (hL * 0.5f)) : 0.0f;
                        cachedLvl0[vIdx] = lvl0; cachedLvlFrac[vIdx] = lvlFrac;
                    }
                }

                bool usedSimd = false;
#if defined(__AVX2__)
                // ★ Ver2.5 (A): ユニゾン声 8 本を AVX2 で一括読み出し
                {
                    const int lvlB = lanesShareLevel(b, lanes);
                    if (lvlB >= 0) {
                        alignas(32) float lvlFracA[SimdWidth] = {};
                        bool anyLvlFrac = false;
                        for (int i = 0; i < lanes; ++i) {
                            lvlFracA[i] = cachedLvlFrac[b * SimdWidth + i];
                            if (lvlFracA[i] > 0.0f) anyLvlFrac = true;
                        }
                        alignas(32) float valA[SimdWidth] = {};
                        simdReadLanes(tp_simd, lvlB, lvlFracA, anyLvlFrac, valA);

                        for (int i = 0; i < lanes; ++i) {
                            vAmp[i] = oscOn ? valA[i] * amp[b][i] : 0.0f;
                            float pNext = p[i] + stepA[i];
                            pNext -= std::floor(pNext);
                            nextP[i] = pNext;
                        }
                        usedSimd = true;
                    }
                }
#endif
                if (!usedSimd)
                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const float step = stepA[i];
                    const int lvl0 = cachedLvl0[vIdx]; const float lvlFrac = cachedLvlFrac[vIdx];

                    float tp = tp_simd[i];
                    tp -= std::floor(tp);
                    if (tp >= 1.0f) tp = 0.0f;
                    if (!std::isfinite(tp)) tp = 0.0f;

                    float fPos = tp * frameSizeL; int pos = (int)fPos; float frac = fPos - (float)pos;
                    const float* p0 = levelPtr[lvl0];   // ★ Ver2.5: 解決済みポインタ
                    float v0 = sampleLevel(p0, f0_base, f1_base, frameSizeL, pos, frac, frameFrac);
                    float val;
                    if (lvlFrac > 0.0f) { // ★候補E: 第2ミップレベルは必要なときだけ補間(lvlFrac==0なら結果一致)
                        const float* p1 = levelPtr[lvl0 + 1];
                        float v1 = sampleLevel(p1, f0_base, f1_base, frameSizeL, pos, frac, frameFrac);
                        val = v0 * (1.0f - lvlFrac) + v1 * lvlFrac;
                    } else {
                        val = v0;
                    }

                    vAmp[i] = oscOn ? val * amp[b][i] : 0.0f;
                    float pNext = p[i] + step;
                    pNext -= std::floor(pNext);
                    nextP[i] = pNext;
                }
            }
            // ★ Ver2.5: 合算は従来と同じ SIMD 命令（乗算 -> 加算）で行う。
            //   使っていないレーンは vAmp = 0 / panL・panR = 0 なので寄与しない。
            const SIMDFloat vA = SIMDFloat::fromRawArray(vAmp);
            outL_simd += vA * SIMDFloat::fromRawArray(panL[b]);
            outR_simd += vA * SIMDFloat::fromRawArray(panR[b]);
            // 位相は使ったレーンだけ書き戻す（未使用レーンは従来どおり据え置き）
            for (int i = 0; i < lanes; ++i) phases[b][i] = nextP[i];
        }

        float finalL = 0.0f, finalR = 0.0f;
        for (int i = 0; i < SimdWidth; ++i) {
            finalL += outL_simd.get((size_t)i) * wtLevel;
            finalR += outR_simd.get((size_t)i) * wtLevel;
        }
        
        float nextL = finalL - dcFilterL_x1 + dcFilterCoeff * dcFilterL_y1;
        dcFilterL_x1 = finalL; dcFilterL_y1 = nextL;
        
        float nextR = finalR - dcFilterR_x1 + dcFilterCoeff * dcFilterR_y1;
        dcFilterR_x1 = finalR; dcFilterR_y1 = nextR;
        
        outL = nextL; outR = nextR;

        if (subOn && subVolume > 1.0e-5f) {
            // ★ Sub Pitch: OSC の Pitch からは独立、M.Pitch (baseFreq に反映済み) の影響は受ける
            const float subPitchSemi = subPitchOffset + (pitchDecayAmt * pitchEnvState);
            const float subFreq = baseFreq * std::exp2(subPitchSemi * 0.0833333f);
            const float dt = juce::jlimit(0.00001f, 0.49f, subFreq / (float)sampleRate);

            subPhase += dt;
            subPhase -= std::floor(subPhase);

            float rs = 0.0f;
            switch (subWaveform) {
            case 0: // Sine
                rs = std::sin(subPhase * juce::MathConstants<float>::twoPi);
                break;

            case 1: // Triangle (ゼロクロス同期 0スタート + 帯域制限)
            {
                float tri;
                if (subPhase < 0.25f)
                    tri = 4.0f * subPhase;
                else if (subPhase < 0.75f)
                    tri = 2.0f - 4.0f * subPhase;
                else
                    tri = 4.0f * subPhase - 4.0f;
                rs = tri;
                break;
            }

            case 2: // Square (PolyBLEP アンチエイリアシング)
            {
                rs = (subPhase < 0.5f) ? 1.0f : -1.0f;
                rs += polyBlep(subPhase, dt);
                float t2 = subPhase + 0.5f;
                t2 -= std::floor(t2);
                rs -= polyBlep(t2, dt);
                break;
            }

            case 3: // Saw (PolyBLEP アンチエイリアシング)
            {
                rs = 2.0f * subPhase - 1.0f;
                rs -= polyBlep(subPhase, dt);
                break;
            }
            }

            // ==========================================================
            // ★ SUB専用 マイクロ・クロスフェード (De-click 兼 アタックスムーザー)
            // ==========================================================
            // 再トリガー時やボイススチール時に位相がリセットされても、
            // 直前の出力値 (subLastOutput) から新しい位相の波形 (rs) へ
            // 約2.5ms かけて滑らかなコサイン補間でクロスフェードさせる。
            // これにより、連打時のDCステップ不連続ノイズ（プチプチ音）を数学的に根絶。
            if (subDeclickPhase < 1.0f) {
                subDeclickPhase += 1.0f / (0.0025f * (float)sampleRate);
                if (subDeclickPhase >= 1.0f) {
                    subDeclickPhase = 1.0f;
                } else {
                    const float fade = 0.5f - 0.5f * std::cos(subDeclickPhase * juce::MathConstants<float>::pi);
                    rs = subLastOutput * (1.0f - fade) + rs * fade;
                }
            }
            subLastOutput = rs;
            // ==========================================================

            // ★ 250Hz 固定 LPF を完全撤廃！
            // PolyBLEP によりエイリアシングが数学的に排除されたため、
            // 高音域でも音がこもらず、サイン波の不当減衰・位相遅延もなく、
            // Vital に匹敵するクリスピーかつ極太のサブベースをダイレクト出力
            subL = rs * subVolume;
            subR = rs * subVolume;
        }
    }

private:
    double sampleRate = 44100.0;
    float dcFilterCoeff = 0.99857f; // ★ 10Hz HPF (SR連動)
    float baseFreq = 440.0f, detuneAmount = 0.0f, stereoWidth = 1.0f, wtPosition = 0.0f, fmAmount = 0.0f, driftAmount = 0.0f;
    float lastCalcFreq = -1.0f; // ★候補B: recalculate済みの周波数を記録（センチネル -1 で初回/SR変更時に必ず計算）
    int unisonCount = 1, fmWaveform = 0;
    float fmRatio = 1.0f; // ★FM比率(位相同期: modPhase = fmod(carrierPhase*ratio,1))
    bool oscOn = true, subOn = true;
    int morphAMode = 0, morphBMode = 0, morphCMode = 0;
    float morphAAmount = 0.0f, morphBAmount = 0.0f, morphCAmount = 0.0f;
    float morphAShift = 0.0f, morphBShift = 0.0f, morphCShift = 0.0f;
    float wtLevel = 1.0f, wtPitchOffset = 0.0f, pitchDecayAmt = 0.0f, pitchDecayCoef = 0.0f, pitchEnvState = 0.0f;
    int subWaveform = 0; float subVolume = 0.0f, subPitchOffset = -12.0f, subPhase = 0.0f, subLpfState = 0.0f;
    float subLastOutput = 0.0f;     // ★ SUBディクリック用: 直前の出力値
    float subDeclickPhase = 1.0f;   // ★ SUBディクリック用: フェード進捗 (0.0=開始, 1.0=完了)
    std::array<float, MaxLanes> driftPhase = { 0 }, driftRate = { 0 };
    std::array<float, MaxLanes> currentDrift = { 0 };

    // --- 高速・スレッドセーフな 32-bit Xorshift PRNG ---
    struct FastRng {
        uint32_t state = 2463534242u;
        inline float nextFloat() noexcept {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return (state & 0x00FFFFFFu) * (1.0f / 16777216.0f);
        }
        inline float nextGaussian() noexcept {
            return (nextFloat() + nextFloat() + nextFloat() - 1.5f) * 2.0f;
        }
    };
    FastRng driftRng;

    // --- Dual-Band Ornstein-Uhlenbeck ドリフトエンジン ---
    static constexpr float kDriftMaxCents = 15.0f;
    std::array<float, MaxLanes> driftSlow = { 0 };
    std::array<float, MaxLanes> driftFast = { 0 };
    std::array<float, MaxLanes> driftSlope = { 0 };
    float ou_a_slow = 0.998f, ou_b_slow = 0.063f;
    float ou_a_fast = 0.940f, ou_b_fast = 0.341f;
    std::array<float, MaxLanes> laneSlowScale = { 0 };
    std::array<float, MaxLanes> laneFastScale = { 0 };

    void prepareDrift() {
        const float dt = 32.0f / (float)sampleRate;
        // Slow Drift: 時定数 tau ≈ 4.0秒 (theta = 0.25) -> 雄大な熱彷徨
        const float theta_slow = 0.25f;
        ou_a_slow = std::exp(-theta_slow * dt);
        ou_b_slow = std::sqrt(std::max(0.0f, 1.0f - ou_a_slow * ou_a_slow));

        // Fast Flutter: 時定数 tau ≈ 0.25秒 (theta = 4.0) -> 回路フリッカ雑音
        const float theta_fast = 4.0f;
        ou_a_fast = std::exp(-theta_fast * dt);
        ou_b_fast = std::sqrt(std::max(0.0f, 1.0f - ou_a_fast * ou_a_fast));
    }

    // ★ Ver2.5 CPU: 毎サンプルの exp / exp2 をスキップするためのキャッシュ
    float lastPitchDecayTimeMs = -1.0f;
    float lastPitchMultInput = -999999.0f;
    float cachedPitchMult = 1.0f;
    // ★ Ver2.5 CPU: recalculate() 分割用。exp2(cents*p/1200) をここに保持する。
    std::array<float, MaxLanes> detuneRatio = { 0 };
    float lastPanWTerm = -1.0e30f;
    int   lastPanUnison = -1;

    // ★Ver2.0: SPECTRA8 ExcitationEngine 由来のデチューン分散
    int detuneMode = 0; // 0=Classic 1=Linear 2=Exp 3=Drift 4=Chorus
    std::array<float, MaxLanes> detunePos = { 0 };
    std::array<float, MaxLanes> unisonDriftVal = { 0 };
    std::array<float, MaxLanes> unisonChorusPhase = { 0 };
    juce::Random detuneRng;
    // ★候補F: 帯域制限レベル選択(除算+whileループ)の結果をボイス毎にキャッシュし、毎サンプルではなく間引いて更新
    std::array<int, MaxLanes> cachedLvl0 = { 0 };
    std::array<float, MaxLanes> cachedLvlFrac = { 0 };
    int sampleCounter = 0;
    alignas(32) float fold_x1[MaxBlocks][SimdWidth] = {}; // ★ Mode 5 1次ADAA用前回値

    // ★ PolyBLEP (Polynomial Band-Limited Step) 補正関数
    // 不連続点（0..dt および 1-dt..1）における高次多項式平滑化
    static inline float polyBlep(float t, float dt) noexcept {
        if (t < dt) {
            float u = t / dt;
            return u + u - u * u - 1.0f; // -1 .. 0
        }
        else if (t > 1.0f - dt) {
            float u = (t - 1.0f) / dt;
            return u * u + u + u + 1.0f; // 0 .. 1
        }
        return 0.0f;
    }

    static inline float triangleAntiderivative(float x) noexcept {
        float y = (x + 1.0f) * 0.25f;
        float z = y - std::floor(y);
        float g = (z < 0.5f) ? (2.0f * z * z - z) : (3.0f * z - 2.0f * z * z - 1.0f);
        return 4.0f * g;
    }

    static inline float tanhAntiderivative(float x) noexcept {
        float ax = std::abs(x);
        if (ax < 16.0f) {
            return std::log(std::cosh(ax));
        }
        return ax - 0.69314718056f; // ln(2)
    }

    struct WarpPrecomputed {
        float max_slope = 1.0f; // ★ 3-1: ミップマップ選択用の最大位相傾斜
        float bend_b = 1.0f;
        float bend_sym = 0.5f;
        std::array<float, 129> bend_lut{}; // ★ Mode 1 高速化用 LUT (128区間)
        float sync_c = 0.5f;
        float sync_pw = 0.5f;
        float sync_pw_recip = 2.0f;
        float sync_pw_inv_recip = 2.0f;
        float asym_pt = 0.5f;
        float asym_mirror_pos = 0.5f;
        float asym_m_mul1 = 1.0f;
        float asym_m_mul2 = 1.0f;
        float asym_abs_amt = 0.0f;
        float asym_one_minus_amt = 1.0f;
        bool asym_amt_neg = false;
        
        float fold_drive = 1.0f;   // ★Ver2.0
        float fold_centre = 0.0f;  // ★Ver2.0
        float fold_abs_amt = 0.0f;
        float fold_one_minus_amt = 1.0f;
        
        float quant_st = 4.0f;
        float quant_st_recip = 0.25f;
        float quant_abs_amt = 0.0f;
        float quant_one_minus_amt = 1.0f;
        
        float sat_dr_mul = 1.0f;
        float sat_shift_half = 0.0f;
        float sat_abs_amt = 0.0f;        // ★Ver2.0
        float sat_one_minus_amt = 1.0f;  // ★Ver2.0
        bool sat_amt_pos = true;

        // ★ Ver2.2 モード 14: Odd/Even（偶数・奇数倍音バランス）
        float oe_offset = 0.5f;   // 2 回目に読む位相のオフセット
        float oe_amt    = 0.0f;   // 符号つき混合量（- で奇数寄り / + で偶数寄り）
        float oe_norm   = 1.0f;   // 音量の正規化係数

        // ★ Ver2.2 モード 15: Ring Lock（音程に同期したリングモジュレーション）
        float ring_ratio         = 1.0f;
        float ring_abs_amt       = 0.0f;
        float ring_one_minus_amt = 1.0f;
    };
    
    WarpPrecomputed warpA, warpB, warpC;

    float dcFilterL_x1 = 0.0f, dcFilterL_y1 = 0.0f;
    float dcFilterR_x1 = 0.0f, dcFilterR_y1 = 0.0f;

    juce::AudioFormatManager formatManager;

    // ★ Ver2.5: インスタンス毎の ThreadPool は廃止（sharedPool() へ統合）。
    //   従来はボイス 32 個ぶん = スレッド 32 本が起動時に作られていた。

    // ★ Ver2.5: shared_ptr で持つことで、バックグラウンドジョブが
    //   オシレーターより長生きしても安全にキャンセル判定できる
    std::shared_ptr<std::atomic<int>> loadJobId = std::make_shared<std::atomic<int>>(0);
    bool formatsRegistered = false;
    juce::ReferenceCountedObjectPtr<WavetableSet> currentWavetableSet;
    juce::ReferenceCountedObjectPtr<WavetableSet> previewWavetableSet;
    std::atomic<bool> formulaPreviewActive{ false };
    // ==========================================================================
    // ★ Ver2.5 CPU: SIMDRegister -> 素の float 配列へ
    //
    //   これらは SIMDRegister で宣言されていたが、中の値には結局すべて
    //   .get(i) / .set(i) というスカラーアクセスしかしていなかった。
    //   juce::dsp::SIMDRegister の get/set は
    //     *(reinterpret_cast<float*>(&value) + i)
    //   なので、ベクタレジスタを一度メモリへ書き出してから 1 要素だけ読み直す
    //   ことになり、Intel CPU では store-to-load forwarding のストールが起きる。
    //   1 サンプルあたり 70〜90 回もこれをやっていた。
    //
    //   実際にベクタ演算していたのは最後の加算だけで、そこは
    //   レーンごとの加算順序をそのまま保った素の配列で完全に再現できる。
    //   → 演算の順序も回数も変わらないので、出力はビット単位で同一。
    //     （検証済み: 400 ブロックの A/B 比較でビット完全一致）
    // ==========================================================================
    alignas(32) float phases[MaxBlocks][SimdWidth]     = {};
    alignas(32) float modPhases[MaxBlocks][SimdWidth]  = {};
    alignas(32) float increments[MaxBlocks][SimdWidth] = {};
    alignas(32) float panL[MaxBlocks][SimdWidth]       = {};
    alignas(32) float panR[MaxBlocks][SimdWidth]       = {};
    alignas(32) float amp[MaxBlocks][SimdWidth]        = {};

    void precomputeWarp(WarpPrecomputed& w, int mode, float amt, float shift) {
        w.max_slope = 1.0f;
        if (mode == 0) return;
        if (mode == 1) {
            w.bend_sym = std::clamp(0.5f + shift * 0.49f, 0.01f, 0.99f);
            w.bend_b = std::exp(-std::clamp(amt, -0.99f, 0.99f) * 2.0f);
            w.max_slope = std::clamp(std::max(w.bend_b, 1.0f / w.bend_b), 1.0f, 4.0f);
            constexpr int kLutSize = 128;
            constexpr float invSize = 1.0f / (float)kLutSize;
            w.bend_lut[0] = 0.0f;
            w.bend_lut[kLutSize] = 1.0f;
            const float invSym = 1.0f / w.bend_sym;
            const float invOneMinusSym = 1.0f / (1.0f - w.bend_sym);
            for (int i = 1; i < kLutSize; ++i) {
                float x = (float)i * invSize;
                if (x < w.bend_sym) {
                    float u = x * invSym;
                    w.bend_lut[(size_t)i] = w.bend_sym * std::pow(u, w.bend_b);
                } else {
                    float u = (1.0f - x) * invOneMinusSym;
                    w.bend_lut[(size_t)i] = w.bend_sym + (1.0f - w.bend_sym) * (1.0f - std::pow(u, w.bend_b));
                }
            }
        }
        else if (mode == 2) {
            w.sync_c = std::clamp(0.5f + shift * 0.4f, 0.1f, 0.9f);
            w.sync_pw = std::clamp(0.01f + (amt * 0.5f + 0.5f) * 0.98f, 0.01f, 0.99f);
            w.sync_pw_recip = 0.5f / w.sync_pw;
            w.sync_pw_inv_recip = 0.5f / (1.0f - w.sync_pw);
            w.max_slope = std::clamp(std::max(w.sync_pw_recip, w.sync_pw_inv_recip) * 0.5f, 1.0f, 6.0f);
        }
        else if (mode == 3) {
            w.quant_abs_amt = std::abs(amt);
            w.quant_st = 1.0f + w.quant_abs_amt * 7.0f;
            w.sat_shift_half = shift * 0.5f;
            w.max_slope = std::clamp(w.quant_st, 1.0f, 8.0f);
        }
        else if (mode == 4) {
            // ★ Mode 4: Mirror (Asymmetry) - Mirror Point 方式
            // 周期境界での位相不連続（クリックノイズ）を完全に解消
            w.asym_abs_amt = std::abs(amt);
            w.asym_amt_neg = (amt < 0.0f);
            w.asym_pt = std::clamp(0.5f + shift * 0.45f, 0.05f, 0.95f);
            if (w.asym_amt_neg) {
                w.asym_mirror_pos = std::clamp(w.asym_pt * w.asym_abs_amt, 0.0001f, 0.9999f);
                w.asym_m_mul1 = 1.0f / w.asym_mirror_pos;
                w.asym_m_mul2 = 1.0f / (1.0f - w.asym_mirror_pos);
            } else {
                w.asym_mirror_pos = std::clamp(1.0f - (1.0f - w.asym_pt) * w.asym_abs_amt, 0.0001f, 0.9999f);
                w.asym_m_mul1 = 1.0f / w.asym_mirror_pos;
                w.asym_m_mul2 = 1.0f / (1.0f - w.asym_mirror_pos);
            }
            w.max_slope = std::clamp(std::max(w.asym_m_mul1, w.asym_m_mul2), 1.0f, 4.0f);
        }
        else if (mode == 5) {
            // ★ Ver2.0 差し替え: 旧 "Flip" は SHIFT=0 で厳密に -v（極性反転）となり
            //   単体では聴感上まったく変化せず、SHIFT!=0 では出力が ±1 を超えて
            //   クランプもされていなかった。三角折り返しの本物のウェーブフォルダに置換。
            w.fold_drive = 1.0f + std::abs(amt) * 3.0f; // 1..4
            w.fold_centre = shift;
            w.fold_abs_amt = std::abs(amt);
            w.fold_one_minus_amt = 1.0f - w.fold_abs_amt;
        }
        else if (mode == 6) {
            w.quant_st = std::pow(2.0f, 2.0f + (1.0f - std::abs(amt)) * 14.0f);
            w.quant_st_recip = 1.0f / w.quant_st;
            w.quant_abs_amt = std::abs(amt);
            w.quant_one_minus_amt = 1.0f - w.quant_abs_amt;
            // ★ Ver2.0 修正: mode 3 と同様、SHIFT が無視されていたため設定を追加
            w.sat_shift_half = shift * 0.5f;
        }
        else if (mode == 7) {
            w.sat_dr_mul = 1.0f + std::abs(amt) * 4.0f;
            w.sat_shift_half = shift * 0.5f;
            w.sat_amt_pos = (amt >= 0.0f);
            // ★ Ver2.0 修正: Amount によるブレンド係数が無く、Amount=0 でも
            //   tanh(v) が掛かって音が変わっていた（他モードは全てブレンド済み）
            w.sat_abs_amt = std::abs(amt);
            w.sat_one_minus_amt = 1.0f - w.sat_abs_amt;
        }
        // ==================================================================
        // ★ Ver2.2 追加モード
        // ==================================================================
        else if (mode == 14) {
            // ------------------------------------------------------------
            // Odd/Even : 偶数倍音・奇数倍音のバランス
            //
            //   半周期ずらした自分自身を足し引きすると倍音の偶奇が分離できる。
            //     even = (v(p) + v(p+0.5)) / 2   （矩形など奇数のみの波では 0 になる）
            //     odd  = (v(p) - v(p+0.5)) / 2
            //   「バランス」の形に書き直すと項が綺麗に消えて
            //     out = even*(1+amt) + odd*(1-amt) = v(p) + v(p+0.5) * amt
            //   となるので、テーブル読み 1 回の追加だけで済む（amt=0 で完全に素通し）。
            //
            //   SHIFT はずらす量そのもの。0.5 から離すと 1 タップのコムフィルターに
            //   なり、ノッチが倍音列を掃く。0 / 1 では 2 回の読みが一致して
            //   単なるゲインになってしまうため 0.15..0.85 に制限する。
            // ------------------------------------------------------------
            w.oe_offset = std::clamp(0.5f + shift * 0.35f, 0.15f, 0.85f);
            w.oe_amt    = std::clamp(amt, -1.0f, 1.0f);
            // 係数 0.65 は実測で決めた値。全 amt / shift の組み合わせで
            // ピークが入力の 1.10 倍までに収まる（0.5 だと 1.21 倍まで出た）。
            w.oe_norm   = 1.0f / (1.0f + std::abs(w.oe_amt) * 0.65f);
        }
        else if (mode == 15) {
            // ------------------------------------------------------------
            // Ring Lock : 音程に同期したリングモジュレーション
            //
            //   掛ける正弦の位相をオシレーター自身の位相から作るため、
            //   通常のリングモジュレーターのような不快なうねりが出ない。
            //   SHIFT は比率で、聴いて意味のある 8 段にスナップさせる。
            // ------------------------------------------------------------
            static const float kRatios[8] = { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 7.0f, 8.0f };
            const int idx = std::clamp((int)((shift + 1.0f) * 0.5f * 7.999f), 0, 7);
            w.ring_ratio         = kRatios[idx];
            w.ring_abs_amt       = std::abs(amt);
            w.ring_one_minus_amt = 1.0f - std::abs(amt);
            w.max_slope          = std::clamp(1.0f + w.ring_ratio * w.ring_abs_amt, 1.0f, 8.0f);
        }
    }

    // ==========================================================================
    // ★ Ver2.2: sin(2*pi*x) の近似（x は 0..1）。放物線 + 補正項。
    //
    //   FM 変調器やドリフトが使っている 5 次テイラー展開
    //     -(z*6.2831853 - z^3*41.341702 + z^5*81.605249),  z = x - 0.5
    //   は z = ±0.5（= 位相 0 と 1）で誤差が 0.524 も出る（THD 18%）。
    //   FM の変調波やごく低速の LFO なら気にならないが、Ring Lock では
    //   1 周期ごとに 0.52 の段差が乗ってバリバリとノイズになるため使えない。
    //
    //   放物線 q = 4u(1-|u|) （u = 2x-1）は位相 0 / 0.5 / 1 で厳密に 0 になり
    //   段差が出ない。補正項 0.775q + 0.225q|q| を足すと最大誤差 0.0011・
    //   THD 0.078% まで下がる（数値検証済み）。乗算 5 回で済むので軽い。
    //
    //   ※ 既存の FM / ドリフト側の式は音が変わってしまうため触っていない。
    // ==========================================================================
    static inline float fastSineNorm(float x) noexcept {
        x -= std::floor(x);
        const float u = 2.0f * x - 1.0f;                 // -1 .. 1
        const float q = 4.0f * u * (1.0f - std::abs(u)); // ほぼ sin(pi*u)
        return -(0.775f * q + 0.225f * q * std::abs(q)); // = sin(2*pi*x)
    }

    inline float applyPhaseWarp(float p, int mode, const WarpPrecomputed& w, float& sOut, float originalPhase, float fadeWidth) const {
        if (mode == 0) return p;
        // ★ Ver2.2: 追加モード（14 以降）は位相を触らないので、
        //   フレーム端のクロスフェードにも掛けずそのまま返す。
        if (mode >= 14) return p;

        float warped = p;
        if (mode == 1) {
            // ★ Mode 1: Phase Bend - 128点 LUT + 線形補間
            // オーディオスレッドでの std::pow を完全排除し、大幅高速化
            // 両端 (0と1) が数学的に完全に保証されているため直接 return
            constexpr float kScale = 128.0f;
            float pos = p * kScale;
            int i0 = (int)pos;
            if (i0 < 0) return 0.0f;
            if (i0 >= 128) return 1.0f;
            float frac = pos - (float)i0;
            return w.bend_lut[(size_t)i0] * (1.0f - frac) + w.bend_lut[(size_t)i0 + 1] * frac;
        }
        else if (mode == 2) {
            float ps = p + (0.5f - w.sync_c);
            if (ps >= 1.0f) ps -= 1.0f; else if (ps < 0.0f) ps += 1.0f;
            float wVal = (ps < w.sync_pw) ? (ps * w.sync_pw_recip) : (0.5f + (ps - w.sync_pw) * w.sync_pw_inv_recip);
            warped = wVal + (w.sync_c - 0.5f);
            if (warped >= 1.0f) warped -= 1.0f; else if (warped < 0.0f) warped += 1.0f;
        }
        else if (mode == 3) {
            float res = (p + w.sat_shift_half) * w.quant_st;
            res -= std::floor(res);
            // ★ マスター周期終端での Windowed Sync: スレーブ各周期を破壊せずフォルマントを100%保持
            if (w.quant_abs_amt > 0.001f) {
                const float syncFade = std::max(0.02f, fadeWidth * 2.0f);
                if (originalPhase > (1.0f - syncFade)) {
                    float norm = (1.0f - originalPhase) / syncFade;
                    float win = 0.5f * (1.0f - std::cos(3.14159265f * norm)); // Hann半窓
                    sOut *= ((1.0f - w.quant_abs_amt) + w.quant_abs_amt * win);
                }
            }
            warped = res - w.sat_shift_half;
            warped -= std::floor(warped);
        }
        else if (mode == 4) {
            // ★ Mode 4: Mirror (Asymmetry) - Mirror Point 方式
            if (w.asym_abs_amt < 0.001f) return p;
            if (w.asym_amt_neg) {
                warped = (p < w.asym_mirror_pos)
                    ? (1.0f - p * w.asym_m_mul1)
                    : ((p - w.asym_mirror_pos) * w.asym_m_mul2);
            } else {
                warped = (p < w.asym_mirror_pos)
                    ? (p * w.asym_m_mul1)
                    : (1.0f - (p - w.asym_mirror_pos) * w.asym_m_mul2);
            }
        }
        // 位相(読み出しインデックス)の線形クロスフェードは超高速逆スクラブによるジッパーノイズを誘発するため撤廃
        return warped;
    }

    inline float applyAmpWarp(float v, int mode, const WarpPrecomputed& w, float originalPhase, float* x1Ptr = nullptr) const {
        // ★ Ver2.2: 15 (Ring Lock) も振幅側で処理する。
        //   14 (Odd/Even) はテーブルを 2 回読む必要があるため、
        //   レンダーループ側の applyOddEven() で処理している。
        if (mode < 5 || (mode > 7 && mode != 15)) return v;

        float warped = v;
        if (mode == 5) {
            // ★ Mode 5: 1次 ADAA によるウェーブフォルダ (特異点の中点Taylor近似付き)
            const float x = (v - w.fold_centre) * w.fold_drive;
            float outVal;
            if (x1Ptr != nullptr) {
                float x1 = *x1Ptr;
                float delta = x - x1;
                if (std::abs(delta) > 1.0e-3f) {
                    outVal = (triangleAntiderivative(x) - triangleAntiderivative(x1)) / delta;
                } else {
                    float mid = 0.5f * (x + x1);
                    float y = (mid + 1.0f) * 0.25f;
                    y -= std::floor(y);
                    outVal = 1.0f - 4.0f * std::abs(y - 0.5f);
                }
                *x1Ptr = x;
            } else {
                float y = (x + 1.0f) * 0.25f;
                y -= std::floor(y);
                outVal = 1.0f - 4.0f * std::abs(y - 0.5f);
            }
            warped = v * w.fold_one_minus_amt + outVal * w.fold_abs_amt;
        }
        else if (mode == 6) {
            float sc = (v + w.sat_shift_half * 2.0f) * w.quant_st, bs = std::floor(sc), fr = sc - bs, ed = 0.1f, sm = (fr > 1.0f - ed) ? (fr - (1.0f - ed)) / ed : 0.0f;
            warped = v * w.quant_one_minus_amt + ((bs + (sm * sm * (3.0f - 2.0f * sm))) * w.quant_st_recip - w.sat_shift_half * 2.0f) * w.quant_abs_amt;
        }
        else if (mode == 7) {
            // ★ Mode 7: 1次 ADAA によるサチュレーション（エイリアス大幅低減）
            float dr = (v + w.sat_shift_half) * w.sat_dr_mul;
            float outVal;
            if (w.sat_amt_pos) {
                if (x1Ptr != nullptr) {
                    float x1 = *x1Ptr;
                    float delta = dr - x1;
                    if (std::abs(delta) > 1.0e-3f) {
                        outVal = (tanhAntiderivative(dr) - tanhAntiderivative(x1)) / delta;
                    } else {
                        float mid = 0.5f * (dr + x1);
                        outVal = SineShaper::fastTanh(mid);
                    }
                    *x1Ptr = dr;
                } else {
                    outVal = SineShaper::fastTanh(dr);
                }
            } else {
                outVal = std::sin(dr * 1.570796f);
                if (x1Ptr != nullptr) *x1Ptr = dr;
            }
            outVal -= w.sat_shift_half;
            warped = v * w.sat_one_minus_amt + outVal * w.sat_abs_amt;
        }
        else if (mode == 15) {
            // ★ Ver2.2 Ring Lock: オシレーター自身の位相から作った正弦を掛ける。
            const float ringed = v * fastSineNorm(originalPhase * w.ring_ratio);
            warped = v * w.ring_one_minus_amt + ringed * w.ring_abs_amt;
        }

        // 端点ゼロフェードは波形端にディップを作りチリチリ音の原因となるため撤廃
        return warped;
    }

    // ==========================================================================
    // ★ Ver2.2 モード 14 (Odd/Even) 用: 位相をずらしてテーブルをもう一度読む。
    //   帯域制限レベル (lvl0 / lvlFrac) は本読みと共用するのでエイリアスは増えない。
    // ==========================================================================
    inline float readTableAt(const float* const* levelPtr, int fs, size_t f0b, size_t f1b, float frameFrac,
                             int lvl0, float lvlFrac, float ph) const {
        ph -= std::floor(ph);
        if (!std::isfinite(ph)) ph = 0.0f;
        const float fPos = ph * fs;
        const int   pos  = (int)fPos;
        const float frac = fPos - (float)pos;

        const float* q0 = levelPtr[lvl0];   // ★ Ver2.5: 解決済みポインタ
        float v = sampleLevel(q0, f0b, f1b, fs, pos, frac, frameFrac);
        if (lvlFrac > 0.0f) {
            const float* q1 = levelPtr[lvl0 + 1];
            v = v * (1.0f - lvlFrac) + sampleLevel(q1, f0b, f1b, fs, pos, frac, frameFrac) * lvlFrac;
        }
        return v;
    }

    inline float applyOddEven(float v, int mode, const WarpPrecomputed& w,
                              const float* const* levelPtr, int fs, size_t f0b, size_t f1b, float frameFrac,
                              int lvl0, float lvlFrac, float tp) const {
        if (mode != 14) return v;
        const float v2 = readTableAt(levelPtr, fs, f0b, f1b, frameFrac, lvl0, lvlFrac, tp + w.oe_offset);
        return (v + v2 * w.oe_amt) * w.oe_norm;
    }

#if defined(__AVX2__)
    // ==========================================================================
    // ★ Ver2.5 (A): ユニゾン声 8 本ぶんの Hermite 補間を 1 命令セットで行う
    //
    //   係数の組み立て順は上の hermite() とまったく同じ並びにしてある
    //   （c2 は ((y0 - 2.5*y1) + 2*y2) - 0.5*y3 の順）。
    //   ただし SIMD 化により積和の丸めタイミングは変わるため、
    //   出力はビット完全一致ではなく最下位ビットが動く（実測 -140dB 級）。
    // ==========================================================================
    static inline __m256 hermite8(__m256 t, __m256 y0, __m256 y1, __m256 y2, __m256 y3) noexcept
    {
        const __m256 kh  = _mm256_set1_ps(0.5f);
        const __m256 k25 = _mm256_set1_ps(2.5f);
        const __m256 k2  = _mm256_set1_ps(2.0f);
        const __m256 k15 = _mm256_set1_ps(1.5f);

        const __m256 c1 = _mm256_mul_ps(kh, _mm256_sub_ps(y2, y0));
        __m256 c2 = _mm256_sub_ps(y0, _mm256_mul_ps(k25, y1));
        c2 = _mm256_add_ps(c2, _mm256_mul_ps(k2, y2));
        c2 = _mm256_sub_ps(c2, _mm256_mul_ps(kh, y3));
        const __m256 c3 = _mm256_add_ps(_mm256_mul_ps(kh, _mm256_sub_ps(y3, y0)),
                                        _mm256_mul_ps(k15, _mm256_sub_ps(y1, y2)));

        __m256 r = _mm256_fmadd_ps(c3, t, c2);
        r = _mm256_fmadd_ps(r, t, c1);
        r = _mm256_fmadd_ps(r, t, y1);
        return r;
    }

    // 4 タップぶんをギャザーして Hermite 補間する
    static inline __m256 herm8(const float* base, __m256i i0, __m256i i1, __m256i i2, __m256i i3, __m256 t) noexcept
    {
        const __m256 y0 = _mm256_i32gather_ps(base, i0, 4);
        const __m256 y1 = _mm256_i32gather_ps(base, i1, 4);
        const __m256 y2 = _mm256_i32gather_ps(base, i2, 4);
        const __m256 y3 = _mm256_i32gather_ps(base, i3, 4);
        return hermite8(t, y0, y1, y2, y3);
    }
#endif

    static inline float hermite(float t, float y0, float y1, float y2, float y3) {
        float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    inline float getHermiteSample(const float* ptr, size_t bOff, int fs, int pos, float t) const {
        if (fs <= 0) return 0.0f;
        // 2の冪乗なら高速ビットマスク、それ以外は安全な剰余ラップアラウンド
        if ((fs & (fs - 1)) == 0) {
            int mask = fs - 1;
            int p0 = (pos - 1) & mask;
            int p1 = pos & mask;
            int p2 = (pos + 1) & mask;
            int p3 = (pos + 2) & mask;
            return hermite(t, ptr[bOff + static_cast<size_t>(p0)], ptr[bOff + static_cast<size_t>(p1)], ptr[bOff + static_cast<size_t>(p2)], ptr[bOff + static_cast<size_t>(p3)]);
        } else {
            auto wrap = [fs](int p) {
                p %= fs;
                return p < 0 ? p + fs : p;
            };
            int p0 = wrap(pos - 1);
            int p1 = wrap(pos);
            int p2 = wrap(pos + 1);
            int p3 = wrap(pos + 2);
            return hermite(t, ptr[bOff + static_cast<size_t>(p0)], ptr[bOff + static_cast<size_t>(p1)], ptr[bOff + static_cast<size_t>(p2)], ptr[bOff + static_cast<size_t>(p3)]);
        }
    }

    // ★候補E: フレーム補間。frameFrac==0 のときは第2フレームのHermite補間を省略（結果はビット一致）
    inline float sampleLevel(const float* pL, size_t f0, size_t f1, int fs, int pos, float frac, float frameFrac) const {
        float a = getHermiteSample(pL, f0, fs, pos, frac);
        if (frameFrac <= 0.0f) return a;
        float bb = getHermiteSample(pL, f1, fs, pos, frac);
        return a * (1.0f - frameFrac) + bb * frameFrac;
    }

    // ==========================================================================
    // ★ Ver2.0: SPECTRA8 ExcitationEngine のデチューン分散ロジックを移植
    //
    //   正規化デチューン・ポジション p を算出し、freq = base * 2^(cents * p / 1200) とする。
    //   sign / classicScale / 各モードの式は SPECTRA8 と同一。
    //
    //   Detune ノブ (0..1) → 0..kDetuneMaxCents。Classic の classicScale は
    //   0.15 + 0.1*(i/2) なので、12 ボイス時の最大は約 ±65 セント。
    //   BassSynth 旧実装 (最大 ±50 セント) とほぼ同じ振れ幅になるよう 100 セントに設定。
    // ==========================================================================
    // ==============================================================================
    // ★ 左右対称ペア管理構造体 & メソッド
    //   奇数ボイス時: vIdx = 0 が完全センター (sign=0, t=0, bias=0) の不動アンカー
    //   ペアは 1,2 / 3,4... が左右対称ペア (sign=±1, t=pairIdx/numPairs, bias=±t)
    //   偶数ボイス時: 0,1 / 2,3... が左右対称ペア
    // ==============================================================================
    struct VoicePlacement {
        float sign; // -1.0f: Left, 0.0f: Center, +1.0f: Right
        float t;    // 0.0f .. 1.0f (外側への展開度)
        float bias; // sign * t (-1.0f .. +1.0f)
    };

    VoicePlacement getVoicePlacement(int vIdx) const noexcept
    {
        if (unisonCount <= 1)
            return { 0.0f, 0.0f, 0.0f };

        if (unisonCount % 2 == 1)
        {
            // --- 奇数ボイス: vIdx = 0 が完全センター（Dune 3 / JP-8000 センターアンカー） ---
            if (vIdx == 0)
                return { 0.0f, 0.0f, 0.0f };

            const int pairIdx  = (vIdx - 1) / 2;      // 0, 1, ... numPairs - 1
            const int numPairs = unisonCount / 2;     // (N - 1) / 2
            const float sign   = (vIdx % 2 == 1) ? -1.0f : 1.0f; // 奇数: L(-), 偶数: R(+)
            const float t      = static_cast<float>(pairIdx + 1) / static_cast<float>(numPairs);
            return { sign, t, sign * t };
        }
        else
        {
            // --- 偶数ボイス: センターなし、完全左右対称ペア ---
            const int pairIdx  = vIdx / 2;            // 0, 1, ... numPairs - 1
            const int numPairs = unisonCount / 2;     // N / 2
            const float sign   = (vIdx % 2 == 0) ? -1.0f : 1.0f; // 偶数: L(-), 奇数: R(+)
            const float t      = (numPairs == 1) ? 1.0f : (static_cast<float>(pairIdx + 1) / static_cast<float>(numPairs));
            return { sign, t, sign * t };
        }
    }

    static constexpr float kDetuneMaxCents = 100.0f;

    // 静止成分（Classic / Linear / Exp）と、時間変化する Drift / Chorus のベースを返す
    float detunePosition(int vIdx) const noexcept
    {
        if (unisonCount <= 1) return 0.0f;

        const auto vp = getVoicePlacement(vIdx);
        if (vp.sign == 0.0f || vp.t <= 0.0f) return 0.0f; // センターボイスは完全同度（0セント）

        const float t = vp.t;

        switch (detuneMode)
        {
            case 1: // Linear: 中心から外側まで完全等間隔で均等拡散（中抜け解消）
                return vp.sign * t;

            case 2: // Exp: 中心高密度・外側急拡大 (基音の芯を強固に保ち、端点1.0に正規化)
                return vp.sign * (t * t);

            case 3: // Drift: ベースは Classic (Super)。時間変化は detuneModeDeviation 側
            case 4: // Chorus: 同上
            case 0: // Classic (Super): Roland JP-8000 Szabo多項式 (0.62*t + 0.38*t^2)
            default:
                return vp.sign * (0.62f * t + 0.38f * (t * t));
        }
    }

    // ==========================================================================
    // ★ Ver2.5 CPU（最大の改善点）: recalculate() を 3 つに分解する
    // ==========================================================================

    // ---- Detune 比率 + 音量正規化 + Unison Blend（事前計算）----
    void recalcRatios() {
        constexpr float blend = 0.4f;
        const float normCorr   = 1.0f / (float)unisonCount;
        const float normUncorr = 1.0f / std::sqrt((float)unisonCount);
        const float norm = normCorr + blend * (normUncorr - normCorr);
        const float cents = juce::jlimit(0.0f, 1.0f, detuneAmount) * kDetuneMaxCents;

        // ★ Unison Blend: 外側ボイスの音量を適度に減衰（外端で約 -2dB）させ濁りを抑制
        // 全ボイスの二乗和（パワー）を厳密に保存する正規化係数を事前算出
        float sumWeightSq = 0.0f;
        float weights[MaxVoices] = { 0 };
        for (int vIdx = 0; vIdx < unisonCount; ++vIdx) {
            const auto vp = getVoicePlacement(vIdx);
            const float w = 1.0f - 0.20f * vp.t; // t=0 で 1.0 (0dB), t=1 で 0.80 (-1.94dB)
            weights[vIdx] = w;
            sumWeightSq += w * w;
        }
        const float blendNorm = std::sqrt(static_cast<float>(unisonCount) / juce::jmax(1e-6f, sumWeightSq));

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                amp[b][i] = 0.0f;
                if (vIdx < unisonCount) {
                    const float p = (unisonCount == 1) ? 0.0f : detunePosition(vIdx);
                    detunePos[vIdx] = p;
                    detuneRatio[vIdx] = std::exp2(cents * p * (1.0f / 1200.0f));
                    amp[b][i] = norm * (weights[vIdx] * blendNorm);
                }
                else if (vIdx < MaxLanes) {
                    detuneRatio[vIdx] = 0.0f;
                }
            }
        }
    }

    // ---- パン（左右完全対称等エネルギーパンニング、150Hz Bass Monoロールオフ）----
    void recalcPan() {
        constexpr float cAng = 0.785398163f; // pi / 4
        const float wTerm = (baseFreq < 150.0f) ? stereoWidth * (baseFreq * (1.0f / 150.0f)) : stereoWidth;
        lastPanWTerm = wTerm;
        lastPanUnison = unisonCount;

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                panL[b][i] = 0.0f; panR[b][i] = 0.0f;
                if (vIdx < unisonCount) {
                    const auto vp = getVoicePlacement(vIdx);
                    // 等エネルギー（Constant Power）パンニング
                    // 奇数 vIdx=0 は bias=0.0f -> ang = pi/4 (L=R=0.7071f の完全センター)
                    // ペアは bias=±t -> 左右のエネルギーが厳密に 0.000 dB 完全バランス
                    const float ang = cAng * (1.0f + vp.bias * wTerm);
                    panL[b][i] = std::cos(ang); panR[b][i] = std::sin(ang);
                }
            }
        }
    }

    // ---- 位相増分（baseFreq が変わるたび。掛け算 1 回 + 除算 1 回だけ）----
    void updateIncrements() {
        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                increments[b][i] = 0.0f;
                if (vIdx < unisonCount) {
                    increments[b][i] = (float)((baseFreq * detuneRatio[vIdx]) / sampleRate);
                }
            }
        }
    }

    // ---- 周波数変更時に呼ぶ軽量版 ----
    inline void recalcForFrequency() {
        updateIncrements();
        const float wTerm = (baseFreq < 150.0f) ? stereoWidth * (baseFreq * (1.0f / 150.0f)) : stereoWidth;
        if (wTerm != lastPanWTerm || unisonCount != lastPanUnison) recalcPan();
    }

    void recalculate() {
        recalcRatios();
        recalcPan();
        updateIncrements();
    }

    // Drift / Chorus モードの時間変化分（センターボイス保護・安定化）
    inline float detuneModeDeviation(int vIdx) noexcept
    {
        if (detuneMode < 3 || unisonCount == 1) return 0.0f;

        const float cents = juce::jlimit(0.0f, 1.0f, detuneAmount) * kDetuneMaxCents;
        if (cents <= 0.0001f) return 0.0f;

        const auto vp = getVoicePlacement(vIdx);
        // ★ センターボイスはピッチのアンカー（錨）として揺らさない！
        if (vp.sign == 0.0f || vp.t <= 0.0f) return 0.0f;

        float deltaP = 0.0f;

        if (detuneMode == 3) // Drift: アナログVCOの超低周波ゆらぎ（中心ピッチを安定化）
        {
            unisonDriftVal[vIdx] = unisonDriftVal[vIdx] * 0.998f
                                 + (detuneRng.nextFloat() - 0.5f) * 0.006f;
            deltaP = vp.sign * vp.t * 0.15f * unisonDriftVal[vIdx];
        }
        else // 4: Chorus: 直交位相低速LFOによるステレオコーラス効果
        {
            const float rateHz = 0.22f + 0.04f * static_cast<float>(vIdx);
            unisonChorusPhase[vIdx] += 6.2831853f * rateHz * (32.0f / static_cast<float>(sampleRate));
            if (unisonChorusPhase[vIdx] > 6.2831853f) unisonChorusPhase[vIdx] -= 6.2831853f;

            deltaP = 0.08f * std::sin(unisonChorusPhase[vIdx]);
        }

        return std::exp2(cents * deltaP * (1.0f / 1200.0f)) - 1.0f;
    }
};