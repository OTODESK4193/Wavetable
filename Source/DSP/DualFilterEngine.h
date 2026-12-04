// ==============================================================================
// Source/DSP/DualFilterEngine.h
//
// Ver 2.0 (Wavetable)
//  - JUCE の StateVariableTPTFilter を自前 TPT (Zavalishin) 実装に置き換え。
//    係数 (g / h / R2) は 16 サンプルごとにのみ再計算し、途中は線形補間する。
//    これにより毎サンプル走っていた std::tan() を 1/16 に削減（CPU の最大要因だった）。
//    伝達関数は JUCE 版と同一式なので、係数が静止していれば従来と同じ音になる。
//  - フィルタータイプを追加:
//      6 = Vowel  (A/E/I/O/U フォルマント 3バンド。PicoSampler / QuadMorphFilter 由来)
//      7 = Comb+  (フィードバックコム + Wet Mix。PicoSampler 由来)
//    0..5 は BassSynth と同じ挙動を維持（既存プリセット互換）。
//  - 12dB / 24dB スロープ切替を追加（LPF / HPF / BPF のみ。既定は 12dB = 従来動作）。
//  - GUI のカーブ表示用に getMagnitudeForFrequency() を提供。
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <algorithm>
#include "LadderFilter.h"

class DualFilterEngine
{
public:
    enum FilterType
    {
        LPF = 0, HPF, BPF, Notch, Comb, LadderLPF, Vowel, CombPlus, Phaser,
        DiodeAcid, SampleHold, DriveSVF, NumFilterTypes
    };
    enum Routing { Serial = 0, Parallel };

    // 係数を再計算する間隔（サンプル）。この間は線形補間で繋ぐ。
    // ★ Ver2.6 (T2-4) 却下: 32 サンプルへ伸ばすことを試したが、
    //   401 ケース検証で最悪 +6.8dB（＝まったく別の音）になった。
    //   このファイル冒頭のコメントどおり、補間中は h が g/R2 と
    //   整合しない状態になるため、窓を伸ばすと高レゾナンス時に
    //   フィルターが破綻する。16 のまま据え置く。
    static constexpr int kCoefInterval = 16;
    // 状態変数の異常検出しきい値（これを超えたらリセット）
    static constexpr float kStateLimit = 1000.0f;

    DualFilterEngine() = default;

    void prepare(double sr, int samplesPerBlock)
    {
        sampleRate = (sr > 1000.0) ? sr : 44100.0;
        juce::dsp::ProcessSpec spec{ sampleRate, (juce::uint32)juce::jmax(1, samplesPerBlock), 2 };

        secA.prepare(sampleRate, spec);
        secB.prepare(sampleRate, spec);
    }

    // ★ Phase 4: オーバーサンプリング切替時用・ヒープ確保ゼロのサンプルレート追従
    void setSampleRateNoAlloc(double sr) noexcept
    {
        sampleRate = (sr > 1000.0) ? sr : 44100.0;
        secA.setSampleRateNoAlloc(sampleRate);
        secB.setSampleRateNoAlloc(sampleRate);
    }

    void reset()
    {
        secA.reset();
        secB.reset();
    }

    // --- 毎サンプル呼ばれる。ターゲットを書き込むだけなので安価。---
    inline void setFilterA(int type, float cutoff, float res,
                           float formant = 0.0f, float combMix = 0.5f, bool slope24 = false) noexcept
    {
        secA.setTargets(type, cutoff, res, formant, combMix, slope24);
    }

    inline void setFilterB(int type, float cutoff, float res,
                           float formant = 0.0f, float combMix = 0.5f, bool slope24 = false) noexcept
    {
        secB.setTargets(type, cutoff, res, formant, combMix, slope24);
    }

    // ★ Ver2.0: フィルター A / B の個別バイパス
    inline void setEnabled(bool aOn, bool bOn) noexcept { onA = aOn; onB = bOn; }

    inline void setRouting(int routingMode, float mixVal) noexcept
    {
        currentRouting = (routingMode == 1) ? Parallel : Serial;
        mix = juce::jlimit(0.0f, 1.0f, mixVal);
    }

    inline void processStereo(float& inL, float& inR) noexcept
    {
        if (!onA && !onB) return; // 両方 OFF なら完全バイパス

        if (onA) secA.tick();
        if (onB) secB.tick();

        // ★ V1.1.3: 片方のみ ON のときは完全対称に、生きているフィルターを 100% 出力する
        //   （従来は A OFF / B ON 時だけ MIX が掛かり原音が混ざり、カーブ表示と乖離していた）
        if (onA && !onB)
        {
            inL = secA.process(0, inL);
            inR = secA.process(1, inR);
            return;
        }
        if (!onA && onB)
        {
            inL = secB.process(0, inL);
            inR = secB.process(1, inR);
            return;
        }

        const float aL = secA.process(0, inL);
        const float aR = secA.process(1, inR);

        if (currentRouting == Serial)
        {
            // 直列: A の出力を B へ (Mix は B の Wet 量)
            const float bL = secB.process(0, aL);
            const float bR = secB.process(1, aR);
            inL = aL * (1.0f - mix) + bL * mix;
            inR = aR * (1.0f - mix) + bR * mix;
        }
        else
        {
            // 並列: 原音を B にも入れ、A と B の結果をブレンド
            const float bL = secB.process(0, inL);
            const float bR = secB.process(1, inR);
            inL = aL * (1.0f - mix) + bL * mix;
            inR = aR * (1.0f - mix) + bR * mix;
        }
    }

