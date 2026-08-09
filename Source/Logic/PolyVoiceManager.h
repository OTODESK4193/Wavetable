#pragma once
#include <JuceHeader.h>
#include <vector>
#include <array>
#include <atomic>
#include <algorithm>
#include "BassSynthVoice.h"

class PolyVoiceManager
{
public:
    PolyVoiceManager() = default;

    void init(const VoiceParams& params) {
        for (auto& voice : voices) {
            voice.init(params);
        }
    }

    void prepare(double sampleRate, int maxBlockSize) {
        for (auto& voice : voices) {
            voice.prepare(sampleRate, maxBlockSize);
        }
    }

    void setMaxVoices(int numVoices) {
        maxVoices = std::clamp(numVoices, 1, 32);
    }

    void loadFactoryWavetable(int index) {
        if (voices.size() == 0) return;
        voices[0].loadFactoryWavetable(index);
        auto sharedSet = voices[0].getWavetableSet();
        for (size_t i = 1; i < voices.size(); ++i) {
            voices[i].setWavetableSet(sharedSet);
        }
    }

    void loadCustomWavetable(const juce::File& file) {
        if (voices.size() == 0) return;
        voices[0].loadCustomWavetable(file);
        auto sharedSet = voices[0].getWavetableSet();
        for (size_t i = 1; i < voices.size(); ++i) {
            voices[i].setWavetableSet(sharedSet);
        }
    }

    void loadEmbeddedWavetable(const void* data, size_t size) {
        if (voices.size() == 0) return;
        voices[0].loadEmbeddedWavetable(data, size);
        auto sharedSet = voices[0].getWavetableSet();
        for (size_t i = 1; i < voices.size(); ++i) {
            voices[i].setWavetableSet(sharedSet);
        }
    }

    // ==========================================================================
    // ★ Ver2.5 CPU: MSEG 形状の配布を「変わったときだけ」にする。
    //
    //   従来は processBlock が毎ブロック無条件に呼んでいたため、
    //   MsegState (32点 x 3float = 384B) を 32 ボイス x 2 基 = 24.5KB、
    //   毎ブロックコピーしていた。さらに hasNewState が立つので
    //   オーディオ側でもう 24.5KB コピーが走り、合計 50KB/ブロックの
    //   まったく無駄なメモリ移動で L1/L2 キャッシュを汚していた。
    //
    //   MSEG エディタで点を動かしたときだけ配ればよい。
    //   PluginProcessor 側が「形状が変わった」ことを世代番号で知らせる。
    // ==========================================================================
    void updateMsegStates(const MsegState& state0, const MsegState& state1) {
        for (auto& voice : voices) {
            voice.updateMsegStates(state0, state1);
        }
    }

    // 世代番号が前回と違うときだけ配布する版（オーディオスレッドから毎ブロック呼ぶ用）
    void updateMsegStatesIfChanged(const MsegState& state0, const MsegState& state1, uint32_t generation) {
        if (generation == lastMsegGeneration) return;
        lastMsegGeneration = generation;
        updateMsegStates(state0, state1);
    }

