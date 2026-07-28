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
    void setParameters(bool sync, float rate, int beat, float amt, int tMode) {
        isSync = sync;
        rateHz = rate;
        beatIdx = beat;
        depth = std::clamp(amt, 0.0f, 1.0f);
        trigMode = std::clamp(tMode, 0, 2);
    }

    // ★ GUIスレッドから呼ばれる安全なデータ更新（ダブルバッファリング）
    void pushNewState(const MsegState& newState) {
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
        // getNextSample() を通らないので、ここでも保留中の形状を取り込む
        if (hasNewState.exchange(false, std::memory_order_acquire)) activeState = pendingState;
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
        if (trigMode == 0) {
            // Free: 位相はリセットしないが、グローバル・クロックへは合わせる
            if (globalRef != nullptr) syncToGlobal(*globalRef);
            return;
        }

        phase = 0.0;
        oneShotDone = false;
    }

    inline float getNextSample(double bpm) {
        // ★ オーディオスレッド側：新しい波形データが届いていたらコピーしてフラグを下ろす（ロックフリー）
        if (hasNewState.exchange(false, std::memory_order_acquire)) {
            activeState = pendingState;
        }

        if (trigMode == 2 && oneShotDone) {
            return evaluateMseg(1.0f) * depth; // One-Shot 完了時は終端の値を維持
        }

        // ★ Ver2.2: Lfo と同じく位相の累積は double（float だと長時間でドリフトする）
        phase += static_cast<double>(currentFreq(bpm)) / sampleRate;

        if (phase >= 1.0) {
            if (trigMode == 2) {
                phase = 1.0;
                oneShotDone = true;
            }
            else {
                phase -= std::floor(phase);
            }
        }

        return evaluateMseg((float)phase) * depth;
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

    MsegState activeState;
    MsegState pendingState;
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

                // ★ カーブ（曲率）の適用
                if (p0.curve > 0.001f) {
                    // Exponential: 曲率がプラスの場合、急激に立ち上がる/落ちる
                    float expFactor = 1.0f + p0.curve * 5.0f;
                    t = std::pow(t, expFactor);
                }
                else if (p0.curve < -0.001f) {
                    // Logarithmic: 曲率がマイナスの場合、ゆっくり立ち上がる/落ちる
                    float logFactor = 1.0f / (1.0f - p0.curve * 5.0f);
                    t = std::pow(t, logFactor);
                }

                // Y値の線形補間（カーブ適用後の t を使用）
                return p0.y + (p1.y - p0.y) * t;
            }
        }
        return 0.0f;
    }
};