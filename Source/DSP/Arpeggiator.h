// ==============================================================================
// Source/DSP/Arpeggiator.h
//
// 最強アルペジエイター (Advanced Poly/Mono Arpeggiator)
// - 全25種の独立アルペジオパターン（重複ゼロ・RT完全ゼロアロケーション）
// - 独立2系統ポリメトリックエンジン:
//     * 16-Step Sequencer (Loop / Velocity / Duration / Octave / Active / Tie)
//     * Euclidean Rhythm Generator (1..32 Steps / Hits / Offset)
//   同時 ON 時は 2 本のステップカウンタが完全独立進行し、論理積 (AND) ゲートで
//   ポリメトリック合成を実現（STEP SEQ OFF 時は ARP GATE を 100% そのまま適用）。
// - 正確な MPC/Ableton 式 Swing (2ステップ合計長を厳密保存・DAWテンポと無ズレ)
// - 倍精度位相アキュムレータ & PPQ Transport Lock (変拍子/2〜4小節/32step完全対応)
// - 遅延発音キューによるサンプル精度 Strum / SR連動 Humanize / ブロック内完結 Note-Off
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include <vector>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include "../Logic/ScaleQuantizer.h"

class Arpeggiator
{
public:
    enum Pattern
    {
        Up = 0, Down, UpDown, DownUp, UpDownIncl,
        Converge, Diverge, PedalLow, PedalHigh,
        AsPlayed, RandomPattern, RandomWalk, Chord,
        // ★ 古今東西名機からの大幅拡充 (全25種・完全差別化)
        Inward, Outward, ThumbBass, PinkyTop, ZigZag,
        SpiralUp, SpiralDown, BrownianWalk, DoubleStepUp, DoubleStepDown,
        Leapfrog, Strum,
        NumPatterns
    };

    static juce::StringArray getPatternNames()
    {
        return { "Up", "Down", "Up-Down", "Down-Up", "Up-Down (Incl)",
                 "Converge", "Diverge", "Pedal Low", "Pedal High",
                 "As Played", "Random", "Random Walk", "Chord",
                 "Inward", "Outward", "Thumb Bass", "Pinky Top", "Zig-Zag",
                 "Spiral Up", "Spiral Down", "Brownian Walk", "Double Step Up", "Double Step Down",
                 "Leapfrog", "Strum" };
    }

    static juce::StringArray getSyncRateNames()
    {
        return { "1/1", "1/2", "1/2T", "1/4", "1/4.", "1/4T",
                 "1/8", "1/8.", "1/8T", "1/16", "1/16.", "1/16T", "1/32" };
    }

    static constexpr int kNumSyncRates = 13;
    static constexpr int kMaxSteps = 16;

    static int syncRateToRank(int idx) noexcept;
    static int rankToSyncRate(int rank) noexcept;

    struct StepConfig
    {
        bool active = true;      // false = 休符 (Rest)
        bool tie = false;        // 次のステップとタイ接続 (スライド/レガート)
        int ratchet = 1;         // 1..4 (1ステップ内の連打数)
        float velocity = 1.0f;   // 0.0..1.0
        float gateScale = 1.0f;  // ★ デフォルト 1.0f (STEP SEQ OFF 時に ARP GATE を 100% 維持)
        int octaveOffset = 0;    // -2..+2 (Octave)
    };

    struct Params
    {
        bool enable = false;
        bool latch = false;
        bool sync = true;
        int pattern = 0;
        int rateSync = 9;           // 1/16 (既定)
        float rateFreeHz = 8.0f;    // 1.0..30.0 Hz
        int octaves = 1;            // 1..4
        int offset = 0;             // -12..+12 半音
        int repeat = 1;             // 1..4 (ステップリピート)
        float accent = 0.0f;        // -1.0..+1.0
        float swing = 0.0f;         // 0.0..0.75
        float gatePct = 0.8f;       // 0.05..1.0
        bool scaleEnable = false;   // ★ Scale Quantize On/Off 連動
        int key = 0;                // 0=C..11=B
        int scale = 0;              // 0=Chromatic..81
        double bpm = 120.0;
        double ppqPosition = 0.0;   // ★ ホスト再生位置 (四分音符基準)
        bool isPlaying = false;     // ★ ホストが再生中かどうか (Transport Lock用)

        // ★ ユークリッドリズム (独立ステップカウンタで動作)
        bool euclidEnable = false;
        int euclidSteps = 16;       // 1..32
        int euclidHits = 16;        // 1..32
        int euclidOffset = 0;       // 0..31

