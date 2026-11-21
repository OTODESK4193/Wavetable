#pragma once
#include <JuceHeader.h>
#include "../DSP/WavetableOscillator.h"
#include "../DSP/SpectralMorphProcessor.h"
#include "../DSP/DualFilterEngine.h"
#include "../DSP/SineShaper.h"
#include "AdsrEnvelope.h"
#include "Lfo.h"
#include "Mseg.h"
#include "ScaleQuantizer.h" // ★Ver2.0 (LIFT-X より完全移植)

struct VoiceParams {
    std::atomic<float>* pOscOn = nullptr;
    std::atomic<float>* pWave = nullptr;
    std::atomic<float>* pPos = nullptr;
    std::atomic<float>* pOscLevel = nullptr;
    std::atomic<float>* pOscPitch = nullptr;
    std::atomic<float>* pPDecayAmt = nullptr;
    std::atomic<float>* pPDecayTime = nullptr;
    std::atomic<float>* pFm = nullptr;
    std::atomic<float>* pFmWave = nullptr;
    std::atomic<float>* pMorphAMode = nullptr;
    std::atomic<float>* pMorphAAmt = nullptr;
    std::atomic<float>* pMorphAShift = nullptr;
    std::atomic<float>* pMorphBMode = nullptr;
    std::atomic<float>* pMorphBAmt = nullptr;
    std::atomic<float>* pMorphBShift = nullptr;
    std::atomic<float>* pMorphCMode = nullptr;
    std::atomic<float>* pMorphCAmt = nullptr;
    std::atomic<float>* pMorphCShift = nullptr;
    std::atomic<float>* pUni = nullptr;
    std::atomic<float>* pDetune = nullptr;
    std::atomic<float>* pDetuneMode = nullptr; // ★Ver2.0 (SPECTRA8 由来)
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pDrift = nullptr;
    std::atomic<float>* pSubOn = nullptr;
    std::atomic<float>* pSubWave = nullptr;
    std::atomic<float>* pSubVol = nullptr;
    std::atomic<float>* pSubPitch = nullptr;
    // ★ Ver2.3: ボイス段のルーティング（点灯 = そのバスへ掛ける）
    std::atomic<float>* pDstOsc = nullptr; std::atomic<float>* pDstSub = nullptr; // DIST / SHAPER
    std::atomic<float>* pFltOsc = nullptr; std::atomic<float>* pFltSub = nullptr; // FILTER A/B
    std::atomic<float>* pMasterPitch = nullptr; // ★①マスターピッチ(半音)
    std::atomic<float>* pPitchBendSt = nullptr; // ★ピッチベンドセミトーン値(リアルタイム)
    std::atomic<float>* pVibDepth = nullptr;    // ★ビブラート深さ(半音)
    std::atomic<float>* pModWheel = nullptr;    // ★Modulationホイール値(リアルタイム)
    std::atomic<float>* pScaleOn = nullptr;     // ★Ver2.0 スケール量子化
    std::atomic<float>* pScaleKey = nullptr;
    std::atomic<float>* pScaleType = nullptr;
    std::atomic<float>* pVelSens = nullptr;      // ★Velocity感度(0=無効, 1=フル)
    std::atomic<float>* pFmRatio = nullptr;      // ★FM比率
    std::atomic<float>* pVelSmooth = nullptr;    // ★Velソース スムーズ
    std::atomic<float>* pVelGateN = nullptr;     // ★Vel>n 閾値(1..127)
    std::atomic<float>* pVelGateSmooth = nullptr;// ★Vel>n スムーズ
    std::atomic<float>* pTrigRanSmooth = nullptr;// ★Trig.Ran スムーズ

    std::atomic<float>* pFltAType = nullptr;
    std::atomic<float>* pFltACutoff = nullptr;
    std::atomic<float>* pFltAReso = nullptr;
    std::atomic<float>* pFltBType = nullptr;
    std::atomic<float>* pFltBCutoff = nullptr;
    std::atomic<float>* pFltBReso = nullptr;
    std::atomic<float>* pFltAOn = nullptr;      // ★フィルター A バイパス
    std::atomic<float>* pFltBOn = nullptr;      // ★フィルター B バイパス
    std::atomic<float>* pFltAFormant = nullptr; // ★Vowel モーフ (A/E/I/O/U)
    std::atomic<float>* pFltACombMix = nullptr; // ★Comb+ Wet Mix
    std::atomic<float>* pFltASlope = nullptr;   // ★12dB / 24dB
    std::atomic<float>* pFltBFormant = nullptr;
    std::atomic<float>* pFltBCombMix = nullptr;
    std::atomic<float>* pFltBSlope = nullptr;
    std::atomic<float>* pFltRouting = nullptr;
    std::atomic<float>* pFltMix = nullptr;
    std::atomic<float>* pFltAEnvAmt = nullptr;
    std::atomic<float>* pFltBEnvAmt = nullptr;

    std::atomic<float>* pAAtk = nullptr;
    std::atomic<float>* pADec = nullptr;
    std::atomic<float>* pASus = nullptr;
    std::atomic<float>* pARel = nullptr;
    std::atomic<float>* pFAtkA = nullptr;
    std::atomic<float>* pFDecA = nullptr;
    std::atomic<float>* pFSusA = nullptr;
    std::atomic<float>* pFRelA = nullptr;
    std::atomic<float>* pFAtkB = nullptr;
    std::atomic<float>* pFDecB = nullptr;
    std::atomic<float>* pFSusB = nullptr;
    std::atomic<float>* pFRelB = nullptr;

    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pShpAmt = nullptr;
    std::atomic<float>* pShpRate = nullptr;
    std::atomic<float>* pShpBit = nullptr;

    std::array<std::atomic<float>*, 3> pModOn, pModAtk, pModDec, pModSus, pModRel, pModAmt;
    std::array<std::atomic<float>*, 3> pModSpeed; // ★ Ver2.2e
    std::array<std::atomic<float>*, 3> pLfoOn, pLfoWave, pLfoSync, pLfoRate, pLfoBeat, pLfoAmt, pLfoTrig;
    std::array<std::atomic<float>*, 2> pMsegOn, pMsegSync, pMsegRate, pMsegBeat, pMsegAmt, pMsegTrig;
    std::array<std::atomic<float>*, 2> pMsegLoop; // ★ Ver2.2b
    std::array<std::atomic<float>*, 3> pLfoSmooth, pLfoDelay; // ★ Ver2.4
    std::array<std::atomic<float>*, 2> pMsegDelay;            // ★ Ver2.4

    // ★ Ver2.0: 18 レーン + レーン毎の極性
    static constexpr int kNumMatrixSlots = 18;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixSrc;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixDest;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixAmt;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixBip;

    std::atomic<float>* pColorMix = nullptr;
    std::atomic<float>* pGlide = nullptr;
};

class BassSynthVoice
{
public:
    // 変調宛先の総数 (0=None .. 65)
    static constexpr int kNumDests = 66;
    // 変調ソースの総数 (0=None, 1-3=ModEnv, 4-6=LFO, 7-8=MSEG, 9=Vel, 10=Vel>n, 11=Trig.Ran)
    static constexpr int kNumSources = 12;
    // tempEnvBuffer で使用するレーン数
    static constexpr int kNumEnvLanes = 20;

    // ソースが本来バイポーラ(-1..1)かどうか。レーン毎の極性変換に使う。
    static constexpr bool kSrcIsNativelyBipolar[kNumSources] = {
        false,               // 0 None
        false, false, false, // 1-3 Mod Env  (0..1)
        true,  true,  true,  // 4-6 LFO      (-1..1)
        true,  true,         // 7-8 MSEG     (-1..1)
        false, false, false  // 9-11 Vel / Vel>n / Trig.Ran (0..1)
    };

    // ★ 追加: Formulaジェネレーターの Play Preview 用の WT Position 上書き。
    //   pos01 < 0 で解除（通常のノブ/モッドマトリクス制御へ戻る）。
    static void setPreviewPositionOverride(float pos01) noexcept
    {
        previewPosOverride.store(pos01, std::memory_order_relaxed);
    }

    BassSynthVoice() = default;

    void init(const VoiceParams& params) {
        p = params;
    }