    // ==========================================================================
    // GUI 用: 周波数特性（振幅）。オーディオスレッドの状態には一切触れない純関数。
    // ==========================================================================
    struct CurveParams
    {
        int    type    = LPF;
        float  cutoff  = 20000.0f;
        float  res     = 0.0f;    // 0..1 (UI レンジ)
        float  formant = 0.0f;    // 0..1
        float  combMix = 0.5f;    // 0..1
        bool   slope24 = false;
        double sampleRate = 44100.0;
    };

    static float getMagnitudeForFrequency(float freqHz, const CurveParams& p) noexcept
    {
        const float fc = juce::jlimit(20.0f, 20000.0f, p.cutoff);
        const float q  = resToQ(p.res);

        switch (p.type)
        {
            case LPF: case HPF: case BPF: case Notch:
            {
                const float w  = freqHz / fc;
                const float w2 = w * w;
                // 24dB カスケード時は各段 sqrt(Q) にスケーリング
                const float effQ = (p.slope24) ? std::sqrt(q) : q;
                const float d  = 1.0f / effQ;
                const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                const float base = 1.0f / std::max(1.0e-4f, den);

                float m = base;
                if      (p.type == BPF)   m = base * (w * d);
                else if (p.type == HPF)   m = base * w2;
                else if (p.type == Notch) m = std::abs(1.0f - w2) * base; // ★ 完全なゼロトラップ Notch

                if (p.slope24) m = m * m;
                return m;
            }

            case LadderLPF:
            {
                // 4 次ローパス近似 + レゾナンスピーク
                const float w  = freqHz / fc;
                const float w2 = w * w;
                const float d  = 1.0f / std::max(0.35f, q);
                const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                const float m = 1.0f / std::max(1.0e-4f, den);
                return m * m;
            }

            case Comb:
            case CombPlus:
            {
                // チューニング補正 (1サンプル) を反映したディレイ長
                const float delaySamples = std::max(2.0f, (float)p.sampleRate / std::max(20.0f, fc) - 1.0f);
                const float fb = (p.type == Comb) ? juce::jlimit(0.0f, 0.995f, p.res * 0.995f)
                                                  : juce::jlimit(0.0f, 0.98f, p.res * 0.98f);
                const float wD = 2.0f * juce::MathConstants<float>::pi * freqHz
                                 * (delaySamples / (float)p.sampleRate);
                const float combMag = 1.0f / std::sqrt(std::max(1.0e-4f,
                                        1.0f + fb * fb - 2.0f * fb * std::cos(wD)));
                if (p.type == Comb) return combMag;

                const float wet = juce::jlimit(0.0f, 1.0f, p.combMix);
                return (1.0f - wet) + combMag * wet;
            }

            case Phaser:
            {
                const int   stages = p.slope24 ? 8 : 4;
                const float phi = -2.0f * (float)stages * std::atan(freqHz / fc);
                const float mix = juce::jlimit(0.0f, 1.0f, p.combMix);
                const float dry = 1.0f - mix;

                float m = std::sqrt(juce::jmax(0.0f,
                            dry * dry + mix * mix + 2.0f * dry * mix * std::cos(phi)));

                const float fb = juce::jlimit(0.0f, 0.95f, p.res * 0.95f);
                m /= juce::jmax(0.25f, 1.0f - fb * std::cos(phi) * 0.75f);
                return m;
            }

            case Vowel:
            {
                float f1 = 800.0f, f2 = 1150.0f, f3 = 2900.0f;
                getVowelFreqs(p.formant, p.cutoff, (float)p.sampleRate, f1, f2, f3);
                const float vq = vowelQ(p.res);
                const float norm = 1.0f / vq; // ★ DSP と一致した 1/Q 正規化

                auto bandMag = [&](float centreF)
                {
                    const float w  = freqHz / std::max(10.0f, centreF);
                    const float w2 = w * w;
                    const float d  = 1.0f / vq;
                    const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                    return (w * d) / std::max(1.0e-4f, den);
                };
                return (bandMag(f1) * 1.2f + bandMag(f2) * 1.0f + bandMag(f3) * 0.8f) * norm;
            }

            case DiodeAcid:
            {
                // TB-303 特有のレゾナンスによる周波数上方シフト (+30%)
                const float effFc = fc * (1.0f + 0.35f * p.res * p.res);
                const float w = freqHz / effFc;
                const float w2 = w * w;
                const float d = 1.0f / std::max(0.4f, q * 0.85f);
                const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                const float m = 1.0f / std::max(1.0e-4f, den);
                // 18dB/oct 的な緩やかな肩と鋭いピーク
                return m * std::sqrt(m);
            }

            case SampleHold:
            {
                // ダウンサンプル S&H 特性: sinc(pi * f / fc) + エイリアス共振
                const float w = freqHz / std::max(20.0f, fc);
                const float sinc = (w < 1.0e-4f) ? 1.0f : std::abs(std::sin(juce::MathConstants<float>::pi * w) / (juce::MathConstants<float>::pi * w));
                const float resPeak = 1.0f / (1.0f + 10.0f * (w - 1.0f) * (w - 1.0f));
                return sinc + p.res * 2.5f * resPeak;
            }

            case DriveSVF:
            {
                // ドライブ付き SVF (LPF 特性 + 飽和リミット)
                const float w  = freqHz / fc;
                const float w2 = w * w;
                const float effQ = (p.slope24) ? std::sqrt(q) : q;
                const float d  = 1.0f / effQ;
                const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                float m = 1.0f / std::max(1.0e-4f, den);
                if (p.slope24) m = m * m;
                return m;
            }

            default: return 1.0f;
        }
    }

private:
    // --- 共通のマッピング（DSP と GUI カーブで必ず同じ式を使う）---
    static inline float resToQ(float res01) noexcept
    {
        // BassSynth 互換: 0..1 -> 0.707..10 (JUCE setResonance と同じレンジ)
        return juce::jmap(juce::jlimit(0.0f, 1.0f, res01), 0.707f, 10.0f);
    }

