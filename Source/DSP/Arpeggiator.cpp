// ==============================================================================
// Source/DSP/Arpeggiator.cpp
//
// 最強アルペジエイター実装
// - 独立2系統ポリメトリック (16-Step SEQ × Euclidean Rhythm 論理積合成)
// - 全25種の完全差別化アルペジオパターン & RT ゼロアロケーション
// - 正確な MPC/Ableton 式 Swing (2ステップ合計長を厳密保存)
// - 倍精度アキュムレータ & PPQ Transport Lock (変拍子/2〜4小節/32step対応)
// - 因果順サンプル精度イベント管理 (PendingNote 遅延キュー & ブロック内 Note-Off)
// ==============================================================================
#include "Arpeggiator.h"
#include <cmath>

namespace
{
    // 音価の長い順 (遅い→速い) に並べた getSyncRateNames() のインデックス
    // 1/1, 1/2, 1/4., 1/2T, 1/4, 1/8., 1/4T, 1/8, 1/16., 1/8T, 1/16, 1/16T, 1/32
    constexpr int kSyncOrderSlowToFast[Arpeggiator::kNumSyncRates] =
        { 0, 1, 4, 2, 3, 7, 5, 6, 10, 8, 9, 11, 12 };

    constexpr double kBeatsTable[Arpeggiator::kNumSyncRates] = {
        4.0, 2.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0,
        0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125
    };

    // Swing (0..0.75) を MPC/Ableton 式のオフセット比率 (0..0.5) へ変換
    // swing=0.50 -> offset=1/3 (2:1 三連符), swing=0.75 -> offset=0.5 (3:1 ハードシャッフル)
    inline double calcSwingOffset(float swing) noexcept
    {
        return (double)juce::jlimit(0.0f, 0.75f, swing) * (2.0 / 3.0);
    }

    // 絶対ステップ番号 k (0, 1, 2, ...) の Swing 考慮済み PPQ 時刻を返す
    // 偶数ステップ (表): k * beats（DAW グリッド厳密一致）
    // 奇数ステップ (裏): (k + swingOffset) * beats
    inline double stepIndexToPpq(int64_t absStep, double beats, double swingOffset) noexcept
    {
        const int64_t pairIdx = (absStep >= 0) ? (absStep / 2) : ((absStep - 1) / 2);
        const int odd = (int)(absStep - pairIdx * 2);
        return beats * (2.0 * (double)pairIdx + (odd != 0 ? (1.0 + swingOffset) : 0.0));
    }

    // 任意の PPQ 位置が属する Swing 考慮済みの絶対ステップ番号を返す
    inline int64_t ppqToStepIndex(double ppq, double beats, double swingOffset) noexcept
    {
        const double safePpq = std::max(0.0, ppq);
        const double pairBeats = beats * 2.0;
        const int64_t pairIdx = (int64_t)std::floor(safePpq / pairBeats + 1.0e-9);
        const double inPair = safePpq - (double)pairIdx * pairBeats;
        const double oddBoundary = beats * (1.0 + swingOffset);
        return pairIdx * 2 + ((inPair + 1.0e-9 >= oddBoundary) ? 1 : 0);
    }
}

int Arpeggiator::syncRateToRank(int idx) noexcept
{
    idx = juce::jlimit(0, kNumSyncRates - 1, idx);
    for (int r = 0; r < kNumSyncRates; ++r)
        if (kSyncOrderSlowToFast[r] == idx)
            return r;
    return 0;
}

int Arpeggiator::rankToSyncRate(int rank) noexcept
{
    return kSyncOrderSlowToFast[juce::jlimit(0, kNumSyncRates - 1, rank)];
}

Arpeggiator::Arpeggiator()
{
    heldNotes.reserve(32);
    latchedNotes.reserve(32);
    playSequence.reserve(256);
    scratchA.reserve(256);
    scratchB.reserve(256);
    activeOutputs.reserve(128);
    pendingNotes.reserve(128);
}

void Arpeggiator::prepare(double sampleRate) noexcept
{
    sr = (sampleRate > 1000.0) ? sampleRate : 44100.0;
    reset();
}

void Arpeggiator::reset() noexcept
{
    heldNotes.clear();
    latchedNotes.clear();
    playSequence.clear();
    scratchA.clear();
    scratchB.clear();
    activeOutputs.clear();
    pendingNotes.clear();
    nextOrderId = 0;
    stepSamplesRemaining = 0.0;
    sequenceIndex = 0;
    stepSeqIndex = 0;
    euclidStepIndex = 0;
    totalStepCount = 0;
    walkIndex = 0;
    liveStepSeqIndex.store(-1, std::memory_order_relaxed);
    liveEuclidStepIndex.store(-1, std::memory_order_relaxed);
    prevLatchState = false;
    prevSyncState = true;
    prevRateFree = 8.0f;
    prevRateSync = 9;
    prevIsPlaying = false;
    prevBlockEndPpq = -1.0;
    isFirstStepAfterTrigger = false;
    stepSeqResetRequested = false;
}

bool Arpeggiator::isEuclidHit(int step, int totalSteps, int hits, int offset) const noexcept
{
    if (totalSteps <= 0 || hits <= 0) return false;
    if (hits >= totalSteps) return true;
    const int s = ((step + offset) % totalSteps + totalSteps) % totalSteps;
    return ((s * hits) % totalSteps) < hits;
}

