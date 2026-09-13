// ==============================================================================
// Source/DSP/Arpeggiator.cpp
//
// 最強アルペジエイター実装 (PicoSampler完全網羅 + 16StepSeq + Euclid + Ratchet + Tie)
// ==============================================================================
#include "Arpeggiator.h"

namespace
{
    // 音価の長い順 (遅い→速い) に並べた getSyncRateNames() のインデックス
    // 1/1, 1/2, 1/4., 1/2T, 1/4, 1/8., 1/4T, 1/8, 1/16., 1/8T, 1/16, 1/16T, 1/32
    constexpr int kSyncOrderSlowToFast[Arpeggiator::kNumSyncRates] =
        { 0, 1, 4, 2, 3, 7, 5, 6, 10, 8, 9, 11, 12 };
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
    playSequence.reserve(128);
    activeOutputs.reserve(64);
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
    activeOutputs.clear();
    nextOrderId = 0;
    stepSampleCounter = 0;
    sequenceIndex = 0;
    currentStepIndex = 0;
    directionUp = true;
    walkIndex = 0;
    prevSyncState = true;
    prevRateFree = 4.0f;
    prevRateSync = 6;
    isFirstStepAfterTrigger = false;
    stepResetRequested = false;
}

bool Arpeggiator::isEuclidHit(int step, int totalSteps, int hits, int offset) const noexcept
{
    if (totalSteps <= 0 || hits <= 0) return false;
    if (hits >= totalSteps) return true;
    const int s = ((step + offset) % totalSteps + totalSteps) % totalSteps;
    return ((s * hits) % totalSteps) < hits;
}