    void prepare(double sr, int maxBlockSize) {
        sampleRate = std::max(1.0, sr);
        oscillator.prepare(sampleRate);
        spectralMorph.prepare(sampleRate, maxBlockSize);
        dualFilter.prepare(sampleRate, maxBlockSize);
        subFilter.prepare(sampleRate, maxBlockSize); // ★ Ver2.3
        shaper.prepare(sampleRate);
        subShaper.prepare(sampleRate); // ★ Ver2.2c
        ampEnv.setSampleRate(sampleRate);
        filterEnvA.setSampleRate(sampleRate);
        filterEnvB.setSampleRate(sampleRate);
        for (int i = 0; i < 3; ++i) {
            modEnvs[i].setSampleRate(sampleRate);
            smoothedLfoRates[i].reset(sampleRate, 0.05);
            smoothedLfoAmts[i].reset(sampleRate, 0.01);
        }
        for (int i = 0; i < 3; ++i) lfos[i].setSampleRate(sampleRate);
        for (int i = 0; i < 2; ++i) {
            msegs[i].setSampleRate(sampleRate);
            smoothedMsegRates[i].reset(sampleRate, 0.05);
        }

        // ★ Ver2.5 (H1): オーディオスレッドでのヒープ確保を避けるため、
        //   ホストが宣言したブロックサイズより余裕を持って確保しておく。
        //   （renderNextBlock 内の setSize が走ると、その瞬間にドロップアウトする）
        const int alloc = juce::jmax(64, maxBlockSize) * 2;
        tempEnvBuffer.setSize(24, alloc, true, true, true);
        tempSubBuffer.setSize(2, alloc, true, true, true);
        tempWavetableBuffer.setSize(2, alloc, true, true, true);

        smoothedWtLevel.reset(sampleRate, 0.005);
        smoothedWtPitch.reset(sampleRate, 0.005);
        smoothedPDecayAmt.reset(sampleRate, 0.005);
        smoothedPDecayTime.reset(sampleRate, 0.005);
        smoothedFltACutoff.reset(sampleRate, 0.01);
        smoothedFltAReso.reset(sampleRate, 0.01);
        smoothedFltBCutoff.reset(sampleRate, 0.01);
        smoothedFltBReso.reset(sampleRate, 0.01);
        smoothedFltMix.reset(sampleRate, 0.01);
        // ★ Phase 1: 大バッファ (512/1024 samples) 時も折れ線ジッパーを防ぐようブロック長連動のスムージング時間を確保
        const double wtPosSmoothSec = std::max(0.012, ((double)std::max(64, maxBlockSize) / sampleRate) * 1.15);
        smoothedWtPos.reset(sampleRate, wtPosSmoothSec);
        smoothedFm.reset(sampleRate, 0.01);
        smoothedDrift.reset(sampleRate, 0.01);
        smoothedSubVol.reset(sampleRate, 0.005);
        smoothedMorphAAmt.reset(sampleRate, 0.01);
        smoothedMorphAShift.reset(sampleRate, 0.01);
        smoothedMorphBAmt.reset(sampleRate, 0.01);
        smoothedMorphBShift.reset(sampleRate, 0.01);
        smoothedMorphCAmt.reset(sampleRate, 0.01);
        smoothedMorphCShift.reset(sampleRate, 0.01);
        
        smoothedDrive.reset(sampleRate, 0.01);
        smoothedShpAmt.reset(sampleRate, 0.01);
        smoothedShpRate.reset(sampleRate, 0.01);
        smoothedShpBit.reset(sampleRate, 0.01);

        // ★ Ver2.0: 従来スムージングが無くジッパーノイズの原因になっていたパラメータを追加
        smoothedFltAFormant.reset(sampleRate, 0.01);
        smoothedFltACombMix.reset(sampleRate, 0.01);
        smoothedFltBFormant.reset(sampleRate, 0.01);
        smoothedFltBCombMix.reset(sampleRate, 0.01);
        smoothedFltAEnvAmt.reset(sampleRate, 0.01);
        smoothedFltBEnvAmt.reset(sampleRate, 0.01);
        smoothedColorMix.reset(sampleRate, 0.01);
        smoothedMasterPitch.reset(sampleRate, 0.02);
        smoothedDetune.reset(sampleRate, 0.02);
        smoothedWidth.reset(sampleRate, 0.02);
        smoothedSubPitch.reset(sampleRate, 0.02);
        // ★ Phase 4: PitchBend / ModWheel / FM Ratio / Matrix Amount サンプル単位スムージング
        smoothedPitchBend.reset(sampleRate, 0.008);
        smoothedModWheel.reset(sampleRate, 0.008);
        smoothedFmRatio.reset(sampleRate, 0.008);
        matAmtAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.008)));
        smoothedMatAmt.fill(0.0f);

        // ★ Phase 3: ボイススチール時 3.5ms 指数ディクリックテール係数＆状態初期化
        stealDecayCoef = std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.0035)));
        stealTailL = stealTailR = stealSubTailL = stealSubTailR = 0.0f;
        lastVoiceOutL = lastVoiceOutR = lastSubOutL = lastSubOutR = 0.0f;
        stealTailActive = false;
    }

    // ★ Phase 4: オーバーサンプリング切替時用・ヒープ確保ゼロのサンプルレート更新
    //   prepareToPlay で既に 4x 最大サイズのバッファが確保済みのため、係数とSRのみ安全に再設定する
    void setSampleRateNoAlloc(double sr) noexcept {
        sampleRate = std::max(1000.0, sr);
        oscillator.prepare(sampleRate);
        spectralMorph.setSampleRateNoAlloc(sampleRate);
        dualFilter.setSampleRateNoAlloc(sampleRate);
        subFilter.setSampleRateNoAlloc(sampleRate);
        shaper.setSampleRateNoAlloc(sampleRate);
        subShaper.setSampleRateNoAlloc(sampleRate);
        ampEnv.setSampleRate(sampleRate);
        filterEnvA.setSampleRate(sampleRate);
        filterEnvB.setSampleRate(sampleRate);
        for (int i = 0; i < 3; ++i) {
            modEnvs[i].setSampleRate(sampleRate);
            lfos[i].setSampleRate(sampleRate);
        }
        for (int i = 0; i < 2; ++i) msegs[i].setSampleRate(sampleRate);
        matAmtAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.008)));
        stealDecayCoef = std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.0035)));
    }

    void loadFactoryWavetable(int index) {
        oscillator.loadFactoryWavetable(index);
    }

    void loadCustomWavetable(const juce::File& file) {
        oscillator.loadCustomWavetableFile(file);
    }

    void loadEmbeddedWavetable(const void* data, size_t size) {
        oscillator.loadEmbeddedWavetableData(data, size);
    }

    void loadPreviewWavetable(const juce::File& file) {
        oscillator.loadPreviewWavetableFile(file);
    }

    void setFormulaPreviewActive(bool active) {
        oscillator.setFormulaPreviewActive(active);
    }

    void noteOn(int noteNumber, float velocity, bool isLegato) {
        bool wasActive = isActive;
        currentNoteNumber = noteNumber;
        currentVelocity = velocity;
        // ★ Phase 3: レガート復帰 (noteOff->noteOn(true)) で保持中ノートの Trig.Ran を再抽選しない
        if (!isLegato)
            trigRandomValue = juce::Random::getSystemRandom().nextFloat(); // ★Trig.Ran: 新規トリガー時のみ更新
        isActive = true;
        onTime = ++globalTimeCounter;

        targetFrequency = (float)juce::MidiMessage::getMidiNoteInHertz(noteNumber);
        if (!isLegato) {
            if (wasActive) {
                // ★ Phase 3: ボイススチール／アクティブ再トリガー時のゼロ遅延ディクリック保護
                //   直前出力（既に既存の stealTail を含む総出力値）を 3.5ms 指数減衰テールへ退避し、
                //   新ノート自体は位相0・フィルター0・エンベロープ0から遅延ゼロでクリーンに立ち上げる。
                stealTailL    = lastVoiceOutL;
                stealTailR    = lastVoiceOutR;
                stealSubTailL = lastSubOutL;
                stealSubTailR = lastSubOutR;
                stealTailActive = (std::abs(stealTailL) + std::abs(stealTailR)
                                 + std::abs(stealSubTailL) + std::abs(stealSubTailR)) > 1.0e-6f;
            } else {
                lastVoiceOutL = lastVoiceOutR = lastSubOutL = lastSubOutR = 0.0f;
            }

            currentFrequency = targetFrequency;
            glideFreqStage1 = targetFrequency;
            // ★ Unison Pro: resetPhase() の前に最新の Unison 数 / DetMode / Detune / Width を同期し、
            //   無音中に UNISON 数を変更した直後の1音目で新規レーンが位相0完全同相になるのを防止
            if (p.pUni != nullptr)        oscillator.setUnisonCount((int)p.pUni->load(std::memory_order_relaxed));
            if (p.pDetuneMode != nullptr) oscillator.setDetuneMode((int)p.pDetuneMode->load(std::memory_order_relaxed));
            if (p.pDetune != nullptr)     oscillator.setUnisonDetune(p.pDetune->load(std::memory_order_relaxed));
            if (p.pWidth != nullptr)      oscillator.setStereoWidth(p.pWidth->load(std::memory_order_relaxed));
            oscillator.resetPhase(false);
            vibPhase = 0.0f;
            spectralMorph.reset();
            dualFilter.reset();
            subFilter.reset();
            shaper.reset();
            subShaper.reset();
            spLatchA = spLatchB = spLatchC = false;
            lastDestMods.fill(0.0f);

            // 新規ノートオン時はベロシティゲインをアタック開始値に即座に設定
            currentVelGain_ = 1.0f - p.pVelSens->load(std::memory_order_relaxed) * (1.0f - currentVelocity);
            oscillator.triggerPitchDecay();

            // 新規ノートオン時はパラメータのスムージングを現在のターゲット値に瞬時ジャンプさせ、アタックの遅れを防ぐ
            smoothedWtLevel.setCurrentAndTargetValue(p.pOscLevel->load(std::memory_order_relaxed));
            smoothedWtPitch.setCurrentAndTargetValue(p.pOscPitch->load(std::memory_order_relaxed));
            smoothedPDecayAmt.setCurrentAndTargetValue(p.pPDecayAmt->load(std::memory_order_relaxed));
            smoothedPDecayTime.setCurrentAndTargetValue(p.pPDecayTime->load(std::memory_order_relaxed));
            smoothedFltACutoff.setCurrentAndTargetValue(p.pFltACutoff->load(std::memory_order_relaxed));
            smoothedFltAReso.setCurrentAndTargetValue(p.pFltAReso->load(std::memory_order_relaxed));
            smoothedFltBCutoff.setCurrentAndTargetValue(p.pFltBCutoff->load(std::memory_order_relaxed));
            smoothedFltBReso.setCurrentAndTargetValue(p.pFltBReso->load(std::memory_order_relaxed));
            smoothedFltMix.setCurrentAndTargetValue(p.pFltMix->load(std::memory_order_relaxed));
            smoothedWtPos.setCurrentAndTargetValue(p.pPos->load(std::memory_order_relaxed));
            smoothedFm.setCurrentAndTargetValue(p.pFm->load(std::memory_order_relaxed));
            smoothedDrift.setCurrentAndTargetValue(p.pDrift->load(std::memory_order_relaxed));
            smoothedSubVol.setCurrentAndTargetValue(p.pSubVol->load(std::memory_order_relaxed));
            smoothedMorphAAmt.setCurrentAndTargetValue(p.pMorphAAmt->load(std::memory_order_relaxed));
            smoothedMorphAShift.setCurrentAndTargetValue(p.pMorphAShift->load(std::memory_order_relaxed));
            smoothedMorphBAmt.setCurrentAndTargetValue(p.pMorphBAmt->load(std::memory_order_relaxed));
            smoothedMorphBShift.setCurrentAndTargetValue(p.pMorphBShift->load(std::memory_order_relaxed));
            smoothedMorphCAmt.setCurrentAndTargetValue(p.pMorphCAmt->load(std::memory_order_relaxed));
            smoothedMorphCShift.setCurrentAndTargetValue(p.pMorphCShift->load(std::memory_order_relaxed));
            smoothedDrive.setCurrentAndTargetValue(p.pDrive->load(std::memory_order_relaxed));
            smoothedShpAmt.setCurrentAndTargetValue(p.pShpAmt->load(std::memory_order_relaxed));
            smoothedShpRate.setCurrentAndTargetValue(p.pShpRate->load(std::memory_order_relaxed));
            smoothedShpBit.setCurrentAndTargetValue(p.pShpBit->load(std::memory_order_relaxed));
            smoothedFltAFormant.setCurrentAndTargetValue(p.pFltAFormant->load(std::memory_order_relaxed));
            smoothedFltACombMix.setCurrentAndTargetValue(p.pFltACombMix->load(std::memory_order_relaxed));
            smoothedFltBFormant.setCurrentAndTargetValue(p.pFltBFormant->load(std::memory_order_relaxed));
            smoothedFltBCombMix.setCurrentAndTargetValue(p.pFltBCombMix->load(std::memory_order_relaxed));
            smoothedFltAEnvAmt.setCurrentAndTargetValue(p.pFltAEnvAmt->load(std::memory_order_relaxed));
            smoothedFltBEnvAmt.setCurrentAndTargetValue(p.pFltBEnvAmt->load(std::memory_order_relaxed));
            smoothedColorMix.setCurrentAndTargetValue(p.pColorMix->load(std::memory_order_relaxed));
            smoothedMasterPitch.setCurrentAndTargetValue(p.pMasterPitch->load(std::memory_order_relaxed));
            smoothedDetune.setCurrentAndTargetValue(p.pDetune->load(std::memory_order_relaxed));
            smoothedWidth.setCurrentAndTargetValue(p.pWidth->load(std::memory_order_relaxed));
            smoothedSubPitch.setCurrentAndTargetValue(p.pSubPitch->load(std::memory_order_relaxed));
            smoothedPitchBend.setCurrentAndTargetValue(p.pPitchBendSt ? p.pPitchBendSt->load(std::memory_order_relaxed) : 0.0f);
            smoothedModWheel.setCurrentAndTargetValue(p.pModWheel ? p.pModWheel->load(std::memory_order_relaxed) : 0.0f);
            smoothedFmRatio.setCurrentAndTargetValue(p.pFmRatio ? p.pFmRatio->load(std::memory_order_relaxed) : 1.0f);
            for (int s = 0; s < VoiceParams::kNumMatrixSlots; ++s) {
                smoothedMatAmt[(size_t)s] = p.pMatrixAmt[(size_t)s]->load(std::memory_order_relaxed);
            }
            for (int i = 0; i < 3; ++i) {
                smoothedLfoRates[i].setCurrentAndTargetValue(p.pLfoRate[i]->load(std::memory_order_relaxed));
                smoothedLfoAmts[i].setCurrentAndTargetValue(p.pLfoAmt[i]->load(std::memory_order_relaxed));
            }
            for (int i = 0; i < 2; ++i) {
                smoothedMsegRates[i].setCurrentAndTargetValue(p.pMsegRate[i]->load(std::memory_order_relaxed));
            }

            ampEnv.resetAndNoteOn();
            filterEnvA.resetAndNoteOn();
            filterEnvB.resetAndNoteOn();
            for (auto& env : modEnvs) env.resetAndNoteOn();
        } else {
            ampEnv.noteOn(true);
            filterEnvA.noteOn(true);
            filterEnvB.noteOn(true);
            for (auto& env : modEnvs) env.noteOn(true);
        }

        // ★ Ver2.2: Free モードのときはグローバル・クロックへ位相を合わせる。
        //   これでノート非再生中も位相が進み、全ボイスの位相が揃う。
        for (int i = 0; i < 3; ++i)
            lfos[(size_t)i].noteOn(isLegato, globalLfos != nullptr ? &globalLfos[i] : nullptr);
        for (int i = 0; i < 2; ++i)
            msegs[(size_t)i].noteOn(isLegato, globalMsegs != nullptr ? &globalMsegs[i] : nullptr);

        // ★ Ver2.2: 変調ソースの一次ローパス (tau 3ms) の状態を初期化させる。
        //   従来はここをリセットしていなかったため、ボイスを使い回すと
        //   前のノートの最終値から新しい値へ約 9ms かけて滑り込んでいた。
        //   「LFO が 0 に戻ったのに、そこから動き出すまでラグがある」
        //   「トリガー毎に現在値がワープする」の直接の原因。
        //   実測: sine を +0.9 の位置から Retrig すると初期誤差 0.894、
        //         誤差 0.01 未満になるまで 8.9ms。
        if (!isLegato) seedModStates = true;
    }

    // ★ Ver2.2: グローバル（ノート非依存）の LFO / MSEG クロックへの参照。
    //   PluginProcessor が所有し、prepareToPlay で一度だけ渡される。
    void setGlobalModClocks(const Lfo* lfo3, const Mseg* mseg2) noexcept {
        globalLfos = lfo3;
        globalMsegs = mseg2;
    }

    void noteOff(bool isLegato) {
        juce::ignoreUnused(isLegato);
        ampEnv.noteOff();
        filterEnvA.noteOff();
        filterEnvB.noteOff();
        for (auto& env : modEnvs) env.noteOff();
    }

    // ★ Panic / 全音即時停止・DSP内部状態完全クリア (オーディオスレッド専用・RT安全)
    void panicReset() noexcept {
        isActive = false;
        currentNoteNumber = -1;
        currentVelocity = 0.0f;

        stealTailL = 0.0f; stealTailR = 0.0f;
        stealSubTailL = 0.0f; stealSubTailR = 0.0f;
        lastVoiceOutL = 0.0f; lastVoiceOutR = 0.0f;
        lastSubOutL = 0.0f; lastSubOutR = 0.0f;
        stealTailActive = false;

        ampEnv.reset();
        filterEnvA.reset();
        filterEnvB.reset();
        for (auto& env : modEnvs) env.reset();

        oscillator.resetPhase(false);
        spectralMorph.reset();
        spLatchA = false; spLatchB = false; spLatchC = false;

        dualFilter.reset();
        subFilter.reset();
        shaper.reset();
        subShaper.reset();

        modSourceStates.fill(0.0f);
        seedModStates = true;
        lastDestMods.fill(0.0f);
        lastFltEnvA = 0.0f;
        lastFltEnvB = 0.0f;
        smoothedMatAmt.fill(0.0f);

        tempEnvBuffer.clear();
        tempSubBuffer.clear();
        tempWavetableBuffer.clear();
    }

    void updateMsegStates(const MsegState& state0, const MsegState& state1) {
        msegs[0].pushNewState(state0);
        msegs[1].pushNewState(state1);
    }

    void setUIParams(float pos, float fmAmt, int fmWave, float fmRatio = 1.0f) {
        oscillator.setWavetablePosition(pos);
        oscillator.setFMAmount(fmAmt);
        oscillator.setFMWaveform(fmWave);
        oscillator.setFMRatio(fmRatio); // ★FM比率(表示)
    }

    // ★ 追加: ノート非再生時に、表示用オシレーターへMorph(位相ワープ系 mode1〜7)を反映させる
    void setUIMorph(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC) {
        oscillator.setMorphA(mA, aA, sA);
        oscillator.setMorphB(mB, aB, sB);
        oscillator.setMorphC(mC, aC, sC);
    }

    float getLastModPos() const { return oscillator.getWavetablePosition(); }
    float getLastModFm() const { return oscillator.getFMAmount(); }
    void setSharedWavetableSlots(std::shared_ptr<WavetableOscillator::WavetableSlot> mainSlot,
                                 std::shared_ptr<WavetableOscillator::WavetableSlot> previewSlot) noexcept {
        oscillator.setSharedWavetableSlots(std::move(mainSlot), std::move(previewSlot));
    }
    std::shared_ptr<WavetableOscillator::WavetableSlot> getMainWavetableSlot() const noexcept { return oscillator.getMainWavetableSlot(); }
    std::shared_ptr<WavetableOscillator::WavetableSlot> getPreviewWavetableSlot() const noexcept { return oscillator.getPreviewWavetableSlot(); }

    void getMorphValues(float& aA, float& sA, float& aB, float& sB, float& aC, float& sC) const {
        aA = oscillator.getMorphAAmount();
        sA = oscillator.getMorphAShift();
        aB = oscillator.getMorphBAmount();
        sB = oscillator.getMorphBShift();
        aC = oscillator.getMorphCAmount();
        sC = oscillator.getMorphCShift();
    }

    bool getIsActive() const { return isActive; }
    bool isReleasing() const noexcept { return ampEnv.isReleasing(); }
    float getAmpEnvValue() const noexcept { return ampEnv.getCurrentValue(); }
    int getNoteNumber() const { return currentNoteNumber; }
    uint32_t getOnTime() const { return onTime; }
    Mseg& getMsegEngine(int index) { return msegs[index]; }

    // ★ Ver2.0: subOutBuffer に分岐出力すると、サブだけ FX チェーンを迂回できる。
    //   （サブにリバーブやディレイを掛けたくない、という一般的な使い方に対応）
    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         juce::AudioBuffer<float>& subOutBuffer, double bpm) {
        if (!isActive) return;

        // ★ Phase 1: ブロック単位でウェーブテーブルの読み取りポインタをロックフリー確保（毎サンプルのオーバーヘッドゼロ）
        auto wtBlockGuard = oscillator.acquireBlockWavetable();

        int numSamples = outputBuffer.getNumSamples();

        float glideTimeMs = p.pGlide->load(std::memory_order_relaxed);
        float glideCoef = 0.0f;
        if (glideTimeMs > 0.001f) {
            glideCoef = std::exp(-std::log(1000.0f) / (glideTimeMs * 0.001f * (float)sampleRate));
        }

        // パラメータ値のスムージング更新とターゲット設定
        smoothedWtLevel.setTargetValue(p.pOscLevel->load(std::memory_order_relaxed));
        smoothedWtPitch.setTargetValue(p.pOscPitch->load(std::memory_order_relaxed));
        smoothedPDecayAmt.setTargetValue(p.pPDecayAmt->load(std::memory_order_relaxed));
        smoothedPDecayTime.setTargetValue(p.pPDecayTime->load(std::memory_order_relaxed));
        smoothedFltACutoff.setTargetValue(p.pFltACutoff->load(std::memory_order_relaxed));
        smoothedFltAReso.setTargetValue(p.pFltAReso->load(std::memory_order_relaxed));
        smoothedFltBCutoff.setTargetValue(p.pFltBCutoff->load(std::memory_order_relaxed));
        smoothedFltBReso.setTargetValue(p.pFltBReso->load(std::memory_order_relaxed));
        smoothedFltMix.setTargetValue(p.pFltMix->load(std::memory_order_relaxed));
        const float previewPosBlock = previewPosOverride.load(std::memory_order_relaxed);
        const bool previewPosActive = (previewPosBlock >= 0.0f);
        smoothedWtPos.setTargetValue(previewPosActive ? juce::jlimit(0.0f, 1.0f, previewPosBlock)
                                                      : p.pPos->load(std::memory_order_relaxed));
        smoothedFm.setTargetValue(p.pFm->load(std::memory_order_relaxed));
        smoothedDrift.setTargetValue(p.pDrift->load(std::memory_order_relaxed));
        smoothedSubVol.setTargetValue(p.pSubVol->load(std::memory_order_relaxed));
        smoothedMorphAAmt.setTargetValue(p.pMorphAAmt->load(std::memory_order_relaxed));
        smoothedMorphAShift.setTargetValue(p.pMorphAShift->load(std::memory_order_relaxed));
        smoothedMorphBAmt.setTargetValue(p.pMorphBAmt->load(std::memory_order_relaxed));
        smoothedMorphBShift.setTargetValue(p.pMorphBShift->load(std::memory_order_relaxed));
        smoothedMorphCAmt.setTargetValue(p.pMorphCAmt->load(std::memory_order_relaxed));
        smoothedMorphCShift.setTargetValue(p.pMorphCShift->load(std::memory_order_relaxed));
        
        smoothedDrive.setTargetValue(p.pDrive->load(std::memory_order_relaxed));
        smoothedShpAmt.setTargetValue(p.pShpAmt->load(std::memory_order_relaxed));
        smoothedShpRate.setTargetValue(p.pShpRate->load(std::memory_order_relaxed));
        smoothedShpBit.setTargetValue(p.pShpBit->load(std::memory_order_relaxed));

        // ★ Ver2.0: 追加スムージング
        smoothedFltAFormant.setTargetValue(p.pFltAFormant->load(std::memory_order_relaxed));
        smoothedFltACombMix.setTargetValue(p.pFltACombMix->load(std::memory_order_relaxed));
        smoothedFltBFormant.setTargetValue(p.pFltBFormant->load(std::memory_order_relaxed));
        smoothedFltBCombMix.setTargetValue(p.pFltBCombMix->load(std::memory_order_relaxed));
        smoothedFltAEnvAmt.setTargetValue(p.pFltAEnvAmt->load(std::memory_order_relaxed));
        smoothedFltBEnvAmt.setTargetValue(p.pFltBEnvAmt->load(std::memory_order_relaxed));
        smoothedColorMix.setTargetValue(p.pColorMix->load(std::memory_order_relaxed));
        smoothedMasterPitch.setTargetValue(p.pMasterPitch->load(std::memory_order_relaxed));
        smoothedDetune.setTargetValue(p.pDetune->load(std::memory_order_relaxed));
        smoothedWidth.setTargetValue(p.pWidth->load(std::memory_order_relaxed));
        smoothedSubPitch.setTargetValue(p.pSubPitch->load(std::memory_order_relaxed));
        smoothedPitchBend.setTargetValue(p.pPitchBendSt ? p.pPitchBendSt->load(std::memory_order_relaxed) : 0.0f);
        smoothedModWheel.setTargetValue(p.pModWheel ? p.pModWheel->load(std::memory_order_relaxed) : 0.0f);
        smoothedFmRatio.setTargetValue(p.pFmRatio ? p.pFmRatio->load(std::memory_order_relaxed) : 1.0f);

        for (int i = 0; i < 3; ++i) {
            smoothedLfoRates[i].setTargetValue(p.pLfoRate[i]->load(std::memory_order_relaxed)); // ★ Ver2.5 relaxed
            smoothedLfoAmts[i].setTargetValue(p.pLfoAmt[i]->load(std::memory_order_relaxed));
            // ★ Ver2.5: ブロック先頭でキャッシュを無効化 → 波形/Sync/Beat 等の
            //   変更が必ず 1 サンプル目で LFO へ反映される
            lastLfoRate_[i] = -1.0e30f;
            lastLfoAmt_[i]  = -1.0e30f;
        }
        for (int i = 0; i < 2; ++i) {
            smoothedMsegRates[i].setTargetValue(p.pMsegRate[i]->load(std::memory_order_relaxed));
            lastMsegRate_[i] = -1.0e30f;
        }

        // オシレーターとフィルターの設定
        oscillator.setOscOn(p.pOscOn->load(std::memory_order_relaxed) > 0.5f);
        oscillator.setSubOn(p.pSubOn->load(std::memory_order_relaxed) > 0.5f);
        oscillator.setSubWaveform((int)p.pSubWave->load(std::memory_order_relaxed));
        oscillator.setUnisonCount((int)p.pUni->load(std::memory_order_relaxed));
        oscillator.setDetuneMode((int)p.pDetuneMode->load(std::memory_order_relaxed)); // ★Ver2.0
        oscillator.setFMWaveform((int)p.pFmWave->load(std::memory_order_relaxed));

        ampEnv.setParameters(p.pAAtk->load(std::memory_order_relaxed), p.pADec->load(std::memory_order_relaxed), p.pASus->load(std::memory_order_relaxed), p.pARel->load(std::memory_order_relaxed));
        filterEnvA.setParameters(p.pFAtkA->load(std::memory_order_relaxed), p.pFDecA->load(std::memory_order_relaxed), p.pFSusA->load(std::memory_order_relaxed), p.pFRelA->load(std::memory_order_relaxed));
        filterEnvB.setParameters(p.pFAtkB->load(std::memory_order_relaxed), p.pFDecB->load(std::memory_order_relaxed), p.pFSusB->load(std::memory_order_relaxed), p.pFRelB->load(std::memory_order_relaxed));

        for (int i = 0; i < 3; ++i) {
            // ★ Ver2.2e: SPEED で A / D / R の時間をまとめて割る（大きいほど速い）
            const float spd = (p.pModSpeed[i] != nullptr)
                            ? juce::jlimit(0.25f, 8.0f, p.pModSpeed[i]->load()) : 1.0f;
            const float invSpd = 1.0f / spd;
            modEnvs[i].setParameters(juce::jmax(1.0e-4f, p.pModAtk[i]->load() * invSpd),
                                     juce::jmax(1.0e-4f, p.pModDec[i]->load() * invSpd),
                                     p.pModSus[i]->load(),
                                     juce::jmax(1.0e-4f, p.pModRel[i]->load() * invSpd));
        }

        // バッファのリサイズ
        if (tempEnvBuffer.getNumSamples() < numSamples) {
            tempEnvBuffer.setSize(24, numSamples, true, true, true);
            tempSubBuffer.setSize(2, numSamples, true, true, true);
            tempWavetableBuffer.setSize(2, numSamples, true, true, true);
        }

        auto* wtL = tempWavetableBuffer.getWritePointer(0); auto* wtR = tempWavetableBuffer.getWritePointer(1);
        float stft_aA = 0.0f, stft_sA = 0.0f, stft_aB = 0.0f, stft_sB = 0.0f, stft_aC = 0.0f, stft_sC = 0.0f;

        float modAlpha = std::exp(-1.0f / static_cast<float>(sampleRate * 0.003));
        // ★ Ver2.2: 連続波形 (Sine / Triangle) 用の短い時定数 (0.5ms)
        float contAlpha = std::exp(-1.0f / static_cast<float>(sampleRate * 0.0005));
        float destMods[kNumDests] = { 0.0f };
        // ★ ブロック先頭サンプル i==0 で LFO Rate (20..22) / LFO Amt (48..50) / MSEG Rate (55..56) が 0 落ちするのを防止
        destMods[20] = lastDestMods[20];
        destMods[21] = lastDestMods[21];
        destMods[22] = lastDestMods[22];
        destMods[48] = lastDestMods[48];
        destMods[49] = lastDestMods[49];
        destMods[50] = lastDestMods[50];
        destMods[55] = lastDestMods[55];
        destMods[56] = lastDestMods[56];

        // ★候補H: ブロック内で不変のパラメータはここで1回だけ読み込む（毎サンプルのatomic読み込みを排除。出力は完全一致）
        int   lfoWave_[3], lfoBeat_[3], lfoTrig_[3];
        bool  lfoSync_[3];
        float lfoAlpha_[3];
        bool  modOn_[3], lfoOn_[3];
        float modAmt_[3]; // ★ Mod Env AMT ノブの値を反映
        float lfoSmooth_[3], lfoDelay_[3]; // ★ Ver2.4
        for (int m = 0; m < 3; ++m) {
            lfoWave_[m] = (int)p.pLfoWave[m]->load(std::memory_order_relaxed);
            lfoSync_[m] = p.pLfoSync[m]->load(std::memory_order_relaxed) > 0.5f;
            lfoBeat_[m] = (int)p.pLfoBeat[m]->load(std::memory_order_relaxed);
            lfoTrig_[m] = (int)p.pLfoTrig[m]->load(std::memory_order_relaxed);
            modOn_[m]   = p.pModOn[m]->load(std::memory_order_relaxed) > 0.5f;
            modAmt_[m]  = (p.pModAmt[m] != nullptr) ? p.pModAmt[m]->load(std::memory_order_relaxed) : 1.0f;
            lfoOn_[m]   = p.pLfoOn[m]->load(std::memory_order_relaxed) > 0.5f;
            lfoSmooth_[m] = p.pLfoSmooth[m] != nullptr ? p.pLfoSmooth[m]->load(std::memory_order_relaxed) : 0.0f; // ★ Ver2.4
            lfoDelay_[m]  = p.pLfoDelay[m]  != nullptr ? p.pLfoDelay[m]->load(std::memory_order_relaxed)  : 0.0f; // ★ Ver2.4
            // ★ Ver2.2: 連続波形 (Sine / Triangle) は 0.5ms、段差のある波形は従来の 3ms
            lfoAlpha_[m] = Lfo::waveformIsContinuous(lfoWave_[m]) ? contAlpha : modAlpha;
        }
        bool  msegOn_[2], msegSync_[2], msegLoop_[2];
        int   msegBeat_[2], msegTrig_[2];
        float msegAmt_[2], msegDelay_[2];
        for (int k = 0; k < 2; ++k) {
            msegOn_[k]    = p.pMsegOn[k]->load(std::memory_order_relaxed) > 0.5f;
            msegSync_[k]  = p.pMsegSync[k]->load(std::memory_order_relaxed) > 0.5f;
            msegBeat_[k]  = (int)p.pMsegBeat[k]->load(std::memory_order_relaxed);
            msegAmt_[k]   = p.pMsegAmt[k]->load(std::memory_order_relaxed);
            msegTrig_[k]  = (int)p.pMsegTrig[k]->load(std::memory_order_relaxed);
            msegLoop_[k]  = (p.pMsegLoop[k] == nullptr) || (p.pMsegLoop[k]->load(std::memory_order_relaxed) > 0.5f);
            msegDelay_[k] = (p.pMsegDelay[k] != nullptr) ? p.pMsegDelay[k]->load(std::memory_order_relaxed) : 0.0f;
        }

        // ★ Ver2.0: 18 レーン。極性はレーン毎に持つ。
        //   使用中のレーンだけを詰めて持ち、毎サンプルのループを短くする（未使用レーンのコストをゼロに）
        int   matSrc_[VoiceParams::kNumMatrixSlots], matDest_[VoiceParams::kNumMatrixSlots], matSlot_[VoiceParams::kNumMatrixSlots];
        float matAmt_[VoiceParams::kNumMatrixSlots];
        bool  matBip_[VoiceParams::kNumMatrixSlots];
        int   numActiveLanes = 0;
        bool srcUsed_[kNumSources] = { false };
        bool subVolModulated = false;
        for (int s = 0; s < VoiceParams::kNumMatrixSlots; ++s) {
            const int  src  = (int)p.pMatrixSrc[s]->load(std::memory_order_relaxed);
            const int  dst  = (int)p.pMatrixDest[s]->load(std::memory_order_relaxed);
            const float amt = p.pMatrixAmt[s]->load(std::memory_order_relaxed);
            if (src <= 0 || src >= kNumSources || dst <= 0 || dst >= kNumDests) {
                smoothedMatAmt[(size_t)s] = amt; // 非アクティブレーンは現在値に追従させて有効化時ジャンプ防止
                continue;
            }

            matSrc_[numActiveLanes]  = src;
            matDest_[numActiveLanes] = dst;
            matSlot_[numActiveLanes] = s;
            matAmt_[numActiveLanes]  = amt;
            matBip_[numActiveLanes]  = p.pMatrixBip[s]->load(std::memory_order_relaxed) > 0.5f;
            ++numActiveLanes;
            srcUsed_[src] = true;
            if (dst == 45 && (std::abs(amt) > 1.0e-6f || std::abs(smoothedMatAmt[(size_t)s]) > 1.0e-6f))
                subVolModulated = true;
        }
        // ★ 使われているソースだけを「動かす」。ON スイッチとの AND を取る。
        //   （runModEnv_ はボイス解放判定でも使うのでメンバー変数）
        bool runLfo_[3], runMseg_[2];
        for (int m = 0; m < 3; ++m) {
            runModEnv_[m] = modOn_[m] && srcUsed_[1 + m];
            runLfo_[m]    = lfoOn_[m] && srcUsed_[4 + m];
        }
        for (int k = 0; k < 2; ++k) runMseg_[k] = msegOn_[k] && srcUsed_[7 + k];

        // ★ Ver2.5: MSEG の形状取り込みはブロック先頭で 1 回だけ
        //   （従来は getNextSample() 内で毎サンプル atomic exchange していた）
        msegs[0].beginBlock();
        msegs[1].beginBlock();
        int   fltAType_   = (int)p.pFltAType->load(std::memory_order_relaxed);
        int   fltBType_   = (int)p.pFltBType->load(std::memory_order_relaxed);
        int   fltRouting_ = (int)p.pFltRouting->load(std::memory_order_relaxed);
        bool  fltASlope_  = p.pFltASlope->load(std::memory_order_relaxed) > 0.5f;
        bool  fltBSlope_  = p.pFltBSlope->load(std::memory_order_relaxed) > 0.5f;
        const bool fltAOn_ = p.pFltAOn->load(std::memory_order_relaxed) > 0.5f; // ★Ver2.0
        const bool fltBOn_ = p.pFltBOn->load(std::memory_order_relaxed) > 0.5f;
        dualFilter.setEnabled(fltAOn_, fltBOn_);
        subFilter.setEnabled(fltAOn_, fltBOn_); // ★ Ver2.3

        // ★ Ver2.0: Master Pitch のスケール量子化 (LIFT-X 移植)
        const bool scaleOn_  = p.pScaleOn->load(std::memory_order_relaxed) > 0.5f;
        const int  scaleKey_ = juce::jlimit(0, 11, (int)p.pScaleKey->load(std::memory_order_relaxed));
        const int  scaleType_ = juce::jlimit(0, ScaleQuantizer::numScales() - 1,
                                             (int)p.pScaleType->load(std::memory_order_relaxed));
        // ★Velocity感度: sens=0で常にフル音量、sens=1で音量がVelocityに比例
        const float targetVelGain = 1.0f - p.pVelSens->load(std::memory_order_relaxed) * (1.0f - currentVelocity);
        // レガート時のベロシティ変化に伴う振幅ステップ段差を滑らかに補間 (時定数約 3.5ms)
        const float velGainAlpha = std::exp(-1.0f / static_cast<float>(sampleRate * 0.0035));

        // ★新ソース用: スムーズノブ(0..1)→時定数(0.5ms..200ms)→1次係数。閾値は0..1へ正規化。
        auto smoothToAlpha = [&](float s) {
            float tSec = 0.0005f + juce::jlimit(0.0f, 1.0f, s) * 0.2f;
            return std::exp(-1.0f / static_cast<float>(sampleRate * tSec));
        };
        float velAlpha_     = smoothToAlpha(p.pVelSmooth->load(std::memory_order_relaxed));
        float velGateAlpha_ = smoothToAlpha(p.pVelGateSmooth->load(std::memory_order_relaxed));
        float trigRanAlpha_ = smoothToAlpha(p.pTrigRanSmooth->load(std::memory_order_relaxed));
        float velGateThr_   = juce::jlimit(0.0f, 1.0f, p.pVelGateN->load(std::memory_order_relaxed) / 127.0f);
        // ★ Ver2.0: ソースは「自然な形（ENV/Vel系=0..1、LFO/MSEG=-1..1）」のまま保持し、
        //   極性変換は MATRIX のレーン毎に行う。
        float srcVelocity_ = currentVelocity;
        // ★ Ver2.2b: Vel>n は「二値ゲート」に変更。
        //   従来は閾値から 127 までを線形ランプにしていたため、
        //   Vel>120 の設定で 121 を受けても 0.14 にしかならなかった
        //   （127 でようやく 1.0）。
        //   本来この機能は「閾値を超えたか否か」のスイッチなので、
        //   超えていれば 121 でも 127 でも一律 1.0 を返す。
        //   0 -> 1 への移動速度は CONFIG の Vel>n Smooth が決める
        //   （modSourceStates[10] の一次ローパス。時定数 0.5ms 〜 200ms）。
        //   1/127 = 0.00787 なので、しきい値の比較には十分小さい余裕を持たせる。
        float srcVelGate_ = (currentVelocity > velGateThr_ + 1.0e-4f) ? 1.0f : 0.0f;
        float srcTrigRan_  = trigRandomValue;

        // ==================================================================
        // ★ Ver2.3: SUB は常に独立したバスとして扱う（"NO FX" は廃止）
        //
        //   OSC と SUB で別々のエフェクトを掛けるには、その時点で 2 つの信号が
        //   分かれている必要がある。従来のように途中で合算してしまうと
        //   そこから先は原理的に分離できない。そこで
        //     WT  -> outputBuffer
        //     SUB -> subOutBuffer
        //   と最後まで別々に流し、マスター段でも段ごとに掛け分ける。
        //   合流はマスターゲインの直前（PluginProcessor 側）。
        //
        //   ボイス段のルーティングは DIST/SHAPER と FILTER の 2 つ。
        //   「点灯 = そのバスへ掛ける」。既定は
        //     DIST : OSC=ON  SUB=ON   （Ver2.2c でサブにも掛ける仕様にしたため）
        //     FLT  : OSC=ON  SUB=OFF  （従来の NO FX = ON と同じ）
        // ==================================================================
        const bool dstOsc = p.pDstOsc == nullptr || p.pDstOsc->load(std::memory_order_relaxed) > 0.5f;
        const bool fltOsc = p.pFltOsc == nullptr || p.pFltOsc->load(std::memory_order_relaxed) > 0.5f;
        const bool fltSub = p.pFltSub != nullptr && p.pFltSub->load(std::memory_order_relaxed) > 0.5f;

        // ==================================================================
        // ★ Ver2.5 (P3): SUB が鳴っていないときは SUB バスの処理を丸ごと飛ばす
        //
        //   SUB は既定で音量 0（sub_vol の初期値が 0.0）だが、
        //   ルーティングの DIST->SUB は既定 ON なので、
        //   【無音のバッファに対して】ADAA の tanh が毎サンプル 2 回
        //   走り続けていた。24 ボイスで 1 コアの 3〜5% に相当する。
        //
        //   subOn が OFF か音量がほぼ 0 のときは subLBuf / subRBuf は
        //   全部 0 なので、Shaper も Filter も出力は 0 のまま。飛ばしても同じ。
        //   （内部状態は 0 入力で自然に 0 へ収束するため、次に音量を上げたときも
        //     クリックは出ない）
        // ==================================================================
        const bool subAudible = (p.pSubOn->load(std::memory_order_relaxed) > 0.5f)
                              && (p.pSubVol->load(std::memory_order_relaxed) > 1.0e-5f
                                  || smoothedSubVol.isSmoothing()
                                  || subVolModulated);
        const bool dstSub = subAudible
                         && (p.pDstSub == nullptr || p.pDstSub->load(std::memory_order_relaxed) > 0.5f);


        // ==================================================================
        // ★ Ver2.5 (B): 1 パス統合
        //
        //   従来はボイス 1 個につきブロックを 3〜4 回なめていた:
        //     (1) 変調 + オシレーター  -> env[20 レーン] と wt/sub バッファへ書き出し
        //     (2) シェイパー(OSC)      -> env[8..11] を読み戻し
        //     (2') シェイパー(SUB)
        //     (3) フィルター           -> env[0..6,13..19] を読み戻し
        //   ブロック長 256 なら env だけで 20 x 256 x 4 = 20KB を
        //   書いて読み直しており、L1 キャッシュを毎ブロック使い切っていた。
        //
        //   スペクトル系 Morph は「ブロック全体が揃ってから FFT」なので
        //   分割が必要だが、それ以外（＝大半の音色）では 1 パスにまとめられる。
        //   まとめれば中間バッファが丸ごと不要になる。
        //
        //   Morph モードはブロック内で変わらないので、ここで先に読んで判定する。
        //   （従来は i == 0 のときに読んでいたが、値は同じ）
        // ==================================================================
        currentModeA = (int)p.pMorphAMode->load(std::memory_order_relaxed);
        currentModeB = (int)p.pMorphBMode->load(std::memory_order_relaxed);
        currentModeC = (int)p.pMorphCMode->load(std::memory_order_relaxed);
        const bool anySpectralMode = SpectralMorphProcessor::isSpectralMode(currentModeA)
                                  || SpectralMorphProcessor::isSpectralMode(currentModeB)
                                  || SpectralMorphProcessor::isSpectralMode(currentModeC);
        const bool mergedPath = !anySpectralMode;

        auto* outL = outputBuffer.getWritePointer(0);
        auto* outR = outputBuffer.getWritePointer(1);
        auto* subOutL = subOutBuffer.getWritePointer(0);
        auto* subOutR = subOutBuffer.getWritePointer(1);

        // --- 1 サンプル分のフィルター段 + 出力加算（分割パス・統合パスで共用）---
        //   ここを 1 箇所にしておかないと、2 つの経路で式がずれる危険がある。
        auto filterAndMix = [&](int i, float sL, float sR, float bL, float bR,
                                float aVal, float fValA, float fValB,
                                float cutModA, float resModA, float cutModB, float resModB,
                                float formantA, float combMixA, float formantB, float combMixB,
                                float envAmtA, float envAmtB, float fltMixMod) noexcept
        {
            const float ccA = smoothedFltACutoff.getNextValue(), crA = smoothedFltAReso.getNextValue();
            const float ccB = smoothedFltBCutoff.getNextValue(), crB = smoothedFltBReso.getNextValue();

            float mcA = ccA * std::exp2(cutModA * 8.0f); mcA += (fValA * envAmtA * 10000.0f);
            float mcB = ccB * std::exp2(cutModB * 8.0f); mcB += (fValB * envAmtB * 10000.0f);
            const float mix19 = juce::jlimit(0.0f, 1.0f, smoothedFltMix.getNextValue() + fltMixMod);

            if (fltOsc) {
                dualFilter.setFilterA(fltAType_, mcA, crA + resModA, formantA, combMixA, fltASlope_);
                dualFilter.setFilterB(fltBType_, mcB, crB + resModB, formantB, combMixB, fltBSlope_);
                // ★ Ver2.1: MIX (B) を変調宛先 29 として受け付ける
                dualFilter.setRouting(fltRouting_, mix19);
                dualFilter.processStereo(sL, sR);
            }
            // ★ Ver2.3: SUB にもフィルターを掛ける場合だけ 2 基目を動かす。
            // ★ Ver2.5 (P3): 無音の SUB にフィルターは掛けない
            if (fltSub && subAudible) {
                subFilter.setFilterA(fltAType_, mcA, crA + resModA, formantA, combMixA, fltASlope_);
                subFilter.setFilterB(fltBType_, mcB, crB + resModB, formantB, combMixB, fltBSlope_);
                subFilter.setRouting(fltRouting_, mix19);
                subFilter.processStereo(bL, bR);
            }

            // ボイス出力を加算ミックス（★Velocity感度を滑らかに適用＋ボイススチール時 3.5ms ディクリックテール）
            const float vg = aVal * currentVelGain_;
            float totalOutL = sL * vg;
            float totalOutR = sR * vg;
            float totalSubL = bL * vg;
            float totalSubR = bR * vg;

            if (stealTailActive) {
                stealTailL    *= stealDecayCoef;
                stealTailR    *= stealDecayCoef;
                stealSubTailL *= stealDecayCoef;
                stealSubTailR *= stealDecayCoef;
                totalOutL += stealTailL;
                totalOutR += stealTailR;
                totalSubL += stealSubTailL;
                totalSubR += stealSubTailR;
                if (std::abs(stealTailL) + std::abs(stealTailR)
                    + std::abs(stealSubTailL) + std::abs(stealSubTailR) < 1.0e-6f) {
                    stealTailL = stealTailR = stealSubTailL = stealSubTailR = 0.0f;
                    stealTailActive = false;
                }
            }

            lastVoiceOutL = totalOutL;
            lastVoiceOutR = totalOutR;
            lastSubOutL   = totalSubL;
            lastSubOutR   = totalSubR;

            outL[i]    += totalOutL;
            outR[i]    += totalOutR;
            subOutL[i] += totalSubL;
            subOutR[i] += totalSubR;
        };

        // ★ Ver2.0 CPU: AudioBuffer::setSample/getSample を生ポインタ書き込みに置き換え
        float* env[kNumEnvLanes];
        for (int c = 0; c < kNumEnvLanes; ++c) env[c] = tempEnvBuffer.getWritePointer(c);
        float* subLBuf = tempSubBuffer.getWritePointer(0);
        float* subRBuf = tempSubBuffer.getWritePointer(1);

        // サンプル処理ループ
        for (int i = 0; i < numSamples; ++i) {
            if (ampEnv.popJustReset()) {
                oscillator.resetPhase();
                spectralMorph.reset();
                currentFrequency = targetFrequency;
                glideFreqStage1 = targetFrequency;
            }

            // ★ レガート時の振幅ステップジャンプを防止する滑らかなベロシティ追従
            currentVelGain_ = currentVelGain_ * velGainAlpha + targetVelGain * (1.0f - velGainAlpha);

            for (int m = 0; m < 3; ++m) {
                const float r = juce::jlimit(0.01f, 50.0f, smoothedLfoRates[m].getNextValue() + destMods[20 + m] * 25.0f);
                const float a = juce::jlimit(0.0f, 1.0f, smoothedLfoAmts[m].getNextValue() + destMods[48 + m]);
                // ★ Ver2.5 CPU: RATE / AMT が動いていないときは書き込みを省く。
                //   （ブロック先頭では lastLfoRate_ / lastLfoAmt_ を無効化してあるので、
                //     波形 / Sync / Beat などの変更は必ず 1 サンプル目で反映される）
                if (r != lastLfoRate_[m] || a != lastLfoAmt_[m]) {
                    lastLfoRate_[m] = r;
                    lastLfoAmt_[m]  = a;
                    lfos[m].setParameters(lfoWave_[m], lfoSync_[m], r, lfoBeat_[m], a, lfoTrig_[m],
                                           lfoSmooth_[m], lfoDelay_[m]); // ★ Ver2.4
                }
            }
            for (int k = 0; k < 2; ++k) {
                float baseR = smoothedMsegRates[k].getNextValue();
                const float rateMod = destMods[55 + k];
                if (rateMod != 0.0f)
                    baseR *= std::exp2(rateMod * 12.2877124f); // 対数レンジ (0.01..50Hz, ratio 5000) と厳密一致
                const float r = juce::jlimit(0.01f, 50.0f, baseR);
                if (r != lastMsegRate_[k]) {
                    lastMsegRate_[k] = r;
                    msegs[k].setParameters(msegSync_[k], r, msegBeat_[k], msegAmt_[k], msegTrig_[k],
                                           msegLoop_[k], msegDelay_[k]);
                }
            }

            // ==============================================================
            // ★ Ver2.5 CPU: MATRIX で使われていない LFO / MSEG は
            //   「位相だけ進めて、波形の評価はしない」。
            //
            //   その値は destMods に一切足されないので、音は完全に同一。
            //   位相は進めるので、GUI のカーブ表示（白ドット）は今まで通り動く。
            //   ON スイッチが OFF のときは従来どおり位相も進めない。
            // ==============================================================
            float lfoVal_[3], msegVal_[2];
            for (int m = 0; m < 3; ++m) {
                if (!lfoOn_[m])        lfoVal_[m] = 0.0f;
                else if (runLfo_[m])   lfoVal_[m] = lfos[m].getNextSample(bpm);
                else                 { lfos[m].skipSample(bpm); lfoVal_[m] = 0.0f; }
            }
            for (int k = 0; k < 2; ++k) {
                if (!msegOn_[k])       msegVal_[k] = 0.0f;
                else if (runMseg_[k])  msegVal_[k] = msegs[k].getNextSample(bpm);
                else                 { msegs[k].skipSample(bpm); msegVal_[k] = 0.0f; }
            }

            // ★ Ver2.0: ソースは自然形のまま。ENV/Vel系は 0..1、LFO/MSEG は -1..1。
            //   ※ Mod Env は「ボイスの解放判定」と GUI のカーブ表示にも使うため、
            //     MATRIX で未使用でも従来どおり必ず進める（1 本 1〜2ns と十分軽い）。
            float rawSources[kNumSources] = {
                0.0f,
                (modOn_[0] ? modEnvs[0].getNextSample() * modAmt_[0] : 0.0f),
                (modOn_[1] ? modEnvs[1].getNextSample() * modAmt_[1] : 0.0f),
                (modOn_[2] ? modEnvs[2].getNextSample() * modAmt_[2] : 0.0f),
                lfoVal_[0],
                lfoVal_[1],
                lfoVal_[2],
                msegVal_[0],
                msegVal_[1],
                srcVelocity_, // 9: Velocity
                srcVelGate_,  // 10: Vel>n (閾値以上をランプ、未満は 0)
                srcTrigRan_   // 11: Trig.Ran
            };

            // ★ Ver2.2: ノートオン直後の 1 サンプルだけは、平滑化せず実測値をそのまま入れる。
            //   これをやらないと前のノートの残り値から滑り込むことになり、
            //   「0 に戻ったはずの LFO が別の値から始まる」「トリガー毎にワープする」
            //   という症状になる（実測で初期誤差 0.894 / 追従に 8.9ms）。
            //   ★ Ver2.2b: 初期化するのは 1..8（Mod Env / LFO / MSEG）だけ。
            //   9..11（Velocity / Vel>n / Trig.Ran）は CONFIG の Smooth ノブで
            //   「設定した時間をかけて新しい値へ動く」のが仕様なので、
            //   ここで初期化してしまうとスムージングが効かなくなる。
            if (seedModStates) {
                for (int s = 1; s < 9; ++s) modSourceStates[s] = rawSources[s];
                seedModStates = false;

                modSourceStates[9]  = velAlpha_     * modSourceStates[9]  + (1.0f - velAlpha_)     * rawSources[9];
                modSourceStates[10] = velGateAlpha_ * modSourceStates[10] + (1.0f - velGateAlpha_) * rawSources[10];
                modSourceStates[11] = trigRanAlpha_ * modSourceStates[11] + (1.0f - trigRanAlpha_) * rawSources[11];
            }
            else {
                // ★ Ver2.2: LFO は波形ごとに時定数を変える。
                //   Sine / Triangle は数学的に連続なので平滑化は不要で、
                //   3ms を掛けると 50Hz で -2.8dB も痩せてしまう（実測）。
                //   0.5ms なら 50Hz でも -0.12dB。
                //   段差を持つ Saw / Pulse / Random は従来どおり 3ms のまま
                //   （＝既存プリセットの音は変わらない）。
                for (int s = 1; s < 4; ++s) // Mod Env 1-3
                    modSourceStates[s] = modAlpha * modSourceStates[s] + (1.0f - modAlpha) * rawSources[s];

                for (int m = 0; m < 3; ++m) { // LFO 1-3
                    const float a = lfoAlpha_[m];
                    modSourceStates[4 + m] = a * modSourceStates[4 + m] + (1.0f - a) * rawSources[4 + m];
                }

                for (int s = 7; s < 9; ++s) // MSEG 1-2
                    modSourceStates[s] = modAlpha * modSourceStates[s] + (1.0f - modAlpha) * rawSources[s];

                // ★新ソースはソース毎のスムーズ係数で処理
                modSourceStates[9]  = velAlpha_     * modSourceStates[9]  + (1.0f - velAlpha_)     * rawSources[9];
                modSourceStates[10] = velGateAlpha_ * modSourceStates[10] + (1.0f - velGateAlpha_) * rawSources[10];
                modSourceStates[11] = trigRanAlpha_ * modSourceStates[11] + (1.0f - trigRanAlpha_) * rawSources[11];
            }

            std::fill(std::begin(destMods), std::end(destMods), 0.0f);
            for (int lane = 0; lane < numActiveLanes; ++lane) {
                const int srcIdx = matSrc_[lane];
                float v = modSourceStates[srcIdx];

                // ★ レーン毎の極性変換
                if (matBip_[lane]) {
                    // Bipolar 出力を要求: 元が 0..1 のソースは -1..1 へ広げる
                    if (!kSrcIsNativelyBipolar[srcIdx]) {
                        // Vel>n は「閾値未満 = 完全に無効」を維持したいので 0 のときは 0 のまま
                        if (!(srcIdx == 10 && v <= 0.0f)) v = v * 2.0f - 1.0f;
                    }
                }
                else {
                    // Unipolar 出力を要求: 元が -1..1 のソースは 0..1 へ畳む
                    if (kSrcIsNativelyBipolar[srcIdx]) v = (v + 1.0f) * 0.5f;
                }

                // ★ Phase 4: matrix_amt_* を毎サンプル平滑化（WT Position 等への変調量ドラッグ時ジッパー根絶）
                float& smAmt = smoothedMatAmt[(size_t)matSlot_[lane]];
                smAmt += matAmtAlpha * (matAmt_[lane] - smAmt);
                destMods[matDest_[lane]] += v * smAmt;
            }

            // ★ Phase 1: Formula Preview の Position 上書きも smoothedWtPos を通すことで
            //   大バッファ時の階段ジッパーおよびプレビュー終了時のジャンプクリックを根絶
            const float smoothPos = smoothedWtPos.getNextValue();
            float modPos = previewPosActive
                               ? juce::jlimit(0.0f, 1.0f, smoothPos)
                               : juce::jlimit(0.0f, 1.0f, smoothPos + destMods[1]);
            float modFm = juce::jlimit(0.0f, 3.0f, smoothedFm.getNextValue() + destMods[2] * 3.0f);
            float aA = juce::jlimit(-1.0f, 1.0f, smoothedMorphAAmt.getNextValue() + destMods[3]);
            float sA = juce::jlimit(-1.0f, 1.0f, smoothedMorphAShift.getNextValue() + destMods[4]);
            float aB = juce::jlimit(-1.0f, 1.0f, smoothedMorphBAmt.getNextValue() + destMods[5]);
            float sB = juce::jlimit(-1.0f, 1.0f, smoothedMorphBShift.getNextValue() + destMods[6]);
            float aC = juce::jlimit(-1.0f, 1.0f, smoothedMorphCAmt.getNextValue() + destMods[7]);
            float sC = juce::jlimit(-1.0f, 1.0f, smoothedMorphCShift.getNextValue() + destMods[8]);

            float modWtPitch = smoothedWtPitch.getNextValue() + destMods[14] * 24.0f;
            float modDrive = juce::jlimit(1.0f, 10.0f, smoothedDrive.getNextValue() + destMods[15] * 9.0f);
            float modShpAmt = juce::jlimit(0.0f, 1.0f, smoothedShpAmt.getNextValue() + destMods[16]);
            float modRate = juce::jlimit(1.0f, 20.0f, smoothedShpRate.getNextValue() + destMods[17] * 19.0f);
            float modBits = juce::jlimit(1.0f, 24.0f, smoothedShpBit.getNextValue() + destMods[18] * 23.0f);
            // ★Vowel モーフは変調可能 (dest 27 / 28)
            float modFormantA = juce::jlimit(0.0f, 1.0f, smoothedFltAFormant.getNextValue() + destMods[27]);
            float modFormantB = juce::jlimit(0.0f, 1.0f, smoothedFltBFormant.getNextValue() + destMods[28]);

            // ★ Ver2.5: Morph モードはループ前で読み済み（ブロック内で不変）
            stft_aA = aA; stft_sA = sA; stft_aB = aB; stft_sB = sB; stft_aC = aC; stft_sC = sC;

            oscillator.setWavetablePosition(modPos);
            oscillator.setFMAmount(modFm);
            oscillator.setFMRatio(juce::jlimit(0.25f, 16.0f, smoothedFmRatio.getNextValue() + destMods[26] * 7.0f)); // ★Phase 4: FM Ratio 平滑化
            oscillator.setWavetablePitchOffset(modWtPitch);
            float modPDecayAmt = juce::jlimit(-24.0f, 24.0f, smoothedPDecayAmt.getNextValue() + destMods[24] * 24.0f);   // ★P.Decay宛先
            float modPDecayTime = juce::jlimit(1.0f, 2000.0f, smoothedPDecayTime.getNextValue() + destMods[25] * 2000.0f); // ★P.Time宛先
            oscillator.setPitchDecay(modPDecayAmt, modPDecayTime);
            oscillator.setDriftAmount(smoothedDrift.getNextValue());
            // ★ Phase 3: Morph A/B/C は毎サンプル更新へ昇格（内部の差分キャッシュにより静止時コストゼロ、
            //   LFO/ENV/ノブ変調時の 2.75kHz 階段ジッパーノイズ＆Sync 位相飛びクリックを完全根絶）
            oscillator.setMorphA(currentModeA, aA, sA);
            oscillator.setMorphB(currentModeB, aB, sB);
            oscillator.setMorphC(currentModeC, aC, sC);

            // ★ Detune (dest 46) / Width (dest 47) / SubPitch を毎サンプル更新へ統一
            //   （各 setter 冒頭の同値ガードにより静止時は比較 1 回のみ、変調時は 2.75kHz 階段ジッパー完全ゼロ）
            oscillator.setUnisonDetune(juce::jlimit(0.0f, 1.0f, smoothedDetune.getNextValue() + destMods[46]));
            oscillator.setStereoWidth(juce::jlimit(0.0f, 1.0f, smoothedWidth.getNextValue() + destMods[47]));
            oscillator.setSubPitchOffset(smoothedSubPitch.getNextValue());

            oscillator.setWavetableLevel(juce::jlimit(0.0f, 1.0f, smoothedWtLevel.getNextValue() + destMods[51])); // ★ dest 51: WT Level
            oscillator.setSubVolume(juce::jlimit(0.0f, 1.0f, smoothedSubVol.getNextValue() + destMods[45]));

            // ピッチとグライド (★ 2-pole 臨界制動 S字カーブ平滑化: dω/dt の立ち上がり不連続と過渡スパイクを完全消滅)
            if (glideCoef > 0.0f) {
                glideFreqStage1 = targetFrequency + (glideFreqStage1 - targetFrequency) * glideCoef;
                currentFrequency = glideFreqStage1 + (currentFrequency - glideFreqStage1) * glideCoef;
            }
            else {
                glideFreqStage1 = targetFrequency;
                currentFrequency = targetFrequency;
            }
            // ★ Phase 4: PitchBend / ModWheel も毎サンプル平滑化（大バッファ時の階段ジッパー根絶）
            const float pbSt = smoothedPitchBend.getNextValue();
            const float mw   = smoothedModWheel.getNextValue();
            const float vibDepth = (p.pVibDepth != nullptr) ? p.pVibDepth->load(std::memory_order_relaxed) : 0.0f;
            float vibSt = 0.0f;
            if (mw > 0.0001f && vibDepth > 0.0001f) {
                vibPhase += 5.5f / (float)sampleRate;
                if (vibPhase >= 1.0f) vibPhase -= 1.0f;
                vibSt = std::sin(vibPhase * juce::MathConstants<float>::twoPi) * mw * vibDepth;
            }
            const float semiOffset = smoothedMasterPitch.getNextValue() + destMods[23] * 12.0f + pbSt + vibSt;
            float cf;

            if (scaleOn_)
            {
                // ★ Ver2.0: 絶対ピッチ(MIDIノート番号スケール)へ変換してスケールへスナップ。
                //   出力は階段状になるため、16 サンプルに 1 回の更新で十分（log2 と探索を 1/16 に）。
                if (--scaleQuantCounter <= 0)
                {
                    const float baseHz = juce::jmax(1.0f, currentFrequency);
                    const float noteF = 69.0f + 12.0f * std::log2(baseHz * (1.0f / 440.0f)) + semiOffset;
                    const float snapped = ScaleQuantizer::quantize(noteF, scaleKey_, scaleType_);
                    quantizedFreq = 440.0f * std::exp2((snapped - 69.0f) * 0.0833333f);
                    scaleQuantCounter = 16;
                }
                cf = quantizedFreq;
            }
            else
            {
                // ★ Ver2.5 CPU: Master Pitch も P.Bend も動いていない定常状態では
                //   semiOffset は毎サンプル同じ値になる。そのときは exp2 を省く
                //   （結果はビット単位で同一）。
                if (semiOffset != lastSemiOffset) {
                    lastSemiOffset = semiOffset;
                    cachedSemiMult = std::exp2(semiOffset * 0.0833333f);
                }
                cf = currentFrequency * cachedSemiMult;
                scaleQuantCounter = 0; // 次に ON にした瞬間すぐ反映されるように
            }

            if (cf < 1.0f) cf = 1.0f;
            oscillator.setFrequency(cf);

            float aVal = ampEnv.getNextSample();
            float fValA = filterEnvA.getNextSample();
            float fValB = filterEnvB.getNextSample();

            // ★ dest 57/58: FLT A/B Comb Mix, dest 52/53: FLT A/B Env Amt
            const float combMixA = juce::jlimit(0.0f, 1.0f, smoothedFltACombMix.getNextValue() + destMods[57]);
            const float combMixB = juce::jlimit(0.0f, 1.0f, smoothedFltBCombMix.getNextValue() + destMods[58]);
            const float envAmtA  = juce::jlimit(0.0f, 1.0f, smoothedFltAEnvAmt.getNextValue()  + destMods[52]);
            const float envAmtB  = juce::jlimit(0.0f, 1.0f, smoothedFltBEnvAmt.getNextValue()  + destMods[53]);

            float oL = 0.0f, oR = 0.0f, subL = 0.0f, subR = 0.0f;
            oscillator.getSampleStereo(oL, oR, subL, subR);

            if (mergedPath) {
                // ---- 統合パス: 中間バッファを使わずそのまま最後まで流す ----
                float sL = oL, sR = oR, bL = subL, bR = subR;
                if (dstOsc) shaper.processStereo(sL, sR, modDrive, modShpAmt, modRate, modBits, sL, sR);
                if (dstSub) subShaper.processStereo(bL, bR, modDrive, modShpAmt, modRate, modBits, bL, bR);
                const float gainMod = juce::jlimit(0.0f, 4.0f, 1.0f + destMods[13]);
                filterAndMix(i, sL, sR, bL, bR, aVal * gainMod, fValA, fValB,
                             destMods[9], destMods[10], destMods[11], destMods[12],
                             modFormantA, combMixA, modFormantB, combMixB,
                             envAmtA, envAmtB, destMods[29]);
                lastFltEnvA = fValA; lastFltEnvB = fValB;
            }
            else {
                // ---- 分割パス: スペクトル系はブロック全体が揃ってから FFT する ----
                env[0][i]  = aVal * juce::jlimit(0.0f, 4.0f, 1.0f + destMods[13]);
                env[1][i]  = fValA;
                env[2][i]  = fValB;
                env[3][i]  = destMods[9];
                env[4][i]  = destMods[10];
                env[5][i]  = destMods[11];
                env[6][i]  = destMods[12];

                env[8][i]  = modDrive;
                env[9][i]  = modShpAmt;
                env[10][i] = modRate;
                env[11][i] = modBits;

                env[13][i] = modFormantA;
                env[14][i] = combMixA;
                env[15][i] = modFormantB;
                env[16][i] = combMixB;
                env[17][i] = envAmtA;
                env[18][i] = envAmtB;
                env[19][i] = destMods[29]; // ★Ver2.1 FLT Mix(B)

                wtL[i] = oL; wtR[i] = oR;
                subLBuf[i] = subL; subRBuf[i] = subR;
            }
        }

        // ★ Ver2.5 (B): ここから先はスペクトル系 Morph を使うときだけ通る。
        //   それ以外はサンプルループの中で完結している。
        if (!mergedPath) {
        // CPU負荷対策: Morphが完全に0でないときのみリアルタイムFFTを実行
        //
        // ★ Ver2.2c 重大バグ修正:
        //   ここはスペクトル系モードの範囲を 8..13 とベタ書きしていたため、
        //   Ver2.2 で追加した 16 (Harm Shift) / 17 (Spec Gate) / 18 (Spec Mirror) が
        //   この条件を通らず、spectralMorph.process() が一度も呼ばれていなかった。
        //   表示側 (processSingleCycleForDisplay) は isSpectralMode() を使っていたため
        //   「波形表示は変わるのに音は変わらない」という症状になっていた。
        //   判定を SpectralMorphProcessor::isSpectralMode() に一本化して二重管理をやめる。
        // ==================================================================
        // ★ Ver2.5 (P5): しきい値にヒステリシスを持たせる
        //
        //   従来は「Amount の絶対値 > 0.001」という 1 本のしきい値だったため、
        //   MATRIX で Morph Amount を LFO / ENV で振ると、その値が 0.001 を
        //   またぐたびに【全ボイス同時に】2048点 FFT が ON/OFF していた。
        //   CPU が突然 100% を超える症状の直接原因のひとつ。
        //
        //   ON は 0.001 のまま（＝これまで音が出ていた条件は完全に維持）、
        //   OFF は 0.0005 まで下がってから。0.0005..0.001 の極小区間で
        //   FFT が少し長く回るだけなので、聞こえ方は変わらない。
        // ==================================================================
        auto spActive = [](int mode, float amt, bool& latch) {
            if (!SpectralMorphProcessor::isSpectralMode(mode)) { latch = false; return false; }
            const float a = std::abs(amt);
            if (a > 0.001f)       latch = true;
            else if (a < 0.0005f) latch = false;
            return latch;
        };
        const bool isSpA = spActive(currentModeA, stft_aA, spLatchA);
        const bool isSpB = spActive(currentModeB, stft_aB, spLatchB);
        const bool isSpC = spActive(currentModeC, stft_aC, spLatchC);
        if (isSpA || isSpB || isSpC) {
            // ★ Ver2.5: numSamples を明示的に渡す。作業バッファは maxBlockSize で
            //   確保されているため、getNumSamples() に任せると実際のブロック長より
            //   多く FIFO へ流し込んでしまい、STFT が破綻する。
            const int forceActive = (isSpA ? 1 : 0) | (isSpB ? 2 : 0) | (isSpC ? 4 : 0);
            spectralMorph.process(tempWavetableBuffer, currentModeA, stft_aA, stft_sA, currentModeB, stft_aB, stft_sB, currentModeC, stft_aC, stft_sC,
                                  numSamples, forceActive);
        }

        // --- DISTORTION & SHAPER（バス毎に専用インスタンスで処理）---
        if (dstOsc) {
            for (int i = 0; i < numSamples; ++i) {
                float sL = wtL[i]; float sR = wtR[i];
                shaper.processStereo(sL, sR, env[8][i], env[9][i], env[10][i], env[11][i], sL, sR);
                wtL[i] = sL; wtR[i] = sR;
            }
        }
        if (dstSub) {
            for (int i = 0; i < numSamples; ++i) {
                float sL = subLBuf[i]; float sR = subRBuf[i];
                subShaper.processStereo(sL, sR, env[8][i], env[9][i], env[10][i], env[11][i], sL, sR);
                subLBuf[i] = sL; subRBuf[i] = sR;
            }
        }

        // --- FILTER A/B ---（統合パスと同じ実体 filterAndMix を使う）---
        for (int i = 0; i < numSamples; ++i) {
            filterAndMix(i, wtL[i], wtR[i], subLBuf[i], subRBuf[i],
                         env[0][i], env[1][i], env[2][i],
                         env[3][i], env[4][i], env[5][i], env[6][i],
                         env[13][i], env[14][i], env[15][i], env[16][i],
                         env[17][i], env[18][i], env[19][i]);
        }

        }

        // ★ Ver2.0: GUI 表示用にブロック最後の変調量を保存（オーディオ処理には影響しない）
        for (int d = 0; d < kNumDests; ++d) lastDestMods[(size_t)d] = destMods[d];
        // フィルターカーブをエンベロープに追従させるため、最後のENV値も公開する
        // （統合パスではサンプルループ内で更新済み）
        if (!mergedPath && numSamples > 0) {
            lastFltEnvA = env[1][numSamples - 1];
            lastFltEnvB = env[2][numSamples - 1];
        }

        // ★ Ver2.4: 音量(ampEnv)がリリースし切っても、MOD ENV の Release が
        //   ampEnv より長く設定されている場合はまだそちらが動いている途中なので、
        //   ここで即座に非アクティブ化すると MOD ENV の Release 後半が
        //   丸ごと切り捨てられてしまう（GUI 表示も Sustain 付近で止まって見える）。
        //   すべてのエンベロープ（音量 / フィルター / MOD ENV）が
        //   リリースし切ってから非アクティブ化する。
        //
        // ★ Ver2.5 (P4) 重要な CPU 改善:
        //   ただし「MATRIX のどこにも割り当てていない MOD ENV」は、
        //   リリースが終わるのを待つ意味がまったくない。
        //   MOD ENV は既定で 3 本とも ON なので、従来は未使用の MOD ENV の
        //   Release が終わるまでボイスが解放されなかった。
        //   PAD のように音が重なる音色では、これが原因で
        //   実際に押している鍵盤より遥かに多くのボイスが常時アクティブになり、
        //   「和音を足していくとある所で急に 100% を超える」原因になっていた。
        //
        //   ここで見るのは「実際に音へ effect している MOD ENV」だけにする。
        //   使っている MOD ENV の挙動は 1 ミリも変わらない。
        const bool modEnvBusy = (runModEnv_[0] && modEnvs[0].isActive())
                             || (runModEnv_[1] && modEnvs[1].isActive())
                             || (runModEnv_[2] && modEnvs[2].isActive());
        if (!ampEnv.isActive() && !filterEnvA.isActive() && !filterEnvB.isActive() && !modEnvBusy && !stealTailActive) {
            isActive = false;
            lastVoiceOutL = lastVoiceOutR = lastSubOutL = lastSubOutR = 0.0f;
            stealTailL = stealTailR = stealSubTailL = stealSubTailR = 0.0f;
        }
    }

    void generateSingleCycle(std::array<float, 512>& buffer) {
        oscillator.generateSingleCycle(buffer);
    }

    // ★ Ver2.0: GUI の「変調後ライブ値」表示用。ブロック最後の変調量を返す。
    const float* getLastDestMods() const noexcept { return lastDestMods.data(); }

    // ★ Ver2.2b: GUI のカーブ表示用。位相だけ渡せば形は GUI 側で描ける。
    float getLfoPhase(int i)  const noexcept { return (float)lfos[(size_t)i].getPhase(); }
    // ★ Ver2.2e: Mod Env のカーブ表示用
    float getModEnvValue(int i) const noexcept { return modEnvs[(size_t)i].getCurrentValue(); }
    int   getModEnvStage(int i) const noexcept { return modEnvs[(size_t)i].getStateIndex(); }
    float getMsegPhase(int i) const noexcept { return (float)msegs[(size_t)i].getPhase(); }
    float getLastFilterEnvA() const noexcept { return lastFltEnvA; }
    float getLastFilterEnvB() const noexcept { return lastFltEnvB; }

