// ==============================================================================
// Source/PluginProcessor.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include <mutex>
#include <cstring> // ★ Ver2.5: computeMsegHash() の std::memcpy 用
#include "DSP/WavetableOscillator.h"
#include "DSP/SpectralMorphProcessor.h"
#include "DSP/DualFilterEngine.h"
#include "DSP/SineShaper.h"
#include "DSP/ColorIREngine.h"
#include "DSP/ZeroLatencyLimiter.h"
#include "DSP/DimensionChorus.h" // ★④FX
#include "DSP/StereoDelay.h"     // ★④FX
#include "DSP/SimpleReverb.h"    // ★④FX
#include "DSP/AmpSim.h"          // ★Ver2.0 FX: AMP 1/2/3 (LiquidDream 由来)
#include "DSP/Arpeggiator.h"     // ★新設 最強アルペジエイター
#include "Logic/PolyVoiceManager.h"

// ★ Ver2.5: AsyncUpdater を継承。ウェーブテーブルの生成（数MBの確保 + FFT）を
//   オーディオスレッドから追い出すために使う。
class WavetableAudioProcessor : public juce::AudioProcessor,
                                private juce::AsyncUpdater
{
public:
    // ★ Ver2.0: FX スロット数 (0=Chorus 1=Delay 2=Reverb 3=Amp)
    static constexpr int kNumFxSlots = 4;
    // ★ Ver2.0: 変調マトリクスのレーン数 (10 -> 18)
    static constexpr int kNumMatrixSlots = 18;

    WavetableAudioProcessor();
    ~WavetableAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Wavetable1.1.5"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int index) override {}
    const juce::String getProgramName(int index) override { return {}; }
    void changeProgramName(int index, const juce::String& newName) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    float* getOutputScopePtr() { return outputScopeData.data(); }

    // ★ Phase 4: GUI スレッド専用の displayOscillator + ロックフリー・ライブスナップショットで
    //   波形表示を生成し、オーディオスレッド稼働中の voices[0] への無ロック競合アクセスを完全根絶
    void getStaticWaveform(std::array<float, 512>& buffer) {
        const int mA = (int)pMorphAMode->load(std::memory_order_relaxed);
        const int mB = (int)pMorphBMode->load(std::memory_order_relaxed);
        const int mC = (int)pMorphCMode->load(std::memory_order_relaxed);
        const int fmWave = (int)pFmWave->load(std::memory_order_relaxed);
        const float fmRatio = pFmRatio ? pFmRatio->load(std::memory_order_relaxed) : 1.0f;

        float dispPos = 0.0f, dispFm = 0.0f;
        float aA = 0.0f, sA = 0.0f, aB = 0.0f, sB = 0.0f, aC = 0.0f, sC = 0.0f;
        if (!voiceManager.getLiveDisplayState(dispPos, dispFm, aA, sA, aB, sB, aC, sC)) {
            dispPos = pPos->load(std::memory_order_relaxed);
            dispFm  = pFm->load(std::memory_order_relaxed);
            aA = pMorphAAmt->load(std::memory_order_relaxed);
            sA = pMorphAShift->load(std::memory_order_relaxed);
            aB = pMorphBAmt->load(std::memory_order_relaxed);
            sB = pMorphBShift->load(std::memory_order_relaxed);
            aC = pMorphCAmt->load(std::memory_order_relaxed);
            sC = pMorphCShift->load(std::memory_order_relaxed);
        }

        displayOscillator.setWavetablePosition(dispPos);
        displayOscillator.setFMAmount(dispFm);
        displayOscillator.setFMWaveform(fmWave);
        displayOscillator.setFMRatio(fmRatio);
        displayOscillator.setMorphA(mA, aA, sA);
        displayOscillator.setMorphB(mB, aB, sB);
        displayOscillator.setMorphC(mC, aC, sC);
        displayOscillator.generateSingleCycle(buffer);

        displaySpectralMorph.processSingleCycleForDisplay(buffer, mA, aA, sA, mB, aB, sB, mC, aC, sC);
    }

    ColorIREngine& getColorEngine() { return colorEngine; }
    const ColorIREngine& getColorEngine() const { return colorEngine; }

    // ★ Ver2.0: GUI のノブ表示用「変調後ライブ値」（表示専用・ロックフリー）
    float getLiveDestMod(int dest) const noexcept { return voiceManager.getLiveDestMod(dest); }
    // ★ Ver2.0: フィルターカーブをエンベロープに追従させるためのライブ値
    float getLiveFilterEnv(int ab) const noexcept { return voiceManager.getLiveFilterEnv(ab); }

    // ★ Ver2.2b: LFO / MSEG のカーブ表示用の再生位置（0..1。表示専用・ロックフリー）
    float getLiveLfoPhase(int i) const noexcept { return voiceManager.getLiveLfoPhase(i); }
    float getLiveMsegPhase(int i) const noexcept { return voiceManager.getLiveMsegPhase(i); }
    // ★ Ver2.2e: Mod Env のカーブ表示用（値 0..1 と ADSR のどの区間か）
    float getLiveModEnvValue(int i) const noexcept { return voiceManager.getLiveModEnvValue(i); }
    int   getLiveModEnvStage(int i) const noexcept { return voiceManager.getLiveModEnvStage(i); }

    // ★ GUI スケーリング (SPECTRA8 準拠)
    int getSavedEditorWidth() const noexcept { return savedEditorWidth; }
    int getSavedEditorHeight() const noexcept { return savedEditorHeight; }
    void setSavedEditorSize(int w, int h) noexcept
    {
        savedEditorWidth = w;
        savedEditorHeight = h;
    }

    // ★ Ver2.0: getActiveMidiNotes() は未使用かつ
    //   「オーディオスレッドが握るロックを GUI から奪う + vector のコピー」で
    //   リアルタイム性を損なうため削除した。Arp へは processBlock 内で
    //   事前確保済みの arpNotesScratch を渡している。

    void loadCustomWavetable(const juce::File& file);
    void loadEmbeddedWavetable(const juce::String& name);
    void loadFactoryWavetable(int index);

    // ★ Formula Preview Mode: 本体波形を変更せず、プレビュー試聴時のみ優先波形をボイスに指示する
    void setFormulaPreview(bool active, const juce::File& tempFile)
    {
        if (active && tempFile.existsAsFile())
        {
            voiceManager.loadPreviewWavetable(tempFile);
            voiceManager.setFormulaPreviewActive(true);
            displayOscillator.setFormulaPreviewActive(true);
        }
        else
        {
            voiceManager.setFormulaPreviewActive(false);
            displayOscillator.setFormulaPreviewActive(false);
        }
    }

    // ★ 追加: Formulaジェネレーターの「Play Preview」用。
    //   ロックフリーにメッセージスレッドから要求 → 次の processBlock で
    //   noteOn し、一定時間後に自動で noteOff する。
    void triggerPreviewNote(int midiNote = 57, float velocity = 0.85f, int durationMs = 2200)
    {
        previewVelocity.store(velocity, std::memory_order_relaxed);
        previewDurationMs.store(durationMs, std::memory_order_relaxed);
        previewNoteRequest.store(midiNote, std::memory_order_release);
    }

    void setUserFolders(const juce::StringArray& folders);
    juce::StringArray getUserFolders() const { return userWavetableFolders; }

    void setFavorites(const juce::StringArray& favs);
    juce::StringArray getFavorites() const { return favoriteWavetables; }

    // ★ Panic ボタン用: GUI スレッドからロックフリーで全音即時停止＆全DSP状態クリアを要求
    void requestPanic() noexcept { panicRequested.store(true, std::memory_order_release); }
    void performPanicReset() noexcept;

    MsegState msegStates[2];
    Mseg& getMsegEngine(int index) { return voiceManager.getMsegEngine(index); }

    // ★ Phase 4: GUI / プリセットロードからの MSEG 更新を SpinLock 保護のステージング領域へ安全にコミット
    //   オーディオスレッドは msegStates に直接触れず、tryLock でティアリングゼロのコピーを取得する
    void commitMsegState(int idx, const MsegState& st) noexcept
    {
        if (idx < 0 || idx >= 2) return;
        {
            const juce::SpinLock::ScopedLockType lock(msegTransferLock);
            msegAudioPending[(size_t)idx] = st;
        }
        msegGeneration.fetch_add(1, std::memory_order_release);
    }

    std::atomic<bool> presetLoadedFlag{ false };
    std::atomic<bool> forceScopeUpdate{ false };
    bool isCustomWavetableLoaded() const { return customWavetableLoaded.load(); }
    juce::String getCustomWavetablePath() const { return currentCustomWavetablePath; }
    int getFactoryIndex() const { return (int)pWave->load(); }
    int getArpCurrentStep() const noexcept       { return arpeggiator.getCurrentStep(); }
    int getArpCurrentEuclidStep() const noexcept { return arpeggiator.getCurrentEuclidStep(); }

    // ★ ヘッダー最終 OUT メーター & Limiter GR 表示用 (ロックフリー Peak/MinGain 取り出し)
    void consumeOutputMeter(float& outPeakL, float& outPeakR, float& outMinGain, bool& outLimiterOn) noexcept
    {
        outPeakL     = meterPeakL.exchange(0.0f, std::memory_order_relaxed);
        outPeakR     = meterPeakR.exchange(0.0f, std::memory_order_relaxed);
        outMinGain   = meterMinGain.exchange(1.0f, std::memory_order_relaxed);
        outLimiterOn = meterLimiterOn.load(std::memory_order_relaxed);
    }

    struct StepSeqRndPattern {
        int loopStart = 1;
        int loopEnd = 16;
        std::array<float, 16> vel {};
        std::array<float, 16> dur {};
        std::array<int, 16> oct {};
        std::array<bool, 16> act {};
    };

    // ★ 変更：ID（番号）ではなく、プリセットの「名前」を記憶する
    juce::String lastSelectedPresetName = "Init";

    // ★ GENERATE機能の対象カテゴリマスク (Bit 0:Bass, 1:Brass, 2:Leads, 3:Mallets, 4:Organ, 5:Pads, 6:Plucks)
    int generateCategoryMask = 0x7F;

private:
    juce::AudioProcessorValueTreeState apvts;
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    ColorIREngine colorEngine;
    PolyVoiceManager voiceManager;

    // ★ 追加: プレビュー再生の状態 (ロックフリー、processBlock 内で消費)
    std::atomic<bool>  panicRequested{ false };
    std::atomic<int>   previewNoteRequest{ -1 };
    std::atomic<int>   previewActiveNote{ -1 };
    std::atomic<int>   previewSamplesRemaining{ 0 };
    std::atomic<int>   previewTotalSamples{ 0 };
    std::atomic<float> previewVelocity{ 0.85f };
    std::atomic<int>   previewDurationMs{ 900 };
    ZeroLatencyLimiter masterLimiter;
    std::atomic<float> meterPeakL{ 0.0f };
    std::atomic<float> meterPeakR{ 0.0f };
    std::atomic<float> meterMinGain{ 1.0f };
    std::atomic<bool>  meterLimiterOn{ true };
    WavetableOscillator displayOscillator; // ★ Phase 4: GUI スレッド専用の波形表示オシレータ（共有ロックフリースロット使用）
    SpectralMorphProcessor displaySpectralMorph;

    // ==========================================================================
    // ★ Ver2.2: ノートに依存しないグローバル LFO / MSEG クロック
    //
    //   LFO / MSEG の実体はボイスのメンバーなので、従来はボイスが発音中しか
    //   位相が進まなかった。Free モードなのに
    //     - ノートを離すと位相が止まる
    //     - ボイスごとに位相が発散する
    //     - GUI のライブ表示がノート毎にワープし、無音時は 0 へ落ちる
    //   という状態だったため、ここに「常に回り続ける基準クロック」を持つ。
    //
    //   用途は 2 つ。
    //     1) Free モードのノートオン時、ボイス側の位相をここへ合わせる
    //     2) 発音していないときの GUI ライブ表示をここから作る
    //   音そのものは従来どおりボイス側の LFO が生成する。
    // ==========================================================================
    std::array<Lfo, 3>  globalLfos;
    std::array<Mseg, 2> globalMsegs;
    void advanceGlobalModClocks(int numSamples, double bpm);
    void publishIdleModsForDisplay();

    // ★④ FX エンジン（最終ミックスに対して1回だけ処理＝軽量）
    DimensionChorus fxChorus;
    StereoDelay fxDelay;
    SimpleReverb fxReverb;
    AmpSim fxAmp; // ★Ver2.0

    // ==========================================================================
    // ★ Ver2.2e: SUB 専用バス用のエフェクト
    //
    //   SUB の NO FX が ON のとき、サブは専用バスへ分岐してマスターの
    //   チェーンを迂回する。そのうえで「この効果だけはサブにも掛けたい」を
    //   個別に選べるようにするため、専用のインスタンスをここに持つ。
    //   Chorus / Delay / Reverb は状態を持つので本線と共有できない。
    //
    //   既定はすべてバイパスなので、使わない限り処理は一切走らない
    //   （＝ CPU 追加コストはゼロ）。
    // ==========================================================================
    DimensionChorus  subChorus;
    StereoDelay      subDelay;
    SimpleReverb     subReverb;
    AmpSim           subAmp;
    OttMultiband     subOtt;
    SootheResonance  subSoothe;
    struct LiveFxParams {
        float ottDepth = 0.0f;
        float sootheDepth = 0.0f, sootheFocus = 0.0f;
        float choMix = 0.0f, choDepth = 0.0f, choSpeed = 0.5f, choWidth = 1.0f, choTone = 0.5f;
        float dlyTime = 0.25f, dlyFb = 0.0f, dlyMix = 0.0f, dlyDamp = 0.3f, dlyDuck = 0.5f;
        int   dlySync = 0; bool dlyPing = false;
        float revMix = 0.0f, revSize = 0.5f, revWidth = 1.0f, revDecay = 0.5f, revDamp = 0.3f, revPre = 0.01f;
        int   ampType = 0; float ampDrive = 0.0f, ampMix = 0.0f, ampTone = 0.5f, ampPres = 0.5f;
    };
    void processSubBusFx(juce::AudioBuffer<float>& sub, int numSamples, double bpm, const LiveFxParams& fx);

    // ★ Ver2.0: SUB BYPASS FX 用のサブ専用バス（FX チェーンを迂回してマスター直前で合流）
    juce::AudioBuffer<float> subBusBuffer;

    std::array<float, 512> outputScopeData;
    std::array<float, 512> tempScopeBuffer;
    int scopeWriteIndex = 0;

    std::vector<int> activeMidiNotes;
    std::mutex midiNotesMutex;

    // ★ Ver2.0 CPU: オーディオスレッドでのヒープ確保を排除するための事前確保バッファ
    std::vector<float> arpEnvScratch;   // 旧 dummyEnv
    std::vector<int>   arpNotesScratch; // 旧 currentNotes

    // ★ Ver2.0: FX / マスター系のスムージング（従来は生の atomic 値を直接使用）
    juce::SmoothedValue<float> smChoMix, smChoDepth, smChoSpeed;
    juce::SmoothedValue<float> smChoWidth, smChoTone;
    juce::SmoothedValue<float> smDlyTime, smDlyFb, smDlyMix, smDlyDamp, smDlyDuck;
    juce::SmoothedValue<float> smRevMix, smRevSize, smRevWidth, smRevDecay, smRevDamp, smRevPreDelay;
    juce::SmoothedValue<float> smAmpDrive, smAmpMix, smAmpTone, smAmpPresence;
    juce::SmoothedValue<float> smLimitCeil;
    juce::SmoothedValue<float> smColorMix, smColorIrVol, smColorPreHp, smColorPostHp;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler4x;
    int currentOversamplingMode = 0;
    double baseSampleRate = 44100.0;
    int baseBlockSize = 512;

    juce::String currentCustomWavetablePath;
    juce::StringArray userWavetableFolders;
    juce::StringArray favoriteWavetables;
    std::atomic<bool> customWavetableLoaded{ false };

    // ==========================================================================
    // ★ Ver2.5 (G1): ウェーブテーブルのロードをオーディオスレッドから追い出す
    //
    //   従来は processBlock の中で voiceManager.loadFactoryWavetable() を
    //   直接呼んでいた。その中身は
    //     ・64フレーム x 2048サンプルを sin/pow で生成
    //     ・5.24MB のバッファを 10 レベルぶん確保してコピー
    //     ・removeAllJobs(true, 10) = 最大 10ms のブロッキング待ち
    //   なので、波形を切り替えた瞬間に必ずドロップアウトしていた。
    //   ここではフラグを立てるだけにして、実際の処理はメッセージスレッドで行う。
    // ==========================================================================
    std::atomic<int> pendingWavetableIndex{ -1000 }; // -1000 = 予約なし
    std::atomic<int> pendingLatencySamples{ -1 };    // ★ Phase 4: RT安全なレイテンシ通知用 (-1 = 通知なし)
    void handleAsyncUpdate() override;

    std::atomic<int> loadedWaveIdx{ -1000 };

    // ★ Phase 4: スレッドセーフ MSEG 転送スロット（msegStates は GUI 専用、Audio は tryLock のみ）
    mutable juce::SpinLock msegTransferLock;
    MsegState msegAudioPending[2];
    std::atomic<uint32_t> msegGeneration{ 1 };
    uint32_t lastMsegGen = 0;

    // 互換保持用（未使用）
    uint32_t computeMsegHash() const noexcept;
    uint32_t lastMsegHash = 0xFFFFFFFFu;


    std::atomic<float>* pOscOn = nullptr; std::atomic<float>* pWave = nullptr; std::atomic<float>* pPos = nullptr;
    std::atomic<float>* pOscLevel = nullptr; std::atomic<float>* pOscPitch = nullptr;
    std::atomic<float>* pPDecayAmt = nullptr; std::atomic<float>* pPDecayTime = nullptr;
    std::atomic<float>* pFm = nullptr; std::atomic<float>* pFmWave = nullptr;
    std::atomic<float>* pMorphAMode = nullptr; std::atomic<float>* pMorphAAmt = nullptr; std::atomic<float>* pMorphAShift = nullptr;
    std::atomic<float>* pMorphBMode = nullptr; std::atomic<float>* pMorphBAmt = nullptr; std::atomic<float>* pMorphBShift = nullptr;
    std::atomic<float>* pMorphCMode = nullptr; std::atomic<float>* pMorphCAmt = nullptr; std::atomic<float>* pMorphCShift = nullptr;
    std::atomic<float>* pUni = nullptr; std::atomic<float>* pDetune = nullptr; std::atomic<float>* pWidth = nullptr; std::atomic<float>* pDrift = nullptr;
    std::atomic<float>* pDetuneMode = nullptr; // ★Ver2.0
    std::atomic<float>* pSubOn = nullptr; std::atomic<float>* pSubWave = nullptr; std::atomic<float>* pSubVol = nullptr; std::atomic<float>* pSubPitch = nullptr;
    // ★ Ver2.3: ルーティング。添字は 0=DIST 1=FILTER 2=OTT 3=SOOTHE 4=CHORUS 5=DELAY 6=REVERB 7=AMP
    enum RouteSlot { RtDist = 0, RtFilter, RtOtt, RtSoothe, RtChorus, RtDelay, RtReverb, RtAmp, RtCount };
    std::array<std::atomic<float>*, RtCount> pRouteOsc {}, pRouteSub {};
    bool routeOsc(int slot) const noexcept { return pRouteOsc[(size_t)slot]->load(std::memory_order_relaxed) > 0.5f; }
    bool routeSub(int slot) const noexcept { return pRouteSub[(size_t)slot]->load(std::memory_order_relaxed) > 0.5f; } // ★Ver2.0

    std::atomic<float>* pFltAType = nullptr; std::atomic<float>* pFltACutoff = nullptr; std::atomic<float>* pFltAReso = nullptr;
    std::atomic<float>* pFltBType = nullptr; std::atomic<float>* pFltBCutoff = nullptr; std::atomic<float>* pFltBReso = nullptr;
    std::atomic<float>* pFltAOn = nullptr; std::atomic<float>* pFltBOn = nullptr; // ★Ver2.0
    std::atomic<float>* pFltAFormant = nullptr; std::atomic<float>* pFltACombMix = nullptr; std::atomic<float>* pFltASlope = nullptr;
    std::atomic<float>* pFltBFormant = nullptr; std::atomic<float>* pFltBCombMix = nullptr; std::atomic<float>* pFltBSlope = nullptr;
    std::atomic<float>* pFltRouting = nullptr; std::atomic<float>* pFltMix = nullptr;
    std::atomic<float>* pFltAEnvAmt = nullptr; std::atomic<float>* pFltBEnvAmt = nullptr;

    std::atomic<float>* pDrive = nullptr; std::atomic<float>* pShpAmt = nullptr; std::atomic<float>* pShpRate = nullptr; std::atomic<float>* pShpBit = nullptr;
    std::atomic<float>* pGain = nullptr; std::atomic<float>* pGlide = nullptr; std::atomic<float>* pLegato = nullptr;
    std::atomic<float>* pMasterPitch = nullptr; // ★①マスターピッチ
    std::atomic<float>* pPbUp = nullptr;         // ★Upピッチベンドレンジ(半音)
    std::atomic<float>* pPbDown = nullptr;       // ★Downピッチベンドレンジ(半音)
    std::atomic<float>  pitchBendSemitones { 0.0f }; // ★リアルタイムPBセミトーン値
    std::atomic<float>* pVib = nullptr;          // ★ビブラート深さ(半音)
    std::atomic<float>  modWheelNorm { 0.0f };   // ★リアルタイムModulationホイール値 (0.0..1.0)
    std::atomic<float>* pScaleOn = nullptr; std::atomic<float>* pScaleKey = nullptr; std::atomic<float>* pScaleType = nullptr; // ★Ver2.0
    std::atomic<float>* pFmRatio = nullptr; std::atomic<float>* pVelSens = nullptr; std::atomic<float>* pVelSmooth = nullptr; std::atomic<float>* pVelGateN = nullptr; std::atomic<float>* pVelGateSmooth = nullptr; std::atomic<float>* pTrigRanSmooth = nullptr; // ★Config系
    std::atomic<float>* pOversampling = nullptr; // ★ Phase 3: オーバーサンプリング (1x, 2x, 4x)
    std::atomic<float>* pAAtk = nullptr; std::atomic<float>* pADec = nullptr; std::atomic<float>* pASus = nullptr; std::atomic<float>* pARel = nullptr;
    std::atomic<float>* pFAtkA = nullptr; std::atomic<float>* pFDecA = nullptr; std::atomic<float>* pFSusA = nullptr; std::atomic<float>* pFRelA = nullptr;
    std::atomic<float>* pFAtkB = nullptr; std::atomic<float>* pFDecB = nullptr; std::atomic<float>* pFSusB = nullptr; std::atomic<float>* pFRelB = nullptr;

    std::atomic<float>* pColorOn = nullptr; std::atomic<float>* pColorType = nullptr;
    std::atomic<float>* pColorMix = nullptr; std::atomic<float>* pColorIrVol = nullptr;
    std::atomic<float>* pColorPreHp = nullptr; std::atomic<float>* pColorPostHp = nullptr;
    std::atomic<float>* pColorAtk = nullptr; std::atomic<float>* pColorDec = nullptr;
    std::atomic<float>* pColorTilt = nullptr; std::atomic<float>* pColorSpread = nullptr; // ★Ver2.0
    std::atomic<float>* pColorWater = nullptr; std::atomic<float>* pColorSizzle = nullptr; // ★Ver2.7 (B006)
    std::atomic<float>* pColorMetal = nullptr; std::atomic<float>* pColorCleanUp = nullptr;
    std::atomic<float>* pOttDepth = nullptr; std::atomic<float>* pOttTime = nullptr;
    std::atomic<float>* pOttUp = nullptr; std::atomic<float>* pOttDown = nullptr;
    std::atomic<float>* pOttGain = nullptr;
    // ★ Ver2.0 OTT 追加パラメータ
    std::atomic<float>* pOttOn = nullptr;
    std::atomic<float>* pOttGate = nullptr; std::atomic<float>* pOttXLo = nullptr; std::atomic<float>* pOttXHi = nullptr;
    std::array<std::atomic<float>*, 3> pOttBandUp{}, pOttBandDn{}, pOttBandGain{};

    std::atomic<float>* pSootheOn = nullptr;    // ★Ver2.0
    std::atomic<float>* pSootheDepth = nullptr; // ★Ver2.0
    std::atomic<float>* pSootheSelectivity = nullptr; std::atomic<float>* pSootheSharpness = nullptr; std::atomic<float>* pSootheFocus = nullptr;
    std::atomic<float>* pArpWave = nullptr; std::atomic<float>* pArpMode = nullptr;
    std::atomic<float>* pArpSpeed = nullptr; std::atomic<float>* pArpPitch = nullptr;
    std::atomic<float>* pArpLevel = nullptr;
    std::atomic<float>* pArpStrum = nullptr; std::atomic<float>* pArpFlourish = nullptr; // ★Ver2.7 (B006)
    std::atomic<float>* pArpCresc = nullptr;
    std::atomic<float>* pArpRange = nullptr;
    std::atomic<float>* pArpSync = nullptr; std::atomic<float>* pArpBeat = nullptr;

    // ★ 新設: 最強アルペジエイター (Advanced Poly/Mono Arpeggiator)
    Arpeggiator arpeggiator;
    std::atomic<float>* pMainArpOn = nullptr;
    std::atomic<float>* pMainArpLatch = nullptr;
    std::atomic<float>* pMainArpSync = nullptr;
    std::atomic<float>* pMainArpPattern = nullptr;
    std::atomic<float>* pMainArpBeat = nullptr;
    std::atomic<float>* pMainArpRateFree = nullptr;
    std::atomic<float>* pMainArpGate = nullptr;
    std::atomic<float>* pMainArpSwing = nullptr;
    std::atomic<float>* pMainArpOctaves = nullptr;
    std::atomic<float>* pMainArpOffset = nullptr;
    std::atomic<float>* pMainArpRepeat = nullptr;
    std::atomic<float>* pMainArpAccent = nullptr;
    std::atomic<float>* pMainArpEuclidOn = nullptr;
    std::atomic<float>* pMainArpEuclidSteps = nullptr;
    std::atomic<float>* pMainArpEuclidHits = nullptr;
    std::atomic<float>* pMainArpEuclidOffset = nullptr;
    std::atomic<float>* pMainArpEuclidSyncRnd = nullptr;
    std::atomic<float>* pMainArpEuclidSyncRate = nullptr;
    std::atomic<int> pendingRandomEuclidOffset { -1 };
    int activeEuclidRndOffset = 0;
    uint32_t euclidRndRequestedGen = 0;
    std::atomic<uint32_t> euclidRndRequestedGenAtomic { 0 };
    std::atomic<uint32_t> euclidRndAppliedGen { 0 };
    int64_t lastEuclidSyncCycle = -1;
    double freeEuclidBeatAccum = 0.0;
    std::atomic<float>* pMainArpHumanVel = nullptr;
    std::atomic<float>* pMainArpHumanTime = nullptr;
    std::atomic<float>* pMainArpStepOn = nullptr;
    std::atomic<float>* pMainArpStepSyncRnd = nullptr;
    std::atomic<float>* pMainArpStepSyncRate = nullptr;
    int64_t lastStepSyncCycle = -1;
    double freeStepBeatAccum = 0.0;
    juce::SpinLock stepSeqRndLock;
    std::atomic<bool> pendingStepSeqRndFlag { false };
    StepSeqRndPattern pendingStepSeqPattern;
    uint32_t stepSeqRndRequestedGen = 0;
    std::atomic<uint32_t> stepSeqRndRequestedGenAtomic { 0 };
    std::atomic<uint32_t> stepSeqRndAppliedGen { 0 };
    StepSeqRndPattern activeStepSeqPattern;
    juce::Random arpSyncRng;
    std::atomic<float>* pMainArpLoopStart = nullptr;
    std::atomic<float>* pMainArpLoopEnd = nullptr;
    std::array<std::atomic<float>*, 16> pMainArpStepVel {}, pMainArpStepGate {}, pMainArpStepAct {}, pMainArpStepTie {}, pMainArpStepOct {};

    std::atomic<float>* pLimitOn = nullptr;
    std::atomic<float>* pLimitCeil = nullptr;

    // ★④ FX パラメータ
    std::atomic<float>* pChoOn = nullptr; std::atomic<float>* pChoMix = nullptr; std::atomic<float>* pChoDepth = nullptr; std::atomic<float>* pChoSpeed = nullptr;
    std::atomic<float>* pChoWidth = nullptr; std::atomic<float>* pChoTone = nullptr;
    std::atomic<float>* pDlyOn = nullptr; std::atomic<float>* pDlyTime = nullptr; std::atomic<float>* pDlyFb = nullptr; std::atomic<float>* pDlyMix = nullptr; std::atomic<float>* pDlyDamp = nullptr; std::atomic<float>* pDlyPing = nullptr;
    std::atomic<float>* pDlyDuck = nullptr; std::atomic<float>* pDlySync = nullptr;
    std::atomic<float>* pRevOn = nullptr; std::atomic<float>* pRevMix = nullptr; std::atomic<float>* pRevSize = nullptr; std::atomic<float>* pRevWidth = nullptr; std::atomic<float>* pRevDecay = nullptr;
    std::atomic<float>* pRevDamp = nullptr; std::atomic<float>* pRevPreDelay = nullptr;
    std::atomic<float>* pAmpOn = nullptr; std::atomic<float>* pAmpType = nullptr; std::atomic<float>* pAmpDrive = nullptr; std::atomic<float>* pAmpMix = nullptr;
    std::atomic<float>* pAmpTone = nullptr; std::atomic<float>* pAmpPresence = nullptr;
    std::array<std::atomic<float>*, kNumFxSlots> pFxOrd = {}; // ★FXチェーン順
    std::atomic<float>* pMaxVoices = nullptr;
    std::atomic<float>* pColorTheme = nullptr; // ★Ver2.0 (プリセット保存から除外するため保持)

    std::array<std::atomic<float>*, 3> pModOn, pModAtk, pModDec, pModSus, pModRel, pModAmt;
    std::array<std::atomic<float>*, 3> pModSpeed; // ★ Ver2.2e
    std::array<std::atomic<float>*, 3> pLfoOn, pLfoWave, pLfoSync, pLfoRate, pLfoBeat, pLfoAmt, pLfoTrig;
    std::array<std::atomic<float>*, 2> pMsegOn, pMsegSync, pMsegRate, pMsegBeat, pMsegAmt, pMsegTrig;
    std::array<std::atomic<float>*, 2> pMsegLoop; // ★ Ver2.2b
    std::array<std::atomic<float>*, 3> pLfoSmooth, pLfoDelay; // ★ Ver2.4
    std::array<std::atomic<float>*, 2> pMsegDelay;            // ★ Ver2.4

    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixSrc;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixDest;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixAmt;
    std::array<std::atomic<float>*, kNumMatrixSlots> pMatrixBip; // ★Ver2.0 レーン毎の極性

    juce::SmoothedValue<float> smoothedGain;

    // ★ GUI スケーリング (SPECTRA8 準拠)
    int savedEditorWidth{ 1180 };
    int savedEditorHeight{ 800 };

    float lastOscFreq = -1.0f;
    int lastModeA = -1, lastModeB = -1, lastModeC = -1;

    juce::String serializeMsegState(const MsegState& state) {
        juce::String result;
        for (int i = 0; i < state.numPoints; ++i) {
            result << state.points[i].x << "," << state.points[i].y << "," << state.points[i].curve;
            if (i < state.numPoints - 1) result << ";";
        }
        return result;
    }

    MsegState deserializeMsegState(const juce::String& str) {
        MsegState state;
        if (str.isEmpty()) return state;

        juce::StringArray parts;
        parts.addTokens(str, ";", "");
        state.numPoints = std::min(MAX_MSEG_POINTS, parts.size());
        for (int i = 0; i < state.numPoints; ++i) {
            juce::StringArray vals;
            vals.addTokens(parts[i], ",", "");
            if (vals.size() >= 3) {
                state.points[i].x = vals[0].getFloatValue();
                state.points[i].y = vals[1].getFloatValue();
                state.points[i].curve = vals[2].getFloatValue();
            }
        }
        return state;
    }

    juce::String serializeChord(const std::vector<int>& notes) {
        juce::StringArray strArr;
        for (int n : notes) strArr.add(juce::String(n));
        return strArr.joinIntoString(",");
    }

    std::vector<int> deserializeChord(const juce::String& str) {
        std::vector<int> notes;
        if (str.isEmpty()) return notes;
        juce::StringArray strArr;
        strArr.addTokens(str, ",", "");
        for (auto& s : strArr) notes.push_back(s.getIntValue());
        return notes;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavetableAudioProcessor)
};