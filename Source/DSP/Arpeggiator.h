// ==============================================================================
// Source/DSP/Arpeggiator.h
//
// 最強アルペジエイター (Advanced Poly/Mono Arpeggiator)
// - PicoSamplerの全13パターン (Up, Down, UpDown, DownUp, UpDownIncl, Converge, Diverge,
//   PedalLow, PedalHigh, AsPlayed, Random, RandomWalk, Chord)
// - 16ステップ・シーケンサー (Active, Tie/Slide, Ratchet 1..4, Step Velocity, Step Gate)
// - ユークリッド・リズム生成 (Euclid Steps, Hits, Offset)
// - ヒューマナイズ (Velocity & Timing 揺らぎ)
// - スケール量子化連携 (ScaleQuantizer 82音階)
// - 精密 Note-Off サンプル配置 & Rate急変追従 (クリック・連打防止)
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include <vector>
#include <array>
#include <algorithm>
#include "../Logic/ScaleQuantizer.h"

class Arpeggiator
{
public:
    enum Pattern
    {
        Up = 0, Down, UpDown, DownUp, UpDownIncl,
        Converge, Diverge, PedalLow, PedalHigh,
        AsPlayed, RandomPattern, RandomWalk, Chord,
        // ★ 古今東西名機からの大幅拡充 (全25種)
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
        float gateScale = 0.8f;  // 0.0..1.0 (Duration)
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
        float gatePct = 0.8f;       // 0.1..1.0
        bool scaleEnable = false;   // ★ Scale Quantize On/Off 連動
        int key = 0;                // 0=C..11=B
        int scale = 0;              // 0=Chromatic..81
        double bpm = 120.0;
        double ppqPosition = 0.0;   // ★ ホスト再生位置 (四分音符基準)
        bool isPlaying = false;     // ★ ホストが再生中かどうか (Transport Lock用)

        // ★ キラー機能: ユークリッドリズム
        bool euclidEnable = false;
        int euclidSteps = 16;       // 1..32
        int euclidHits = 16;        // 1..32
        int euclidOffset = 0;       // 0..31

        // ★ キラー機能: ヒューマナイズ
        float humanizeVel = 0.0f;   // 0.0..1.0 (ベロシティランダム幅)
        float humanizeTime = 0.0f;  // 0.0..1.0 (微小タイミング揺らぎ幅)

        // ★ キラー機能: 16ステップシーケンサー配列 (Loop指定 / 5段構成)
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

    // 現在の再生ステップ番号 (GUIの再生ヘッド表示用, 0..15)
    int getCurrentStep() const noexcept { return currentStepIndex; }

    // ステップシーケンサーの再生位置を先頭にリセット
    void resetStep() noexcept
    {
        stepResetRequested = true;
        stepSampleCounter = 0;
    }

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
        int samplesRemaining = 0;
        bool isTied = false;
    };

    void handleIncomingMidi(const juce::MidiBuffer& midi, bool latch) noexcept;
    void rebuildSequence(const Params& p) noexcept;
    int calculateStepSamples(const Params& p) const noexcept;
    int calculateGateSamples(const Params& p, int stepSamples, float gateScale) const noexcept;
    void stopAllActiveNotes(juce::MidiBuffer& outMidi, int sampleOffset) noexcept;
    bool isEuclidHit(int step, int totalSteps, int hits, int offset) const noexcept;

    double sr = 44100.0;

    // 固定キャパシティでオーディオスレッドでのメモリ再確保を防止
    std::vector<NoteInfo> heldNotes;
    std::vector<NoteInfo> latchedNotes;
    std::vector<NoteInfo> playSequence;
    std::vector<ActiveOutputNote> activeOutputs;

    uint32_t nextOrderId = 0;
    int stepSampleCounter = 0;
    size_t sequenceIndex = 0;
    int currentStepIndex = 0;
    bool directionUp = true;
    int walkIndex = 0;

    bool prevSyncState = true;
    float prevRateFree = 4.0f;
    int prevRateSync = 6;
    bool isFirstStepAfterTrigger = false;
    bool stepResetRequested = false;

    juce::Random rng;
};
