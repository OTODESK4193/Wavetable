// ==============================================================================
// Source/Logic/Mseg.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include "Lfo.h" // ★ Ver2.2: Sync の拍換算 (Lfo::beatsPerCycleFor) を共有する

// ★ 最大32ノード（固定長）でリアルタイム安全性を確保
constexpr int MAX_MSEG_POINTS = 32;

struct MsegPoint {
    float x{ 0.0f };     // 位相 (0.0 ~ 1.0)
    float y{ 0.0f };     // 値 (-1.0 ~ 1.0)
    float curve{ 0.0f }; // カーブのテンション (-1.0 ~ 1.0)
};

struct MsegState {
    std::array<MsegPoint, MAX_MSEG_POINTS> points;
    int numPoints{ 0 };

    // デフォルト状態（ノコギリ波のような形）で初期化
    MsegState() {
        points[0] = { 0.0f, 1.0f, 0.0f };
        points[1] = { 1.0f, -1.0f, 0.0f };
        numPoints = 2;
    }
};

class Mseg
{
public:
    Mseg() {
        activeState = MsegState();
        pendingState = MsegState();
    }

    void setSampleRate(double sr) {
        sampleRate = std::max(1.0, sr);
    }

    // パラメータの設定 (Lfo.h と完全互換の設計)
    //   ★ Ver2.2b: loop を追加。ON のとき LFO と同じく無限に周回する
    //   （TRIG が OneShot でも止まらない）。OFF なら 1 周で終端値を保持。
    // ★ Ver2.4: delaySec（ノートオンから掛かり始めるまでの秒数）を追加
    void setParameters(bool sync, float rate, int beat, float amt, int tMode, bool loopOn = true,
                       float delaySec = 0.0f) {
        isSync = sync;
        rateHz = rate;
        beatIdx = beat;
        depth = std::clamp(amt, 0.0f, 1.0f);
        trigMode = std::clamp(tMode, 0, 2);
        loop = loopOn;
        if (loop) oneShotDone = false; // LOOP を入れた瞬間に走り出せるように
        delayTime = std::max(0.0f, delaySec);
    }

    // ★ Phase 4: SpinLock による完全ティアリング防止（複数スレッド書込みにも安全・オーディオスレッドは tryLock で非ブロッキング）
    void pushNewState(const MsegState& newState) noexcept {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        pendingState = newState;
        hasNewState.store(true, std::memory_order_release);
    }

    // ==========================================================================
    // ★ Ver2.2: Lfo と同じくグローバル・クロック対応。
    //   Free モードでもノート非再生中に位相が止まらないようにする。
    //   Sync の拍換算は Lfo::beatsPerCycleFor() と完全に共通。
    // ==========================================================================
    inline float currentFreq(double bpm) const noexcept {
        if (isSync && bpm > 0.0)
            return static_cast<float>(bpm / 60.0) / Lfo::beatsPerCycleFor(beatIdx);
        return rateHz;
    }

    void advanceBlock(int numSamples, double bpm) noexcept {
        beginBlock();
        if (numSamples <= 0) return;
        phase += static_cast<double>(currentFreq(bpm)) * static_cast<double>(numSamples) / sampleRate;
        if (phase >= 1.0) phase -= std::floor(phase);
        if (!std::isfinite(phase)) phase = 0.0;
    }

    double getPhase() const noexcept { return phase; }

    // GUI ライブ表示用（位相は進めない）
    float getCurrentValue() const {
        return evaluateMseg((float)phase) * depth;
    }

    void syncToGlobal(const Mseg& g) noexcept { phase = g.phase; }

    void noteOn(bool isLegato = false, const Mseg* globalRef = nullptr) {
        if (isLegato) return;

        // ★ Ver2.2c: LOOP OFF で一度終端まで行ったあとも、
        //   新しいノートで必ず走り直せるようにフラグを落とす。
        oneShotDone = false;
        // ★ Ver2.4: DELAY はトリガー方式に関わらず「ノートオンからの経過時間」で数える
        timeSinceTrigger = 0.0;

        if (trigMode == 0) {
            // Free: 位相はリセットしないが、グローバル・クロックへは合わせる
            if (globalRef != nullptr) syncToGlobal(*globalRef);
            return;
        }

        phase = 0.0;
    }

    // ==========================================================================
    // ★ Ver2.5 CPU: 形状の取り込みを「毎サンプル」から「ブロック先頭 1 回」へ移動。
    //
    //   従来は getNextSample() の中で hasNewState.exchange() を毎サンプル
    //   実行していた。これは x86 では lock 付き命令になり、パイプラインが止まる。
    //   2 基 x 24 ボイス x 48000 = 毎秒 230 万回のロック命令が発生していた。
    //   形状が届くのはブロック境界（GUI 操作時）だけなので、ここで 1 回見れば十分。
    //   1 ブロック内で形状が切り替わらなくなるが、元々 GUI 側の更新は
    //   ブロック単位でしか来ないので挙動は変わらない。
    // ==========================================================================
    inline void beginBlock() noexcept {
        if (!hasNewState.load(std::memory_order_acquire)) return;
        const juce::SpinLock::ScopedTryLockType lock(stateLock);
        if (lock.isLocked() && hasNewState.exchange(false, std::memory_order_acq_rel)) {
            activeState = pendingState;
        }
    }

    // ==========================================================================
    // ★ Ver2.5 CPU: 位相だけ進めて、形状の評価（セグメント探索）はしない軽量版。
    //   MATRIX で未使用の MSEG 用。値は誰も読まないので音は完全に同一で、
    //   GUI のカーブ表示に必要な位相だけが今まで通り進む。
    // ==========================================================================
    inline void skipSample(double bpm) noexcept {
        if (!(!loop && oneShotDone)) {
            phase += static_cast<double>(currentFreq(bpm)) / sampleRate;
            if (phase >= 1.0) {
                if (!loop) { phase = 1.0; oneShotDone = true; }
                else       { phase -= std::floor(phase); }
            }
        }
        timeSinceTrigger += 1.0 / sampleRate;
    }

