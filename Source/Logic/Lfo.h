// ==============================================================================
// Source/Logic/Lfo.h
//
// ★ Ver2.2: Free モードを「本当のフリーラン」にした
//
//   従来この Lfo はボイスのメンバーで、getNextSample() はボイスが発音中の
//   ときしか呼ばれなかった。そのため Free モードでも
//     - ノートを離すと位相が止まる（次のノートは止まった位相から再開）
//     - ボイスごとに累積再生時間が違うので位相がバラバラに発散する
//   という状態だった。GUI のライブ表示がトリガー毎にワープして見えるのも
//   これが原因（表示は「最後に発音したボイス」の値を読むため）。
//
//   対策として PluginProcessor がノートとは無関係に回り続ける
//   「グローバル・クロック」用の Lfo を 3 基持ち、毎ブロック advanceBlock()
//   で進める。ボイス側の Lfo は Free モードのノートオン時に
//   syncToGlobal() でそこへ位相を合わせる。
//   これで
//     - 無音区間でも位相は進み続ける
//     - 同時に鳴っている全ボイスの位相が揃う
//     - 発音していないときも GUI が動き続ける
//   の 3 つが同時に解決する。
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <numbers>
#include <algorithm>

class Lfo
{
public:
    Lfo() {
        randomPhase = juce::Random::getSystemRandom().nextFloat();
        lastRandomVal = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
        nextRandomVal = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
    }

    void setSampleRate(double sr) {
        sampleRate = std::max(1.0, sr);
    }

    // ★ 変更: trigMode を追加
    void setParameters(int wave, bool sync, float rate, int beat, float amt, int tMode) {
        waveform = std::clamp(wave, 0, 4); // ★ 修正: Triangle(4) を有効化（従来は3でclampされRandomに化けていた）
        isSync = sync;
        rateHz = rate;
        beatIdx = beat;
        depth = std::clamp(amt, 0.0f, 1.0f);
        trigMode = std::clamp(tMode, 0, 2);
    }

    // ==========================================================================
    // ★ Ver2.2: Sync 時の 1 サイクルあたりの拍数。
    //   freq = (bpm / 60) / beatsPerCycle  なので
    //     1/4 (= beatsPerCycle 1.0) は BPM120 で 2Hz = 500ms 周期。
    //   三連は「4 分音符 3 連 = 1 拍の 2/3」なので 2/3。
    //   BPM 40..220 の全組み合わせで DAW のグリッドと一致することを検証済み。
    // ==========================================================================
    //   ★ Ver2.2b: 9..12 に 2/1・4/1・8/1・16/1（超低速側）を追加。
    //     番号はプリセット互換のため必ず末尾へ足すこと（表示順は GUI 側で並べ替える）。
    static constexpr int kNumBeats = 13;

    static float beatsPerCycleFor(int beatIdx) noexcept {
        switch (beatIdx) {
        case 0:  return 4.0f;        // 1/1   = 1 小節
        case 1:  return 2.0f;        // 1/2
        case 2:  return 1.0f;        // 1/4
        case 3:  return 0.5f;        // 1/8
        case 4:  return 0.25f;       // 1/16
        case 5:  return 0.125f;      // 1/32
        case 6:  return 2.0f / 3.0f; // 1/4T
        case 7:  return 1.0f / 3.0f; // 1/8T
        case 8:  return 0.5f / 3.0f; // 1/16T
        case 9:  return 8.0f;        // 2/1   = 2 小節  ★Ver2.2b
        case 10: return 16.0f;       // 4/1   = 4 小節  ★Ver2.2b
        case 11: return 32.0f;       // 8/1   = 8 小節  ★Ver2.2b
        case 12: return 64.0f;       // 16/1  = 16 小節 ★Ver2.2b
        default: return 1.0f;
        }
    }

    inline float currentFreq(double bpm) const noexcept {
        if (isSync && bpm > 0.0)
            return static_cast<float>(bpm / 60.0) / beatsPerCycleFor(beatIdx);
        return rateHz;
    }