        // ★ ヒューマナイズ (SR連動・ブロック跨ぎキュー対応)
        float humanizeVel = 0.0f;   // 0.0..1.0 (ベロシティランダム幅)
        float humanizeTime = 0.0f;  // 0.0..1.0 (微小タイミング揺らぎ幅: 0..20ms)

        // ★ 16ステップシーケンサー配列 (独立ステップカウンタ・Loop指定 / 5段構成)
        bool stepSeqEnable = false;
        int loopStart = 0;          // 0..15 (1..16 step)
        int loopEnd = 15;           // 0..15 (1..16 step)
        std::array<StepConfig, kMaxSteps> steps;
    };

    Arpeggiator();
    ~Arpeggiator() = default;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // MIDIブロック処理 (ホストからのMIDIをインターセプトしてArpノートへ差し替え)
    void process(juce::MidiBuffer& midi, int numSamples, const Params& p) noexcept;

    // 現在の再生ステップ番号 (GUIの再生ヘッド表示用: 停止時は -1、再生中は実際に鳴っているステップ)
    int getCurrentStep() const noexcept       { return liveStepSeqIndex.load(std::memory_order_relaxed); }
    int getCurrentEuclidStep() const noexcept { return liveEuclidStepIndex.load(std::memory_order_relaxed); }

    // 16-Step Sequencer SyncRND 発火時用: Step Seq 側のみ先頭へ戻し、Euclid のポリメトリック位相を維持
    void resetStepSeqOnly() noexcept
    {
        stepSeqResetRequested = true;
    }

    // 互換用 (Step Seq リセット)
    void resetStep() noexcept { resetStepSeqOnly(); }

private:
    struct NoteInfo
    {
        int noteNumber = 60;
        float velocity = 0.8f;
        uint32_t orderId = 0;
    };

    struct ActiveOutputNote
    {
        int noteNumber = 60;
        int samplesRemaining = 0; // 次ブロック開始時点での残りゲート長 (isTied 時は次ステップまで保持)
        bool isTied = false;
        bool keptAliveThisStep = false;
    };

    struct PendingNote
    {
        int noteNumber = 60;
        float velocity = 0.8f;
        int delaySamples = 0;     // 発音までの残りサンプル数
        int gateSamples = 1;      // 発音後のゲート長 (サンプル)
        bool isTied = false;
    };

    int handleIncomingMidi(const juce::MidiBuffer& midi, bool latch) noexcept;
    void rebuildSequence(const Params& p) noexcept;
    double calculateStepSamplesDouble(const Params& p) const noexcept;
    int calculateGateSamples(const Params& p, double stepSamples, float gateScale) const noexcept;
    void triggerNoteAt(juce::MidiBuffer& outMidi, int numSamples, int offset,
                       int noteNum, float vel, int gateSamples, bool isTied) noexcept;
    void releaseUntouchedTiedNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept;
    void stopAllActiveNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept;
    bool isEuclidHit(int step, int totalSteps, int hits, int offset) const noexcept;

    double sr = 44100.0;

    // 固定キャパシティ事前確保 (オーディオスレッドでのヒープ確保完全ゼロ)
    std::vector<NoteInfo> heldNotes;
    std::vector<NoteInfo> latchedNotes;
    std::vector<NoteInfo> playSequence;
    std::vector<NoteInfo> scratchA;
    std::vector<NoteInfo> scratchB;
    std::vector<ActiveOutputNote> activeOutputs;
    std::vector<PendingNote> pendingNotes;

    uint32_t nextOrderId = 0;
    double stepSamplesRemaining = 0.0; // 倍精度フェーズアキュムレータ (整数切り捨てドリフトゼロ)
    size_t sequenceIndex = 0;
    int stepSeqIndex = 0;              // 16-Step Sequencer 専用独立カウンタ (lStart..lEnd)
    int euclidStepIndex = 0;           // Euclidean Rhythm 専用独立カウンタ (0..euclidSteps-1)
    int64_t totalStepCount = 0;        // 絶対ステップ数 (変拍子でも崩れない Swing 表裏判定用)
    int walkIndex = 0;

    // GUI ライブプレイヘッド公開用 (ロックフリー)
    std::atomic<int> liveStepSeqIndex { -1 };
    std::atomic<int> liveEuclidStepIndex { -1 };

    bool prevLatchState = false;
    bool prevSyncState = true;
    float prevRateFree = 8.0f;
    int prevRateSync = 9;
    bool prevIsPlaying = false;
    double prevBlockEndPpq = -1.0;
    bool isFirstStepAfterTrigger = false;
    bool stepSeqResetRequested = false;

    juce::Random rng;
};