    void noteOn(int noteNumber, float velocity, bool legatoEnabled) {
        // ノートスタックの更新：すでにある場合は一度削除し、最新として末尾に追加
        noteStack.erase(std::remove_if(noteStack.begin(), noteStack.end(),
            [noteNumber](const KeyInfo& k) { return k.noteNumber == noteNumber; }), noteStack.end());
        noteStack.push_back({ noteNumber, velocity });

        // すでに同じノートが鳴っているボイスがあればリリースに移行させる（多重発音防止）
        for (auto& voice : voices) {
            if (voice.getIsActive() && voice.getNoteNumber() == noteNumber) {
                voice.noteOff(false);
            }
        }

        // --- レガート制御 ---
        // UI側でレガート（legatoEnabled）が有効かつ、すでにアクティブなボイスがあれば
        if (legatoEnabled && hasActiveVoices()) {
            int activeVoiceIdx = -1;
            uint32_t latestTime = 0;
            // 最も新しく発音されたアクティブなボイスを探す
            for (int i = 0; i < maxVoices; ++i) {
                if (voices[i].getIsActive() && voices[i].getOnTime() > latestTime) {
                    latestTime = voices[i].getOnTime();
                    activeVoiceIdx = i;
                }
            }

            if (activeVoiceIdx != -1) {
                // 既存のボイスを isLegato = true にして再トリガー（ピッチ・エンベロープ等の滑らかな接続）
                voices[activeVoiceIdx].noteOn(noteNumber, velocity, true);
                return;
            }
        }

        // 1. 空いている（非アクティブ）ボイスを探す
        for (int i = 0; i < maxVoices; ++i) {
            if (!voices[i].getIsActive()) {
                voices[i].noteOn(noteNumber, velocity, false);
                return;
            }
        }

        // 2. 空きがない場合、発音中のボイスの中から「最も古い」ボイスを奪う (Voice Stealing)
        int oldestVoiceIndex = -1;
        uint32_t oldestTime = std::numeric_limits<uint32_t>::max();

        for (int i = 0; i < maxVoices; ++i) {
            if (voices[i].getIsActive() && voices[i].getOnTime() < oldestTime) {
                oldestTime = voices[i].getOnTime();
                oldestVoiceIndex = i;
            }
        }

        if (oldestVoiceIndex != -1) {
            // 最も古いボイスを即座に再起動
            voices[oldestVoiceIndex].noteOn(noteNumber, velocity, false);
        }
    }

    void noteOff(int noteNumber, bool legatoEnabled) {
        // ノートスタックから削除
        noteStack.erase(std::remove_if(noteStack.begin(), noteStack.end(),
            [noteNumber](const KeyInfo& k) { return k.noteNumber == noteNumber; }), noteStack.end());

        // UI側でレガート（legatoEnabled）が有効な場合のみ復帰処理を行う
        if (legatoEnabled) {
            if (!noteStack.empty()) {
                // まだキーが押されている場合、最後のキー（最新のキー）へ遷移させる
                auto nextKey = noteStack.back();
                
                // 現在鳴っているアクティブなボイスを見つけ、そのボイスのピッチを移行
                int activeVoiceIdx = -1;
                uint32_t latestTime = 0;
                for (int i = 0; i < maxVoices; ++i) {
                    if (voices[i].getIsActive() && voices[i].getOnTime() > latestTime) {
                        latestTime = voices[i].getOnTime();
                        activeVoiceIdx = i;
                    }
                }

                if (activeVoiceIdx != -1) {
                    voices[activeVoiceIdx].noteOn(nextKey.noteNumber, nextKey.velocity, true);
                }
                return;
            }
        }

        // スタックが空になった場合、またはレガート無効の通常ポリフォニック時：
        // 該当ノートを鳴らしているボイスをノートオフにする
        for (auto& voice : voices) {
            if (voice.getIsActive() && voice.getNoteNumber() == noteNumber) {
                voice.noteOff(false);
            }
        }
    }