private:
    VoiceParams p;
    double sampleRate = 44100.0;
    bool isActive = false;
    int currentNoteNumber = -1;
    float currentVelocity = 0.0f;
    uint32_t onTime = 0;

    static inline std::atomic<uint32_t> globalTimeCounter{ 0 };

    // ==========================================================================
    // ★ 追加: Formulaジェネレーターの「Play Preview」用。
    //   -1 のときは通常どおり smoothedWtPos(+モッドマトリクス) を使う。
    //   0..1 が入っているときは、全ボイス共通でこの値を WT Position として使う
    //   （プレビュー中は Y 軸を自動で揺らして音を確認したいので、ノブや
    //   モッドマトリクスより優先する。プレビュー終了で -1 に戻す）。
    // ==========================================================================
    static inline std::atomic<float> previewPosOverride{ -1.0f };

    float targetFrequency = 440.0f;
    float currentFrequency = 440.0f;
    float glideFreqStage1 = 440.0f; // ★ 2-pole 臨界制動 S字カーブ Glide 用
    float currentVelGain_ = 1.0f;   // ★ レガート時のベロシティ段差ジャンプ防止用

    WavetableOscillator oscillator;
    SpectralMorphProcessor spectralMorph;
    DualFilterEngine dualFilter;
    SineShaper shaper;
    SineShaper subShaper;      // ★ Ver2.2c: サブ専用シェイパー
    DualFilterEngine subFilter; // ★ Ver2.3: サブ専用フィルター（FLT->SUB が ON のときだけ動く）
    
    AdsrEnvelope ampEnv, filterEnvA, filterEnvB;
    std::array<AdsrEnvelope, 3> modEnvs;
    std::array<Lfo, 3> lfos;
    std::array<Mseg, 2> msegs;

    juce::AudioBuffer<float> tempEnvBuffer;
    juce::AudioBuffer<float> tempSubBuffer;
    juce::AudioBuffer<float> tempWavetableBuffer;

    juce::SmoothedValue<float> smoothedWtLevel, smoothedWtPitch, smoothedPDecayAmt, smoothedPDecayTime;
    juce::SmoothedValue<float> smoothedFltACutoff, smoothedFltAReso, smoothedFltBCutoff, smoothedFltBReso, smoothedFltMix;
    juce::SmoothedValue<float> smoothedDrive, smoothedShpAmt, smoothedShpRate, smoothedShpBit;
    juce::SmoothedValue<float> smoothedWtPos, smoothedFm, smoothedDrift, smoothedSubVol;
    juce::SmoothedValue<float> smoothedMorphAAmt, smoothedMorphAShift, smoothedMorphBAmt, smoothedMorphBShift, smoothedMorphCAmt, smoothedMorphCShift;
    // ★ Ver2.0 追加スムージング（従来ジッパーノイズの原因になっていた箇所）
    juce::SmoothedValue<float> smoothedFltAFormant, smoothedFltACombMix, smoothedFltBFormant, smoothedFltBCombMix;
    juce::SmoothedValue<float> smoothedFltAEnvAmt, smoothedFltBEnvAmt, smoothedColorMix;
    juce::SmoothedValue<float> smoothedMasterPitch, smoothedDetune, smoothedWidth, smoothedSubPitch;
    juce::SmoothedValue<float> smoothedPitchBend, smoothedModWheel, smoothedFmRatio;
    std::array<juce::SmoothedValue<float>, 3> smoothedLfoRates;
    std::array<juce::SmoothedValue<float>, 3> smoothedLfoAmts;
    std::array<juce::SmoothedValue<float>, 2> smoothedMsegRates;
    std::array<float, VoiceParams::kNumMatrixSlots> smoothedMatAmt = {};
    float matAmtAlpha = 0.0028f;

    std::array<float, kNumSources> modSourceStates = { 0.0f }; // ★+Velocity/Vel>n/Trig.Ran
    bool seedModStates = true;                                 // ★ Ver2.2 ノートオン時に実測値で初期化する
    const Lfo*  globalLfos  = nullptr;                         // ★ Ver2.2 グローバル・クロック（所有しない）
    const Mseg* globalMsegs = nullptr;
    float trigRandomValue = 0.0f;                      // ★Trig.Ran: ノート毎の乱数
    int currentModeA = 0, currentModeB = 0, currentModeC = 0;

    // ★ Ver2.5 CPU: 毎サンプルの無駄を省くためのキャッシュ / 状態
    float lastLfoRate_[3]  = { -1.0e30f, -1.0e30f, -1.0e30f }; // LFO setParameters の重複呼び出し防止
    float lastLfoAmt_[3]   = { -1.0e30f, -1.0e30f, -1.0e30f };
    float lastMsegRate_[2] = { -1.0e30f, -1.0e30f };           // MSEG setParameters の重複呼び出し防止
    float lastSemiOffset = -1.0e30f;                          // cf の exp2 キャッシュ
    float cachedSemiMult = 1.0f;
    bool  spLatchA = false, spLatchB = false, spLatchC = false; // ★ P5: FFT の ON/OFF ヒステリシス
    // ★ P4: MATRIX で実際に使われている MOD ENV かどうか（毎ブロック更新）
    bool  runModEnv_[3] = { true, true, true };

    // ★ Ver2.0: スケール量子化のキャッシュ（16 サンプルに 1 回だけ再計算）
    float quantizedFreq = 440.0f;
    int   scaleQuantCounter = 0;
    float vibPhase = 0.0f; // ★ビブラート LFO 位相 (5.5Hz)

    // ★ Ver2.0: GUI 表示用の変調量スナップショット
    std::array<float, kNumDests> lastDestMods = { 0.0f };
    float lastFltEnvA = 0.0f, lastFltEnvB = 0.0f;

    // ★ Phase 3: ボイススチール時 3.5ms ゼロ遅延ディクリックテール
    float stealDecayCoef = 0.9935f;
    float stealTailL = 0.0f, stealTailR = 0.0f, stealSubTailL = 0.0f, stealSubTailR = 0.0f;
    float lastVoiceOutL = 0.0f, lastVoiceOutR = 0.0f, lastSubOutL = 0.0f, lastSubOutR = 0.0f;
    bool  stealTailActive = false;
};
