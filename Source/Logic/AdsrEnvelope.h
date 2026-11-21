// ==============================================================================
// Source/Logic/AdsrEnvelope.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <algorithm>

class AdsrEnvelope
{
public:
    enum class State { Idle, Declick, Attack, Decay, Sustain, Release };

    AdsrEnvelope() = default;

    void setSampleRate(double sr) {
        sampleRate = std::max(1000.0, sr);
        updateCoefficients();
    }

    void setParameters(float a, float d, float s, float r) {
        paramA = std::isfinite(a) ? std::max(0.0005f, a) : 0.01f;
        paramD = std::isfinite(d) ? std::max(0.0005f, d) : 0.1f;
        sustainLevel = std::isfinite(s) ? juce::jlimit(0.0f, 1.0f, s) : 1.0f;
        paramR = std::isfinite(r) ? std::max(0.0005f, r) : 0.1f;
        updateCoefficients();
    }

    void noteOn(bool isLegato = false) {
        if (isLegato) return; // Legato時はエンベロープを再トリガーしない

        state = State::Attack;
        justResetFlag = true;
    }

    // ★ Phase 3: ボイススチール／アクティブ再トリガー専用
    //   旧ノート音声はボイス出力段の 3.5ms stealTail へシームレスに退避済みのため、
    //   新ノート自体は遅延ゼロ・位相0・エンベロープ0からクリーンに立ち上げる。
    void resetAndNoteOn() noexcept {
        currentValue = 0.0f;
        state = State::Attack;
        justResetFlag = false;
    }

    void noteOff() {
        if (state != State::Idle) {
            state = State::Release;
        }
    }

    // ★ Panic / 全音即時停止用: リリースを経由せず即座に Idle (0.0f) へリセット
    void reset() noexcept {
        state = State::Idle;
        currentValue = 0.0f;
        justResetFlag = false;
    }

    // オシレーターの位相リセットタイミングを通知するフラグ
    bool popJustReset() {
        bool result = justResetFlag;
        justResetFlag = false;
        return result;
    }

    // アナログ RC 充放電カーブによる高品質 ADSR 演算
    float getNextSample() {
        switch (state) {
        case State::Attack:
            // ★ Target Overshoot 方式 (目標値 1.5f):
            // パンチのある凸型指数カーブを描き、1.0f 到達時に即座に Decay へ移行
            currentValue += attackAlpha * (1.5f - currentValue);
            if (currentValue >= 1.0f) {
                currentValue = 1.0f;
                state = State::Decay;
            }
            break;

        case State::Decay:
            // 目標値 sustainLevel に向けて指数減衰
            if (currentValue > sustainLevel) {
                currentValue += decayAlpha * (sustainLevel - currentValue);
                if (currentValue <= sustainLevel + 0.0001f) {
                    currentValue = sustainLevel;
                    state = State::Sustain;
                }
            } else {
                // ★ Phase 3: Decay 中に Sustain ノブが現在値より上へ引き上げられた場合、
                //   1 サンプルの垂直ジャンプを起こさず Sustain の 8ms スムーザーで滑らかに追従する
                state = State::Sustain;
                currentValue += sustainFollowAlpha * (sustainLevel - currentValue);
            }
            break;

        case State::Sustain:
            // ★ 鍵盤押下中の Sustain ノブ操作・変調にリアルタイム追従（時定数約8ms）
            currentValue += sustainFollowAlpha * (sustainLevel - currentValue);
            break;

        case State::Release:
            // ★ 仮想アンダーシュート (-0.005f) への指数減衰:
            // 終盤でプツンと切れない自然な対数減衰と、有限時間での確実なゼロクロス（デノーマル撲滅）
            currentValue += releaseAlpha * (-0.005f - currentValue);
            if (currentValue <= 0.0f) {
                currentValue = 0.0f;
                state = State::Idle;
            }
            break;

        case State::Declick:
            // 互換性のために保持（通常は即時アタックを使用）
            currentValue += releaseAlpha * (-0.005f - currentValue);
            if (currentValue <= 0.0f) {
                currentValue = 0.0f;
                state = State::Attack;
                justResetFlag = true;
            }
            break;

        case State::Idle:
            currentValue = 0.0f;
            break;
        }
        return currentValue;
    }

    bool isActive() const noexcept { return state != State::Idle; }
    bool isReleasing() const noexcept { return state == State::Release; }

    // ★ Ver2.2e: GUI のカーブ表示用（読み出しのみ。処理には一切影響しない）
    float getCurrentValue() const noexcept { return currentValue; }
    //   0=Idle 1=Declick 2=Attack 3=Decay 4=Sustain 5=Release
    int   getStateIndex()  const noexcept { return (int)state; }

private:
    void updateCoefficients() noexcept {
        const float fs = (float)sampleRate;
        // Attack: 0 -> 1.0 (目標 1.5) に要する時定数係数
        // 1.5 - (1.5 - 0)*e^(-t/tau) = 1.0 => e^(-t/tau) = 1/3 => t/tau = ln(3) ≈ 1.0986
        attackAlpha = 1.0f - std::exp(-1.098612f / (paramA * fs));
        attackAlpha = juce::jlimit(0.00001f, 1.0f, attackAlpha);

        // Decay: 3 時定数で約 95% 減衰
        decayAlpha = 1.0f - std::exp(-3.0f / (paramD * fs));
        decayAlpha = juce::jlimit(0.00001f, 1.0f, decayAlpha);

        // Release: 4 時定数で確実に減衰
        releaseAlpha = 1.0f - std::exp(-4.0f / (paramR * fs));
        releaseAlpha = juce::jlimit(0.00001f, 1.0f, releaseAlpha);

        // Sustain 追従 (時定数約 8ms)
        sustainFollowAlpha = 1.0f - std::exp(-1.0f / (0.008f * fs));
    }

    double sampleRate = 44100.0;
    State state = State::Idle;
    float currentValue = 0.0f;

    float paramA = 0.01f;
    float paramD = 0.1f;
    float sustainLevel = 1.0f;
    float paramR = 0.1f;

    float attackAlpha = 0.01f;
    float decayAlpha = 0.01f;
    float releaseAlpha = 0.01f;
    float sustainFollowAlpha = 0.01f;

    bool justResetFlag = false;
};