    static inline float vowelQ(float res01) noexcept
    {
        return juce::jlimit(0.5f, 8.0f, 0.5f + juce::jlimit(0.0f, 1.0f, res01) * 7.5f);
    }

    static inline void getVowelFreqs(float formant01, float cutoffHz, float sr,
                                     float& f1, float& f2, float& f3) noexcept
    {
        // A, E, I, O, U の基本 3 フォルマント (Hz) - E の F1 を音響学標準 530Hz に修正
        static const float vowelFreqs[5][3] = {
            { 800.0f, 1150.0f, 2900.0f }, // A
            { 530.0f, 2000.0f, 2800.0f }, // E
            { 270.0f, 2300.0f, 3000.0f }, // I
            { 450.0f,  800.0f, 2830.0f }, // O
            { 325.0f,  700.0f, 2700.0f }  // U
        };

        const float pos  = juce::jlimit(0.0f, 4.0f, juce::jlimit(0.0f, 1.0f, formant01) * 4.0f);
        const int   idx  = juce::jlimit(0, 4, (int)pos);
        const float frac = pos - (float)idx;
        const int   nextIdx = std::min(4, idx + 1);

        f1 = juce::jmap(frac, vowelFreqs[idx][0], vowelFreqs[nextIdx][0]);
        f2 = juce::jmap(frac, vowelFreqs[idx][1], vowelFreqs[nextIdx][1]);
        f3 = juce::jmap(frac, vowelFreqs[idx][2], vowelFreqs[nextIdx][2]);

        // Cutoff ノブでフォルマント全体をシフト
        const float shift = juce::jlimit(0.02f, 20.0f, cutoffHz / 1000.0f);
        const float nyq = sr * 0.45f;
        f1 = juce::jlimit(50.0f, nyq, f1 * shift);
        f2 = juce::jlimit(50.0f, nyq, f2 * shift);
        f3 = juce::jlimit(50.0f, nyq, f3 * shift);
    }

    static inline float snapToZero(float v) noexcept
    {
        return (std::abs(v) < 1.0e-15f) ? 0.0f : v;
    }

    // ==========================================================================
    // 1 系統ぶんのフィルター
    // ==========================================================================
    struct Section
    {
        void prepare(double sr, const juce::dsp::ProcessSpec& spec)
        {
            sampleRate = sr;
            piOverSr = juce::MathConstants<float>::pi / (float)sr;
            // ★ 安全なナイキストマージン (0.45 * sr) により tan() 発散・負ラップを構造的に根絶
            maxG = std::tan(juce::MathConstants<float>::pi * 0.45f);
            maxCutoff = juce::jmin(20000.0f, (float)sr * 0.45f);
            dcBlockCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 5.0f / (float)sr);

            ladderL.prepare(sr);
            ladderR.prepare(sr);

            combDelay.prepare(spec);
            combDelay.setMaximumDelayInSamples((int)(sr * 0.05) + 16);

            reset();
            snapCoefficientsToTarget();
        }