    inline float getNextSample(double bpm) {
        // ★ Ver2.2c: LOOP を「周回するか否か」の唯一のスイッチにした。
        //   Ver2.2b では TRIG = OneShot のときにしか効かなかったため、
        //   Free / Retrig で LOOP を切り替えても違いが出なかった。
        //     LOOP ON  : 何周でも回り続ける（LFO と同じ）
        //     LOOP OFF : 1 周して終端の値を保持する（エンベロープと同じ）
        //   TRIG は「ノートオンで位相を 0 に戻すかどうか」だけを決める。
        float raw;
        if (!loop && oneShotDone) {
            raw = evaluateMseg(1.0f) * depth;
        }
        else
        {
            // ★ Ver2.2: Lfo と同じく位相の累積は double（float だと長時間でドリフトする）
            phase += static_cast<double>(currentFreq(bpm)) / sampleRate;

            if (phase >= 1.0) {
                if (!loop) {
                    phase = 1.0;
                    oneShotDone = true;
                }
                else {
                    phase -= std::floor(phase);
                }
            }

            raw = evaluateMseg((float)phase) * depth;
        }

        // ★ Ver2.4: DELAY（ノートオンから掛かり始めるまでの時間）。0 なら従来通り素通し。
        float fadeGain = 1.0f;
        if (delayTime > 0.0f) {
            constexpr float kFadeRamp = 0.03f; // クリック防止の 30ms ランプ
            if (timeSinceTrigger < delayTime) fadeGain = 0.0f;
            else if (timeSinceTrigger < delayTime + kFadeRamp)
                fadeGain = (float)((timeSinceTrigger - delayTime) / kFadeRamp);
        }
        timeSinceTrigger += 1.0 / sampleRate;

        return raw * fadeGain;
    }

private:
    double sampleRate = 44100.0;
    double phase = 0.0; // ★ Ver2.2

    bool isSync = false;
    float rateHz = 1.0f;
    int beatIdx = 2;
    float depth = 1.0f;
    int trigMode = 0;     // 0:Free, 1:Retrig, 2:One-Shot
    bool oneShotDone = false;
    bool loop = true;     // ★ Ver2.2b: ON なら LFO と同じく無限に周回する

    // ★ Ver2.4: DELAY
    float delayTime = 0.0f;          // 秒
    double timeSinceTrigger = 1.0e9; // ノートオンからの経過秒

    MsegState activeState;
    MsegState pendingState;
    mutable juce::SpinLock stateLock;
    std::atomic<bool> hasNewState{ false };

    // 位相(0.0~1.0)に対応するY値を計算
    inline float evaluateMseg(float p) const {
        if (activeState.numPoints == 0) return 0.0f;
        if (activeState.numPoints == 1) return activeState.points[0].y;

        // 範囲外の保護
        if (p <= activeState.points[0].x) return activeState.points[0].y;
        if (p >= activeState.points[activeState.numPoints - 1].x) return activeState.points[activeState.numPoints - 1].y;

        // 現在の位相が含まれるセグメント（ノード間）を探す
        for (int i = 0; i < activeState.numPoints - 1; ++i) {
            const auto& p0 = activeState.points[i];
            const auto& p1 = activeState.points[i + 1];

            if (p >= p0.x && p <= p1.x) {
                float rangeX = p1.x - p0.x;
                if (rangeX <= 0.0f) return p1.y;

                // セグメント内の正規化された進行度 (0.0 ~ 1.0)
                float t = (p - p0.x) / rangeX;

                // ==========================================================
                // ★ Ver2.2b: カーブ（曲率）の式を「停滞しない」形へ変更
                //
                //   旧: curve > 0 -> t = pow(t, 1 + curve*5)   （最大 t^6）
                //       curve < 0 -> t = pow(t, 1/(1 - curve*5))
                //
                //   pow(t, e) は e > 1 のとき t = 0 での傾きが厳密に 0 になる。
                //   つまりノードの値に達したあと、しばらく値がまったく動かない
                //   区間ができる。カーブを付けたジグザグ MSEG で
                //   「最小/最大値に達してから動き出すまでに間がある」と
                //   感じられていたのはこれが原因。
                //   （curve < 0 側は逆に「次のノードへ着く手前」で停滞する）
                //
                //   新: 直線成分を必ず 15% 残したブレンドにする。
                //       t' = t*(1-a) + curved*a      a = |curve| * 0.85
                //   これで傾きの最小値が直線の 0.15 倍で下げ止まり、
                //   どの位置でも必ず動き続ける。pow を使わないので軽い
                //   （乗算 4 回）。曲率の最大は t^6 から t^4 相当へ緩めた。
                // ==========================================================
                const float c = p0.curve;
                if (c > 0.001f || c < -0.001f) {
                    const float a = std::min(std::abs(c), 1.0f) * 0.85f;
                    float curved;
                    if (c > 0.0f) {
                        const float q = t * t;      // 立ち上がりが遅い
                        curved = q * q;
                    }
                    else {
                        const float u = 1.0f - t;   // 立ち上がりが速い
                        const float q = u * u;
                        curved = 1.0f - q * q;
                    }
                    t = t * (1.0f - a) + curved * a;
                }

                // Y値の線形補間（カーブ適用後の t を使用）
                return p0.y + (p1.y - p0.y) * t;
            }
        }
        return 0.0f;
    }
};