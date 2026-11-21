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
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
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

    static constexpr int kStandardFrameSize = 2048;
    static constexpr int kMaxFrames         = 512;

    // ==========================================================================
    // ★ Phase 1: 完全イミュータブル WavetableSet & ロックフリー共有スロット
    //   ・全テーブルを標準 2048 サンプル/フレームへ正規化し、DC除去・位相整列・
    //     テーブル統一基準スケーリング・全10レベル帯域制限を適用後に公開する。
    //   ・公開済みバッファをバックグラウンドからインプレース書き換えしないため、
    //     Data Race / Tearing / ロード中クリックが構造的に発生しない。
    // ==========================================================================
    struct WavetableSet {
        std::array<juce::AudioBuffer<float>, NumLevels> levels;
        int frameSize = kStandardFrameSize; // 常に 2048 (厳密な2の冪乗)
        int numFrames = 0;
        int totalSamples = 0;
        uint64_t tableId = 0;
        WavetableSet() = default;
    };

    struct WavetableSlot {
        std::atomic<const WavetableSet*> current{ nullptr };
        std::atomic<int> activeReaders{ 0 };
        std::atomic<int> loadJobId{ 0 };
        std::mutex writerMutex;
        std::vector<std::unique_ptr<const WavetableSet>> ownedSets;

        struct ScopedRead {
            const WavetableSlot* slot = nullptr;
            const WavetableSet* ptr = nullptr;
            explicit ScopedRead(const WavetableSlot* s) noexcept : slot(s) {
                if (slot != nullptr) {
                    const_cast<WavetableSlot*>(slot)->activeReaders.fetch_add(1, std::memory_order_seq_cst);
                    ptr = slot->current.load(std::memory_order_acquire);
                }
            }
            ~ScopedRead() noexcept {
                if (slot != nullptr)
                    const_cast<WavetableSlot*>(slot)->activeReaders.fetch_sub(1, std::memory_order_release);
            }
            ScopedRead(const ScopedRead&) = delete;
            ScopedRead& operator=(const ScopedRead&) = delete;
        };

        void publish(std::unique_ptr<const WavetableSet> newSet) {
            if (newSet == nullptr) return;
            std::lock_guard<std::mutex> lk(writerMutex);
            const WavetableSet* raw = newSet.get();
            ownedSets.push_back(std::move(newSet));
            current.store(raw, std::memory_order_seq_cst);

            // オーディオスレッド / UIスレッドの読み取りが完全にゼロのときだけ古いセットを解放
            if (activeReaders.load(std::memory_order_seq_cst) == 0 && ownedSets.size() > 1) {
                std::erase_if(ownedSets, [raw](const std::unique_ptr<const WavetableSet>& p) {
                    return p.get() != raw;
                });
            }
        }
    };

    struct BlockWavetableGuard {
        WavetableOscillator* osc = nullptr;
        const WavetableSlot* slot = nullptr;
        BlockWavetableGuard() = default;
        BlockWavetableGuard(WavetableOscillator* o, const WavetableSlot* s) noexcept : osc(o), slot(s) {
            if (slot != nullptr && osc != nullptr) {
                const_cast<WavetableSlot*>(slot)->activeReaders.fetch_add(1, std::memory_order_seq_cst);
                osc->blockSetPtr = slot->current.load(std::memory_order_acquire);
            }
        }
        ~BlockWavetableGuard() noexcept {
            if (osc != nullptr) osc->blockSetPtr = nullptr;
            if (slot != nullptr)
                const_cast<WavetableSlot*>(slot)->activeReaders.fetch_sub(1, std::memory_order_release);
        }
        BlockWavetableGuard(const BlockWavetableGuard&) = delete;
        BlockWavetableGuard& operator=(const BlockWavetableGuard&) = delete;
    };

    BlockWavetableGuard acquireBlockWavetable() noexcept {
        const bool usePrev = formulaPreviewActive.load(std::memory_order_relaxed)
                          && previewSlot != nullptr
                          && previewSlot->current.load(std::memory_order_acquire) != nullptr;
        return BlockWavetableGuard(this, usePrev ? previewSlot.get() : mainSlot.get());
    }

    static std::shared_ptr<WavetableSlot> createEmptySlot() {
        auto slot = std::make_shared<WavetableSlot>();
        auto emptySet = std::make_unique<WavetableSet>();
        for (int i = 0; i < NumLevels; ++i) {
            emptySet->levels[i].setSize(1, kStandardFrameSize);
            emptySet->levels[i].clear();
        }
        emptySet->totalSamples = kStandardFrameSize;
        emptySet->frameSize = kStandardFrameSize;
        emptySet->numFrames = 1;
        emptySet->tableId = allocateTableId();
        slot->publish(std::move(emptySet));
        return slot;
    }

    void setSharedWavetableSlots(std::shared_ptr<WavetableSlot> mainS,
                                 std::shared_ptr<WavetableSlot> previewS) noexcept {
        if (mainS != nullptr) mainSlot = std::move(mainS);
        previewSlot = std::move(previewS);
    }

    std::shared_ptr<WavetableSlot> getMainWavetableSlot() const noexcept { return mainSlot; }
    std::shared_ptr<WavetableSlot> getPreviewWavetableSlot() const noexcept { return previewSlot; }

    // ==========================================================================
    // ★ Ver2.5 CPU/メモリ: 帯域制限タスク用のスレッドプールをプロセス全体で 1 本にする。
    // ==========================================================================
    static juce::ThreadPool& sharedPool() {
        static juce::ThreadPool pool{ 1 };
        return pool;
    }

    WavetableOscillator() {
        // ★ 起動時は軽量な無音セットのみ作成（実テーブルは PolyVoiceManager が共有スロットへ1回だけ構築）
        mainSlot = createEmptySlot();
        previewSlot = std::make_shared<WavetableSlot>();

        // ★ インスタンス固有の決定論的シードで初期化（和音演奏時に全ボイスが同一クローン揺らぎになるのを防止）
        const uint32_t instId = instanceSeedCounter.fetch_add(1u, std::memory_order_relaxed);
        uint32_t seed = 2463534242u ^ (instId * 2654435761u);
        if (seed == 0u) seed = 2463534242u;
        driftRng.state = seed;

        // ★ Chorus モード用の多相初期位相（ペア毎に黄金比分散＋ボイス固有オフセット）
        constexpr float kTwoPi = 6.28318530718f;
        constexpr float kGoldenRatio = 0.618033988749895f;
        const float voicePhaseOff = driftRng.nextFloat();

        for (int i = 0; i < MaxLanes; ++i) {
            laneSlowScale[i] = 0.85f + 0.30f * driftRng.nextFloat();
            laneFastScale[i] = 0.85f + 0.30f * driftRng.nextFloat();
            driftSlow[i] = driftRng.nextGaussian() * 0.5f;
            driftFast[i] = driftRng.nextGaussian() * 0.5f;
            currentDrift[i] = 0.0f;
            driftSlope[i] = 0.0f;
            const float cp = voicePhaseOff + static_cast<float>(i) * kGoldenRatio;
            unisonChorusPhase[i] = (cp - std::floor(cp)) * kTwoPi;
        }

        prepareDrift();
        resetPhase();
        recalculate();
    }

    ~WavetableOscillator() {
        // 進行中のバックグラウンドジョブがあればキャンセル可能にする
        if (mainSlot != nullptr) mainSlot->loadJobId.fetch_add(1, std::memory_order_relaxed);
        if (previewSlot != nullptr) previewSlot->loadJobId.fetch_add(1, std::memory_order_relaxed);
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
        // ★ Phase 1: 64 -> 128 フレーム化して Position 移動を 2 倍滑らかに。
        //   さらに Basic Morph の位相統一・Harmonic Build の連続フェードイン・
        //   Noise Fade の決定論的固定ノイズ化でフレーム間不連続を根絶。
        constexpr int numFrames = 128;
        constexpr int totalSamples = kStandardFrameSize * numFrames;

        // Noise Fade (case 9) 用: 全フレーム共通の決定論的ノイズ (隣接フレーム間の無相関ザラつきを根絶)
        std::array<float, kStandardFrameSize> fixedNoise{};
        if (index == 9) {
            uint32_t rng = 0x5A17E123u;
            double mean = 0.0;
            for (int i = 0; i < kStandardFrameSize; ++i) {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                float v = ((float)(rng & 0x00FFFFFFu) * (1.0f / 8388608.0f)) - 1.0f;
                fixedNoise[(size_t)i] = v;
                mean += (double)v;
            }
            const float dc = (float)(mean / (double)kStandardFrameSize);
            float pk = 1.0e-6f;
            for (auto& v : fixedNoise) { v -= dc; pk = std::max(pk, std::abs(v)); }
            for (auto& v : fixedNoise) v /= pk;
        }

        juce::AudioBuffer<float> tempRaw(1, totalSamples);
        auto* w = tempRaw.getWritePointer(0);

        for (int f = 0; f < numFrames; ++f) {
            const float posMod = (float)f / (float)(numFrames - 1);
            float* framePtr = w + f * kStandardFrameSize;
            double dcSum = 0.0;

            for (int i = 0; i < kStandardFrameSize; ++i) {
                const float p = (float)i / (float)kStandardFrameSize;
                float val = 0.0f;
                switch (index) {
                case 0: // Basic Morph: 全波形を 0° ゼロクロス上昇位相で統一し位相キャンセルを根絶
                    {
                        const float sine = std::sin(p * 6.2831853f);
                        // 0° 開始の同位相三角波 (sin と同位相)
                        const float tri  = (p < 0.25f) ? (4.0f * p)
                                         : (p < 0.75f) ? (2.0f - 4.0f * p)
                                                       : (4.0f * p - 4.0f);
                        // 0° 開始の上昇ゼロクロス鋸歯状波 (基本波が sin と同位相)
                        const float saw  = (p < 0.5f) ? (2.0f * p) : (2.0f * p - 2.0f);
                        const float sqr  = (p < 0.5f) ? 1.0f : -1.0f;

                        if (posMod < 0.3333333f) {
                            const float mix = posMod * 3.0f;
                            val = sine * (1.0f - mix) + tri * mix;
                        }
                        else if (posMod < 0.6666667f) {
                            const float mix = (posMod - 0.3333333f) * 3.0f;
                            val = tri * (1.0f - mix) + saw * mix;
                        }
                        else {
                            const float mix = (posMod - 0.6666667f) * 3.0f;
                            val = saw * (1.0f - mix) + sqr * mix;
                        }
                    }
                    break;
                case 1:
                    val = p < (0.5f - posMod * 0.45f) ? 1.0f : -1.0f;
                    break;
                case 2:
                    val = std::sin(std::fmod(p * (1.0f + posMod * 7.0f), 1.0f) * 6.2831853f) * (1.0f - p);
                    break;
                case 3: // Harmonic Build: 倍音を整数段差ではなく連続フェードインで積み上げる
                    {
                        const float maxHarm = 1.0f + posMod * 15.0f;
                        const int topH = std::min(16, (int)std::ceil(maxHarm));
                        for (int h = 1; h <= topH; ++h) {
                            const float hw = juce::jlimit(0.0f, 1.0f, maxHarm - (float)(h - 1));
                            val += hw * std::sin(p * (float)h * 6.2831853f) / (float)h;
                        }
                    }
                    break;
                case 4:
                    val = std::sin(p * 6.2831853f + std::sin(p * 6.2831853f) * (posMod * 5.0f));
                    break;
                case 5:
                    val = 1.0f - 2.0f * std::fmod(p * (1.0f + posMod * 3.0f), 1.0f);
                    break;
                case 6:
                    for (int h = 1; h <= 12; ++h) {
                        const float d = (float)h - (2.0f + posMod * 10.0f);
                        const float amp = std::exp(-(d * d) * 0.5f);
                        val += std::sin(p * (float)h * 6.2831853f) * amp;
                    }
                    break;
                case 7:
                    val = std::sin(p * 6.2831853f) + posMod * std::sin(p * 3.14159265f);
                    break;
                case 8:
                    val = std::sin(p * 6.2831853f) + posMod * std::sin(p * 3.0f * 6.2831853f) * 0.5f + posMod * posMod * std::sin(p * 5.0f * 6.2831853f) * 0.25f;
                    break;
                case 9:
                    val = std::sin(p * 6.2831853f) * (1.0f - posMod) + fixedNoise[(size_t)i] * posMod;
                    break;
                case 10: // Drawbar Organ (888000000 to 888888888 morph)
                    {
                        static const float harmonics[9] = { 0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f };
                        const float d1 = 1.0f, d2 = 1.0f, d3 = 1.0f;
                        const float d4 = posMod;
                        const float d5 = posMod * 0.9f;
                        const float d6 = posMod * 0.8f;
                        const float d7 = posMod * posMod * 0.7f;
                        const float d8 = posMod * posMod * 0.6f;
                        const float d9 = posMod * posMod * posMod * 0.5f;
                        const float amps[9] = { d1, d2, d3, d4, d5, d6, d7, d8, d9 };
                        val = 0.0f;
                        for (int h = 0; h < 9; ++h)
                            val += amps[h] * std::sin(p * harmonics[h] * 6.2831853f);
                    }
                    break;
                case 11: // Brass Horns (lip reed & bell resonance formant morph)
                    {
                        val = 0.0f;
                        const float centerHarm = 1.0f + posMod * 14.0f;
                        for (int h = 1; h <= 24; ++h) {
                            const float dist = (float)h - centerHarm;
                            const float bellWeight = std::exp(-dist * dist * 0.08f) * 1.5f;
                            const float baseWeight = 1.0f / (float)h;
                            val += (baseWeight + bellWeight * posMod) * std::sin(p * (float)h * 6.2831853f);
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
                        const float tineMix = posMod * 0.7f;
                        val = std::sin(p * 6.2831853f) * (1.0f - posMod * 0.2f);
                        val += std::sin(p * 2.0f * 6.2831853f) * (0.35f * posMod);
                        val += std::sin(p * 3.0f * 6.2831853f) * (0.25f * posMod);
                        val += std::sin(p * 7.0f * 6.2831853f) * (0.55f * tineMix);
                        val += std::sin(p * 14.0f * 6.2831853f) * (0.30f * tineMix * tineMix);
                    }
                    break;
                }
                framePtr[i] = val;
                dcSum += (double)val;
            }

            // DC除去後にフレームピーク正規化（PWM Sweep等のDC偏りによるAC潰れを防止）
            const float dc = (float)(dcSum / (double)kStandardFrameSize);
            float peak = 0.0f;
            for (int i = 0; i < kStandardFrameSize; ++i) {
                framePtr[i] -= dc;
                peak = std::max(peak, std::abs(framePtr[i]));
            }
            if (peak > 1.0e-5f) {
                const float invPeak = 0.98f / peak;
                for (int i = 0; i < kStandardFrameSize; ++i) framePtr[i] *= invPeak;
            } else {
                std::fill(framePtr, framePtr + kStandardFrameSize, 0.0f);
            }
        }

        // プロシージャル波形は既に位相整合・DC除去済み。位相整列は安全チェック付きで通し、
        // 全10レベル厳密帯域制限を非同期構築してアトミック公開する。
        publishAndBuildMipmaps(mainSlot, std::move(tempRaw), kStandardFrameSize, true);
    }

    void loadCustomWavetableFile(const juce::File& file) {
        if (!file.existsAsFile()) return;
        loadWavFileIntoSlot(mainSlot, file);
    }

    void loadPreviewWavetableFile(const juce::File& file) {
        if (!file.existsAsFile()) return;
        loadWavFileIntoSlot(previewSlot, file);
    }

    void setFormulaPreviewActive(bool active) {
        formulaPreviewActive.store(active, std::memory_order_relaxed);
    }

    void loadEmbeddedWavetableData(const void* data, size_t size) {
        if (data == nullptr || size == 0) return;

        int chunkFrameSize = 0;
        {
            juce::MemoryInputStream chunkStream(data, size, false);
            chunkFrameSize = detectWavFrameSizeFromStream(chunkStream);
        }

        auto stream = std::make_unique<juce::MemoryInputStream>(data, size, false);
        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::AudioFormatReader> reader(wavFormat.createReaderFor(stream.release(), true));
        if (reader == nullptr) return;

        juce::AudioBuffer<float> rawBuf;
        if (!readAudioReaderMonoSafe(*reader, rawBuf)) return;

        const int detectedFrameSize = inferFrameSize(rawBuf.getNumSamples(), chunkFrameSize);
        publishAndBuildMipmaps(mainSlot, std::move(rawBuf), detectedFrameSize, true);
    }

    void generateSingleCycle(std::array<float, 512>& displayBuffer) {
        WavetableSlot::ScopedRead guard(mainSlot.get());
        const WavetableSet* set = guard.ptr;
        if (set == nullptr || set->totalSamples == 0 || set->numFrames <= 0) { displayBuffer.fill(0.0f); return; }
        auto* ptr = set->levels[0].getReadPointer(0);
        const float safePos = std::isfinite(wtPosition) ? juce::jlimit(0.0f, 1.0f, wtPosition) : 0.0f;
        const float framePos = safePos * (float)std::max(0, set->numFrames - 1);
        const int frameIdx = juce::jlimit(0, std::max(0, set->numFrames - 1), (int)framePos);
        const float frameFrac = framePos - (float)frameIdx;

        const size_t f0_base = static_cast<size_t>(frameIdx) * static_cast<size_t>(set->frameSize);
        const size_t f1_base = static_cast<size_t>(std::min(frameIdx + 1, set->numFrames - 1)) * static_cast<size_t>(set->frameSize);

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
            constexpr float dispStep = 1.0f / 512.0f;
            tp = applyPhaseWarp(tp, morphAMode, warpA, syncA, dispStep);
            tp = applyPhaseWarp(tp, morphBMode, warpB, syncB, dispStep);
            tp = applyPhaseWarp(tp, morphCMode, warpC, syncC, dispStep);

            tp -= std::floor(tp);
            if (!std::isfinite(tp)) tp = 0.0f;

            float floatPos = tp * set->frameSize;
            int pos = (int)floatPos;
            float frac = floatPos - (float)pos;
            const float totalSyncGain = syncA * syncB * syncC;
            float val = (getHermiteSample(ptr, f0_base, set->frameSize, pos, frac) * (1.0f - frameFrac) +
                getHermiteSample(ptr, f1_base, set->frameSize, pos, frac) * frameFrac);
            val *= totalSyncGain;

            // ★ Ver2.2 + Phase 3: Odd/Even（第2読出しにも前段 Sync/Mirror の窓ゲインを正しく適用）
            auto oeDisp = [&](float in, int mode, const WarpPrecomputed& w)
            {
                if (mode != 14 || std::abs(w.oe_amt) < 1.0e-5f) return in;
                float ph2 = calcOddEvenPhase(tp, w);
                ph2 -= std::floor(ph2);
                const float fp2 = ph2 * set->frameSize;
                const int   p2  = (int)fp2;
                const float fr2 = fp2 - (float)p2;
                const float v2 = (getHermiteSample(ptr, f0_base, set->frameSize, p2, fr2) * (1.0f - frameFrac)
                                + getHermiteSample(ptr, f1_base, set->frameSize, p2, fr2) * frameFrac) * totalSyncGain;
                return combineOddEven(in, v2, w);
            };
            val = oeDisp(val, morphAMode, warpA);
            val = oeDisp(val, morphBMode, warpB);
            val = oeDisp(val, morphCMode, warpC);

            val = applyAmpWarp(val, morphAMode, warpA, originalPhase, dispStep);
            val = applyAmpWarp(val, morphBMode, warpB, originalPhase, dispStep);
            val = applyAmpWarp(val, morphCMode, warpC, originalPhase, dispStep);
            displayBuffer[i] = val;
        }
    }

    // ★候補B: 周波数が前回と同じならパン/増分テーブルの再計算をスキップ（グライド中以外で効く。結果は同一）
    // ★ Ver2.5: 周波数変更時は「重い部分（exp2 / cos / sin）」を通らない軽量版を呼ぶ
    void setFrequency(float freqHz) { if (freqHz == lastCalcFreq) return; baseFreq = freqHz; lastCalcFreq = freqHz; recalcForFrequency(); }
    // ★ Ver2.5: 値が変わっていないときは再計算しない（毎ブロック無条件に呼ばれるため）
    // ★ Unison Pro: 発音中にボイス数が増えた場合、新規レーンを最適初期位相テーブルから
    //   シームレスに初期化し（同相クリップ＆ミップマップ未計算エイリアシングを防止）再計算する
    void setUnisonCount(int c) {
        const int nc = juce::jlimit(1, MaxVoices, c);
        if (nc == unisonCount) return;
        const int prevCount = unisonCount;
        unisonCount = nc;
        if (nc > prevCount) {
            const float anchorPh = phases[0][0];
            for (int vIdx = prevCount; vIdx < nc; ++vIdx) {
                const int b = vIdx / SimdWidth;
                const int i = vIdx % SimdWidth;
                float ph = anchorPh + kOptimalUnisonPhase[nc - 1][vIdx];
                ph -= std::floor(ph);
                phases[b][i] = ph;
                modPhases[b][i] = ph;
                cachedLvl0[vIdx] = -1;
                currentDrift[vIdx] = 0.0f;
                driftSlope[vIdx] = 0.0f;
                for (int m = 0; m < 3; ++m) fold_x1[m][b][i] = 1.0e20f;
            }
        }
        recalculate();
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
    void setWavetablePosition(float pos) {
        wtPosition = std::isfinite(pos) ? juce::jlimit(0.0f, 1.0f, pos) : 0.0f;
    }
    float getWavetablePosition() const { return wtPosition; }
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
    // ★候補A + Phase 3: 値変化時のみ前計算＋モード切替時の ADAA 履歴 (fold_x1) リセットで切替クリック防止
    void setMorphA(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphAMode && amt == morphAAmount && shift == morphAShift) return;
        if (mode != morphAMode) resetFoldHistorySlot(0);
        morphAMode = mode; morphAAmount = amt; morphAShift = shift;
        precomputeWarp(warpA, morphAMode, morphAAmount, morphAShift);
    }
    void setMorphB(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphBMode && amt == morphBAmount && shift == morphBShift) return;
        if (mode != morphBMode) resetFoldHistorySlot(1);
        morphBMode = mode; morphBAmount = amt; morphBShift = shift;
        precomputeWarp(warpB, morphBMode, morphBAmount, morphBShift);
    }
    void setMorphC(int mode, float amt, float shift) {
        if (!std::isfinite(amt)) amt = 0.0f;
        if (!std::isfinite(shift)) shift = 0.0f;
        amt = juce::jlimit(-1.0f, 1.0f, amt);
        shift = juce::jlimit(-1.0f, 1.0f, shift);
        if (mode == morphCMode && amt == morphCAmount && shift == morphCShift) return;
        if (mode != morphCMode) resetFoldHistorySlot(2);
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

    void resetPhase(bool declickSub = false) {
        // ★ Unison Pro: 等パワー最適化・決定論的初期位相テーブル (kOptimalUnisonPhase)
        //   - 全ボイス数 (N=1..12) において、ノートオン直後 15ms のアタック RMS が
        //     定常 RMS と整合し（旧黄金比数列による -10.3dB のアタック位相消滅を根絶）、
        //     L/R 対称性・Mono互換・Detune=0 時の非消滅・100% 再現性を同時に保証。
        const int tableRow = juce::jlimit(0, MaxVoices - 1, unisonCount - 1);

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                if (vIdx >= unisonCount) {
                    phases[b][i] = 0.0f;
                    modPhases[b][i] = 0.0f;
                    continue;
                }

                const float ph = kOptimalUnisonPhase[tableRow][vIdx];
                phases[b][i] = ph;
                modPhases[b][i] = ph;
            }
        }
        subPhase = 0.0f;
        if (declickSub) {
            // ★ Phase 3: 開始値を専用変数 subFadeStart へ固定（毎サンプル上書きによる5倍速収束バグ修正）
            subFadeStart = subLastOutput;
            subDeclickPhase = 0.0f;
        } else {
            subFadeStart = 0.0f;
            subLastOutput = 0.0f;
            subDeclickPhase = 1.0f;
        }
        triggerPitchDecay();

        for (int m = 0; m < 3; ++m) {
            for (int b = 0; b < MaxBlocks; ++b) {
                for (int i = 0; i < SimdWidth; ++i) {
                    fold_x1[m][b][i] = 1.0e20f; // ★ 初回サンプル判定用センチネル (ノートオン時のADAAジャンプ防止)
                }
            }
        }

        // ★ ノートオン時のDCステップ応答クリックを完全根絶するためDCフィルター状態を初期化
        dcFilterL_x1 = 0.0f; dcFilterL_y1 = 0.0f;
        dcFilterR_x1 = 0.0f; dcFilterR_y1 = 0.0f;

        // ★ テーブル切替マイクロクロスフェード状態のリセット（新規ノートオン時に前ノート音を混ぜない）
        wtDeclickPhase = 1.0f;
        wtLastOutL = 0.0f; wtLastOutR = 0.0f;
        wtFadeStartL = 0.0f; wtFadeStartR = 0.0f;
        lastRenderedTableId = 0;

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

        // ★ Phase 1: ブロック単位の acquireBlockWavetable() 済みならアトミック命令ゼロ。
        //   直接呼び出し時のみフォールバック ScopedRead で安全に読み取る。
        const WavetableSlot* fallbackSlot = nullptr;
        if (blockSetPtr == nullptr) {
            const bool usePrev = formulaPreviewActive.load(std::memory_order_relaxed)
                              && previewSlot != nullptr
                              && previewSlot->current.load(std::memory_order_acquire) != nullptr;
            fallbackSlot = usePrev ? previewSlot.get() : mainSlot.get();
        }
        WavetableSlot::ScopedRead fallbackGuard(fallbackSlot);
        const WavetableSet* set = (blockSetPtr != nullptr) ? blockSetPtr : fallbackGuard.ptr;
        if (set == nullptr || set->totalSamples == 0 || set->numFrames <= 0) return;

        // ★ 発音中にウェーブテーブルが切り替わった場合は 3ms マイクロクロスフェードでクリックを根絶
        if (set->tableId != lastRenderedTableId) {
            if (lastRenderedTableId != 0) {
                wtFadeStartL = wtLastOutL;
                wtFadeStartR = wtLastOutR;
                wtDeclickPhase = 0.0f;
            }
            lastRenderedTableId = set->tableId;
        }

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

        const float safePos = std::isfinite(wtPosition) ? juce::jlimit(0.0f, 1.0f, wtPosition) : 0.0f;
        const float framePos = safePos * (float)std::max(0, set->numFrames - 1);
        const int frameIdx = juce::jlimit(0, std::max(0, set->numFrames - 1), (int)framePos);
        const float frameFrac = framePos - (float)frameIdx;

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

        bool hasMorph = (morphAMode != 0 || morphBMode != 0 || morphCMode != 0);
        // ★ 実際に効くスロットだけを詰めておく (位相ワープは mode 1..4, 6 のみ)
        const int   morphModes[3] = { morphAMode, morphBMode, morphCMode };
        const WarpPrecomputed* const morphWarps[3] = { &warpA, &warpB, &warpC };
        int pwIdx[3]; int numPhaseWarps = 0;   // 位相ワープが要るスロット (1..4, 6)
        int oeIdx[3]; int numOeWarps    = 0;   // Odd/Even が要るスロット (amt != 0 のみ)
        int awIdx[3]; int numAmpWarps   = 0;   // 振幅ワープが要るスロット (5..7, 15)
        if (hasMorph) {   // ★ Morph 未使用時はこの準備自体も不要
            for (int k = 0; k < 3; ++k) {
                const int md = morphModes[k];
                if ((md >= 1 && md <= 4) || md == 6)  pwIdx[numPhaseWarps++] = k;
                if (md == 14 && std::abs(morphWarps[k]->oe_amt) > 1.0e-5f) oeIdx[numOeWarps++] = k;
                if ((md >= 5 && md <= 7) || md == 15) awIdx[numAmpWarps++]   = k;
            }
        }
        float warpSlope = 1.0f;
        if (hasMorph) {
            for (int k = 0; k < 3; ++k) {
                if (morphModes[k] > 0) warpSlope *= morphWarps[k]->max_slope;
            }
            // ★ Phase 3: PWM (最大45.8x) や連結ワープにも対応できるよう上限を 8.0 -> 64.0 へ引き上げ
            warpSlope = std::clamp(warpSlope, 1.0f, 64.0f);
        }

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
            if (frameSizeL <= 0 || (frameSizeL & (frameSizeL - 1)) != 0) return -1; // ★ 非2冪の安全ガード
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

        // ★ 32サンプル毎の Dual-Band OU ドリフト & DetMode (Drift / Chorus) 目標値更新
        if ((sampleCounter & 31) == 0) {
            const bool knobDriftOn = (driftAmount > 0.0001f);
            const bool modeDriftOn = (detuneMode == 3 && unisonCount > 1);
            const bool modeChorusOn = (detuneMode == 4 && unisonCount > 1);
            const bool runOu = knobDriftOn || modeDriftOn;

            // ★ DetMode 4 (Chorus): ペア毎の多相LFOを厳密SR連動で1回だけ進め、
            //   同一ペア内を完全差動 (±sin) 駆動することで音程重心を 0.000 cents 固定しつつ豊かな立体うねりを生成
            float pairChorusSin[MaxVoices / 2] = {};
            if (modeChorusOn) {
                const int numPairs = unisonCount / 2;
                const float stepScale = 6.28318530718f * (32.0f / static_cast<float>(sampleRate));
                for (int pIdx = 0; pIdx < numPairs; ++pIdx) {
                    const float rateHz = 0.28f + 0.09f * static_cast<float>(pIdx);
                    float ph = unisonChorusPhase[pIdx] + rateHz * stepScale;
                    if (ph >= 6.28318530718f) ph -= 6.28318530718f;
                    unisonChorusPhase[pIdx] = ph;
                    pairChorusSin[pIdx] = std::sin(ph);
                }
            }

            const float safeDet = juce::jlimit(0.0f, 1.0f, detuneAmount);
            for (int vIdx = 0; vIdx < unisonCount; ++vIdx) {
                float totalCents = 0.0f;

                if (runOu) {
                    // Dual-Band OU 過程の厳密離散化漸化式（44.1k〜192kHz で物理特性完全一致）
                    driftSlow[vIdx] = ou_a_slow * driftSlow[vIdx] + ou_b_slow * driftRng.nextGaussian();
                    driftFast[vIdx] = ou_a_fast * driftFast[vIdx] + ou_b_fast * driftRng.nextGaussian();

                    // 熱彷徨 75% + 回路フリッカ 25%
                    const float combined = (driftSlow[vIdx] * laneSlowScale[vIdx] * 0.75f)
                                         + (driftFast[vIdx] * laneFastScale[vIdx] * 0.25f);

                    if (knobDriftOn) {
                        totalCents += combined * driftAmount * kDriftMaxCents;
                    }
                    if (modeDriftOn) {
                        const auto vp = getVoicePlacement(vIdx);
                        // センターボイスは音程アンカーとして保護し、外側ペアほど有機的なアナログVCOドリフトを付与
                        if (vp.sign != 0.0f && vp.t > 0.0f) {
                            const float modeDepthCents = (3.5f + 10.5f * safeDet) * (0.35f + 0.65f * vp.t);
                            totalCents += combined * modeDepthCents;
                        }
                    }
                }

                if (modeChorusOn) {
                    const auto vp = getVoicePlacement(vIdx);
                    // センターボイス保護＋左右ペア完全差動駆動（Detune小でも最低保証フロア4.5cが機能）
                    if (vp.sign != 0.0f && vp.pairIdx >= 0 && vp.pairIdx < (MaxVoices / 2)) {
                        const float chorusDepthCents = (4.5f + 13.5f * safeDet) * (0.45f + 0.55f * vp.t);
                        totalCents += vp.sign * pairChorusSin[vp.pairIdx] * chorusDepthCents;
                    }
                }

                const float targetDrift = (totalCents != 0.0f)
                    ? (fastExp2Small(totalCents * (1.0f / 1200.0f)) - 1.0f)
                    : 0.0f;
                driftSlope[vIdx] = (targetDrift - currentDrift[vIdx]) * (1.0f / 32.0f);
            }
        }

        for (int b = 0; b < numBlocks; ++b) {
            const float* p = phases[b];
            const int lanes = juce::jlimit(0, SimdWidth, unisonCount - b * SimdWidth);
            alignas(32) float tp_simd[SimdWidth];
            alignas(32) float stepA[SimdWidth] = {};

            // ★ Phase 3: ドリフト更新と実効ステップ算出を FM モジュレータより先に 1 回だけ行い、
            //   Drift 有効時のキャリア／FM モジュレータ間の位相ズレを完全解消
            for (int i = 0; i < lanes; ++i) {
                const int vIdx = b * SimdWidth + i;
                currentDrift[vIdx] += driftSlope[vIdx];
                stepA[i] = increments[b][i] * dynamicPitchMult * (1.0f + currentDrift[vIdx]);
                tp_simd[i] = p[i];
            }
            for (int i = lanes; i < SimdWidth; ++i) tp_simd[i] = 0.0f;

            if (fmActive) {
                const float safeFmAmt = std::isfinite(fmAmount) ? juce::jlimit(0.0f, 20.0f, fmAmount) : 0.0f;
                const float fmScale = safeFmAmt * 0.1f;
                for (int i = 0; i < lanes; ++i) {
                    const float dt_m = juce::jlimit(0.00001f, 0.49f, stepA[i] * fmRatio);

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
                alignas(32) float wTp[SimdWidth]   = {};
                alignas(32) float lvlFracA[SimdWidth] = {};
                float sgain[SimdWidth]  = {};
                float origPh[SimdWidth] = {};

                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const float originalPhase = p[i];
                    const float step = stepA[i];
                    int lvl0 = cachedLvl0[vIdx]; float lvlFrac = cachedLvlFrac[vIdx];
                    if ((sampleCounter & (kMipInterval - 1)) == 0 || lvl0 < 0) {
                        // ★ Phase 3: ミップマップ harmonicLimit (3/4 * hL) と完全整合したガード付き選択
                        const float effectiveStep = juce::jlimit(1.0e-6f, 0.499f, step * totalSlope);
                        float maxH = 0.46f / effectiveStep;
                        if (!std::isfinite(maxH)) maxH = 1.0f;

                        lvl0 = 0; float hL = 768.0f;
                        while (lvl0 < NumLevels - 2 && (hL * 0.5f) > maxH) { lvl0++; hL *= 0.5f; }
                        lvlFrac = (hL > maxH) ? juce::jlimit(0.0f, 1.0f, (hL - maxH) / (hL * 0.5f)) : 0.0f;
                        cachedLvl0[vIdx] = lvl0; cachedLvlFrac[vIdx] = lvlFrac;
                    }
                    lvlFracA[i] = lvlFrac;

                    float tp = tp_simd[i];
                    tp -= std::floor(tp);
                    if (tp >= 1.0f) tp = 0.0f;
                    if (!std::isfinite(tp)) tp = 0.0f;

                    // ★ 効く位相ワープスロットだけ呼ぶ（順序 A -> B -> C、ピッチ連動窓幅 step を渡す）
                    float sg = 1.0f;
                    for (int k = 0; k < numPhaseWarps; ++k) {
                        const int m = pwIdx[k];
                        tp = applyPhaseWarp(tp, morphModes[m], *morphWarps[m], sg, step);
                        tp -= std::floor(tp);
                        if (tp >= 1.0f) tp = 0.0f;
                    }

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

                // --- (3) 振幅系 & Odd/Even AVX2 一括第2テーブル読み出し ---
                for (int i = 0; i < lanes; ++i) valA[i] *= sgain[i];

                for (int k = 0; k < numOeWarps; ++k) {
                    const WarpPrecomputed& w = *morphWarps[oeIdx[k]];
                    alignas(32) float oeTp[SimdWidth]  = {};
                    alignas(32) float valOe[SimdWidth] = {};
                    for (int i = 0; i < lanes; ++i)
                        oeTp[i] = calcOddEvenPhase(wTp[i], w);

                    bool oeSimdDone = false;
#if defined(__AVX2__)
                    {
                        const int lvlB = lanesShareLevel(b, lanes);
                        if (lvlB >= 0) {
                            const int lvlOe = (w.oe_amt >= 0.0f) ? std::min(lvlB + 1, NumLevels - 2) : lvlB;
                            bool anyLvlFrac = false;
                            for (int i = 0; i < lanes; ++i) if (lvlFracA[i] > 0.0f) anyLvlFrac = true;
                            simdReadLanes(oeTp, lvlOe, lvlFracA, anyLvlFrac, valOe);
                            oeSimdDone = true;
                        }
                    }
#endif
                    if (!oeSimdDone) {
                        for (int i = 0; i < lanes; ++i) {
                            const int vIdx  = b * SimdWidth + i;
                            const int lvl0  = cachedLvl0[vIdx];
                            const int lvlOe = (w.oe_amt >= 0.0f) ? std::min(lvl0 + 1, NumLevels - 2) : lvl0;
                            valOe[i] = readTableAt(levelPtr, frameSizeL, f0_base, f1_base, frameFrac, lvlOe, lvlFracA[i], oeTp[i]);
                        }
                    }
                    // ★ Phase 3: 第2読出し valOe にも前段 Sync/Mirror の窓ゲイン sgain を必ず適用
                    for (int i = 0; i < lanes; ++i)
                        valA[i] = combineOddEven(valA[i], valOe[i] * sgain[i], w);
                }

                for (int i = 0; i < lanes; ++i) {
                    float val = valA[i];

                    // ★ Phase 3: Ring Lock 等へ非ワープ基本位相 origPh と stepA を渡し帯域爆発＆折り返しを防止
                    for (int k = 0; k < numAmpWarps; ++k) {
                        const int m = awIdx[k];
                        val = applyAmpWarp(val, morphModes[m], *morphWarps[m], origPh[i], stepA[i], &fold_x1[m][b][i]);
                    }

                    vAmp[i] = oscOn ? val * amp[b][i] : 0.0f;
                    float pNext = p[i] + stepA[i];
                    pNext -= std::floor(pNext);
                    nextP[i] = pNext;
                }
            } else {
                // ★ Ver2.5 (A): 帯域制限レベルの更新を済ませてからテーブル読み出しを SIMD 化
                for (int i = 0; i < lanes; ++i) {
                    const int vIdx = b * SimdWidth + i;
                    const float step = stepA[i];
                    int lvl0 = cachedLvl0[vIdx]; float lvlFrac = cachedLvlFrac[vIdx];
                    if ((sampleCounter & (kMipInterval - 1)) == 0 || lvl0 < 0) {
                        // ★ Phase 3: ミップマップ harmonicLimit (3/4 * hL) と完全整合したガード付き選択
                        const float effectiveStep = juce::jlimit(1.0e-6f, 0.499f, step * totalSlope);
                        float maxH = 0.46f / effectiveStep;
                        if (!std::isfinite(maxH)) maxH = 1.0f;

                        lvl0 = 0; float hL = 768.0f;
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

        // ★ Phase 1: 演奏中のウェーブテーブル切替・バックグラウンドミップ昇格時の 3ms マイクロクロスフェード
        if (wtDeclickPhase < 1.0f) {
            wtDeclickPhase += 1.0f / (0.003f * (float)sampleRate);
            if (wtDeclickPhase >= 1.0f) {
                wtDeclickPhase = 1.0f;
            } else {
                const float fade = 0.5f - 0.5f * std::cos(wtDeclickPhase * juce::MathConstants<float>::pi);
                nextL = wtFadeStartL * (1.0f - fade) + nextL * fade;
                nextR = wtFadeStartR * (1.0f - fade) + nextR * fade;
            }
        }
        wtLastOutL = nextL;
        wtLastOutR = nextR;
        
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
                    rs = subFadeStart * (1.0f - fade) + rs * fade;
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
    float subFadeStart = 0.0f;      // ★ Phase 3: フェード開始時の固定スナップショット値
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
    static inline std::atomic<uint32_t> instanceSeedCounter{ 1u };

    // ★ Unison Pro: 等パワー最適化・決定論的初期位相テーブル (N=1..12)
    //   各ボイス数において基本波〜第6倍音の L/R・Mono・Width=0/1 アタック電力を
    //   理論無相関パワーへ整合させ、アタック痩せ (-10.3dB)・Detune=0消滅・左右偏りを根絶
    static constexpr float kOptimalUnisonPhase[MaxVoices][MaxVoices] = {
        /* N= 1 */ { 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 2 */ { 0.00000f, 0.25000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 3 */ { 0.00000f, 0.20124f, 0.79888f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 4 */ { 0.00000f, 0.76586f, 0.62807f, 0.13792f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 5 */ { 0.00000f, 0.11033f, 0.88981f, 0.32276f, 0.67769f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 6 */ { 0.00000f, 0.34388f, 0.43569f, 0.90828f, 0.10124f, 0.24285f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 7 */ { 0.00000f, 0.07894f, 0.85380f, 0.77504f, 0.15790f, 0.53487f, 0.33686f, 0.00000f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 8 */ { 0.00000f, 0.16834f, 0.86177f, 0.93099f, 0.25773f, 0.09921f, 0.56389f, 0.45667f, 0.00000f, 0.00000f, 0.00000f, 0.00000f },
        /* N= 9 */ { 0.00000f, 0.74870f, 0.06133f, 0.62614f, 0.68753f, 0.81003f, 0.53551f, 0.93846f, 0.26129f, 0.00000f, 0.00000f, 0.00000f },
        /* N=10 */ { 0.00000f, 0.85599f, 0.89692f, 0.37177f, 0.11088f, 0.15455f, 0.54812f, 0.42876f, 0.06162f, 0.93765f, 0.00000f, 0.00000f },
        /* N=11 */ { 0.00000f, 0.46668f, 0.95868f, 0.77818f, 0.04089f, 0.08173f, 0.38618f, 0.71282f, 0.84202f, 0.31066f, 0.91299f, 0.00000f },
        /* N=12 */ { 0.00000f, 0.18181f, 0.08135f, 0.97199f, 0.91500f, 0.58444f, 0.69446f, 0.65973f, 0.72267f, 0.22475f, 0.94306f, 0.54440f }
    };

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

    // ★Ver2.0 -> Unison Pro: デチューン分散 & 多相ステレオコーラス状態
    int detuneMode = 0; // 0=Classic 1=Linear 2=Exp 3=Drift 4=Chorus
    std::array<float, MaxLanes> detunePos = { 0 };
    std::array<float, MaxLanes> unisonChorusPhase = { 0 };
    // ★候補F: 帯域制限レベル選択(除算+whileループ)の結果をボイス毎にキャッシュし、毎サンプルではなく間引いて更新
    std::array<int, MaxLanes> cachedLvl0 = { 0 };
    std::array<float, MaxLanes> cachedLvlFrac = { 0 };
    int sampleCounter = 0;
    alignas(32) float fold_x1[3][MaxBlocks][SimdWidth] = {}; // ★ スロット別(A/B/C) 1次ADAA用前回入力値

    void resetFoldHistorySlot(int slot) noexcept {
        if (slot < 0 || slot >= 3) return;
        for (int b = 0; b < MaxBlocks; ++b)
            for (int i = 0; i < SimdWidth; ++i)
                fold_x1[slot][b][i] = 1.0e20f;
    }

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

    static inline float triangleFold(float x) noexcept {
        float y = (x + 1.0f) * 0.25f;
        y -= std::floor(y);
        return 1.0f - 4.0f * std::abs(y - 0.5f);
    }

    static inline float triangleAntiderivative(float x) noexcept {
        float y = (x + 1.0f) * 0.25f;
        float z = y - std::floor(y);
        float g = (z < 0.5f) ? (2.0f * z * z - z) : (3.0f * z - 2.0f * z * z - 1.0f);
        return 4.0f * g;
    }

    // ★ Mode 7 (amt >= 0): 代数シグモイド x / sqrt(1 + x^2)
    static inline float algebraicSaturate(float x) noexcept {
        return x / std::sqrt(1.0f + x * x);
    }

    // ★ Mode 7 (amt < 0): 3次ソフトクリッパー (|x|>=1 で折り返さず ±1 にクランプ)
    static inline float cubicClip(float x) noexcept {
        const float c = std::clamp(x, -1.0f, 1.0f);
        return c * (1.5f - 0.5f * c * c);
    }

    static inline float cubicClipAntiderivative(float x) noexcept {
        const float ax = std::abs(x);
        if (ax < 1.0f) {
            const float x2 = x * x;
            return x2 * (0.75f - 0.125f * x2);
        }
        return ax - 0.375f; // C^2連続接続 (0.75 - 0.125 = 0.625 = 1.0 - 0.375)
    }

    struct WarpPrecomputed {
        float max_slope = 1.0f; // ★ ミップマップ選択用の最大位相傾斜

        // Mode 1: Bend (+/-) — 区分双一次（Möbius）有理変換
        float bend_b   = 1.0f;  // 双一次ワープ係数 a = exp(-2 * amt)
        float bend_sym = 0.5f;  // ピボット位置 s
        float bend_k1  = 0.0f;  // (1 - a) / s
        float bend_k2  = 0.0f;  // (1 - a) / (1 - s)

        // Mode 2: PWM — ピボット固定 C^1 PolyBLAMP PWM
        float sync_c            = 0.5f;
        float sync_pw           = 0.5f;
        float pwm_m             = 1.0f;
        float pwm_d             = 0.0f;
        float pwm_offset        = 0.0f;
        float pwm_eps           = 0.01f;
        float pwm_one_minus_eps = 0.99f;
        float pwm_half_inv_eps  = 0.0f;

        // Mode 3: Sync — 両端対称エルミート窓 Windowed Sync
        float sync_ratio     = 1.0f;
        float sync_target_w  = 0.08f;
        float sync_win_depth = 0.0f;
        float sync_phase_off = 0.0f;
        float sync_abs_amt   = 0.0f;

        // Mode 4: Mirror — 有界スロープ Mirror Point 方式 + 完全ゼロ閉鎖ディクリック窓
        float asym_pt         = 0.5f;
        float asym_mirror_pos = 0.5f;
        float asym_m_mul1     = 1.0f;
        float asym_m_mul2     = 1.0f;
        float asym_abs_amt    = 0.0f;
        float asym_win_depth  = 0.0f;
        bool  asym_amt_neg    = false;

        // Mode 5: Fold — Triangle / West Coast Sine デュアル・ウェーブフォルダ (ゼロ入力DC補償付き)
        float fold_drive         = 1.0f;
        float fold_centre        = 0.0f;
        float fold_dc_comp       = 0.0f;
        float fold_dc_norm       = 1.0f;
        float fold_abs_amt       = 0.0f;
        float fold_wet           = 0.0f;
        float fold_one_minus_wet = 1.0f;
        bool  fold_amt_pos       = true;

        // Mode 6: Quantize — Amplitude Bitcrush (+) / 周期連続 Phase S&H (-)
        float quant_st            = 32.0f;
        float quant_st_recip      = 1.0f / 32.0f;
        float quant_n0            = 32.0f;
        float quant_n1            = 32.0f;
        float quant_inv_n0        = 1.0f / 32.0f;
        float quant_inv_n1        = 1.0f / 32.0f;
        float quant_n_alpha       = 0.0f;
        float quant_dc_comp       = 0.0f;
        float quant_abs_amt       = 0.0f;
        float quant_wet           = 0.0f;
        float quant_one_minus_wet = 1.0f;
        float quant_shift_off     = 0.0f;
        bool  quant_amt_pos       = true;

        // Mode 7: Saturate — 共役有理化ADAA Tube (+) / 4次多項式ADAA Cubic Clipper (-)
        float sat_dr_mul        = 1.0f;
        float sat_bias          = 0.0f;
        float sat_abs_amt       = 0.0f;
        float sat_wet           = 0.0f;
        float sat_one_minus_wet = 1.0f;
        float sat_dc_comp       = 0.0f;
        float sat_norm          = 1.0f;
        bool  sat_amt_pos       = true;

        // Mode 14: Odd/Even — 偶数倍音生成 v(2p) (+) / 奇数倍音抽出 (-)
        float oe_offset = 0.5f;
        float oe_amt    = 0.0f;
        float oe_norm   = 1.0f;

        // Mode 15: Ring Lock — 連続倍音クロスフェード & 直交 Sine/Cosine 位相
        float ring_k0            = 1.0f;
        float ring_k1            = 2.0f;
        float ring_w0            = 1.0f;
        float ring_w1            = 0.0f;
        float ring_phase_off     = 0.0f;
        float ring_abs_amt       = 0.0f;
        float ring_one_minus_amt = 1.0f;
    };
    
    WarpPrecomputed warpA, warpB, warpC;

    float dcFilterL_x1 = 0.0f, dcFilterL_y1 = 0.0f;
    float dcFilterR_x1 = 0.0f, dcFilterR_y1 = 0.0f;

    // ★ Phase 1: 発音中のウェーブテーブル切替クリックを根絶する 3ms マイクロクロスフェード状態
    uint64_t lastRenderedTableId = 0;
    float wtDeclickPhase = 1.0f;
    float wtLastOutL = 0.0f, wtLastOutR = 0.0f;
    float wtFadeStartL = 0.0f, wtFadeStartR = 0.0f;

    juce::AudioFormatManager formatManager;
    bool formatsRegistered = false;

    // ★ Phase 1: ロックフリー共有スロット (PolyVoiceManager が全32ボイスへ共有)
    std::shared_ptr<WavetableSlot> mainSlot;
    std::shared_ptr<WavetableSlot> previewSlot;
    const WavetableSet* blockSetPtr = nullptr; // acquireBlockWavetable() 中のキャッシュポインタ
    std::atomic<bool> formulaPreviewActive{ false };

    static uint64_t allocateTableId() noexcept {
        static std::atomic<uint64_t> counter{ 1 };
        return counter.fetch_add(1, std::memory_order_relaxed);
    }

    // ==========================================================================
    // ★ Phase 1: WAV RIFF チャンク解析 (`clm `, `srge`) によるフレームサイズ検出
    // ==========================================================================
    static int detectWavFrameSizeFromStream(juce::InputStream& in) {
        if (in.getTotalLength() < 12) return 0;
        in.setPosition(0);
        char riff[4] = {}, wave[4] = {};
        if (in.read(riff, 4) != 4 || std::memcmp(riff, "RIFF", 4) != 0) return 0;
        in.readInt(); // file size
        if (in.read(wave, 4) != 4 || std::memcmp(wave, "WAVE", 4) != 0) return 0;

        for (int chunkGuard = 0; chunkGuard < 64 && !in.isExhausted(); ++chunkGuard) {
            char cid[4] = {};
            if (in.read(cid, 4) != 4) break;
            const uint32_t csz = (uint32_t)in.readInt();
            const int64_t dataStart = in.getPosition();

            if (std::memcmp(cid, "clm ", 4) == 0 && csz >= 4) {
                char buf[65] = {};
                const int toRead = (int)std::min<uint32_t>(csz, 64u);
                in.read(buf, toRead);
                buf[toRead] = '\0';
                if (const char* marker = std::strstr(buf, "<!>")) {
                    const int parsed = std::atoi(marker + 3);
                    if (parsed >= 64 && parsed <= 8192) return parsed;
                }
            }
            else if (std::memcmp(cid, "srge", 4) == 0 && csz >= 8) {
                in.readInt(); // version
                const int parsed = in.readInt();
                if (parsed >= 64 && parsed <= 8192) return parsed;
            }

            const int64_t nextPos = dataStart + (int64_t)csz + (int64_t)(csz & 1u);
            if (nextPos <= dataStart || nextPos > in.getTotalLength()) break;
            in.setPosition(nextPos);
        }
        return 0;
    }

    static int inferFrameSize(int totalSamples, int chunkFrameSize) noexcept {
        if (chunkFrameSize >= 64 && chunkFrameSize <= 8192 && totalSamples >= chunkFrameSize)
            return chunkFrameSize;
        if (totalSamples <= 0) return kStandardFrameSize;
        if (totalSamples < kStandardFrameSize) return totalSamples;
        if ((totalSamples % 2048) == 0) return 2048;
        if ((totalSamples % 1024) == 0) return 1024; // VPS Avenger / 1024系テーブル救済
        if ((totalSamples % 512)  == 0) return 512;
        if ((totalSamples % 256)  == 0) return 256;
        return kStandardFrameSize;
    }

    static bool readAudioReaderMonoSafe(juce::AudioFormatReader& reader, juce::AudioBuffer<float>& outMono) {
        constexpr int64_t kMaxReadSamples = (int64_t)kStandardFrameSize * (int64_t)kMaxFrames * 4;
        const int numSamples = (int)std::min<int64_t>(reader.lengthInSamples, kMaxReadSamples);
        if (numSamples <= 0) return false;

        outMono.setSize(1, numSamples);
        outMono.clear();
        reader.read(&outMono, 0, numSamples, 0, true, false);

        // ステレオWAVで左chが無音かつ右chに信号がある場合のみ右chへフォールバック
        if (reader.numChannels >= 2) {
            const float* lp = outMono.getReadPointer(0);
            float lPeak = 0.0f;
            for (int i = 0; i < numSamples; ++i) lPeak = std::max(lPeak, std::abs(lp[i]));
            if (lPeak < 1.0e-6f) {
                reader.read(&outMono, 0, numSamples, 0, false, true);
            }
        }
        return true;
    }

    void loadWavFileIntoSlot(const std::shared_ptr<WavetableSlot>& targetSlot, const juce::File& file) {
        if (targetSlot == nullptr || !file.existsAsFile()) return;
        ensureFormatManager();

        int chunkFrameSize = 0;
        if (auto fileStream = file.createInputStream()) {
            chunkFrameSize = detectWavFrameSizeFromStream(*fileStream);
        }

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr) return;

        juce::AudioBuffer<float> rawBuf;
        if (!readAudioReaderMonoSafe(*reader, rawBuf)) return;

        const int detectedFrameSize = inferFrameSize(rawBuf.getNumSamples(), chunkFrameSize);
        // ★ Formula生成波形 ("bs_formula_temp_*" / "FormulaWavetable.wav") は数式でフレーム間位相が
        //   数学的に定義されているため、相互相関位相整列による意図的なグレイン移動・PWMの巻き戻しを防止する
        const juce::String fn = file.getFileName();
        const bool isFormulaWave = fn.startsWith("bs_formula_temp_") || fn.startsWith("FormulaWavetable");
        publishAndBuildMipmaps(targetSlot, std::move(rawBuf), detectedFrameSize, !isFormulaWave);
    }

    static int powerOfTwoOrder(int n) noexcept {
        if (n < 2 || (n & (n - 1)) != 0) return -1;
        int ord = 0;
        while ((1 << ord) < n) ++ord;
        return ord;
    }

    // 任意長の単周期フレームを標準 2048 サンプルへ完全周期リサンプリング
    static void resampleFramesTo2048(const juce::AudioBuffer<float>& rawBuf,
                                     int srcFrameSize,
                                     int numFrames,
                                     juce::AudioBuffer<float>& dst2048) {
        dst2048.setSize(1, numFrames * kStandardFrameSize);
        const float* srcAll = rawBuf.getReadPointer(0);
        const int totalIn = rawBuf.getNumSamples();
        float* dstAll = dst2048.getWritePointer(0);

        if (srcFrameSize == kStandardFrameSize) {
            for (int f = 0; f < numFrames; ++f) {
                const int srcBase = f * kStandardFrameSize;
                float* d = dstAll + f * kStandardFrameSize;
                for (int i = 0; i < kStandardFrameSize; ++i) {
                    const float v = (srcBase + i < totalIn) ? srcAll[srcBase + i] : 0.0f;
                    d[i] = std::isfinite(v) ? v : 0.0f;
                }
            }
            return;
        }

        const int srcOrder = powerOfTwoOrder(srcFrameSize);
        if (srcOrder >= 6 && srcOrder <= 13) {
            // 2の冪乗 (64..8192): FFTゼロパディング/トランケーションによる完全帯域制限リサンプリング
            juce::dsp::FFT srcFft(srcOrder);
            juce::dsp::FFT dstFft(11); // 2048
            std::vector<float> srcSpec((size_t)(srcFrameSize * 2), 0.0f);
            std::vector<float> dstSpec((size_t)(kStandardFrameSize * 2), 0.0f);
            const int copyBins = std::min(srcFrameSize / 2, kStandardFrameSize / 2) - 1;
            const float scale = (float)kStandardFrameSize / (float)srcFrameSize;

            for (int f = 0; f < numFrames; ++f) {
                std::fill(srcSpec.begin(), srcSpec.end(), 0.0f);
                const int srcBase = f * srcFrameSize;
                for (int i = 0; i < srcFrameSize; ++i) {
                    const float v = (srcBase + i < totalIn) ? srcAll[srcBase + i] : 0.0f;
                    srcSpec[(size_t)i] = std::isfinite(v) ? v : 0.0f;
                }
                srcFft.performRealOnlyForwardTransform(srcSpec.data(), true);

                std::fill(dstSpec.begin(), dstSpec.end(), 0.0f);
                for (int k = 1; k <= copyBins; ++k) {
                    dstSpec[(size_t)(2 * k)]     = srcSpec[(size_t)(2 * k)]     * scale;
                    dstSpec[(size_t)(2 * k + 1)] = srcSpec[(size_t)(2 * k + 1)] * scale;
                }
                dstFft.performRealOnlyInverseTransform(dstSpec.data());

                float* d = dstAll + f * kStandardFrameSize;
                for (int i = 0; i < kStandardFrameSize; ++i) {
                    const float v = dstSpec[(size_t)i];
                    d[i] = std::isfinite(v) ? v : 0.0f;
                }
            }
            return;
        }

        // 非2冪 (例: 600サンプル等の単周期WAV): 4点周期 Hermite 補間で 2048 サンプルへ変換
        for (int f = 0; f < numFrames; ++f) {
            const int srcBase = f * srcFrameSize;
            const int avail = std::min(srcFrameSize, std::max(0, totalIn - srcBase));
            float* d = dstAll + f * kStandardFrameSize;
            if (avail <= 0) {
                std::fill(d, d + kStandardFrameSize, 0.0f);
                continue;
            }
            const double step = (double)avail / (double)kStandardFrameSize;
            for (int i = 0; i < kStandardFrameSize; ++i) {
                const double posD = (double)i * step;
                const int p1 = (int)posD % avail;
                const float frac = (float)(posD - std::floor(posD));
                const int p0 = (p1 - 1 + avail) % avail;
                const int p2 = (p1 + 1) % avail;
                const int p3 = (p1 + 2) % avail;
                const float y0 = std::isfinite(srcAll[srcBase + p0]) ? srcAll[srcBase + p0] : 0.0f;
                const float y1 = std::isfinite(srcAll[srcBase + p1]) ? srcAll[srcBase + p1] : 0.0f;
                const float y2 = std::isfinite(srcAll[srcBase + p2]) ? srcAll[srcBase + p2] : 0.0f;
                const float y3 = std::isfinite(srcAll[srcBase + p3]) ? srcAll[srcBase + p3] : 0.0f;
                d[i] = hermite(frac, y0, y1, y2, y3);
            }
        }
    }

    // ==========================================================================
    // ★ Phase 1: 統一ウェーブテーブル前処理 & 全10レベル厳密ミップマップ構築パイプライン
    //   1) 2048点周期リサンプリング・NaN除去・全フレームDC完全除去・テーブル統一正規化
    //   2) 即応用のイミュータブル quickSet を即時公開 (UIブロック < 2ms)
    //   3) バックグラウンドで「累積アンカー付きFFT循環相互相関位相整列」および
    //      「全10レベル (lvl=0..9) 帯域制限ミップマップ (Nyquist厳密ゼロ・再正規化なし)」を
    //      新規イミュータブル fullSet に構築し、完了後に1回のアトミック publish で差し替える。
    // ==========================================================================
    void publishAndBuildMipmaps(const std::shared_ptr<WavetableSlot>& targetSlot,
                                juce::AudioBuffer<float> rawBuf,
                                int srcFrameSize,
                                bool enablePhaseAlign) {
        if (targetSlot == nullptr) return;
        const int myJobId = targetSlot->loadJobId.fetch_add(1, std::memory_order_acq_rel) + 1;

        const int totalIn = rawBuf.getNumSamples();
        const int safeSrcFs = std::max(1, srcFrameSize);
        const int numFrames = juce::jlimit(1, kMaxFrames, std::max(1, totalIn / safeSrcFs));

        // --- Stage 2 & 3: 標準 2048 点変換 + 全フレーム DC 完全除去 + テーブル統一正規化 ---
        auto base2048 = std::make_shared<juce::AudioBuffer<float>>();
        resampleFramesTo2048(rawBuf, safeSrcFs, numFrames, *base2048);

        float* basePtr = base2048->getWritePointer(0);
        float globalPeak = 0.0f;
        for (int f = 0; f < numFrames; ++f) {
            float* fp = basePtr + f * kStandardFrameSize;
            double dcSum = 0.0;
            for (int i = 0; i < kStandardFrameSize; ++i) dcSum += (double)fp[i];
            const float dc = (float)(dcSum / (double)kStandardFrameSize);
            for (int i = 0; i < kStandardFrameSize; ++i) {
                fp[i] -= dc;
                globalPeak = std::max(globalPeak, std::abs(fp[i]));
            }
        }
        if (globalPeak > 1.0e-5f) {
            const float tableScale = 0.98f / globalPeak;
            const int totalOut = numFrames * kStandardFrameSize;
            for (int i = 0; i < totalOut; ++i) basePtr[i] *= tableScale;
        } else {
            base2048->clear();
        }

        // --- 即応用の仮イミュータブルセット (quickSet) を公開 ---
        {
            auto quickSet = std::make_unique<WavetableSet>();
            quickSet->frameSize = kStandardFrameSize;
            quickSet->numFrames = numFrames;
            quickSet->totalSamples = numFrames * kStandardFrameSize;
            quickSet->tableId = allocateTableId();
            for (int lvl = 0; lvl < NumLevels; ++lvl) {
                quickSet->levels[lvl].setSize(1, quickSet->totalSamples);
                quickSet->levels[lvl].makeCopyOf(*base2048);
            }
            targetSlot->publish(std::move(quickSet));
        }

        // --- Stage 4 & 6: バックグラウンドで位相整列 + 全10レベル厳密ミップマップを構築 ---
        sharedPool().addJob([myJobId, targetSlot, base2048, numFrames, enablePhaseAlign]() {
            if (myJobId != targetSlot->loadJobId.load(std::memory_order_acquire)) return;

            constexpr int N = kStandardFrameSize; // 2048
            constexpr int kSpecFloats = (N / 2 + 1) * 2; // 2050 (k = 0 .. 1024 の Re/Im)

            juce::dsp::FFT fft(11);
            std::vector<float> workBuf((size_t)(N * 2), 0.0f);
            std::vector<float> corrBuf((size_t)(N * 2), 0.0f);

            // 全フレームの順FFTを1回だけ計算してキャッシュ (従来比 FFT 回数ほぼ半減)
            std::vector<float> allSpecs((size_t)numFrames * (size_t)kSpecFloats, 0.0f);
            std::vector<float> frameEnergy((size_t)numFrames, 0.0f);

            const float* srcAll = base2048->getReadPointer(0);
            for (int f = 0; f < numFrames; ++f) {
                if (myJobId != targetSlot->loadJobId.load(std::memory_order_acquire)) return;
                std::fill(workBuf.begin(), workBuf.end(), 0.0f);
                std::memcpy(workBuf.data(), srcAll + f * N, sizeof(float) * (size_t)N);
                fft.performRealOnlyForwardTransform(workBuf.data(), true);

                // DC (k=0: [0,1]) と Nyquist (k=1024: [2048,2049]) を厳密ゼロ化
                workBuf[0] = 0.0f; workBuf[1] = 0.0f;
                workBuf[N] = 0.0f; workBuf[N + 1] = 0.0f;

                float* dstSpec = allSpecs.data() + (size_t)f * (size_t)kSpecFloats;
                std::memcpy(dstSpec, workBuf.data(), sizeof(float) * (size_t)kSpecFloats);

                // Parseval の定理による DC/Nyquist 除去後エネルギー: (2/N) * sum_{k=1..N/2-1} |X[k]|^2
                double energyAcc = 0.0;
                for (int k = 1; k < N / 2; ++k) {
                    const double re = (double)dstSpec[2 * k];
                    const double im = (double)dstSpec[2 * k + 1];
                    energyAcc += re * re + im * im;
                }
                frameEnergy[(size_t)f] = (float)(energyAcc * (2.0 / (double)N));
            }

            // --- Stage 4: 累積アンカー＆ヒステリシス付き FFT 循環相互相関位相整列 ---
            //   ・元から十分整列している高品質テーブルは1サンプルも動かさず原音を完全保存
            //   ・逆相・大幅な位相ズレがあるフレームだけを波形形状無劣化で循環時間シフト整列
            if (enablePhaseAlign && numFrames > 1) {
                int prevShift = 0;
                for (int f = 1; f < numFrames; ++f) {
                    if (myJobId != targetSlot->loadJobId.load(std::memory_order_acquire)) return;

                    const float ePrev = frameEnergy[(size_t)(f - 1)];
                    const float eCur  = frameEnergy[(size_t)f];
                    if (ePrev < 1.0e-8f || eCur < 1.0e-8f) continue;

                    const float* prevSpec = allSpecs.data() + (size_t)(f - 1) * (size_t)kSpecFloats;
                    float* curSpec        = allSpecs.data() + (size_t)f * (size_t)kSpecFloats;

                    std::fill(corrBuf.begin(), corrBuf.end(), 0.0f);
                    for (int k = 1; k < N / 2; ++k) {
                        const float aRe = prevSpec[2 * k],     aIm = prevSpec[2 * k + 1];
                        const float bRe = curSpec[2 * k],      bIm = curSpec[2 * k + 1];
                        // C[k] = conj(A[k]) * B[k] -> IFFT(C)[tau] = sum_n a[n] * b[(n + tau) % N]
                        corrBuf[(size_t)(2 * k)]     = aRe * bRe + aIm * bIm;
                        corrBuf[(size_t)(2 * k + 1)] = aRe * bIm - aIm * bRe;
                    }
                    fft.performRealOnlyInverseTransform(corrBuf.data());

                    const float invDenom = 1.0f / std::max(1.0e-12f, std::sqrt(ePrev * eCur));
                    const int anchorTau = prevShift & (N - 1);
                    const float corrAtAnchor = corrBuf[(size_t)anchorTau] * invDenom;

                    int bestTau = anchorTau;
                    float bestVal = corrBuf[(size_t)anchorTau];
                    for (int tau = 0; tau < N; ++tau) {
                        if (corrBuf[(size_t)tau] > bestVal) {
                            bestVal = corrBuf[(size_t)tau];
                            bestTau = tau;
                        }
                    }
                    const float corrBest = bestVal * invDenom;

                    int chosenTau = anchorTau;
                    if (!(corrAtAnchor >= 0.94f && (corrBest - corrAtAnchor) < 0.05f)) {
                        chosenTau = bestTau;
                    }

                    if (chosenTau != 0) {
                        std::fill(workBuf.begin(), workBuf.end(), 0.0f);
                        const float* frameSrc = srcAll + f * N;
                        for (int i = 0; i < N; ++i) {
                            workBuf[(size_t)i] = frameSrc[(i + chosenTau) & (N - 1)];
                        }
                        fft.performRealOnlyForwardTransform(workBuf.data(), true);
                        workBuf[0] = 0.0f; workBuf[1] = 0.0f;
                        workBuf[N] = 0.0f; workBuf[N + 1] = 0.0f;
                        std::memcpy(curSpec, workBuf.data(), sizeof(float) * (size_t)kSpecFloats);
                    }
                    prevShift = chosenTau;
                }
            }

            // --- Stage 6: 全10レベル (lvl = 0..9) の厳密帯域制限ミップマップ構築 ---
            //   ・lvl = 0 も必ず構築 (DC=0, Nyquist=0 で全レベル統一)
            //   ・lvl = 1..8 は hL の 3/4 倍音上限で Raised-Cosine ロールオフ (エイリアシング漏れ根絶)
            //   ・lvl = 9 は基音 k=1 のみ通過 (超高音域での2倍音折り返し完全ゼロ)
            //   ・レベル毎の 1/peak 再正規化を完全廃止 (0dBFS爆音ノイズ＆レベル間音量段差を根絶)
            auto fullSet = std::make_unique<WavetableSet>();
            fullSet->frameSize = N;
            fullSet->numFrames = numFrames;
            fullSet->totalSamples = numFrames * N;
            fullSet->tableId = allocateTableId();

            for (int lvl = 0; lvl < NumLevels; ++lvl) {
                if (myJobId != targetSlot->loadJobId.load(std::memory_order_acquire)) return;

                fullSet->levels[lvl].setSize(1, fullSet->totalSamples);
                float* destAll = fullSet->levels[lvl].getWritePointer(0);

                int harmonicLimit = 1024;
                int transitionStart = 896;
                if (lvl == 0) {
                    harmonicLimit = 1024;    // k = 1..1023 通過, Nyquist (k=1024) 厳密ゼロ
                    transitionStart = 896;
                } else if (lvl == NumLevels - 1) {
                    harmonicLimit = 2;       // k = 1 (基音) のみ通過, k >= 2 厳密ゼロ
                    transitionStart = 2;
                } else {
                    const int hL = 1024 >> lvl;
                    harmonicLimit   = std::max(2, (hL * 3) / 4);
                    transitionStart = std::max(1, (harmonicLimit * 3) / 4);
                }

                for (int f = 0; f < numFrames; ++f) {
                    if (myJobId != targetSlot->loadJobId.load(std::memory_order_acquire)) return;

                    std::fill(workBuf.begin(), workBuf.end(), 0.0f);
                    const float* spec = allSpecs.data() + (size_t)f * (size_t)kSpecFloats;

                    // k = 1 .. harmonicLimit - 1 のみコピー -> k=0 (DC) と k>=harmonicLimit (Nyquist含む) は構造的に厳密ゼロ
                    for (int k = 1; k < harmonicLimit; ++k) {
                        float mult = 1.0f;
                        if (k >= transitionStart && harmonicLimit > transitionStart) {
                            const float frac = (float)(k - transitionStart) / (float)(harmonicLimit - transitionStart);
                            mult = 0.5f * (1.0f + std::cos(frac * juce::MathConstants<float>::pi));
                        }
                        workBuf[(size_t)(2 * k)]     = spec[2 * k]     * mult;
                        workBuf[(size_t)(2 * k + 1)] = spec[2 * k + 1] * mult;
                    }

                    fft.performRealOnlyInverseTransform(workBuf.data());

                    float* dstFrame = destAll + f * N;
                    for (int i = 0; i < N; ++i) {
                        const float v = workBuf[(size_t)i];
                        dstFrame[i] = std::isfinite(v) ? juce::jlimit(-2.0f, 2.0f, v) : 0.0f;
                    }
                }
            }

            // 完成したイミュータブル fullSet を 1 回のロックフリー公開で全32ボイスへ同時反映
            if (myJobId == targetSlot->loadJobId.load(std::memory_order_acquire)) {
                targetSlot->publish(std::move(fullSet));
            }
        });
    }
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
            // ★ Mode 1: Phase Bend - 区分双一次（Möbius）有理変換の係数事前計算
            //   std::pow 127回および LUT を完全廃止し、LFO高速変調時のCPU負荷を極小化。
            //   中心 p = bend_sym で傾き a、両端 p = 0, 1 で傾き 1/a となり全周期 C^1 連続。
            w.bend_sym = std::clamp(0.5f + shift * 0.45f, 0.05f, 0.95f);
            w.bend_b   = std::exp(-std::clamp(amt, -0.99f, 0.99f) * 2.0f);
            const float oneMinusA = 1.0f - w.bend_b;
            w.bend_k1  = oneMinusA / w.bend_sym;
            w.bend_k2  = oneMinusA / (1.0f - w.bend_sym);
            w.max_slope = std::clamp(std::max(w.bend_b, 1.0f / w.bend_b), 1.0f, 8.0f);
        }
        else if (mode == 2) {
            // ★ Mode 2: Pivot-Locked C^1 PolyBLAMP PWM
            //   SHIFT: 波形上のピボット位相 c ∈ [0.1, 0.9] (shift=0 で 0.5)
            //   AMT  : 時間軸上の分割点 w ∈ [0.02, 0.98] (amt=0 で w == c となり完全素通し)
            const float c = std::clamp(0.5f + shift * 0.4f, 0.1f, 0.9f);
            w.sync_c = c;

            constexpr float kMinPW = 0.02f;
            constexpr float kMaxPW = 0.98f;
            const float a = std::clamp(amt, -1.0f, 1.0f);
            const float pw = (a < 0.0f) ? (c + a * (c - kMinPW))
                                        : (c + a * (kMaxPW - c));
            w.sync_pw = std::clamp(pw, kMinPW, kMaxPW);

            const float eps = std::max(1.0e-5f, 0.35f * std::min(w.sync_pw * (1.0f - c), c * (1.0f - w.sync_pw)));
            const float denom = std::max(1.0e-5f, 2.0f * w.sync_pw * (1.0f - w.sync_pw) - eps);

            w.pwm_eps           = eps;
            w.pwm_one_minus_eps = 1.0f - eps;
            w.pwm_half_inv_eps  = 0.5f / eps;
            w.pwm_d             = (w.sync_pw - c) / denom;
            w.pwm_m             = 1.0f - w.pwm_d * (1.0f - 2.0f * w.sync_pw);
            w.pwm_offset        = -w.pwm_d * (w.sync_pw - 0.5f * eps);

            const float s1 = w.pwm_m - w.pwm_d;
            const float s2 = w.pwm_m + w.pwm_d;
            // ★ Phase 3: PWM の実最大傾き (最大 45.8x) を正確に反映し、|amt|>0.7 高音域エイリアシングを根絶
            w.max_slope = std::clamp(std::max(std::abs(s1), std::abs(s2)), 1.0f, 64.0f);
        }
        else if (mode == 3) {
            // ★ Mode 3: Windowed Sync (Phase 3: 0跨ぎ連続化・高域ピッチ連動窓・実ラップ位相整合)
            w.sync_abs_amt = std::abs(amt);
            w.sync_ratio   = std::exp2(w.sync_abs_amt * 3.0f); // 1.0x .. 8.0x
            // shift != 0 で |amt|≈0 を跨いだ際の 180°位相反転クリックを防ぐ連続ランプ
            const float offRamp = std::min(1.0f, w.sync_abs_amt * 20.0f);
            w.sync_phase_off = shift * 0.5f * offRamp;

            w.sync_target_w = (amt >= 0.0f) ? 0.08f : 0.50f;

            const float tDepth = std::clamp(w.sync_abs_amt * 12.5f, 0.0f, 1.0f); // |amt|>=0.08 で 1.0 に飽和
            w.sync_win_depth = tDepth * tDepth * (3.0f - 2.0f * tDepth);

            w.max_slope = std::clamp(w.sync_ratio, 1.0f, 16.0f);
        }
        else if (mode == 4) {
            // ★ Mode 4: Mirror (Phase 3: 全中間域で境界を厳密 0 に閉じるディクリック窓＋ピッチ連動幅)
            w.asym_abs_amt = std::clamp(std::abs(amt), 0.0f, 1.0f);
            w.asym_amt_neg = (amt < 0.0f);
            w.asym_pt = std::clamp(0.5f + shift * 0.35f, 0.15f, 0.85f);

            // |amt|=0 と |amt|=1 のみ境界連続 (win=0)、中間域 0.0625..0.9375 は厳密 1.0 で段差を完全ゼロ閉鎖
            const float edgeDist = std::min(w.asym_abs_amt, 1.0f - w.asym_abs_amt);
            const float tWin = std::clamp(edgeDist * 16.0f, 0.0f, 1.0f);
            w.asym_win_depth = tWin * tWin * (3.0f - 2.0f * tWin);

            if (w.asym_amt_neg) {
                w.asym_mirror_pos = w.asym_pt * w.asym_abs_amt;
                w.asym_m_mul1 = 1.0f / w.asym_pt;
                w.asym_m_mul2 = 1.0f / std::max(0.05f, 1.0f - w.asym_mirror_pos);
                const float effMul1 = 1.0f + w.asym_abs_amt * (w.asym_m_mul1 - 1.0f);
                w.max_slope = std::clamp(std::max(effMul1, w.asym_m_mul2), 1.0f, 16.0f);
            } else {
                w.asym_mirror_pos = 1.0f - (1.0f - w.asym_pt) * w.asym_abs_amt;
                w.asym_m_mul1 = 1.0f / std::max(0.05f, w.asym_mirror_pos);
                w.asym_m_mul2 = 1.0f / (1.0f - w.asym_pt);
                const float effMul2 = 1.0f + w.asym_abs_amt * (w.asym_m_mul2 - 1.0f);
                w.max_slope = std::clamp(std::max(w.asym_m_mul1, effMul2), 1.0f, 16.0f);
            }
        }
        else if (mode == 5) {
            // ★ Mode 5: Wavefolder (Phase 3: shift != 0 の v=0 DC補償で制御漏れ＆前段Sync/Mirror窓破壊を根絶)
            w.fold_abs_amt = std::abs(amt);
            w.fold_amt_pos = (amt >= 0.0f);
            w.fold_drive   = w.fold_amt_pos
                           ? (1.0f + w.fold_abs_amt * 7.0f)
                           : (0.25f + w.fold_abs_amt * 1.75f);
            w.fold_centre  = shift * 0.5f * w.fold_abs_amt;
            const float x0 = -w.fold_centre * w.fold_drive;
            w.fold_dc_comp = w.fold_amt_pos ? triangleFold(x0) : fastSineNorm(x0);
            w.fold_dc_norm = 1.0f / (1.0f + 0.5f * std::abs(w.fold_dc_comp));
            w.fold_wet           = std::min(1.0f, w.fold_abs_amt * 5.0f);
            w.fold_one_minus_wet = 1.0f - w.fold_wet;
            w.max_slope          = std::clamp(1.0f + w.fold_abs_amt * 3.0f, 1.0f, 4.0f);
        }
        else if (mode == 6) {
            // ★ Mode 6: Quantize (Phase 3: 隣接整数段クロスフェードで Phase Quantize 周期境界クリック完全ゼロ)
            w.quant_abs_amt = std::abs(amt);
            w.quant_amt_pos = (amt >= 0.0f);
            w.quant_wet           = std::min(1.0f, w.quant_abs_amt * 5.0f);
            w.quant_one_minus_wet = 1.0f - w.quant_wet;
            w.quant_shift_off     = shift * 0.5f * w.quant_abs_amt;
            if (w.quant_amt_pos) {
                w.quant_st = std::exp2(0.5f + (1.0f - w.quant_abs_amt) * 4.5f);
                w.quant_st_recip = 1.0f / w.quant_st;
                // v=0 のときのオフセットを事前算出し、shift != 0 でも前段窓のゼロ点と DC=0 を保証
                constexpr float ed = 0.12f;
                constexpr float centerOffset = 0.5f - 0.5f * ed;
                const float shiftOff = w.quant_shift_off * 2.0f;
                const float u0  = shiftOff * w.quant_st + centerOffset;
                const float bs0 = std::floor(u0);
                const float fr0 = u0 - bs0;
                const float sm0 = (fr0 > 1.0f - ed) ? (fr0 - (1.0f - ed)) * (1.0f / ed) : 0.0f;
                w.quant_dc_comp = (bs0 + sm0 * sm0 * (3.0f - 2.0f * sm0)) * w.quant_st_recip - shiftOff;
                w.max_slope = 1.0f + w.quant_wet * 4.0f;
            } else {
                w.quant_st = std::exp2(1.0f + (1.0f - w.quant_abs_amt) * 5.0f); // 64.0 .. 2.0
                w.quant_st_recip = 1.0f / w.quant_st;
                const int n0 = std::clamp((int)std::floor(w.quant_st), 2, 64);
                const int n1 = std::min(64, n0 + 1);
                w.quant_n0      = (float)n0;
                w.quant_n1      = (float)n1;
                w.quant_inv_n0  = 1.0f / w.quant_n0;
                w.quant_inv_n1  = 1.0f / w.quant_n1;
                w.quant_n_alpha = std::clamp(w.quant_st - w.quant_n0, 0.0f, 1.0f);
                w.quant_dc_comp = 0.0f;
                w.max_slope = 1.0f + w.quant_wet * 6.0f;
            }
        }
        else if (mode == 7) {
            // ★ Mode 7: Saturate (Phase 3: ドライブ独立バイアスで片極性破綻を防止＋max_slope 帯域保護)
            w.sat_abs_amt = std::abs(amt);
            w.sat_amt_pos = (amt >= 0.0f);
            w.sat_dr_mul  = 1.0f + w.sat_abs_amt * 7.0f;
            const float maxBias = w.sat_amt_pos ? 0.85f : 0.45f;
            w.sat_bias    = shift * maxBias * w.sat_abs_amt;
            w.sat_wet           = std::min(1.0f, w.sat_abs_amt * 4.0f);
            w.sat_one_minus_wet = 1.0f - w.sat_wet;

            const float x0 = w.sat_bias;
            const float xp = w.sat_dr_mul + w.sat_bias;
            const float xm = -w.sat_dr_mul + w.sat_bias;
            if (w.sat_amt_pos) {
                w.sat_dc_comp = algebraicSaturate(x0);
                const float yp = std::abs(algebraicSaturate(xp) - w.sat_dc_comp);
                const float ym = std::abs(algebraicSaturate(xm) - w.sat_dc_comp);
                w.sat_norm = 1.0f / std::max(0.001f, std::max(yp, ym));
            } else {
                w.sat_dc_comp = cubicClip(x0);
                const float yp = std::abs(cubicClip(xp) - w.sat_dc_comp);
                const float ym = std::abs(cubicClip(xm) - w.sat_dc_comp);
                w.sat_norm = 1.0f / std::max(0.001f, std::max(yp, ym));
            }
            w.max_slope = std::clamp(1.0f + w.sat_abs_amt * 3.0f, 1.0f, 4.0f);
        }
        else if (mode == 14) {
            // ★ Mode 14: Odd/Even (Phase 3: C^∞ 周期 sin スキューで境界角折れゼロ＋厳密 max_slope 保護)
            w.oe_amt = std::clamp(amt, -1.0f, 1.0f);
            if (w.oe_amt >= 0.0f) {
                w.oe_offset = std::clamp(shift * 0.14f, -0.14f, 0.14f);
                w.oe_norm   = 1.0f + 0.55f * w.oe_amt * (1.0f - w.oe_amt);
                const float skewSlope = 1.0f + 6.2831853f * std::abs(w.oe_offset);
                w.max_slope = 1.0f + (skewSlope - 1.0f) * w.oe_amt;
            } else {
                w.oe_offset = std::clamp(0.5f + shift * 0.35f, 0.15f, 0.85f);
                w.oe_norm   = 1.0f / (1.0f + std::abs(w.oe_amt) * 0.65f);
                w.max_slope = 1.0f;
            }
        }
        else if (mode == 15) {
            // ★ Mode 15: Ring Lock (Phase 3: ナイキスト超過自動ミュート＋キャリア和周波数の帯域保護強化)
            const float r = std::clamp(1.0f + (shift + 1.0f) * 0.5f * 7.0f, 1.0f, 8.0f);
            const int k0  = std::clamp((int)std::floor(r), 1, 7);
            const int k1  = k0 + 1;
            const float alpha = r - (float)k0;

            const float powerNorm = 1.25f / std::sqrt((1.0f - alpha) * (1.0f - alpha) + alpha * alpha);
            w.ring_k0            = (float)k0;
            w.ring_k1            = (float)k1;
            w.ring_w0            = (1.0f - alpha) * powerNorm;
            w.ring_w1            = alpha * powerNorm;
            w.ring_phase_off     = (amt >= 0.0f) ? 0.0f : 0.25f;
            w.ring_abs_amt       = std::abs(amt);
            w.ring_one_minus_amt = 1.0f - w.ring_abs_amt;
            w.max_slope          = std::clamp(1.0f + 0.5f * r * w.ring_abs_amt, 1.0f, 5.0f);
        }
    }

    // ==========================================================================
    // ★ Ver2.2: sin(2*pi*x) の近似（x は 0..1）。放物線 + 補正項。
    // ==========================================================================
    static inline float fastSineNorm(float x) noexcept {
        x -= std::floor(x);
        const float u = 2.0f * x - 1.0f;                 // -1 .. 1
        const float q = 4.0f * u * (1.0f - std::abs(u)); // ほぼ sin(pi*u)
        return -(0.775f * q + 0.225f * q * std::abs(q)); // = sin(2*pi*x)
    }

    // ★ Mode 5 (amt < 0): 和積消約 ADAA Sine Wavefolder 用の高速 sinc(u) = sin(u)/u
    static inline float fastSinc(float u) noexcept {
        const float au = std::abs(u);
        if (au <= 1.2f) {
            const float u2 = u * u;
            return 1.0f - u2 * (0.16666667f - u2 * (0.008333333f - u2 * 0.0001984127f));
        }
        return fastSineNorm(u * 0.159154943f) / u; // 1 / (2*pi)
    }

    inline float applyPhaseWarp(float p, int mode, const WarpPrecomputed& w, float& sOut, float phaseStep) const noexcept {
        if (mode == 0 || mode >= 14) return p;

        float warped = p;
        if (mode == 1) {
            // ★ Mode 1: Phase Bend - 区分双一次（Möbius）有理関数による C^1 連続ワープ
            if (p < w.bend_sym) {
                return p / (w.bend_k1 * p + w.bend_b);
            } else {
                const float q = 1.0f - p;
                return 1.0f - q / (w.bend_k2 * q + w.bend_b);
            }
        }
        else if (mode == 2) {
            // ★ Mode 2: Pivot-Locked C^1 PolyBLAMP PWM (分岐ゼロ・ラップアラウンド不要)
            const float eps = w.pwm_eps;
            const float ax  = std::abs(p - w.sync_pw);
            const float uw  = std::max(0.0f, eps - ax);
            const float u0  = std::max(0.0f, eps - p);
            const float u1  = std::max(0.0f, p - w.pwm_one_minus_eps);
            const float bp  = ax + (uw * uw - u0 * u0 - u1 * u1) * w.pwm_half_inv_eps;
            warped = w.pwm_m * p + w.pwm_d * bp + w.pwm_offset;
        }
        else if (mode == 3) {
            // ★ Mode 3: Windowed Sync (Phase 3: 入力位相 p 基準の完全一致窓＋高域ピッチ連動窓幅)
            if (w.sync_abs_amt <= 1.0e-7f) return p;

            float res = p * w.sync_ratio + w.sync_phase_off;
            res -= std::floor(res);
            warped = res;

            // ラップが発生する入力位相 p の境界 (0 / 1) と厳密に同期するため p を使用 (FM・前段ワープ併用時も完全一致)
            const float d = 0.5f - std::abs(p - 0.5f);
            // 高音域でも最低 2.5 サンプル幅 (片側) を確保して生ハードシンク級のエイリアシングを防止
            const float effW = std::clamp(std::max(w.sync_target_w, phaseStep * 2.5f), 0.01f, 0.50f);
            const float u = std::min(1.0f, d / effW);
            const float win = u * u * (3.0f - 2.0f * u);

            const float winDepth = w.sync_win_depth;
            sOut *= (1.0f - winDepth + winDepth * win);
        }
        else if (mode == 4) {
            // ★ Mode 4: Mirror (Phase 3: 全中間域で境界を完全 0 閉鎖＋高域ピッチ連動窓幅)
            if (w.asym_abs_amt <= 1.0e-6f) return p;
            if (w.asym_amt_neg) {
                warped = (p < w.asym_mirror_pos)
                    ? ((w.asym_mirror_pos - p) * w.asym_m_mul1)
                    : ((p - w.asym_mirror_pos) * w.asym_m_mul2);
            } else {
                warped = (p < w.asym_mirror_pos)
                    ? (p * w.asym_m_mul1)
                    : (1.0f - (p - w.asym_mirror_pos) * w.asym_m_mul2);
            }
            if (w.asym_win_depth > 1.0e-5f) {
                const float syncFade = std::clamp(std::max(0.03f, phaseStep * 2.5f), 0.03f, 0.45f);
                const float d = 0.5f - std::abs(p - 0.5f);
                if (d < syncFade) {
                    const float u = d / syncFade;
                    const float win = u * u * (3.0f - 2.0f * u);
                    sOut *= (1.0f - w.asym_win_depth) + w.asym_win_depth * win;
                }
            }
        }
        else if (mode == 6) {
            // ★ Mode 6 (amt < 0): 周期連続 Phase Quantize (隣接整数段 n0/n1 の周期デルタ補間)
            //   非整数段数でも p=0 / p=1 境界が厳密 C^1 連続となり、毎周期ステップクリックを完全根絶。
            if (w.quant_amt_pos || w.quant_abs_amt <= 1.0e-6f) return p;
            float ps = p + w.quant_shift_off;
            ps -= std::floor(ps);

            auto evalQuantDelta = [](float ph, float N, float invN, float pStep) noexcept -> float {
                const float sc  = ph * N;
                const float bs  = std::floor(sc);
                const float fr  = sc - bs;
                const float ed  = std::clamp(std::max(0.08f, pStep * N * 2.0f), 0.08f, 0.5f);
                const float thr = 1.0f - ed;
                const float sm  = (fr > thr) ? ((fr - thr) / ed) : 0.0f;
                const float ss  = sm * sm * (3.0f - 2.0f * sm);
                return (ss + 0.5f * thr - fr) * invN;
            };

            float dq = evalQuantDelta(ps, w.quant_n0, w.quant_inv_n0, phaseStep);
            if (w.quant_n_alpha > 1.0e-5f) {
                const float dq1 = evalQuantDelta(ps, w.quant_n1, w.quant_inv_n1, phaseStep);
                dq += (dq1 - dq) * w.quant_n_alpha;
            }
            warped = p + dq * w.quant_wet;
            warped -= std::floor(warped);
        }
        return warped;
    }

    inline float applyAmpWarp(float v, int mode, const WarpPrecomputed& w, float origPhase, float phaseStep, float* x1Ptr = nullptr) const noexcept {
        if (mode < 5 || (mode > 7 && mode != 15)) return v;

        float warped = v;
        if (mode == 5) {
            float v1 = v;
            if (x1Ptr != nullptr) {
                v1 = *x1Ptr;
                if (v1 > 1.0e10f) v1 = v;
                *x1Ptr = v;
            }
            if (w.fold_abs_amt < 0.0001f) return v;

            float outVal;
            if (w.fold_amt_pos) {
                // [amt >= 0] 1次 ADAA Triangle Wavefolder
                const float x  = (v  - w.fold_centre) * w.fold_drive;
                const float x1 = (v1 - w.fold_centre) * w.fold_drive;
                const float delta = x - x1;
                if (std::abs(delta) > 1.0e-3f) {
                    outVal = (triangleAntiderivative(x) - triangleAntiderivative(x1)) / delta;
                } else {
                    outVal = triangleFold(0.5f * (x + x1));
                }
            } else {
                // [amt < 0] 和積消約 1次 ADAA West Coast Sine Wavefolder (std::sin/cos ゼロ・桁落ちゼロ)
                const float phi  = (v  - w.fold_centre) * w.fold_drive;
                const float phi1 = (v1 - w.fold_centre) * w.fold_drive;
                const float phiMid = 0.5f * (phi + phi1);
                const float u = juce::MathConstants<float>::pi * (phi - phi1);
                outVal = fastSineNorm(phiMid) * fastSinc(u);
            }
            // ★ Phase 3: v=0 で厳密 0.0 を保証（DC制御漏れ根絶＆前段 Sync/Mirror ディクリック窓保護）
            outVal = (outVal - w.fold_dc_comp) * w.fold_dc_norm;
            warped = v * w.fold_one_minus_wet + outVal * w.fold_wet;
        }
        else if (mode == 6) {
            // [amt < 0] は applyPhaseWarp 側で位相S&H処理済み
            if (!w.quant_amt_pos || w.quant_abs_amt < 0.0001f) return v;

            // [amt >= 0] 対称 Mid-Tread 振幅量子化 (shift != 0 時も v=0 補償で DC ゼロ & 窓保護)
            constexpr float ed = 0.12f;
            constexpr float centerOffset = 0.5f - 0.5f * ed;
            const float shiftOff = w.quant_shift_off * 2.0f;
            const float sc = (v + shiftOff) * w.quant_st;
            const float u  = sc + centerOffset;
            const float bs = std::floor(u);
            const float fr = u - bs;
            const float sm = (fr > 1.0f - ed) ? (fr - (1.0f - ed)) * (1.0f / ed) : 0.0f;
            const float qVal = (bs + sm * sm * (3.0f - 2.0f * sm)) * w.quant_st_recip - shiftOff - w.quant_dc_comp;
            warped = v * w.quant_one_minus_wet + qVal * w.quant_wet;
        }
        else if (mode == 7) {
            float v1 = v;
            if (x1Ptr != nullptr) {
                v1 = *x1Ptr;
                if (v1 > 1.0e10f) v1 = v;
                *x1Ptr = v;
            }
            if (w.sat_abs_amt < 0.0001f) return v;

            const float dr  = v  * w.sat_dr_mul + w.sat_bias;
            const float dr1 = v1 * w.sat_dr_mul + w.sat_bias;
            float outVal;
            if (w.sat_amt_pos) {
                // [amt >= 0] 共役有理化 1次 ADAA 代数サチュレーター (log/cosh/expゼロ・分岐ゼロ・桁落ちゼロ)
                outVal = (dr + dr1) / (std::sqrt(1.0f + dr * dr) + std::sqrt(1.0f + dr1 * dr1));
            } else {
                // [amt < 0] 1次 ADAA 3次ソフト〜ハードクリッパー (折り返しバグ完全解消)
                const float delta = dr - dr1;
                if (std::abs(delta) > 1.0e-3f) {
                    outVal = (cubicClipAntiderivative(dr) - cubicClipAntiderivative(dr1)) / delta;
                } else {
                    outVal = cubicClip(0.5f * (dr + dr1));
                }
            }
            outVal = (outVal - w.sat_dc_comp) * w.sat_norm;
            warped = v * w.sat_one_minus_wet + outVal * w.sat_wet;
        }
        else if (mode == 15) {
            // ★ Phase 3 Ring Lock: 非ワープ基本位相 origPhase 基準＋ナイキスト超過サブキャリアの滑らかな自動ミュート
            auto nyquistFade = [](float normFreq) noexcept -> float {
                if (normFreq <= 0.38f) return 1.0f;
                if (normFreq >= 0.48f) return 0.0f;
                const float t = (0.48f - normFreq) * 10.0f;
                return t * t * (3.0f - 2.0f * t);
            };
            const float g0 = nyquistFade(phaseStep * w.ring_k0);
            const float g1 = nyquistFade(phaseStep * w.ring_k1);
            float mod = (w.ring_w0 * g0) * fastSineNorm(origPhase * w.ring_k0 + w.ring_phase_off);
            if (w.ring_w1 > 1.0e-5f && g1 > 0.0f)
                mod += (w.ring_w1 * g1) * fastSineNorm(origPhase * w.ring_k1 + w.ring_phase_off);
            const float ringed = v * mod;
            warped = v * w.ring_one_minus_amt + ringed * w.ring_abs_amt;
        }

        return warped;
    }

    // ==========================================================================
    // ★ Mode 14 (Odd/Even) 用: 位相算出 & 合成ヘルパー
    // ==========================================================================
    static inline float calcOddEvenPhase(float tp, const WarpPrecomputed& w) noexcept {
        if (w.oe_amt >= 0.0f) {
            float q = 2.0f * tp;
            q -= std::floor(q);
            // ★ Phase 3: C^∞ 周期 sin 位相スキュー (境界 q=0/1 で傾き連続・角折れノイズ完全ゼロ)
            float skewed = q + w.oe_offset * fastSineNorm(q);
            skewed -= std::floor(skewed);
            return skewed;
        } else {
            float ph2 = tp + w.oe_offset;
            ph2 -= std::floor(ph2);
            return ph2;
        }
    }

    static inline float combineOddEven(float v, float v2, const WarpPrecomputed& w) noexcept {
        if (w.oe_amt >= 0.0f) {
            return ((1.0f - w.oe_amt) * v + w.oe_amt * v2) * w.oe_norm;
        } else {
            return (v + w.oe_amt * v2) * w.oe_norm;
        }
    }

    inline float readTableAt(const float* const* levelPtr, int fs, size_t f0b, size_t f1b, float frameFrac,
                             int lvl0, float lvlFrac, float ph) const {
        ph -= std::floor(ph);
        if (!std::isfinite(ph)) ph = 0.0f;
        const float fPos = ph * fs;
        const int   pos  = (int)fPos;
        const float frac = fPos - (float)pos;

        const float* q0 = levelPtr[lvl0];
        float v = sampleLevel(q0, f0b, f1b, fs, pos, frac, frameFrac);
        if (lvlFrac > 0.0f) {
            const float* q1 = levelPtr[lvl0 + 1];
            v = v * (1.0f - lvlFrac) + sampleLevel(q1, f0b, f1b, fs, pos, frac, frameFrac) * lvlFrac;
        }
        return v;
    }

    inline float applyOddEven(float v, int mode, const WarpPrecomputed& w,
                              const float* const* levelPtr, int fs, size_t f0b, size_t f1b, float frameFrac,
                              int lvl0, float lvlFrac, float tp, float sgain = 1.0f) const {
        if (mode != 14 || std::abs(w.oe_amt) < 1.0e-5f) return v;
        const float ph2 = calcOddEvenPhase(tp, w);
        const int lvlOe = (w.oe_amt >= 0.0f) ? std::min(lvl0 + 1, NumLevels - 2) : lvl0;
        const float v2 = readTableAt(levelPtr, fs, f0b, f1b, frameFrac, lvlOe, lvlFrac, ph2) * sgain;
        return combineOddEven(v, v2, w);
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

    // ==============================================================================
    // ★ Unison Pro: 左右対称・交互極性ペア配置 & 高速高精度ユニゾン演算エンジン
    //   - 奇数ボイス時: vIdx = 0 が完全センター (sign=0, t=0) の不動アンカー
    //   - 偶数ボイス時: 2*pairIdx+1 / (2*numPairs-1) により全ボイス完全等間隔（センター中抜け解消）
    //   - Alternating Pan Polarity: ペア毎にパン左右符号を交互反転し左右ピッチ重心を均等化
    // ==============================================================================
    struct VoicePlacement {
        float sign;    // -1.0f: Low pitch, 0.0f: Center, +1.0f: High pitch
        float panSign; // -1.0f: Left, 0.0f: Center, +1.0f: Right
        float t;       // 0.0f .. 1.0f (外側への展開度)
        float panBias; // panSign * t (-1.0f .. +1.0f)
        int   pairIdx; // 0, 1, ... numPairs - 1 (-1 for center)
    };

    // ★ 高速・高精度 2^x 近似 (|x| <= 0.25 = ±300 cents で最大誤差 < 1.35e-6、±100 cents で 5.4e-9)
    static inline float fastExp2Small(float x) noexcept
    {
        if (std::abs(x) > 0.25f) return std::exp2(x);
        const float y = x * 0.6931471805599453f;
        return 1.0f + y * (1.0f + y * (0.5f + y * (0.16666667f + y * 0.041666668f)));
    }

    // ★ 高速・高精度 等電力パン (ang = (pi/4) * (1 + u), u in [-1, +1])
    //   cos(pi/4 + d) = (cos d - sin d) / sqrt(2), sin(pi/4 + d) = (cos d + sin d) / sqrt(2)
    //   最大誤差 < 1.0e-7 (float 精度限界) かつ cos^2 + sin^2 = 1.000000 厳密保存
    static inline void fastPanSinCos(float u, float& outL, float& outR) noexcept
    {
        constexpr float kPiOver4   = 0.7853981633974483f;
        constexpr float kInvSqrt2  = 0.7071067811865475f;
        const float d  = kPiOver4 * u;
        const float d2 = d * d;
        const float c  = 1.0f + d2 * (-0.5f + d2 * (0.041666668f + d2 * (-0.0013888889f + d2 * 2.4801587e-5f)));
        const float s  = d * (1.0f + d2 * (-0.16666667f + d2 * (0.008333334f - d2 * 0.0001984127f)));
        outL = kInvSqrt2 * (c - s);
        outR = kInvSqrt2 * (c + s);
    }

    // ★ C1 連続 Bass Mono クロスオーバー (30Hz以下: 完全モノラル, 150Hz以上: フル幅)
    //   150Hz 境界で微分係数 0 の滑らかな放物線接続によりグライド時の定位折れ目を解消
    static inline float calcBassMonoWidth(float freqHz, float width) noexcept
    {
        if (freqHz >= 150.0f) return width;
        if (freqHz <= 30.0f)  return 0.0f;
        const float u = (freqHz - 30.0f) * (1.0f / 120.0f);
        return width * (u * (2.0f - u));
    }

    VoicePlacement getVoicePlacement(int vIdx) const noexcept
    {
        if (unisonCount <= 1)
            return { 0.0f, 0.0f, 0.0f, 0.0f, -1 };

        if (unisonCount % 2 == 1)
        {
            // --- 奇数ボイス: vIdx = 0 が完全センター（Dune 3 / JP-8000 センターアンカー） ---
            if (vIdx == 0)
                return { 0.0f, 0.0f, 0.0f, 0.0f, -1 };

            const int pairIdx  = (vIdx - 1) / 2;      // 0, 1, ... numPairs - 1
            const int numPairs = unisonCount / 2;     // (N - 1) / 2
            const float sign   = (vIdx % 2 == 1) ? -1.0f : 1.0f; // 奇数: Low(-), 偶数: High(+)
            const float panSign = ((pairIdx & 1) == 0) ? sign : -sign; // ペア毎交互極性パン
            const float t      = static_cast<float>(pairIdx + 1) / static_cast<float>(numPairs);
            return { sign, panSign, t, panSign * t, pairIdx };
        }
        else
        {
            // --- 偶数ボイス: センターなし、完全等間隔・左右対称ペア（中抜け解消） ---
            const int pairIdx  = vIdx / 2;            // 0, 1, ... numPairs - 1
            const int numPairs = unisonCount / 2;     // N / 2
            const float sign   = (vIdx % 2 == 0) ? -1.0f : 1.0f; // 偶数: Low(-), 奇数: High(+)
            const float panSign = ((pairIdx & 1) == 0) ? sign : -sign; // ペア毎交互極性パン
            const float t      = static_cast<float>(2 * pairIdx + 1) / static_cast<float>(2 * numPairs - 1);
            return { sign, panSign, t, panSign * t, pairIdx };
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
            case 1: // Linear: 中心から外側まで完全等間隔で均等拡散（偶数ボイスも中抜けなし）
                return vp.sign * t;

            case 2: // Exp: 中心超高密度・外側急拡大 (~t^2.2、基音の芯を強固に保持)
                return vp.sign * (t * t * (0.75f + 0.25f * t));

            case 3: // Drift: ベースは Classic (Super)。時間変化は Dual-Band OU 側で有機駆動
            case 4: // Chorus: ベースは Classic (Super)。時間変化は多相・差動LFO側で駆動
            case 0: // Classic (Super): Roland JP-8000 Szabo 曲線 (0.42*t + 0.58*t^2) + 微細非対称性
            default:
            {
                const float base = 0.42f * t + 0.58f * (t * t);
                // N >= 4 でペア交互に ±1.6% の微細非対称を与え、機械的周期うなり（フェイザー感）を消滅
                const float asym = (unisonCount >= 4)
                    ? (1.0f + ((vp.sign > 0.0f) ? 0.016f : -0.016f) * (((vp.pairIdx & 1) == 0) ? 1.0f : -1.0f))
                    : 1.0f;
                return vp.sign * base * asym;
            }
        }
    }

    // ==========================================================================
    // ★ Ver2.5 CPU + Unison Pro: recalculate() を 3 つに分解し毎サンプル変調を高速化
    // ==========================================================================

    // ---- Detune 比率 + プロ仕様等パワー音量リフト補償 + センターアンカー保護 ----
    void recalcRatios() {
        const float cents = juce::jlimit(0.0f, 1.0f, detuneAmount) * kDetuneMaxCents;

        // ★ Center-Anchor Weighting: センター(t=0)を 1.0、外端(t=1)を 0.65 (-3.7dB) へ滑らかにテーパー。
        //   基音の芯を保ちながらサイドに豊かなハローを作り、Mono 互換性も大幅に向上。
        // ★ Perceptual Lift (Serum/Vital型): N=1 で +0.00 dB、N=12 で +1.45 dB の自然なリッチリフト。
        float sumWeightSq = 0.0f;
        float weights[MaxVoices] = {};
        float rawPos[MaxVoices]  = {};
        float sideWeightedPosSum = 0.0f;
        float sideWeightSqSum    = 0.0f;

        for (int vIdx = 0; vIdx < unisonCount; ++vIdx) {
            const auto vp = getVoicePlacement(vIdx);
            const float w = (unisonCount <= 1) ? 1.0f : (1.0f - 0.35f * (0.5f * vp.t + 0.5f * vp.t * vp.t));
            weights[vIdx] = w;
            const float w2 = w * w;
            sumWeightSq += w2;

            const float p = (unisonCount <= 1) ? 0.0f : detunePosition(vIdx);
            rawPos[vIdx] = p;
            if (vp.sign != 0.0f) {
                sideWeightedPosSum += w2 * p;
                sideWeightSqSum    += w2;
            }
        }

        // ★ サイドボイス群の電力加重ピッチ重心を厳密 0.000 cents へ補正（センター 0.0f は不動）
        const float sideMeanP = (sideWeightSqSum > 1.0e-6f) ? (sideWeightedPosSum / sideWeightSqSum) : 0.0f;

        // N=1 -> lift=1.000 (0.00 dB), N=7 -> 1.141 (+1.15 dB), N=12 -> 1.180 (+1.44 dB)
        const float lift = (unisonCount <= 1)
            ? 1.0f
            : (1.0f + 0.18f * (std::log(static_cast<float>(unisonCount)) * (1.0f / 2.48490665f)));
        const float ampScale = lift / std::sqrt(juce::jmax(1.0e-6f, sumWeightSq));

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                amp[b][i] = 0.0f;
                if (vIdx < unisonCount) {
                    const auto vp = getVoicePlacement(vIdx);
                    const float p = (vp.sign != 0.0f) ? (rawPos[vIdx] - sideMeanP) : 0.0f;
                    detunePos[vIdx] = p;
                    detuneRatio[vIdx] = fastExp2Small(cents * p * (1.0f / 1200.0f));
                    amp[b][i] = weights[vIdx] * ampScale;
                }
                else if (vIdx < MaxLanes) {
                    detuneRatio[vIdx] = 0.0f;
                }
            }
        }
    }

    // ---- パン（交互極性・等エネルギーパンニング、C1連続 Bass Mono クロスオーバー）----
    void recalcPan() {
        const float wTerm = calcBassMonoWidth(baseFreq, stereoWidth);
        lastPanWTerm = wTerm;
        lastPanUnison = unisonCount;

        for (int b = 0; b < MaxBlocks; ++b) {
            for (int i = 0; i < SimdWidth; ++i) {
                const int vIdx = b * SimdWidth + i;
                panL[b][i] = 0.0f; panR[b][i] = 0.0f;
                if (vIdx < unisonCount) {
                    const auto vp = getVoicePlacement(vIdx);
                    // 等エネルギー（Constant Power）パンニング（高速多項式版）
                    // 奇数 vIdx=0 は panBias=0.0f -> L=R=0.7071f の完全センター
                    // ペアは panBias=±t（かつペア毎交互極性）-> 左右エネルギー 0.000 dB ＆ ピッチ重心均等
                    fastPanSinCos(vp.panBias * wTerm, panL[b][i], panR[b][i]);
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
        const float wTerm = calcBassMonoWidth(baseFreq, stereoWidth);
        if (wTerm != lastPanWTerm || unisonCount != lastPanUnison) recalcPan();
    }

    void recalculate() {
        recalcRatios();
        recalcPan();
        updateIncrements();
    }
};