        void setSampleRateNoAlloc(double sr) noexcept
        {
            sampleRate = sr;
            piOverSr = juce::MathConstants<float>::pi / (float)sr;
            maxG = std::tan(juce::MathConstants<float>::pi * 0.45f);
            maxCutoff = juce::jmin(20000.0f, (float)sr * 0.45f);
            dcBlockCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 5.0f / (float)sr);
            ladderL.prepare(sr);
            ladderR.prepare(sr);
            reset();
            snapCoefficientsToTarget();
        }

        void reset()
        {
            for (int st = 0; st < 2; ++st)
                for (int ch = 0; ch < 2; ++ch) { s1[st][ch] = 0.0f; s2[st][ch] = 0.0f; }

            for (int b = 0; b < 3; ++b)
                for (int ch = 0; ch < 2; ++ch) { fs1[b][ch] = 0.0f; fs2[b][ch] = 0.0f; }

            for (int s = 0; s < 8; ++s)
                for (int ch = 0; ch < 2; ++ch) apState[s][ch] = 0.0f;
            apPrev[0] = apPrev[1] = 0.0f;

            for (int i = 0; i < 4; ++i)
                for (int ch = 0; ch < 2; ++ch) ds[i][ch] = 0.0f;
            acidDcX1[0] = acidDcX1[1] = 0.0f;
            acidDcY1[0] = acidDcY1[1] = 0.0f;

            for (int st = 0; st < 2; ++st)
                for (int ch = 0; ch < 2; ++ch) { drvS1[st][ch] = 0.0f; drvS2[st][ch] = 0.0f; }

            shPhase[0] = shPhase[1] = 0.0f;
            shHeld[0] = shHeld[1] = 0.0f;
            dcX1[0] = dcX1[1] = 0.0f;
            dcY1[0] = dcY1[1] = 0.0f;

            ladderL.reset();
            ladderR.reset();
            combDelay.reset();
            counter = 0;
        }

        inline void setTargets(int t, float cutoff, float res,
                               float formantAmt, float combWet, bool s24) noexcept
        {
            if (t == inT && cutoff == inCutoff && res == inRes
                && formantAmt == inFormant && combWet == inCombWet && s24 == inSlope24) return;
            inT = t; inCutoff = cutoff; inRes = res;
            inFormant = formantAmt; inCombWet = combWet; inSlope24 = s24;

            const int  newType    = juce::jlimit(0, (int)NumFilterTypes - 1, t);
            const bool typeChanged  = (newType != type);
            const bool slopeTurnedOn = (s24 && !slope24);

            type      = newType;
            tgtCutoff = std::isfinite(cutoff)     ? juce::jlimit(20.0f, maxCutoff, cutoff) : 1000.0f;
            tgtRes    = std::isfinite(res)        ? juce::jlimit(0.0f, 1.0f, res)          : 0.0f;
            formant   = std::isfinite(formantAmt) ? juce::jlimit(0.0f, 1.0f, formantAmt)   : 0.0f;
            combMix   = std::isfinite(combWet)    ? juce::jlimit(0.0f, 1.0f, combWet)      : 0.5f;
            slope24   = s24;

            if (typeChanged)
            {
                // ★ フィルタータイプ切替時: 過去モードの残留状態・古い係数による暴走クリックを防止
                clearStateForType(type);
                snapCoefficientsToTarget();
                counter = kCoefInterval;
            }
            else if (slopeTurnedOn)
            {
                // ★ 12dB -> 24dB 切替時: 未使用だった2段目の古い残響をクリア
                for (int ch = 0; ch < 2; ++ch) {
                    s1[1][ch] = s2[1][ch] = 0.0f;
                    drvS1[1][ch] = drvS2[1][ch] = 0.0f;
                    for (int s = 4; s < 8; ++s) apState[s][ch] = 0.0f;
                }
            }
        }

        // 16 サンプルごとに係数を再計算し、毎サンプル滑らかに線形補間（オフバイワン修正済み）
        inline void tick() noexcept
        {
            if (counter <= 0)
            {
                recalcTargetsAndDeltas();
                counter = kCoefInterval;
            }

            g  += dG;
            R2 += dR2;
            fR += dFR;
            fg[0] += dFg[0]; fg[1] += dFg[1]; fg[2] += dFg[2];
            combDelaySamples += dCombDelay;
            combFeedback     += dCombFeedback;
            smoothRes        += dSmoothRes;
            smoothCutoff     += dSmoothCutoff;
            --counter;

            if (type <= (int)Notch || type == (int)DriveSVF)
                h = 1.0f / (1.0f + R2 * g + g * g);
            else if (type == (int)Phaser || type == (int)DiodeAcid)
                ladderG = g / (1.0f + g);
        }

        inline float process(int ch, float x) noexcept
        {
            if (!std::isfinite(x)) x = 0.0f;

            switch (type)
            {
                case LadderLPF:
                    return (ch == 0) ? ladderL.processSample(x) : ladderR.processSample(x);

                case Comb:
                {
                    // ★ Lagrange3rd 補間ディレイ（リアルタイム遅延変調時の整数境界クリックを完全解消）
                    combDelay.setDelay(combDelaySamples);
                    const float delayed = combDelay.popSample(ch);

                    // ★ DC ブロッカー (5Hz SR連動) + NaN/デノーマル保護
                    const float dcIn = std::isfinite(delayed) ? delayed : 0.0f;
                    float dcOut = dcIn - dcX1[ch] + dcBlockCoeff * dcY1[ch];
                    if (!std::isfinite(dcOut) || std::abs(dcOut) > kStateLimit) { dcOut = 0.0f; dcX1[ch] = 0.0f; }
                    dcX1[ch] = snapToZero(dcIn);
                    dcY1[ch] = snapToZero(dcOut);

                    const float saturated = std::tanh(x + dcOut * combFeedback);
                    combDelay.pushSample(ch, snapToZero(saturated));
                    return saturated;
                }

                case CombPlus:
                {
                    combDelay.setDelay(combDelaySamples);
                    const float delayed = combDelay.popSample(ch);

                    const float dcIn = std::isfinite(delayed) ? delayed : 0.0f;
                    float dcOut = dcIn - dcX1[ch] + dcBlockCoeff * dcY1[ch];
                    if (!std::isfinite(dcOut) || std::abs(dcOut) > kStateLimit) { dcOut = 0.0f; dcX1[ch] = 0.0f; }
                    dcX1[ch] = snapToZero(dcIn);
                    dcY1[ch] = snapToZero(dcOut);

                    // ★ 緩やかなソフトリミット飽和により通常域はクリーンなまま高FB(0.98)での発散・クリップを防止
                    const float fbRaw = x + dcOut * combFeedback;
                    const float fbSafe = (std::abs(fbRaw) <= 1.0f) ? fbRaw : (2.0f * std::tanh(fbRaw * 0.5f));
                    combDelay.pushSample(ch, snapToZero(fbSafe));
                    // ★ V1.1.3: DC ブロッカー通過後の dcOut を出力に使い、高FB時のDCオフセット漏れを防止
                    return x * (1.0f - combMix) + dcOut * combMix;
                }

                case Vowel:
                    return processVowel(ch, x);

                case Phaser:
                    return processPhaser(ch, x);

                case DiodeAcid:
                    return processDiodeAcid(ch, x);

                case SampleHold:
                    return processSampleHold(ch, x);

                case DriveSVF:
                    return processDriveSVF(ch, x);

                default:
                {
                    // 0=LPF, 1=HPF, 2=BPF, 3=Notch
                    float out = svfStage(0, ch, x, type);
                    if (slope24) out = svfStage(1, ch, out, type);
                    return out;
                }
            }
        }

    private:
        void clearStateForType(int t) noexcept
        {
            switch (t)
            {
                case LadderLPF:
                    ladderL.reset(); ladderR.reset();
                    break;
                case Comb:
                case CombPlus:
                    combDelay.reset();
                    dcX1[0] = dcX1[1] = dcY1[0] = dcY1[1] = 0.0f;
                    break;
                case Vowel:
                    for (int b = 0; b < 3; ++b)
                        for (int ch = 0; ch < 2; ++ch) { fs1[b][ch] = 0.0f; fs2[b][ch] = 0.0f; }
                    break;
                case Phaser:
                    for (int s = 0; s < 8; ++s)
                        for (int ch = 0; ch < 2; ++ch) apState[s][ch] = 0.0f;
                    apPrev[0] = apPrev[1] = 0.0f;
                    break;
                case DiodeAcid:
                    for (int i = 0; i < 4; ++i)
                        for (int ch = 0; ch < 2; ++ch) ds[i][ch] = 0.0f;
                    acidDcX1[0] = acidDcX1[1] = acidDcY1[0] = acidDcY1[1] = 0.0f;
                    break;
                case SampleHold:
                    shPhase[0] = shPhase[1] = 0.0f;
                    shHeld[0] = shHeld[1] = 0.0f;
                    break;
                case DriveSVF:
                    for (int st = 0; st < 2; ++st)
                        for (int ch = 0; ch < 2; ++ch) { drvS1[st][ch] = 0.0f; drvS2[st][ch] = 0.0f; }
                    break;
                default:
                    for (int st = 0; st < 2; ++st)
                        for (int ch = 0; ch < 2; ++ch) { s1[st][ch] = 0.0f; s2[st][ch] = 0.0f; }
                    break;
            }
        }

        // 高速・非分岐ソフトサチュレーター
        static inline float softSaturate(float v) noexcept
        {
            return v / (1.0f + std::abs(v) * 0.5f);
        }

        // ★ TPT SVF: 自己発振対応 & Notch 完全ゼロトラップ
        inline float svfStage(int stage, int ch, float x, int outMode) noexcept
        {
            float& z1 = s1[stage][ch];
            float& z2 = s2[stage][ch];

            const float yHP = h * (x - (R2 + g) * z1 - z2);
            const float yBP = yHP * g + z1;
            const float satBP = softSaturate(yBP);
            z1 = yHP * g + satBP;
            const float yLP = satBP * g + z2;
            z2 = satBP * g + yLP;

            if (!std::isfinite(z1) || !std::isfinite(z2) ||
                std::abs(z1) > kStateLimit || std::abs(z2) > kStateLimit)
            {
                z1 = 0.0f; z2 = 0.0f;
                return 0.0f;
            }
            z1 = snapToZero(z1);
            z2 = snapToZero(z2);

            if (outMode == (int)HPF)   return yHP;
            if (outMode == (int)BPF)   return yBP;
            if (outMode == (int)Notch) return yHP + yLP;
            return yLP;
        }

        inline float processVowel(int ch, float x) noexcept
        {
            static const float bandGain[3] = { 1.2f, 1.0f, 0.8f };
            float out = 0.0f;
            const float norm = 2.0f * fR; // 1/Q 正規化（毎サンプル補間済み fR）

            for (int b = 0; b < 3; ++b)
            {
                float& z1 = fs1[b][ch];
                float& z2 = fs2[b][ch];

                const float gb = fg[b];
                const float hb = 1.0f / (1.0f + 2.0f * fR * gb + gb * gb);

                const float hp = (x - (2.0f * fR + gb) * z1 - z2) * hb;
                const float bp = gb * hp + z1;  z1 = gb * hp + bp;
                const float lp = gb * bp + z2;  z2 = gb * bp + lp;

                if (!std::isfinite(z1) || !std::isfinite(z2) ||
                    std::abs(z1) > kStateLimit || std::abs(z2) > kStateLimit)
                {
                    z1 = 0.0f; z2 = 0.0f;
                    continue;
                }
                z1 = snapToZero(z1);
                z2 = snapToZero(z2);

                out += bp * bandGain[b] * norm;
            }
            return out;
        }

        // ★ Phaser: L/R ステレオ・スプレッドによる包み込むような広がり
        inline float processPhaser(int ch, float x) noexcept
        {
            const float fb = juce::jlimit(0.0f, 0.95f, smoothRes * 0.95f);
            const int stages = slope24 ? 8 : 4;
            const float spreadG = (ch == 0) ? ladderG * 0.985f : ladderG * 1.015f;

            float inAp = std::tanh(x + fb * apPrev[ch]);

            for (int s = 0; s < stages; ++s)
            {
                float& z = apState[s][ch];
                const float v = (inAp - z) * spreadG;
                const float lp = v + z;
                z = snapToZero(lp + v);
                inAp = 2.0f * lp - inAp;
            }

            if (!std::isfinite(inAp) || std::abs(inAp) > kStateLimit)
            {
                for (int s = 0; s < 8; ++s) apState[s][ch] = 0.0f;
                apPrev[ch] = 0.0f;
                return 0.0f;
            }

            apPrev[ch] = snapToZero(inAp);
            return x * (1.0f - combMix) + inAp * combMix;
        }

        // ★ TB-303 Diode Acid Filter（NaN/発散保護 + 5Hz DC ブロッカー追加）
        inline float processDiodeAcid(int ch, float x) noexcept
        {
            const float fb = juce::jlimit(0.0f, 0.98f, smoothRes * 0.98f);
            const float fbSig = ds[3][ch];
            const float sat = (fbSig > 0.0f) ? std::tanh(fbSig * 1.5f) : (fbSig / (1.0f + std::abs(fbSig)));
            float u = x - fb * 4.0f * sat;

            for (int i = 0; i < 4; ++i)
            {
                float& z = ds[i][ch];
                const float v = (u - z) * ladderG;
                const float lp = v + z;
                z = lp + v;
                if (!std::isfinite(z) || std::abs(z) > kStateLimit)
                {
                    for (int j = 0; j < 4; ++j) ds[j][ch] = 0.0f;
                    acidDcX1[ch] = acidDcY1[ch] = 0.0f;
                    return 0.0f;
                }
                z = snapToZero(z);
                u = lp;
            }

            // 非対称ダイオード飽和による DC オフセットを 5Hz HPF で除去
            float dcOut = u - acidDcX1[ch] + dcBlockCoeff * acidDcY1[ch];
            if (!std::isfinite(dcOut) || std::abs(dcOut) > kStateLimit) { dcOut = 0.0f; u = 0.0f; }
            acidDcX1[ch] = snapToZero(u);
            acidDcY1[ch] = snapToZero(dcOut);
            return dcOut;
        }

        // ★ Sample & Hold Decimator Filter（正規化位相加算により Cutoff 急上昇時の破綻を根絶）
        inline float processSampleHold(int ch, float x) noexcept
        {
            const float inc = juce::jlimit(1.0e-5f, 1.0f, smoothCutoff / (float)sampleRate);
            shPhase[ch] += inc;
            if (shPhase[ch] >= 1.0f)
            {
                shPhase[ch] -= std::floor(shPhase[ch]);
                shHeld[ch] = x;
            }
            const float resAmt = juce::jlimit(0.0f, 1.0f, smoothRes) * 0.7f;
            return shHeld[ch] * (1.0f - resAmt * 0.3f) + (shHeld[ch] - x) * resAmt;
        }

        // ★ Drive SVF (MS-20 / OTA Style Driven SVF — NaN/発散/デノーマル保護完備)
        inline float processDriveSVF(int ch, float x) noexcept
        {
            const float drive = 1.0f + juce::jlimit(0.0f, 1.0f, smoothRes) * 3.0f;
            float& z1 = drvS1[0][ch];
            float& z2 = drvS2[0][ch];

            const float driveIn = std::tanh(x * drive);
            const float yHP = h * (driveIn - (R2 + g) * z1 - z2);
            const float yBP = yHP * g + z1;
            const float satBP = std::tanh(yBP);
            z1 = yHP * g + satBP;
            const float yLP = satBP * g + z2;
            z2 = satBP * g + yLP;

            if (!std::isfinite(z1) || !std::isfinite(z2)
                || std::abs(z1) > kStateLimit || std::abs(z2) > kStateLimit)
            {
                z1 = z2 = 0.0f;
                drvS1[1][ch] = drvS2[1][ch] = 0.0f;
                return 0.0f;
            }
            z1 = snapToZero(z1);
            z2 = snapToZero(z2);

            float out = yLP;
            if (slope24)
            {
                float& z1b = drvS1[1][ch];
                float& z2b = drvS2[1][ch];
                const float yHP2 = h * (out - (R2 + g) * z1b - z2b);
                const float yBP2 = yHP2 * g + z1b;
                const float satBP2 = std::tanh(yBP2);
                z1b = yHP2 * g + satBP2;
                const float yLP2 = satBP2 * g + z2b;
                z2b = satBP2 * g + yLP2;

                if (!std::isfinite(z1b) || !std::isfinite(z2b)
                    || std::abs(z1b) > kStateLimit || std::abs(z2b) > kStateLimit)
                {
                    z1b = z2b = 0.0f;
                    return 0.0f;
                }
                z1b = snapToZero(z1b);
                z2b = snapToZero(z2b);
                out = yLP2;
            }
            return out;
        }

        void snapCoefficientsToTarget() noexcept
        {
            recalcTargetsAndDeltas();
            g  += dG  * (float)kCoefInterval;
            R2 += dR2 * (float)kCoefInterval;
            fR += dFR * (float)kCoefInterval;
            for (int b = 0; b < 3; ++b) fg[b] += dFg[b] * (float)kCoefInterval;
            combDelaySamples += dCombDelay * (float)kCoefInterval;
            combFeedback     += dCombFeedback * (float)kCoefInterval;
            smoothRes        += dSmoothRes * (float)kCoefInterval;
            smoothCutoff     += dSmoothCutoff * (float)kCoefInterval;
            dG = dR2 = dFR = 0.0f;
            dFg[0] = dFg[1] = dFg[2] = 0.0f;
            dCombDelay = dCombFeedback = 0.0f;
            dSmoothRes = dSmoothCutoff = 0.0f;
            h = 1.0f / (1.0f + R2 * g + g * g);
            ladderG = g / (1.0f + g);
        }

        void recalcTargetsAndDeltas() noexcept
        {
            const float inv = 1.0f / (float)kCoefInterval;
            dSmoothRes    = (tgtRes    - smoothRes)    * inv;
            dSmoothCutoff = (tgtCutoff - smoothCutoff) * inv;

            if (type == (int)Vowel)
            {
                float f1 = 800.0f, f2 = 1150.0f, f3 = 2900.0f;
                getVowelFreqs(formant, tgtCutoff, (float)sampleRate, f1, f2, f3);
                const float fRt = 1.0f / (2.0f * vowelQ(tgtRes));
                dFR = (fRt - fR) * inv;

                const float t[3] = { f1, f2, f3 };
                for (int b = 0; b < 3; ++b)
                {
                    const float gt = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * t[b]));
                    dFg[b] = (gt - fg[b]) * inv;
                }
                dG = dR2 = 0.0f;
                dCombDelay = dCombFeedback = 0.0f;
                return;
            }

            if (type == (int)Comb || type == (int)CombPlus)
            {
                const float maxDelay = (float)(sampleRate * 0.05);
                const float idealDelay = (float)sampleRate / std::max(20.0f, tgtCutoff);
                tgtCombDelaySamples = juce::jlimit(2.0f, maxDelay, idealDelay - 1.0f);
                dCombDelay = (tgtCombDelaySamples - combDelaySamples) * inv;

                const float maxFb = (type == (int)Comb) ? 0.995f : 0.98f;
                tgtCombFeedback = juce::jlimit(0.0f, maxFb, tgtRes * maxFb);
                dCombFeedback = (tgtCombFeedback - combFeedback) * inv;

                dG = dR2 = dFR = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            if (type == (int)LadderLPF)
            {
                ladderL.setParameters(tgtCutoff, tgtRes);
                ladderR.setParameters(tgtCutoff, tgtRes);
                dG = dR2 = dFR = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                dCombDelay = dCombFeedback = 0.0f;
                return;
            }

            if (type == (int)Phaser)
            {
                const float gt = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * tgtCutoff));
                dG = (gt - g) * inv;
                dR2 = dFR = 0.0f;
                dCombDelay = dCombFeedback = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            if (type == (int)DiodeAcid)
            {
                // ★ Phase 2: 上方シフト後の effCutoff を必ず maxCutoff (<= 0.45*sr) にクランプし、
                //   約16.3kHz (@44.1kHz, res=1) での std::tan() 負ラップ暴落バグを完全根絶
                const float effCutoff = juce::jlimit(20.0f, maxCutoff, tgtCutoff * (1.0f + 0.35f * tgtRes * tgtRes));
                const float gt = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * effCutoff));
                dG = (gt - g) * inv;
                dR2 = dFR = 0.0f;
                dCombDelay = dCombFeedback = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            if (type == (int)SampleHold)
            {
                dG = dR2 = dFR = 0.0f;
                dCombDelay = dCombFeedback = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            // SVF 系 (LPF/HPF/BPF/Notch/DriveSVF)
            float targetQ = resToQ(tgtRes);
            if (slope24 && (type <= (int)Notch || type == (int)DriveSVF))
            {
                targetQ = std::sqrt(targetQ);
            }

            const float gt  = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * tgtCutoff));
            const float R2t = 1.0f / targetQ;

            dG  = (gt  - g)  * inv;
            dR2 = (R2t - R2) * inv;
            dFR = 0.0f;
            dCombDelay = dCombFeedback = 0.0f;
            dFg[0] = dFg[1] = dFg[2] = 0.0f;
        }

        double sampleRate = 44100.0;
        float  piOverSr = juce::MathConstants<float>::pi / 44100.0f;
        float  maxG = 6.314f;
        float  maxCutoff = 19845.0f;
        float  dcBlockCoeff = 0.99929f;

        int   inT = -1; float inCutoff = -1.0f, inRes = -1.0f, inFormant = -1.0f, inCombWet = -1.0f;
        bool  inSlope24 = false;

        int   type = (int)LPF;
        float tgtCutoff = 20000.0f, tgtRes = 0.0f;
        float formant = 0.0f, combMix = 0.5f;
        bool  slope24 = false;

        // 補間中の係数
        float g = 0.05f, h = 0.9f, R2 = 1.414f, ladderG = 0.05f;
        float dG = 0.0f, dR2 = 0.0f;
        float smoothRes = 0.0f, dSmoothRes = 0.0f;
        float smoothCutoff = 20000.0f, dSmoothCutoff = 0.0f;
        int   counter = 0;

        // SVF 状態 [stage][channel]
        float s1[2][2] = {};
        float s2[2][2] = {};

        // Vowel 3 バンド状態 [band][channel]
        float fs1[3][2] = {};
        float fs2[3][2] = {};
        float fg[3] = { 0.05f, 0.05f, 0.05f };
        float dFg[3] = { 0.0f, 0.0f, 0.0f };
        float fR = 0.25f, dFR = 0.0f;

        // Comb (Lagrange3rd 補間 + DC ブロッカー + サンプル補間)
        float combDelaySamples = 100.0f, tgtCombDelaySamples = 100.0f, dCombDelay = 0.0f;
        float combFeedback = 0.0f, tgtCombFeedback = 0.0f, dCombFeedback = 0.0f;
        float dcX1[2] = { 0.0f, 0.0f };
        float dcY1[2] = { 0.0f, 0.0f };

        // Phaser
        float apState[8][2] = {};
        float apPrev[2] = { 0.0f, 0.0f };

        // Diode Acid
        float ds[4][2] = {};
        float acidDcX1[2] = { 0.0f, 0.0f };
        float acidDcY1[2] = { 0.0f, 0.0f };

        // Sample & Hold
        float shPhase[2] = { 0.0f, 0.0f };
        float shHeld[2] = { 0.0f, 0.0f };

        // Drive SVF
        float drvS1[2][2] = {};
        float drvS2[2][2] = {};

        LadderFilter ladderL, ladderR;
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> combDelay;
    };

    double sampleRate = 44100.0;
    Section secA, secB;
    Routing currentRouting = Serial;
    float mix = 0.5f;
    bool onA = true, onB = true; // ★Ver2.0
};