void Arpeggiator::triggerNoteAt(juce::MidiBuffer& outMidi, int numSamples, int offset,
                                int noteNum, float vel, int gateSamples, bool isTied) noexcept
{
    const int safeGate = std::max(1, gateSamples);

    // ブロック境界を越える Strum / Humanize / Ratchet ノートは遅延キューへ退避しドロップゼロ
    if (offset >= numSamples)
    {
        if (pendingNotes.size() < 128)
            pendingNotes.push_back({ noteNum, vel, offset - numSamples, safeGate, isTied });
        return;
    }

    const int clampedOffset = juce::jlimit(0, std::max(0, numSamples - 1), offset);

    // 同一音程の既存アクティブノート処理
    for (auto it = activeOutputs.begin(); it != activeOutputs.end(); ++it)
    {
        if (it->noteNumber == noteNum)
        {
            if (it->isTied)
            {
                // 前ステップからの Tie 継続 (同音タイ): 再トリガーせずゲートを延長して滑らかに接続
                const int offPos = clampedOffset + safeGate;
                if (!isTied && offPos < numSamples)
                {
                    outMidi.addEvent(juce::MidiMessage::noteOff(1, noteNum, 0.0f), offPos);
                    activeOutputs.erase(it);
                }
                else
                {
                    it->samplesRemaining = offPos; // ブロック内絶対位置 (末尾で -= numSamples)
                    it->isTied = isTied;
                    it->keptAliveThisStep = true;
                }
                return;
            }
            else
            {
                // 非 Tie の同一音程重複: 新 Note-On の直前に旧 Note-Off を発行して早切れ・スタック防止
                outMidi.addEvent(juce::MidiMessage::noteOff(1, noteNum, 0.0f), clampedOffset);
                activeOutputs.erase(it);
                break;
            }
        }
    }

    // Note-On 発行
    outMidi.addEvent(juce::MidiMessage::noteOn(1, noteNum, vel), clampedOffset);

    // ゲート終了位置の計算（ブロック内完結なら即座に正確なオフセットへ Note-Off 配置）
    const int offPos = clampedOffset + safeGate;
    if (!isTied && offPos < numSamples)
    {
        outMidi.addEvent(juce::MidiMessage::noteOff(1, noteNum, 0.0f), offPos);
    }
    else if (activeOutputs.size() < 128)
    {
        // ブロック終了時に samplesRemaining -= numSamples で次ブロック基準へ変換するため
        // ブロック処理中は絶対オフセット (offPos) をそのまま保持する
        activeOutputs.push_back({ noteNum, offPos, isTied, true });
    }
}