void Arpeggiator::process(juce::MidiBuffer& midi, int numSamples, const Params& p) noexcept
{
    if (!p.enable)
    {
        if (!activeOutputs.empty() || !heldNotes.empty())
            reset();
        return;
    }

    // 1. 入力MIDI (ユーザーの鍵盤押下・離鍵) を解析
    juce::MidiBuffer incomingMidi = midi;
    midi.clear(); // ユーザーの原音MIDIをArpノートに差し替える

    handleIncomingMidi(incomingMidi, p.latch);

    // ピッチベンドやCCなど、ノート以外のMIDIイベントはそのまま出力バッファへ維持
    for (const auto m : incomingMidi)
    {
        const auto msg = m.getMessage();
        if (!msg.isNoteOn() && !msg.isNoteOff() && !msg.isAllNotesOff())
        {
            midi.addEvent(msg, m.samplePosition);
        }
    }

    // 2. アクティブ出力ノートのゲート長を減衰カウントダウン
    for (auto it = activeOutputs.begin(); it != activeOutputs.end();)
    {
        if (it->samplesRemaining <= numSamples)
        {
            const int offset = juce::jlimit(0, std::max(0, numSamples - 1), it->samplesRemaining);
            if (!it->isTied)
            {
                midi.addEvent(juce::MidiMessage::noteOff(1, it->noteNumber, 0.0f), offset);
            }
            it = activeOutputs.erase(it);
        }
        else
        {
            it->samplesRemaining -= numSamples;
            ++it;
        }
    }

    // 3. 発音対象ノートの確認
    const auto& sourceNotes = p.latch && heldNotes.empty() ? latchedNotes : heldNotes;
    if (sourceNotes.empty())
    {
        playSequence.clear();
        stopAllActiveNotes(midi, 0);
        stepSampleCounter = 0;
        sequenceIndex = 0;
        currentStepIndex = 0;
        return;
    }

    // 4. アルペジオシーケンスのビルド
    rebuildSequence(p);
    if (playSequence.empty()) return;

    const int stepSamples = calculateStepSamples(p);

    // SyncモードまたはRate値のリアルタイム変更追従（クリック・連打防止）
    if (p.sync != prevSyncState || p.rateFreeHz != prevRateFree || p.rateSync != prevRateSync)
    {
        prevSyncState = p.sync;
        prevRateFree = p.rateFreeHz;
        prevRateSync = p.rateSync;
        stepSampleCounter = juce::jmin(stepSampleCounter, stepSamples);
    }

    // 16-Step SEQ または Euclid のループ範囲 (0-based)
    const int lStart = p.stepSeqEnable ? juce::jlimit(0, 15, p.loopStart) : 0;
    const int lEnd   = p.stepSeqEnable ? juce::jlimit(lStart, 15, p.loopEnd)
                                       : (p.euclidEnable ? juce::jlimit(1, 32, p.euclidSteps) - 1 : (kMaxSteps - 1));
    const int lLen   = lEnd - lStart + 1;

    // ★ SyncRND発火等によるステップリセット要求 (ループ先頭に即座に戻す)
    if (stepResetRequested)
    {
        stepResetRequested = false;
        currentStepIndex = lStart;
        stepSampleCounter = 0;
        isFirstStepAfterTrigger = false;
    }

    // ★ Transport Phase Lock: DAWホスト再生中はPPQ位置にグリッド吸着させる
    static const double beatsTable[13] = {
        4.0, 2.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0,
        0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125
    };
    int samplesToNextGrid = 0;
    if (p.sync && p.isPlaying)
    {
        const double bpm = (p.bpm > 1.0) ? p.bpm : 120.0;
        const double beats = beatsTable[juce::jlimit(0, 12, p.rateSync)];
        const double samplesPerBeat = sr * (60.0 / bpm);
        const double ppq = std::max(0.0, p.ppqPosition);
        const double gridPhaseBeats = std::fmod(ppq, beats);
        const double beatsToNextGrid = (gridPhaseBeats < 0.0001) ? 0.0 : (beats - gridPhaseBeats);
        samplesToNextGrid = (int)(beatsToNextGrid * samplesPerBeat);

        // 小節頭からのステップ番号をDAWの拍位置にロック (Loop範囲内)
        const int barStep = lStart + ((int)std::floor(std::fmod(ppq, 4.0) / beats) % lLen);
        if (isFirstStepAfterTrigger)
        {
            currentStepIndex = juce::jlimit(lStart, lEnd, barStep);
        }
        else if (std::abs(barStep - currentStepIndex) > 3 && samplesToNextGrid <= numSamples)
        {
            currentStepIndex = juce::jlimit(lStart, lEnd, barStep);
            stepSampleCounter = juce::jlimit(1, stepSamples, samplesToNextGrid);
        }
    }

    int samplesProcessed = 0;
    while (samplesProcessed < numSamples)
    {
        if (stepSampleCounter <= 0)
        {
            // ループ範囲外（手動変更や短縮時）の安全ガード: 決定されたLOOP範囲を厳格に遵守
            if (currentStepIndex < lStart || currentStepIndex > lEnd)
                currentStepIndex = lStart;

            // スイング (裏拍のタイミング遅延) 計算
            int currentStepSamples = stepSamples;
            if (p.swing > 0.01f && (currentStepIndex % 2 == 1))
            {
                currentStepSamples = (int)((float)stepSamples * (1.0f + juce::jlimit(0.0f, 0.75f, p.swing)));
            }

            // 初回ノート発音後は次のグリッド境界へスナップ吸着
            if (p.sync && p.isPlaying && isFirstStepAfterTrigger && samplesToNextGrid > 0)
            {
                currentStepSamples = juce::jlimit(1, stepSamples, samplesToNextGrid);
                isFirstStepAfterTrigger = false;
            }

            stepSampleCounter = currentStepSamples;

            // 16ステップシーケンサー設定の取得
            StepConfig stepCfg;
            if (p.stepSeqEnable)
            {
                stepCfg = p.steps[(size_t)(currentStepIndex % kMaxSteps)];
            }

            // 発音判定 (16-Step SEQ と Euclid の完全独立化)
            bool shouldPlay = true;
            if (p.stepSeqEnable)
            {
                // 16-Step Sequencer が有効な場合は、シーケンサーのStep設定(Active)のみに従う (Euclidに一切干渉されない)
                shouldPlay = stepCfg.active;
            }
            else if (p.euclidEnable)
            {
                // 16-Step Sequencer が無効で Euclid が有効な場合は、ユークリッドリズム判定に従う
                shouldPlay = isEuclidHit(currentStepIndex, p.euclidSteps, p.euclidHits, p.euclidOffset);
            }

            if (shouldPlay)
            {
                const int gateSamples = calculateGateSamples(p, currentStepSamples, stepCfg.gateScale);
                const int ratchet = juce::jlimit(1, 4, stepCfg.ratchet);
                const int subStepSamples = currentStepSamples / ratchet;
                const int subGateSamples = juce::jlimit(1, subStepSamples, gateSamples / ratchet);

                for (int r = 0; r < ratchet; ++r)
                {
                    int noteOffset = samplesProcessed + r * subStepSamples;
                    if (noteOffset >= numSamples) break;

                    // ヒューマナイズ (Timing 揺らぎ: 最大 ±64 サンプル)
                    if (p.humanizeTime > 0.01f)
                    {
                        int jitter = (int)((rng.nextFloat() * 2.0f - 1.0f) * p.humanizeTime * 64.0f);
                        noteOffset = juce::jlimit(0, numSamples - 1, noteOffset + jitter);
                    }

                    if (p.pattern == Chord || p.pattern == Strum)
                    {
                        // コードモード / ストラムモード
                        const int strumDelaySamples = (p.pattern == Strum)
                            ? juce::jlimit(20, 300, (int)(sr * 0.012)) // 1音あたり約12ms
                            : 0;

                        for (size_t sIdx = 0; sIdx < playSequence.size(); ++sIdx)
                        {
                            const auto& n = playSequence[sIdx];
                            int strumOffset = noteOffset + (int)sIdx * strumDelaySamples;
                            if (strumOffset >= numSamples) break;

                            float vel = n.velocity * stepCfg.velocity;
                            if (p.humanizeVel > 0.01f)
                                vel += (rng.nextFloat() * 2.0f - 1.0f) * p.humanizeVel * 0.2f;
                            vel = juce::jlimit(0.05f, 1.0f, vel);

                            const int noteNum = juce::jlimit(0, 127, n.noteNumber + stepCfg.octaveOffset * 12);
                            midi.addEvent(juce::MidiMessage::noteOn(1, noteNum, vel), strumOffset);
                            activeOutputs.push_back({ noteNum, subGateSamples + strumOffset, (r == ratchet - 1) && stepCfg.tie });
                        }
                    }
                    else
                    {
                        if (sequenceIndex >= playSequence.size()) sequenceIndex = 0;
                        const auto& n = playSequence[sequenceIndex];

                        float vel = n.velocity * stepCfg.velocity;
                        if (p.humanizeVel > 0.01f)
                            vel += (rng.nextFloat() * 2.0f - 1.0f) * p.humanizeVel * 0.2f;
                        vel = juce::jlimit(0.05f, 1.0f, vel);

                        const int noteNum = juce::jlimit(0, 127, n.noteNumber + stepCfg.octaveOffset * 12);
                        midi.addEvent(juce::MidiMessage::noteOn(1, noteNum, vel), noteOffset);
                        activeOutputs.push_back({ noteNum, subGateSamples + noteOffset, (r == ratchet - 1) && stepCfg.tie });

                        if (r == ratchet - 1) // ラチェットの最終連打でシーケンスを進める
                        {
                            if (p.pattern == RandomPattern)
                            {
                                sequenceIndex = (size_t)rng.nextInt((int)playSequence.size());
                            }
                            else if (p.pattern == RandomWalk)
                            {
                                int step = rng.nextBool() ? 1 : -1;
                                const int maxIdx = std::max(0, (int)playSequence.size() - 1);
                                walkIndex = juce::jlimit(0, maxIdx, walkIndex + step);
                                sequenceIndex = (size_t)walkIndex;
                            }
                            else if (p.pattern == BrownianWalk)
                            {
                                int step = (rng.nextFloat() < 0.70f) ? 1 : -1;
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
            }

            // 再生ステップのインクリメント (決定されたLOOP範囲内を厳格に巡回)
            currentStepIndex = lStart + ((currentStepIndex - lStart + 1) % lLen);
        }

        const int chunk = std::min(stepSampleCounter, numSamples - samplesProcessed);
        stepSampleCounter -= chunk;
        samplesProcessed += chunk;
    }
}

void Arpeggiator::handleIncomingMidi(const juce::MidiBuffer& midi, bool latch) noexcept
{
    const bool wasEmpty = heldNotes.empty();

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const float vel = msg.getFloatVelocity();

            if (latch && wasEmpty)
            {
                latchedNotes.clear();
            }

            auto it = std::find_if(heldNotes.begin(), heldNotes.end(),
                                   [note](const NoteInfo& n) { return n.noteNumber == note; });
            if (it != heldNotes.end())
            {
                it->velocity = vel;
            }
            else
            {
                heldNotes.push_back({ note, vel, nextOrderId++ });
            }

            if (latch)
            {
                auto lit = std::find_if(latchedNotes.begin(), latchedNotes.end(),
                                        [note](const NoteInfo& n) { return n.noteNumber == note; });
                if (lit == latchedNotes.end())
                    latchedNotes.push_back({ note, vel, nextOrderId });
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
            if (!latch) latchedNotes.clear();
        }
    }

    if (wasEmpty && !heldNotes.empty())
    {
        stepSampleCounter = 0;
        sequenceIndex = 0;
        currentStepIndex = 0;
        walkIndex = 0;
        isFirstStepAfterTrigger = true;
    }
}

void Arpeggiator::rebuildSequence(const Params& p) noexcept
{
    const auto& src = (p.latch && heldNotes.empty()) ? latchedNotes : heldNotes;
    if (src.empty()) { playSequence.clear(); return; }

    std::vector<NoteInfo> base = src;

    if (p.pattern != AsPlayed)
    {
        std::sort(base.begin(), base.end(), [](const NoteInfo& a, const NoteInfo& b) {
            return a.noteNumber < b.noteNumber;
        });
    }

    playSequence.clear();
    const int numOct = juce::jlimit(1, 4, p.octaves);
    const int rootNote = juce::jlimit(0, 11, p.key);

    for (int oct = 0; oct < numOct; ++oct)
    {
        for (auto n : base)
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
        auto copy = playSequence;
        if (seqSize > 2)
        {
            for (int i = seqSize - 2; i > 0; --i)
                playSequence.push_back(copy[(size_t)i]);
        }
    }
    else if (p.pattern == DownUp)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        auto copy = playSequence;
        if (seqSize > 2)
        {
            for (int i = seqSize - 2; i > 0; --i)
                playSequence.push_back(copy[(size_t)i]);
        }
    }
    else if (p.pattern == UpDownIncl)
    {
        auto copy = playSequence;
        if (seqSize > 1)
        {
            for (int i = seqSize - 1; i >= 0; --i)
                playSequence.push_back(copy[(size_t)i]);
        }
    }
    else if (p.pattern == Converge)
    {
        std::vector<NoteInfo> conv;
        int left = 0, right = seqSize - 1;
        while (left <= right)
        {
            conv.push_back(playSequence[(size_t)left++]);
            if (left <= right) conv.push_back(playSequence[(size_t)right--]);
        }
        playSequence = conv;
    }
    else if (p.pattern == Diverge)
    {
        std::vector<NoteInfo> div;
        int mid = seqSize / 2;
        int left = mid, right = mid + 1;
        while (left >= 0 || right < seqSize)
        {
            if (left >= 0) div.push_back(playSequence[(size_t)left--]);
            if (right < seqSize) div.push_back(playSequence[(size_t)right++]);
        }
        playSequence = div;
    }
    else if (p.pattern == PedalLow)
    {
        if (seqSize > 1)
        {
            const auto pedal = playSequence[0];
            std::vector<NoteInfo> ped;
            for (size_t i = 1; i < playSequence.size(); ++i)
            {
                ped.push_back(pedal);
                ped.push_back(playSequence[i]);
            }
            playSequence = ped;
        }
    }
    else if (p.pattern == PedalHigh)
    {
        if (seqSize > 1)
        {
            const auto pedal = playSequence.back();
            std::vector<NoteInfo> ped;
            for (size_t i = 0; i < playSequence.size() - 1; ++i)
            {
                ped.push_back(playSequence[i]);
                ped.push_back(pedal);
            }
            playSequence = ped;
        }
    }
    else if (p.pattern == Inward)
    {
        std::vector<NoteInfo> inw;
        int lo = 0, hi = seqSize - 1;
        while (lo <= hi)
        {
            inw.push_back(playSequence[(size_t)lo++]);
            if (lo <= hi) inw.push_back(playSequence[(size_t)hi--]);
        }
        playSequence = inw;
    }
    else if (p.pattern == Outward)
    {
        std::vector<NoteInfo> outw;
        int mid = (seqSize - 1) / 2;
        int lo = mid, hi = mid + 1;
        while (lo >= 0 || hi < seqSize)
        {
            if (lo >= 0) outw.push_back(playSequence[(size_t)lo--]);
            if (hi < seqSize) outw.push_back(playSequence[(size_t)hi++]);
        }
        playSequence = outw;
    }
    else if (p.pattern == ThumbBass)
    {
        if (seqSize > 1)
        {
            const auto bass = playSequence[0];
            std::vector<NoteInfo> tb;
            for (size_t i = 1; i < playSequence.size(); ++i)
            {
                tb.push_back(bass);
                tb.push_back(playSequence[i]);
            }
            playSequence = tb;
        }
    }
    else if (p.pattern == PinkyTop)
    {
        if (seqSize > 1)
        {
            const auto top = playSequence.back();
            std::vector<NoteInfo> pt;
            for (size_t i = 0; i < playSequence.size() - 1; ++i)
            {
                pt.push_back(top);
                pt.push_back(playSequence[i]);
            }
            playSequence = pt;
        }
    }
    else if (p.pattern == ZigZag)
    {
        if (seqSize >= 3)
        {
            std::vector<NoteInfo> zz;
            for (int i = 0; i < seqSize - 2; ++i)
            {
                zz.push_back(playSequence[(size_t)i]);
                zz.push_back(playSequence[(size_t)(i + 2)]);
                zz.push_back(playSequence[(size_t)(i + 1)]);
            }
            zz.push_back(playSequence[(size_t)(seqSize - 1)]);
            playSequence = zz;
        }
    }
    else if (p.pattern == SpiralUp)
    {
        std::vector<NoteInfo> sp;
        for (size_t i = 0; i < playSequence.size(); ++i)
        {
            auto n = playSequence[i];
            int octOffset = (int)(i % 3) * 12;
            n.noteNumber = juce::jlimit(0, 127, n.noteNumber + octOffset);
            sp.push_back(n);
        }
        playSequence = sp;
    }
    else if (p.pattern == SpiralDown)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        std::vector<NoteInfo> sp;
        for (size_t i = 0; i < playSequence.size(); ++i)
        {
            auto n = playSequence[i];
            int octOffset = (int)(i % 3) * -12;
            n.noteNumber = juce::jlimit(0, 127, n.noteNumber + octOffset);
            sp.push_back(n);
        }
        playSequence = sp;
    }
    else if (p.pattern == DoubleStepUp)
    {
        std::vector<NoteInfo> ds;
        for (const auto& n : playSequence)
        {
            ds.push_back(n);
            ds.push_back(n);
        }
        playSequence = ds;
    }
    else if (p.pattern == DoubleStepDown)
    {
        std::reverse(playSequence.begin(), playSequence.end());
        std::vector<NoteInfo> ds;
        for (const auto& n : playSequence)
        {
            ds.push_back(n);
            ds.push_back(n);
        }
        playSequence = ds;
    }
    else if (p.pattern == Leapfrog)
    {
        if (seqSize >= 3)
        {
            std::vector<NoteInfo> lf;
            for (int i = 0; i < seqSize - 2; ++i)
            {
                lf.push_back(playSequence[(size_t)i]);
                lf.push_back(playSequence[(size_t)(i + 1)]);
                lf.push_back(playSequence[(size_t)(i + 2)]);
                lf.push_back(playSequence[(size_t)(i + 1)]);
            }
            playSequence = lf;
        }
    }

    if (playSequence.empty()) return;

    // Repeat (ステップリピート 1..4)
    if (p.repeat > 1)
    {
        std::vector<NoteInfo> repSeq;
        for (const auto& n : playSequence)
        {
            for (int r = 0; r < p.repeat; ++r)
                repSeq.push_back(n);
        }
        playSequence = repSeq;
    }

    // Accent (-1.0..+1.0 グラデーション)
    if (std::abs(p.accent) > 0.01f && playSequence.size() > 1)
    {
        const float total = (float)playSequence.size();
        for (size_t idx = 0; idx < playSequence.size(); ++idx)
        {
            const float progress = (float)idx / std::max(1.0f, total - 1.0f);
            float factor = (p.accent > 0.0f)
                ? (1.0f + progress * p.accent)
                : (1.0f + (1.0f - progress) * p.accent);
            playSequence[idx].velocity = juce::jlimit(0.05f, 1.0f, playSequence[idx].velocity * factor);
        }
    }
}

int Arpeggiator::calculateStepSamples(const Params& p) const noexcept
{
    static const double beatsTable[13] = {
        4.0, 2.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0,
        0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125
    };

    double secPerStep = 0.25;
    if (p.sync)
    {
        const double bpm = (p.bpm > 1.0) ? p.bpm : 120.0;
        const double beats = beatsTable[juce::jlimit(0, 12, p.rateSync)];
        secPerStep = (60.0 / bpm) * beats;
    }
    else
    {
        const float freeHz = juce::jlimit(1.0f, 30.0f, p.rateFreeHz);
        secPerStep = 1.0 / (double)freeHz;
    }

    return juce::jmax(1, (int)(secPerStep * sr));
}

int Arpeggiator::calculateGateSamples(const Params& p, int stepSamples, float gateScale) const noexcept
{
    const float g = juce::jlimit(0.05f, 2.0f, p.gatePct * gateScale);
    return juce::jlimit(1, (int)((float)stepSamples * 2.0f), (int)((float)stepSamples * g));
}

void Arpeggiator::stopAllActiveNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept
{
    for (const auto& a : activeOutputs)
    {
        outMidi.addEvent(juce::MidiMessage::noteOff(1, a.noteNumber, 0.0f), sampleOffset);
    }
    activeOutputs.clear();
}