    // ★ Ver2.0: subOutBuffer は「FX を通さないサブ専用バス」。
    //   SUB BYPASS FX が ON のとき、サブはこちらへ出力される。
    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         juce::AudioBuffer<float>& subOutBuffer, double bpm) {
        // ★ Ver2.0: クリアは processBlock 側で済んでいるため二重クリアを廃止
        for (int i = 0; i < maxVoices; ++i) {
            if (voices[i].getIsActive()) {
                voices[i].renderNextBlock(outputBuffer, subOutBuffer, bpm);
            }
        }

        // ★ Ver2.0: GUI の「変調後ライブ値」表示用に、最新ボイスの変調量を公開する
        if (auto* v = getLatestActiveVoice()) {
            const float* src = v->getLastDestMods();
            for (int d = 0; d < BassSynthVoice::kNumDests; ++d)
                liveDestMods[(size_t)d].store(src[d], std::memory_order_relaxed);
            liveFltEnvA.store(v->getLastFilterEnvA(), std::memory_order_relaxed);
            liveFltEnvB.store(v->getLastFilterEnvB(), std::memory_order_relaxed);
            // ★ Ver2.2b: LFO / MSEG のカーブ表示用の再生位置
            for (int i = 0; i < 3; ++i) liveLfoPhase[(size_t)i].store(v->getLfoPhase(i), std::memory_order_relaxed);
            for (int i = 0; i < 2; ++i) liveMsegPhase[(size_t)i].store(v->getMsegPhase(i), std::memory_order_relaxed);
            // ★ Ver2.2e: Mod Env のカーブ表示用
            for (int i = 0; i < 3; ++i) {
                liveModEnvValue[(size_t)i].store(v->getModEnvValue(i), std::memory_order_relaxed);
                liveModEnvStage[(size_t)i].store(v->getModEnvStage(i), std::memory_order_relaxed);
            }
        }
        else {
            // ★ Ver2.2: 発音していなくても Free の LFO / MSEG は回り続けている。
            //   従来はここで一律 0 を書いていたため、ノートを離した瞬間に
            //   GUI の白ドットが中央へ飛び、次のノートでまた別の位置へワープしていた。
            //   PluginProcessor がグローバル・クロックから計算した値を
            //   setIdleDestMods() で渡してくれるので、それをそのまま公開する。
            for (int d = 0; d < BassSynthVoice::kNumDests; ++d)
                liveDestMods[(size_t)d].store(idleDestMods[(size_t)d], std::memory_order_relaxed);
            liveFltEnvA.store(0.0f, std::memory_order_relaxed);
            liveFltEnvB.store(0.0f, std::memory_order_relaxed);
            // ★ Ver2.2c: 発音していないとき、TRIG = Free ならグローバル・クロックの
            //   位置を見せる。Retrig / OneShot は負の値が渡ってくるので更新せず、
            //   最後にトリガーされたときの位置をそのまま保持する。
            for (int i = 0; i < 3; ++i)
                if (idleLfoPhase[(size_t)i] >= 0.0f)
                    liveLfoPhase[(size_t)i].store(idleLfoPhase[(size_t)i], std::memory_order_relaxed);
            for (int i = 0; i < 2; ++i)
                if (idleMsegPhase[(size_t)i] >= 0.0f)
                    liveMsegPhase[(size_t)i].store(idleMsegPhase[(size_t)i], std::memory_order_relaxed);
        }

        // 固定ヘッドルームゲインの適用（ブロック境界のゲイン不連続クリックノイズを100%防止）
        outputBuffer.applyGain(0.25f);
        subOutBuffer.applyGain(0.25f); // サブバスも同じヘッドルームに揃える
    }

    // ★ Ver2.2: グローバル LFO / MSEG クロックへの参照を全ボイスへ配る（所有権は移らない）
    void setGlobalModClocks(const Lfo* lfo3, const Mseg* mseg2) {
        for (auto& v : voices) v.setGlobalModClocks(lfo3, mseg2);
    }

    // ★ Ver2.2: 発音していないときに GUI へ見せる変調量（PluginProcessor が毎ブロック更新）
    void setIdleDestMods(const float* src) noexcept {
        for (int d = 0; d < BassSynthVoice::kNumDests; ++d) idleDestMods[(size_t)d] = src[d];
    }

    // ★ Ver2.2b: 発音していないときのカーブ表示位置（グローバル・クロックの位相）
    void setIdleModPhases(const float* lfo3, const float* mseg2) noexcept {
        for (int i = 0; i < 3; ++i) idleLfoPhase[(size_t)i] = lfo3[i];
        for (int i = 0; i < 2; ++i) idleMsegPhase[(size_t)i] = mseg2[i];
    }

    float getLiveLfoPhase(int i) const noexcept {
        return (i >= 0 && i < 3) ? liveLfoPhase[(size_t)i].load(std::memory_order_relaxed) : 0.0f;
    }
    float getLiveMsegPhase(int i) const noexcept {
        return (i >= 0 && i < 2) ? liveMsegPhase[(size_t)i].load(std::memory_order_relaxed) : 0.0f;
    }

    // ★ Ver2.2e: Mod Env はトリガーでしか動かないので、発音していないときは
    //   最後の値をそのまま保持する（LFO の Retrig / OneShot と同じ扱い）。
    float getLiveModEnvValue(int i) const noexcept {
        return (i >= 0 && i < 3) ? liveModEnvValue[(size_t)i].load(std::memory_order_relaxed) : 0.0f;
    }
    int getLiveModEnvStage(int i) const noexcept {
        return (i >= 0 && i < 3) ? liveModEnvStage[(size_t)i].load(std::memory_order_relaxed) : 0;
    }

    // ★ Ver2.0: GUI スレッドから読む（表示専用。ロックフリー）
    float getLiveDestMod(int dest) const noexcept {
        if (dest < 0 || dest >= BassSynthVoice::kNumDests) return 0.0f;
        return liveDestMods[(size_t)dest].load(std::memory_order_relaxed);
    }

    // ★ Ver2.0: フィルターカーブ表示用のフィルター ENV ライブ値
    float getLiveFilterEnv(int ab) const noexcept {
        return (ab == 0) ? liveFltEnvA.load(std::memory_order_relaxed)
                         : liveFltEnvB.load(std::memory_order_relaxed);
    }

    void setUIParams(float pos, float fmAmt, int fmWave, float fmRatio = 1.0f) {
        voices[0].setUIParams(pos, fmAmt, fmWave, fmRatio);
    }

    // ★ 追加: 表示用(voices[0])オシレーターへMorphを反映
    void setUIMorph(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC) {
        voices[0].setUIMorph(mA, aA, sA, mB, aB, sB, mC, aC, sC);
    }

    const BassSynthVoice* getLatestActiveVoice() const {
        const BassSynthVoice* latestVoice = nullptr;
        uint32_t latestTime = 0;
        for (int i = 0; i < maxVoices; ++i) {
            if (voices[i].getIsActive() && voices[i].getOnTime() > latestTime) {
                latestTime = voices[i].getOnTime();
                latestVoice = &voices[i];
            }
        }
        return latestVoice;
    }

    BassSynthVoice* getLatestActiveVoice() {
        BassSynthVoice* latestVoice = nullptr;
        uint32_t latestTime = 0;
        for (int i = 0; i < maxVoices; ++i) {
            if (voices[i].getIsActive() && voices[i].getOnTime() > latestTime) {
                latestTime = voices[i].getOnTime();
                latestVoice = &voices[i];
            }
        }
        return latestVoice;
    }

    float getLastModPos() const {
        if (auto* v = getLatestActiveVoice()) {
            return v->getLastModPos();
        }
        return voices[0].getLastModPos();
    }

    bool hasActiveVoices() const {
        for (int i = 0; i < maxVoices; ++i) {
            if (voices[i].getIsActive()) return true;
        }
        return false;
    }

    void getMorphValues(float& aA, float& sA, float& aB, float& sB, float& aC, float& sC) const {
        if (auto* v = getLatestActiveVoice()) {
            v->getMorphValues(aA, sA, aB, sB, aC, sC);
        } else {
            voices[0].getMorphValues(aA, sA, aB, sB, aC, sC);
        }
    }

    Mseg& getMsegEngine(int index) {
        return voices[0].getMsegEngine(index);
    }

    void generateSingleCycle(std::array<float, 512>& buffer) {
        if (auto* v = getLatestActiveVoice()) {
            v->generateSingleCycle(buffer);
        } else {
            voices[0].generateSingleCycle(buffer);
        }
    }