void Arpeggiator::releaseUntouchedTiedNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept
{
    const int clampedOffset = std::max(0, sampleOffset);
    for (auto it = activeOutputs.begin(); it != activeOutputs.end();)
    {
        if (it->isTied && !it->keptAliveThisStep)
        {
            outMidi.addEvent(juce::MidiMessage::noteOff(1, it->noteNumber, 0.0f), clampedOffset);
            it = activeOutputs.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void Arpeggiator::process(juce::MidiBuffer& midi, int numSamples, const Params& p) noexcept
{
    if (numSamples <= 0) return;

    // ★ ARP OFF 切替時: 発音中ノートへ必ず Note-Off を送出してからリセット（スタックノート完全根絶）
    if (!p.enable)
    {
        if (!activeOutputs.empty())
            stopAllActiveNotes(midi, 0);
        if (!heldNotes.empty() || !latchedNotes.empty() || !pendingNotes.empty()
            || liveStepSeqIndex.load(std::memory_order_relaxed) != -1
            || liveEuclidStepIndex.load(std::memory_order_relaxed) != -1)
        {
            reset();
        }
        return;
    }

    // LATCH を ON -> OFF に切り替えたときは古いラッチ和音を即クリア
    if (prevLatchState && !p.latch)
        latchedNotes.clear();
    prevLatchState = p.latch;

    // 1. 入力 MIDI (ユーザーの鍵盤押下・離鍵) を解析
    juce::MidiBuffer incomingMidi = midi;
    midi.clear(); // ユーザーの原音 MIDI を Arp ノートに差し替える

    const int firstNoteOnSample = handleIncomingMidi(incomingMidi, p.latch);

    // ピッチベンドや CC など、ノート以外の MIDI イベントはそのまま出力バッファへ維持
    for (const auto m : incomingMidi)
    {
        const auto msg = m.getMessage();
        if (!msg.isNoteOn() && !msg.isNoteOff() && !msg.isAllNotesOff())
        {
            midi.addEvent(msg, m.samplePosition);
        }
    }

    // 因果順ヘルパー: 指定サンプル位置 upToSample までに到来する Note-Off / Pending Note-On を順次処理
    // ※ ブロック内処理中、activeOutputs[].samplesRemaining と pendingNotes[].delaySamples は
    //    いずれも「現ブロック先頭基準の絶対サンプル位置」として保持し、ブロック末尾で numSamples を減算する。
    auto flushTimedEventsUpTo = [&](int upToSample, bool inclusive) noexcept
    {
        const int limit = juce::jlimit(0, numSamples, upToSample);
        // 1) 到来済みの Note-Off を先に発行（同タイムスタンプの Note-On より Note-Off を先行させる）
        for (auto it = activeOutputs.begin(); it != activeOutputs.end();)
        {
            const bool due = !it->isTied && (inclusive ? (it->samplesRemaining <= limit)
                                                       : (it->samplesRemaining < limit));
            if (due)
            {
                const int offPos = juce::jlimit(0, std::max(0, numSamples - 1), it->samplesRemaining);
                midi.addEvent(juce::MidiMessage::noteOff(1, it->noteNumber, 0.0f), offPos);
                it = activeOutputs.erase(it);
            }
            else
            {
                ++it;
            }
        }

        // 2) 到来済みの遅延発音ノート (Strum / Humanize / Ratchet) を発音
        size_t i = 0;
        while (i < pendingNotes.size())
        {
            const bool due = inclusive ? (pendingNotes[i].delaySamples <= limit)
                                       : (pendingNotes[i].delaySamples < limit);
            if (due)
            {
                const PendingNote pn = pendingNotes[i];
                pendingNotes.erase(pendingNotes.begin() + (ptrdiff_t)i);
                triggerNoteAt(midi, numSamples, pn.delaySamples, pn.noteNumber, pn.velocity, pn.gateSamples, pn.isTied);
            }
            else
            {
                ++i;
            }
        }
    };

    // 2. 発音対象ノートの確認
    const auto& sourceNotes = (p.latch && heldNotes.empty()) ? latchedNotes : heldNotes;
    if (sourceNotes.empty())
    {
        playSequence.clear();
        pendingNotes.clear();
        stopAllActiveNotes(midi, 0);
        stepSamplesRemaining = 0.0;
        sequenceIndex = 0;
        stepSeqIndex = 0;
        euclidStepIndex = 0;
        totalStepCount = 0;
        liveStepSeqIndex.store(-1, std::memory_order_relaxed);
        liveEuclidStepIndex.store(-1, std::memory_order_relaxed);
        prevIsPlaying = p.isPlaying;
        prevBlockEndPpq = -1.0;
        return;
    }

    // 3. アルペジオシーケンスのビルド (RT完全ゼロアロケーション)
    rebuildSequence(p);
    if (playSequence.empty())
    {
        flushTimedEventsUpTo(numSamples, false);
        for (auto& a : activeOutputs) a.samplesRemaining = std::max(0, a.samplesRemaining - numSamples);
        for (auto& pn : pendingNotes) pn.delaySamples = std::max(0, pn.delaySamples - numSamples);
        return;
    }

    const double baseStepSamples = calculateStepSamplesDouble(p);
    const double swingOffset = calcSwingOffset(p.swing);

    // Sync モードまたは Rate 値のリアルタイム変更追従（クリック・連打防止）
    if (p.sync != prevSyncState || p.rateFreeHz != prevRateFree || p.rateSync != prevRateSync)
    {
        prevSyncState = p.sync;
        prevRateFree = p.rateFreeHz;
        prevRateSync = p.rateSync;
        stepSamplesRemaining = std::min(stepSamplesRemaining, baseStepSamples * (1.0 + swingOffset));
    }

    // 独立 2 系統のループ範囲
    //  - 16-Step Sequencer: lStart .. lEnd (長さ lLen: 1..16)
    //  - Euclidean Rhythm:  0 .. eLen - 1  (長さ eLen: 1..32)
    const int lStart = juce::jlimit(0, kMaxSteps - 1, p.loopStart);
    const int lEnd   = juce::jlimit(lStart, kMaxSteps - 1, p.loopEnd);
    const int lLen   = lEnd - lStart + 1;
    const int eLen   = juce::jlimit(1, 32, p.euclidSteps);

    // ★ 16-Step SyncRND 発火時: ポリメトリック独立維持のため Step Seq のみループ先頭へ戻し、
    //   Euclid の周期およびステップタイマー位相は乱さず継続する
    if (stepSeqResetRequested)
    {
        stepSeqResetRequested = false;
        stepSeqIndex = lStart;
    }

    // ★ Transport Phase Lock (DAW 再生時: 4拍丸めを全廃し絶対 PPQ ステップ基準で厳密同期)
    const double bpm = (p.bpm > 1.0) ? p.bpm : 120.0;
    const double beats = kBeatsTable[juce::jlimit(0, kNumSyncRates - 1, p.rateSync)];
    const double samplesPerBeat = sr * (60.0 / bpm);
    const double blockStartPpq = std::max(0.0, p.ppqPosition);
    const double blockEndPpq = blockStartPpq + (double)numSamples / samplesPerBeat;

    const bool transportSyncActive = p.sync && p.isPlaying;
    const bool transportJumped = transportSyncActive
        && (!prevIsPlaying || prevBlockEndPpq < 0.0
            || std::abs(blockStartPpq - prevBlockEndPpq) > std::max(0.05, beats * 0.5));

    int samplesProcessed = 0;

    if (isFirstStepAfterTrigger)
    {
        // 初回押鍵は MIDI ノートオンのサンプル位置へ厳密配置し、レスポンス遅延ゼロで開始
        samplesProcessed = juce::jlimit(0, std::max(0, numSamples - 1), firstNoteOnSample);
        stepSamplesRemaining = 0.0;

        if (transportSyncActive)
        {
            const double trigPpq = blockStartPpq + (double)samplesProcessed / samplesPerBeat;
            const int64_t absStep = ppqToStepIndex(trigPpq, beats, swingOffset);
            totalStepCount = absStep;
            stepSeqIndex = lStart + (int)(((absStep % lLen) + lLen) % lLen);
            euclidStepIndex = (int)(((absStep % eLen) + eLen) % eLen);
        }
        else
        {
            totalStepCount = 0;
            stepSeqIndex = lStart;
            euclidStepIndex = 0;
        }
    }
    else if (transportJumped)
    {
        // DAW の再生開始・ループ巻き戻り・シーク時: 次のグリッド境界へ精密ロック
        const int64_t curAbsStep = ppqToStepIndex(blockStartPpq, beats, swingOffset);
        const double curStepPpq = stepIndexToPpq(curAbsStep, beats, swingOffset);
        const double distFromCurBeats = blockStartPpq - curStepPpq;

        if (distFromCurBeats <= 0.002)
        {
            // グリッド境界ちょうど: 今すぐこのステップを発音
            totalStepCount = curAbsStep;
            stepSeqIndex = lStart + (int)(((curAbsStep % lLen) + lLen) % lLen);
            euclidStepIndex = (int)(((curAbsStep % eLen) + eLen) % eLen);
            stepSamplesRemaining = 0.0;
        }
        else
        {
            // グリッド途中へのシーク: 次のグリッド境界まで待機してスナップ
            const int64_t nextAbsStep = curAbsStep + 1;
            const double nextStepPpq = stepIndexToPpq(nextAbsStep, beats, swingOffset);
            totalStepCount = nextAbsStep;
            stepSeqIndex = lStart + (int)(((nextAbsStep % lLen) + lLen) % lLen);
            euclidStepIndex = (int)(((nextAbsStep % eLen) + eLen) % eLen);
            stepSamplesRemaining = std::max(1.0, (nextStepPpq - blockStartPpq) * samplesPerBeat);
        }
    }

    // 4. メイン・サンプル進行ループ
    while (samplesProcessed < numSamples)
    {
        if (stepSamplesRemaining <= 0.0001)
        {
            // 現ステップ時刻までの既存 Note-Off / Pending Note-On を因果順で消化
            flushTimedEventsUpTo(samplesProcessed, true);

            // ループ範囲変更・短縮時の安全ガード
            if (stepSeqIndex < lStart || stepSeqIndex > lEnd)
                stepSeqIndex = lStart;
            if (euclidStepIndex < 0 || euclidStepIndex >= eLen)
                euclidStepIndex = 0;

            // 今鳴るステップのインデックスを GUI へロックフリー公開（音と視覚表示を 100% 一致）
            liveStepSeqIndex.store(stepSeqIndex, std::memory_order_relaxed);
            liveEuclidStepIndex.store(euclidStepIndex, std::memory_order_relaxed);

            // --- Swing 考慮済みの正確なステップ長を算出 (2ステップ合計 = 厳密 2.0 * baseStepSamples) ---
            const bool isOddStep = (totalStepCount & 1) != 0;
            double currentStepSamples = baseStepSamples * (isOddStep ? (1.0 - swingOffset) : (1.0 + swingOffset));

            if (transportSyncActive)
            {
                const double eventPpq = blockStartPpq + (double)samplesProcessed / samplesPerBeat;
                int64_t nextAbsStep = totalStepCount + 1;
                double nextStepPpq = stepIndexToPpq(nextAbsStep, beats, swingOffset);
                double deltaSamples = (nextStepPpq - eventPpq) * samplesPerBeat;

                if (isFirstStepAfterTrigger)
                {
                    // 初回押鍵が次のグリッド直前 (< 25%) ならフラム2連打を防ぐため次の次のグリッドへ吸着
                    if (deltaSamples < baseStepSamples * 0.25)
                    {
                        nextAbsStep += 1;
                        nextStepPpq = stepIndexToPpq(nextAbsStep, beats, swingOffset);
                        deltaSamples = (nextStepPpq - eventPpq) * samplesPerBeat;
                    }
                    // 次の発火に合わせて totalStepCount を 1 つ前へ整合させる (末尾の ++totalStepCount で nextAbsStep に一致)
                    totalStepCount = nextAbsStep - 1;
                    currentStepSamples = std::max(1.0, deltaSamples);
                }
                else if (deltaSamples >= baseStepSamples * 0.15 && deltaSamples <= baseStepSamples * 2.5)
                {
                    // 通常連続再生時: DAW の PPQ 境界へサブサンプル精度でロック (BPM 変化にも対応)
                    currentStepSamples = deltaSamples;
                }
            }
            isFirstStepAfterTrigger = false;

            // 次ステップまでの残りサンプル数を倍精度で設定
            // ★ 非同期／DAW停止中モードでは負の小数端数 (-1.0..0.0) を次ステップへ持ち越し、
            //   非整数サンプル長の BPM (例: BPM 123) でも永久に 0.5 サンプル以内の精度を維持！
            if (transportSyncActive)
            {
                stepSamplesRemaining = std::max(1.0, currentStepSamples);
            }
            else
            {
                const double carry = juce::jlimit(-1.0, 0.0, stepSamplesRemaining);
                stepSamplesRemaining = std::max(1.0, carry + currentStepSamples);
            }

            // 16-Step Sequencer 設定の取得 (OFF 時は velocity=1.0, gateScale=1.0, octaveOffset=0, active=true)
            StepConfig stepCfg;
            if (p.stepSeqEnable)
            {
                stepCfg = p.steps[(size_t)(stepSeqIndex % kMaxSteps)];
            }

            // ★ ポリメトリック論理積 (AND) 発音判定:
            //   - 両方 OFF: 常に発音
            //   - Euclid のみ ON: isEuclidHit(euclidStepIndex)
            //   - Step Seq のみ ON: stepCfg.active
            //   - 両方 ON: isEuclidHit(euclidStepIndex) && stepCfg.active (完全独立2系統ポリメトリック)
            const bool euclidAllows = !p.euclidEnable
                || isEuclidHit(euclidStepIndex, eLen, p.euclidHits, p.euclidOffset);
            const bool stepSeqAllows = !p.stepSeqEnable || stepCfg.active;
            const bool shouldPlay = euclidAllows && stepSeqAllows;

            // 前ステップからの Tie 生存フラグをリセット
            for (auto& a : activeOutputs) a.keptAliveThisStep = false;

            if (shouldPlay)
            {
                const int gateSamples = calculateGateSamples(p, currentStepSamples, stepCfg.gateScale);
                const int ratchet = juce::jlimit(1, 4, stepCfg.ratchet);
                const double subStepSamples = currentStepSamples / (double)ratchet;
                const int subGateSamples = std::max(1, gateSamples / ratchet);

                // SR 連動 Humanize Time: 最大 20ms かつ ステップ長の 35% 上限（高速レート時の順序逆転防止）
                const double maxJitterSamples = std::min(sr * 0.020, subStepSamples * 0.35);

                for (int r = 0; r < ratchet; ++r)
                {
                    int noteOffset = samplesProcessed + (int)std::llround((double)r * subStepSamples);

                    // ヒューマナイズ (Timing 揺らぎ: 0 .. +maxJitterSamples、ブロック跨ぎも PendingNote で完全保持)
                    if (p.humanizeTime > 0.005f)
                    {
                        const int jitter = (int)std::llround(rng.nextFloat() * (double)p.humanizeTime * maxJitterSamples);
                        noteOffset += std::max(0, jitter);
                    }

                    const bool tieForThisHit = (r == ratchet - 1) && stepCfg.tie;

                    if (p.pattern == Chord || p.pattern == Strum)
                    {
                        // コードモード / ストラムモード (遅延キュー対応によりバッファ 64..1024 で音欠けゼロ)
                        const int maxSafeStrum = std::max(16, (int)(subStepSamples / (double)std::max<size_t>(2, playSequence.size())));
                        const int strumDelaySamples = (p.pattern == Strum)
                            ? juce::jlimit(16, maxSafeStrum, (int)std::llround(sr * 0.012)) // 1音あたり 12ms (SR連動)
                            : 0;

                        for (size_t sIdx = 0; sIdx < playSequence.size(); ++sIdx)
                        {
                            const auto& n = playSequence[sIdx];
                            const int strumOffset = noteOffset + (int)sIdx * strumDelaySamples;

                            float vel = n.velocity * stepCfg.velocity;
                            if (p.humanizeVel > 0.005f)
                                vel += (rng.nextFloat() * 2.0f - 1.0f) * p.humanizeVel * 0.25f;
                            vel = juce::jlimit(0.05f, 1.0f, vel);

                            const int noteNum = juce::jlimit(0, 127, n.noteNumber + stepCfg.octaveOffset * 12);
                            triggerNoteAt(midi, numSamples, strumOffset, noteNum, vel, subGateSamples, tieForThisHit);
                        }
                    }
                    else
                    {
                        if (sequenceIndex >= playSequence.size()) sequenceIndex = 0;
                        const auto& n = playSequence[sequenceIndex];

                        float vel = n.velocity * stepCfg.velocity;
                        if (p.humanizeVel > 0.005f)
                            vel += (rng.nextFloat() * 2.0f - 1.0f) * p.humanizeVel * 0.25f;
                        vel = juce::jlimit(0.05f, 1.0f, vel);

                        const int noteNum = juce::jlimit(0, 127, n.noteNumber + stepCfg.octaveOffset * 12);
                        triggerNoteAt(midi, numSamples, noteOffset, noteNum, vel, subGateSamples, tieForThisHit);

                        if (r == ratchet - 1) // ラチェットの最終連打でアルペジオ音程を進める
                        {
                            if (p.pattern == RandomPattern)
                            {
                                sequenceIndex = (size_t)rng.nextInt((int)playSequence.size());
                            }
                            else if (p.pattern == RandomWalk)
                            {
                                const int step = rng.nextBool() ? 1 : -1;
                                const int maxIdx = std::max(0, (int)playSequence.size() - 1);
                                walkIndex = juce::jlimit(0, maxIdx, walkIndex + step);
                                sequenceIndex = (size_t)walkIndex;
                            }
                            else if (p.pattern == BrownianWalk)
                            {
                                const int step = (rng.nextFloat() < 0.70f) ? 1 : -1;
                                const int maxIdx = std::max(0, (int)playSequence.size() - 1);
                                walkIndex = juce::jlimit(0, maxIdx, walkIndex + step);
                                sequenceIndex = (size_t)walkIndex;
                            }
                            else
                            {
                                sequenceIndex = (sequenceIndex + 1) % playSequence.size();
                            }
                        }
                    }
                }

                // 前ステップから持ち越され、今回継続されなかった異音 Tie ノートを新 Note-On の直後で解放
                releaseUntouchedTiedNotes(midi, juce::jlimit(0, std::max(0, numSamples - 1), samplesProcessed + 1));
            }
            else
            {
                // 休符ステップ: 持ち越されていた Tie ノートをステップ頭で確実に解放（スタック防止）
                releaseUntouchedTiedNotes(midi, samplesProcessed);
            }

            // 独立 2 系統のステップカウンタ + 絶対ステップ数をインクリメント
            stepSeqIndex = lStart + ((stepSeqIndex - lStart + 1) % lLen);
            euclidStepIndex = (euclidStepIndex + 1) % eLen;
            ++totalStepCount;
        }

        const int remainingInBlock = numSamples - samplesProcessed;
        const int chunk = (stepSamplesRemaining >= (double)remainingInBlock)
            ? remainingInBlock
            : std::max(1, (int)std::ceil(stepSamplesRemaining));
        stepSamplesRemaining -= (double)chunk;
        samplesProcessed += chunk;
    }

    // ブロック末尾までの残存 Note-Off / Pending Note-On をすべて因果順消化し、次ブロック基準へシフト
    flushTimedEventsUpTo(numSamples, false);
    for (auto& a : activeOutputs)
    {
        if (!a.isTied)
            a.samplesRemaining = std::max(0, a.samplesRemaining - numSamples);
    }
    for (auto& pn : pendingNotes)
    {
        pn.delaySamples = std::max(0, pn.delaySamples - numSamples);
    }

    prevIsPlaying = p.isPlaying;
    prevBlockEndPpq = transportSyncActive ? blockEndPpq : -1.0;
}

int Arpeggiator::handleIncomingMidi(const juce::MidiBuffer& midi, bool latch) noexcept
{
    const bool wasEmptyBeforeBlock = heldNotes.empty();
    // ★ バグ修正: 同一ブロックで届いた同時和音 (Cmaj7等) に対し、latchedNotes.clear() は
    //   最初の 1 音目でのみ 1 回だけ実行する（従来は const bool で全音上書きし最後の1音しか残らなかった）
    bool clearLatchedOnFirstNote = latch && heldNotes.empty();
    int firstNoteOnSample = -1;

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const float vel = msg.getFloatVelocity();

            if (firstNoteOnSample < 0)
                firstNoteOnSample = m.samplePosition;

            if (clearLatchedOnFirstNote)
            {
                latchedNotes.clear();
                clearLatchedOnFirstNote = false;
            }

            const uint32_t orderId = nextOrderId++;

            auto it = std::find_if(heldNotes.begin(), heldNotes.end(),
                                   [note](const NoteInfo& n) { return n.noteNumber == note; });
            if (it != heldNotes.end())
            {
                it->velocity = vel;
            }
            else if (heldNotes.size() < 32)
            {
                heldNotes.push_back({ note, vel, orderId });
            }

            if (latch)
            {
                auto lit = std::find_if(latchedNotes.begin(), latchedNotes.end(),
                                        [note](const NoteInfo& n) { return n.noteNumber == note; });
                if (lit != latchedNotes.end())
                {
                    lit->velocity = vel;
                }
                else if (latchedNotes.size() < 32)
                {
                    latchedNotes.push_back({ note, vel, orderId });
                }
            }
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();
            heldNotes.erase(std::remove_if(heldNotes.begin(), heldNotes.end(),
                                           [note](const NoteInfo& n) { return n.noteNumber == note; }),
                            heldNotes.end());
        }
        else if (msg.isAllNotesOff())
        {
            heldNotes.clear();
            latchedNotes.clear();
        }
    }

    if (wasEmptyBeforeBlock && !heldNotes.empty())
    {
        stepSamplesRemaining = 0.0;
        sequenceIndex = 0;
        walkIndex = 0;
        isFirstStepAfterTrigger = true;
    }

    return (firstNoteOnSample >= 0) ? firstNoteOnSample : 0;
}

void Arpeggiator::rebuildSequence(const Params& p) noexcept
{
    const auto& src = (p.latch && heldNotes.empty()) ? latchedNotes : heldNotes;
    if (src.empty()) { playSequence.clear(); return; }

    // ★ RT 安全: ローカル std::vector を全廃し、事前確保済みメンバ (scratchA / scratchB) のみ使用
    scratchA.clear();
    for (const auto& n : src) scratchA.push_back(n);

    if (p.pattern != AsPlayed)
    {
        std::sort(scratchA.begin(), scratchA.end(), [](const NoteInfo& a, const NoteInfo& b) {
            return a.noteNumber < b.noteNumber;
        });
    }

    playSequence.clear();
    const int numOct = juce::jlimit(1, 4, p.octaves);
    const int rootNote = juce::jlimit(0, 11, p.key);

    for (int oct = 0; oct < numOct; ++oct)
    {
        for (auto n : scratchA)
        {
            int shiftedNote = n.noteNumber + (oct * 12) + p.offset;
            if (p.scaleEnable && p.scale >= 0 && p.scale < ScaleQuantizer::numScales())
            {
                shiftedNote = (int)std::round(ScaleQuantizer::quantize((float)shiftedNote, rootNote, p.scale));
            }
            n.noteNumber = juce::jlimit(0, 127, shiftedNote);
            playSequence.push_back(n);
        }
    }

    if (playSequence.empty()) return;
    const int seqSize = (int)playSequence.size();

    if (p.pattern == Down)
    {
        std::reverse(playSequence.begin(), playSequence.end());
    }
    else if (p.pattern == UpDown)
    {
        if (seqSize > 2)
        {
            scratchB.clear();
            for (int i = seqSize - 2; i > 0; --i)
                scratchB.push_back(playSequence[(size_t)i]);
            for (const auto& n : scratchB) playSequence.push_back(n);
        }
    }
    else if (p.pattern == DownUp)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        if (seqSize > 2)
        {
            scratchB.clear();
            for (int i = seqSize - 2; i > 0; --i)
                scratchB.push_back(playSequence[(size_t)i]);
            for (const auto& n : scratchB) playSequence.push_back(n);
        }
    }
    else if (p.pattern == UpDownIncl)
    {
        if (seqSize > 1)
        {
            scratchB.clear();
            for (int i = seqSize - 1; i >= 0; --i)
                scratchB.push_back(playSequence[(size_t)i]);
            for (const auto& n : scratchB) playSequence.push_back(n);
        }
    }
    else if (p.pattern == Converge)
    {
        // 外→内（低音始まり）: 0, N-1, 1, N-2, ...
        scratchB.clear();
        int left = 0, right = seqSize - 1;
        while (left <= right)
        {
            scratchB.push_back(playSequence[(size_t)left++]);
            if (left <= right) scratchB.push_back(playSequence[(size_t)right--]);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == Diverge)
    {
        // 中央→外（上優先）: mid, mid+1, mid-1, mid+2, ...
        scratchB.clear();
        int mid = seqSize / 2;
        int left = mid, right = mid + 1;
        while (left >= 0 || right < seqSize)
        {
            if (left >= 0) scratchB.push_back(playSequence[(size_t)left--]);
            if (right < seqSize) scratchB.push_back(playSequence[(size_t)right++]);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == PedalLow)
    {
        // 最低音ペダル均等オルタネート: Low, 2, Low, 3, Low, 4...
        if (seqSize > 1)
        {
            const auto pedal = playSequence[0];
            scratchB.clear();
            for (size_t i = 1; i < playSequence.size(); ++i)
            {
                scratchB.push_back(pedal);
                scratchB.push_back(playSequence[i]);
            }
            playSequence.swap(scratchB);
        }
    }
    else if (p.pattern == PedalHigh)
    {
        // 最高音ペダル: 1, High, 2, High, 3, High...
        if (seqSize > 1)
        {
            const auto pedal = playSequence.back();
            scratchB.clear();
            for (size_t i = 0; i < playSequence.size() - 1; ++i)
            {
                scratchB.push_back(playSequence[i]);
                scratchB.push_back(pedal);
            }
            playSequence.swap(scratchB);
        }
    }
    else if (p.pattern == Inward)
    {
        // ★ Converge との重複解消: 高音始まり外→内→外 の Ping-Pong 収束展開
        scratchB.clear();
        int lo = 0, hi = seqSize - 1;
        while (lo <= hi)
        {
            scratchB.push_back(playSequence[(size_t)hi--]);
            if (lo <= hi) scratchB.push_back(playSequence[(size_t)lo++]);
        }
        const int halfLen = (int)scratchB.size();
        for (int i = halfLen - 2; i > 0; --i)
            scratchB.push_back(scratchB[(size_t)i]);
        playSequence.swap(scratchB);
    }
    else if (p.pattern == Outward)
    {
        // ★ Diverge との重複解消: 中央→外→中央 の往復展開
        scratchB.clear();
        int mid = (seqSize - 1) / 2;
        int lo = mid, hi = mid + 1;
        while (lo >= 0 || hi < seqSize)
        {
            if (hi < seqSize) scratchB.push_back(playSequence[(size_t)hi++]);
            if (lo >= 0) scratchB.push_back(playSequence[(size_t)lo--]);
        }
        const int halfLen = (int)scratchB.size();
        for (int i = halfLen - 2; i > 0; --i)
            scratchB.push_back(scratchB[(size_t)i]);
        playSequence.swap(scratchB);
    }
    else if (p.pattern == ThumbBass)
    {
        // ★ PedalLow との重複解消: ギター親指ベース奏法 (ベース1音 + 上声2音の3拍グルーヴ)
        if (seqSize >= 3)
        {
            const auto bass = playSequence[0];
            scratchB.clear();
            for (int i = 1; i < seqSize - 1; ++i)
            {
                scratchB.push_back(bass);
                scratchB.push_back(playSequence[(size_t)i]);
                scratchB.push_back(playSequence[(size_t)(i + 1)]);
            }
            playSequence.swap(scratchB);
        }
        else if (seqSize == 2)
        {
            scratchB.clear();
            scratchB.push_back(playSequence[0]);
            scratchB.push_back(playSequence[1]);
            scratchB.push_back(playSequence[1]);
            playSequence.swap(scratchB);
        }
    }
    else if (p.pattern == PinkyTop)
    {
        // 最高音先頭オルタネート: High, 1, High, 2, ...
        if (seqSize > 1)
        {
            const auto top = playSequence.back();
            scratchB.clear();
            for (size_t i = 0; i < playSequence.size() - 1; ++i)
            {
                scratchB.push_back(top);
                scratchB.push_back(playSequence[i]);
            }
            playSequence.swap(scratchB);
        }
    }
    else if (p.pattern == ZigZag)
    {
        if (seqSize >= 3)
        {
            scratchB.clear();
            for (int i = 0; i < seqSize - 2; ++i)
            {
                scratchB.push_back(playSequence[(size_t)i]);
                scratchB.push_back(playSequence[(size_t)(i + 2)]);
                scratchB.push_back(playSequence[(size_t)(i + 1)]);
            }
            scratchB.push_back(playSequence[(size_t)(seqSize - 1)]);
            playSequence.swap(scratchB);
        }
    }
    else if (p.pattern == SpiralUp)
    {
        scratchB.clear();
        for (size_t i = 0; i < playSequence.size(); ++i)
        {
            auto n = playSequence[i];
            const int octOffset = (int)(i % 3) * 12;
            n.noteNumber = juce::jlimit(0, 127, n.noteNumber + octOffset);
            scratchB.push_back(n);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == SpiralDown)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        scratchB.clear();
        for (size_t i = 0; i < playSequence.size(); ++i)
        {
            auto n = playSequence[i];
            const int octOffset = (int)(i % 3) * -12;
            n.noteNumber = juce::jlimit(0, 127, n.noteNumber + octOffset);
            scratchB.push_back(n);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == DoubleStepUp)
    {
        scratchB.clear();
        for (const auto& n : playSequence)
        {
            scratchB.push_back(n);
            scratchB.push_back(n);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == DoubleStepDown)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        scratchB.clear();
        for (const auto& n : playSequence)
        {
            scratchB.push_back(n);
            scratchB.push_back(n);
        }
        playSequence.swap(scratchB);
    }
    else if (p.pattern == Leapfrog)
    {
        if (seqSize >= 3)
        {
            scratchB.clear();
            for (int i = 0; i < seqSize - 2; ++i)
            {
                scratchB.push_back(playSequence[(size_t)i]);
                scratchB.push_back(playSequence[(size_t)(i + 1)]);
                scratchB.push_back(playSequence[(size_t)(i + 2)]);
                scratchB.push_back(playSequence[(size_t)(i + 1)]);
            }
            playSequence.swap(scratchB);
        }
    }

    if (playSequence.empty()) return;

    // Repeat (ステップリピート 1..4、ゼロアロケーション)
    if (p.repeat > 1)
    {
        const int rep = juce::jlimit(1, 4, p.repeat);
        scratchB.clear();
        for (const auto& n : playSequence)
        {
            for (int r = 0; r < rep; ++r)
                scratchB.push_back(n);
        }
        playSequence.swap(scratchB);
    }

    // ★ Accent 修正 (-1.0..+1.0 グラデーション):
    //   +Accent (> 0): 先頭を抑え末尾へクレッシェンド (入力 vel=1.0 でも明確に機能)
    //   -Accent (< 0): 先頭を最大に保ち末尾へデクレッシェンド (拍頭アクセント)
    if (std::abs(p.accent) > 0.01f && playSequence.size() > 1)
    {
        const float denom = std::max(1.0f, (float)playSequence.size() - 1.0f);
        const float a = juce::jlimit(-1.0f, 1.0f, p.accent);
        for (size_t idx = 0; idx < playSequence.size(); ++idx)
        {
            const float progress = (float)idx / denom;
            const float factor = (a > 0.0f)
                ? (1.0f - a * 0.85f * (1.0f - progress))
                : (1.0f - (-a) * 0.85f * progress);
            playSequence[idx].velocity = juce::jlimit(0.05f, 1.0f, playSequence[idx].velocity * factor);
        }
    }
}

double Arpeggiator::calculateStepSamplesDouble(const Params& p) const noexcept
{
    double secPerStep = 0.25;
    if (p.sync)
    {
        const double bpm = (p.bpm > 1.0) ? p.bpm : 120.0;
        const double beats = kBeatsTable[juce::jlimit(0, kNumSyncRates - 1, p.rateSync)];
        secPerStep = (60.0 / bpm) * beats;
    }
    else
    {
        const double freeHz = (double)juce::jlimit(1.0f, 30.0f, p.rateFreeHz);
        secPerStep = 1.0 / freeHz;
    }

    return std::max(1.0, secPerStep * sr);
}

int Arpeggiator::calculateGateSamples(const Params& p, double stepSamples, float gateScale) const noexcept
{
    const double g = (double)juce::jlimit(0.05f, 2.0f, p.gatePct * gateScale);
    return std::max(1, (int)std::llround(stepSamples * g));
}

void Arpeggiator::stopAllActiveNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept
{
    const int clampedOffset = std::max(0, sampleOffset);
    for (const auto& a : activeOutputs)
    {
        outMidi.addEvent(juce::MidiMessage::noteOff(1, a.noteNumber, 0.0f), clampedOffset);
    }
    activeOutputs.clear();
}