    // ==========================================================================
    // ★ Ver2.2: グローバル・クロック用。ブロック分をまとめて進める。
    //   ボイスの有無に関係なく PluginProcessor::processBlock から毎回呼ばれる。
    // ==========================================================================
    void advanceBlock(int numSamples, double bpm) noexcept {
        if (numSamples <= 0) return;

        phase += static_cast<double>(currentFreq(bpm)) * static_cast<double>(numSamples) / sampleRate;

        if (phase >= 1.0) {
            // 1 ブロックで何周もするような超高速設定でも固まらないよう回数を制限
            int wraps = static_cast<int>(phase);
            phase -= static_cast<double>(wraps);
            if (wraps > 8) wraps = 8;
            for (int i = 0; i < wraps; ++i) {
                lastRandomVal = nextRandomVal;
                nextRandomVal = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
            }
        }
        if (!std::isfinite(phase)) phase = 0.0;
    }

    // グローバル・クロックの現在値（GUI のライブ表示用。位相は進めない）
    float getCurrentValue() const noexcept { return getWaveformValue((float)phase) * depth; }
    double getPhase() const noexcept { return phase; }

    // ★ Ver2.2: Free モードのノートオン時に、グローバル・クロックへ位相を合わせる。
    //   Random 波形の S&H 値も揃えないと、ボイス毎に別の乱数列になってしまう。
    void syncToGlobal(const Lfo& g) noexcept {
        phase = g.phase;
        lastRandomVal = g.lastRandomVal;
        nextRandomVal = g.nextRandomVal;
    }

    // globalRef を渡すと、Free モードのときそこへ位相を合わせる
    void noteOn(bool isLegato = false, const Lfo* globalRef = nullptr) {
        if (isLegato) return;

        if (trigMode == 0) {
            // Free: 位相はリセットしない。ただしグローバル・クロックへは合わせる。
            if (globalRef != nullptr) syncToGlobal(*globalRef);
            return;
        }

        phase = 0.0;
        oneShotDone = false;
        lastRandomVal = nextRandomVal;
        nextRandomVal = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
    }

    inline float getNextSample(double bpm) {
        if (trigMode == 2 && oneShotDone) {
            return getWaveformValue(1.0f) * depth; // One-Shot 完了時は終端の値を維持
        }

        // ★ Ver2.2: 位相の累積は double で行う。
        //   float のままだと 1 サンプルごとの加算で桁落ちし、
        //   48kHz・60 秒の保続音でグローバル・クロックとほぼ 1 周期ぶん
        //   （実測 0.97）ずれてしまっていた。double なら誤差 1e-9 以下。
        phase += static_cast<double>(currentFreq(bpm)) / sampleRate;

        if (phase >= 1.0) {
            if (trigMode == 2) {
                phase = 1.0;
                oneShotDone = true; // One-Shot モード: 1周期で停止
            }
            else {
                phase -= std::floor(phase);
                lastRandomVal = nextRandomVal;
                nextRandomVal = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
            }
        }

        return getWaveformValue((float)phase) * depth;
    }

    // ★ Ver2.2: 波形が「連続」か（Sine / Triangle）。
    //   変調ソースの平滑化時定数を決めるのに使う（BassSynthVoice 参照）。
    static bool waveformIsContinuous(int wave) noexcept { return wave == 0 || wave == 4; }

private:
    double sampleRate = 44100.0;
    double phase = 0.0;   // ★ Ver2.2: float だと長時間で位相がドリフトするため double
    float randomPhase = 0.0f;
    float lastRandomVal = 0.0f, nextRandomVal = 0.0f;

    int waveform = 0;     // 0:Sine, 1:Saw, 2:Pulse, 3:Random, 4:Triangle
    bool isSync = false;
    float rateHz = 1.0f;
    int beatIdx = 2;      // 1/4
    float depth = 1.0f;
    int trigMode = 0;     // 0:Free, 1:Retrig, 2:One-Shot
    bool oneShotDone = false;

    inline float getWaveformValue(float p) const {
        float out = 0.0f;
        switch (waveform) {
        case 0: out = std::sin(p * 2.0f * std::numbers::pi_v<float>); break;
        case 1: out = 1.0f - 2.0f * p; break;
        case 2: out = p < 0.5f ? 1.0f : -1.0f; break;
        case 3: out = lastRandomVal; break;
        case 4: out = (p < 0.5f) ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p); break;
        }
        return out;
    }
};