private:
    struct KeyInfo {
        int noteNumber;
        float velocity;
    };
    std::vector<KeyInfo> noteStack;

    std::array<BassSynthVoice, 32> voices;
    int maxVoices = 12;
    uint32_t lastMsegGeneration = 0xFFFFFFFFu; // ★ Ver2.5: MSEG 形状の世代番号

    // ★ Ver2.0: 表示専用のライブ変調量
    std::array<std::atomic<float>, BassSynthVoice::kNumDests> liveDestMods = {};
    std::array<float, BassSynthVoice::kNumDests> idleDestMods = { 0.0f }; // ★ Ver2.2
    // ★ Ver2.2b: カーブ表示用の再生位置
    std::array<std::atomic<float>, 3> liveLfoPhase = {};
    std::array<std::atomic<float>, 2> liveMsegPhase = {};
    std::array<float, 3> idleLfoPhase = { 0.0f };
    std::array<float, 2> idleMsegPhase = { 0.0f };
    // ★ Ver2.2e: Mod Env（発音していないときは更新しない = 最後の値を保持）
    std::array<std::atomic<float>, 3> liveModEnvValue = {};
    std::array<std::atomic<int>, 3>   liveModEnvStage = {};
    std::atomic<float> liveFltEnvA { 0.0f }, liveFltEnvB { 0.0f };
};
