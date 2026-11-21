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
    PolyVoiceManager() {
        // ★ Phase 1: 全32ボイスが同一のロックフリー WavetableSlot (メイン/プレビュー) を共有する。
        //   これによりテーブル差し替えが全ボイス同時にアトミック反映され、ボイス間の新旧混在や
        //   Preview WAV の32回重複ディスク読み込みが構造的にゼロになる。
        if (!voices.empty()) {
            auto mainS = voices[0].getMainWavetableSlot();
            auto prevS = voices[0].getPreviewWavetableSlot();
            for (size_t i = 1; i < voices.size(); ++i) {
                voices[i].setSharedWavetableSlots(mainS, prevS);
            }
        }
    }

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

    // ★ Phase 4: オーバーサンプリング切替時用・ヒープ確保ゼロのサンプルレート追従
    void setSampleRateNoAlloc(double sampleRate) noexcept {
        for (auto& voice : voices) {
            voice.setSampleRateNoAlloc(sampleRate);
        }
    }

    std::shared_ptr<WavetableOscillator::WavetableSlot> getMainWavetableSlot() const noexcept {
        return voices.empty() ? nullptr : voices[0].getMainWavetableSlot();
    }
    std::shared_ptr<WavetableOscillator::WavetableSlot> getPreviewWavetableSlot() const noexcept {
        return voices.empty() ? nullptr : voices[0].getPreviewWavetableSlot();
    }

    void setMaxVoices(int numVoices) {
        const int clamped = std::clamp(numVoices, 1, 32);
        if (clamped < maxVoices) {
            // ★ Phase 3: maxVoices 減少時に範囲外の発音中ボイスをハードカットせず自然リリースへ移行
            //   （クリックノイズ＆後からのゾンビ復活を完全防止）
            for (int i = clamped; i < maxVoices; ++i) {
                if (voices[(size_t)i].getIsActive()) {
                    voices[(size_t)i].noteOff(false);
                }
            }
        }
        maxVoices = clamped;
    }

    void loadFactoryWavetable(int index) {
        if (voices.empty()) return;
        voices[0].loadFactoryWavetable(index);
    }

    void loadCustomWavetable(const juce::File& file) {
        if (voices.empty()) return;
        voices[0].loadCustomWavetable(file);
    }

    void loadEmbeddedWavetable(const void* data, size_t size) {
        if (voices.empty()) return;
        voices[0].loadEmbeddedWavetable(data, size);
    }

    void loadPreviewWavetable(const juce::File& file) {
        if (voices.empty()) return;
        voices[0].loadPreviewWavetable(file);
    }

    void setFormulaPreviewActive(bool active) {
        for (auto& voice : voices) {
            voice.setFormulaPreviewActive(active);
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

    // ★ Ver2.6.2: その鍵がいま押されているか（ノートスタックにあるか）
    bool isKeyHeld(int noteNumber) const {
        for (const auto& k : noteStack) if (k.noteNumber == noteNumber) return true;
        return false;
    }

    // ★ Panic / 全ボイス・ノートスタック・GUIライブ変調表示の完全即時リセット (オーディオスレッド専用)
    void panicReset() noexcept {
        noteStack.clear();
        for (auto& v : voices) {
            v.panicReset();
        }
        for (auto& m : liveDestMods) {
            m.store(0.0f, std::memory_order_relaxed);
        }
        idleDestMods.fill(0.0f);
        for (int i = 0; i < 3; ++i) {
            liveModEnvValue[(size_t)i].store(0.0f, std::memory_order_relaxed);
            liveModEnvStage[(size_t)i].store(0, std::memory_order_relaxed);
        }
        liveFltEnvA.store(0.0f, std::memory_order_relaxed);
        liveFltEnvB.store(0.0f, std::memory_order_relaxed);
        liveDispActive.store(false, std::memory_order_release);
    }

    // ★ MIDI CC 123 (All Notes Off) 用: 押下スタックをクリアし全アクティブボイスを自然リリースへ移行
    void allNotesOff() noexcept {
        noteStack.clear();
        for (auto& v : voices) {
            if (v.getIsActive()) {
                v.noteOff(false);
            }
        }
    }

    void noteOn(int noteNumber, float velocity, bool legatoEnabled) {
        // ==================================================================
        // ★ Ver2.6.2 不具合修正: レガートは「別の鍵がまだ押されている」ときだけ成立する
        //
        //   従来は hasActiveVoices() だけを見ていた。しかし「アクティブ」には
        //   【リリース中のボイス】も含まれる。そのため
        //     ノートオン -> ノートオフ -> すぐ同じ音をノートオン
        //   としたとき、まだ余韻が残っているボイスがレガート対象に選ばれ、
        //   BassSynthVoice::noteOn(isLegato = true) -> AdsrEnvelope::noteOn(true) が
        //   「レガート中はエンベロープを再トリガーしない」で即 return するため、
        //   ampEnv が Release のまま＝【音がまったく出ない】状態になっていた。
        //   余韻が消えて isActive が false になるまで復帰しないので、
        //   「しっかり音が消えないと次の音が鳴らない」という症状になる。
        //   Poly を増やしても、レガート分岐が空きボイス探索より先に return するため効果がない。
        //
        //   本来レガートは「前の鍵を押したまま次の鍵を弾く」＝音が重なるときの機能。
        //   そこで【他の鍵が実際に押されているか】を判定条件にする。
        // ==================================================================
        bool anotherKeyHeld = false;
        for (const auto& k : noteStack)
            if (k.noteNumber != noteNumber) { anotherKeyHeld = true; break; }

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
        if (legatoEnabled && anotherKeyHeld) {
            int activeVoiceIdx = -1;
            uint32_t latestTime = 0;
            // 「まだ押されている鍵を鳴らしている」ボイスの中から最新のものを選ぶ。
            // リリース中のボイス（鍵が離れている）は対象外。
            for (int i = 0; i < maxVoices; ++i) {
                if (!voices[i].getIsActive()) continue;
                const int vn = voices[i].getNoteNumber();
                if (vn == noteNumber) continue;   // いま押した音そのものは対象外
                if (!isKeyHeld(vn)) continue;     // ★ リリース中のボイスへはレガートしない
                if (voices[i].getOnTime() > latestTime) {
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

        // 2. 空きがない場合 (Voice Stealing):
        //    まずリリース中ボイスの中から最も音量が小さい（聞こえにくい）ボイスを優先して奪う
        int stealIndex = -1;
        float lowestReleaseLevel = 2.0f;
        uint32_t oldestReleaseTime = std::numeric_limits<uint32_t>::max();
        for (int i = 0; i < maxVoices; ++i) {
            if (voices[(size_t)i].getIsActive() && voices[(size_t)i].isReleasing()) {
                const float lv = voices[(size_t)i].getAmpEnvValue();
                if (lv < lowestReleaseLevel - 1.0e-4f
                    || (std::abs(lv - lowestReleaseLevel) <= 1.0e-4f && voices[(size_t)i].getOnTime() < oldestReleaseTime)) {
                    lowestReleaseLevel = lv;
                    oldestReleaseTime = voices[(size_t)i].getOnTime();
                    stealIndex = i;
                }
            }
        }

        // 3. リリース中ボイスが無ければ、保持中ボイスの中から最も古いものを奪う
        if (stealIndex == -1) {
            uint32_t oldestTime = std::numeric_limits<uint32_t>::max();
            for (int i = 0; i < maxVoices; ++i) {
                if (voices[(size_t)i].getIsActive() && voices[(size_t)i].getOnTime() < oldestTime) {
                    oldestTime = voices[(size_t)i].getOnTime();
                    stealIndex = i;
                }
            }
        }

        if (stealIndex != -1) {
            // ボイス出力段の 3.5ms stealTail により遅延ゼロ・クリックゼロで即座に再起動
            voices[(size_t)stealIndex].noteOn(noteNumber, velocity, false);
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
                
                // ★ Ver2.6.2: 遷移させるのは「いま離した鍵を鳴らしていたボイス」か
                //   「まだ押されている鍵を鳴らしているボイス」だけ。
                //   昔の余韻（リリース中）のボイスを掴んでしまうと、
                //   そこへレガートで音程だけ移り、やはり無音のままになる。
                int activeVoiceIdx = -1;
                uint32_t latestTime = 0;
                for (int i = 0; i < maxVoices; ++i) {
                    if (!voices[i].getIsActive()) continue;
                    const int vn = voices[i].getNoteNumber();
                    if (vn != noteNumber && !isKeyHeld(vn)) continue;
                    if (voices[i].getOnTime() > latestTime) {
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
        // ★ Phase 3: maxVoices を下げた直後のリリース中ボイスも含め最後まで描画してクリック＆ゾンビ化を防止
        for (auto& voice : voices) {
            if (voice.getIsActive()) {
                voice.renderNextBlock(outputBuffer, subOutBuffer, bpm);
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
            // ★ Phase 4: GUI スレッド波形表示用のロックフリー・ライブスナップショット公開
            float aA = 0.0f, sA = 0.0f, aB = 0.0f, sB = 0.0f, aC = 0.0f, sC = 0.0f;
            v->getMorphValues(aA, sA, aB, sB, aC, sC);
            liveDispPos.store(v->getLastModPos(), std::memory_order_relaxed);
            liveDispFm.store(v->getLastModFm(), std::memory_order_relaxed);
            liveDispMorph[0].store(aA, std::memory_order_relaxed);
            liveDispMorph[1].store(sA, std::memory_order_relaxed);
            liveDispMorph[2].store(aB, std::memory_order_relaxed);
            liveDispMorph[3].store(sB, std::memory_order_relaxed);
            liveDispMorph[4].store(aC, std::memory_order_relaxed);
            liveDispMorph[5].store(sC, std::memory_order_relaxed);
            liveDispActive.store(true, std::memory_order_release);
        }
        else {
            liveDispActive.store(false, std::memory_order_release);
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

    // ★ Phase 4: GUI スレッドから完全にロックフリーでライブ波形表示状態を取得（voices[0] への競合アクセスを根絶）
    bool getLiveDisplayState(float& pos, float& fmAmt,
                             float& aA, float& sA, float& aB, float& sB, float& aC, float& sC) const noexcept {
        if (!liveDispActive.load(std::memory_order_acquire)) return false;
        pos   = liveDispPos.load(std::memory_order_relaxed);
        fmAmt = liveDispFm.load(std::memory_order_relaxed);
        aA    = liveDispMorph[0].load(std::memory_order_relaxed);
        sA    = liveDispMorph[1].load(std::memory_order_relaxed);
        aB    = liveDispMorph[2].load(std::memory_order_relaxed);
        sB    = liveDispMorph[3].load(std::memory_order_relaxed);
        aC    = liveDispMorph[4].load(std::memory_order_relaxed);
        sC    = liveDispMorph[5].load(std::memory_order_relaxed);
        return true;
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
    // ★ Phase 4: GUI 波形プレビュー用の完全ロックフリー・スナップショット
    std::atomic<bool>  liveDispActive { false };
    std::atomic<float> liveDispPos { 0.0f }, liveDispFm { 0.0f };
    std::array<std::atomic<float>, 6> liveDispMorph = {};
};
