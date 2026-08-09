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
        LPF = 0, HPF, BPF, Notch, Comb, LadderLPF, Vowel, CombPlus, Phaser, NumFilterTypes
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

        const float aL = onA ? secA.process(0, inL) : inL;
        const float aR = onA ? secA.process(1, inR) : inR;

        if (!onB)
        {
            inL = aL;
            inR = aR;
            return;
        }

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
                const float d  = 1.0f / q;
                const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                const float base = 1.0f / std::max(1.0e-4f, den);

                float m = base;
                if      (p.type == BPF)   m = base * w;
                else if (p.type == HPF)   m = base * w2;
                else if (p.type == Notch) m = std::abs(1.0f - base * w); // x - BandPass

                const bool canCascade = (p.type != Notch);
                if (p.slope24 && canCascade) m = m * m;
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
                const float delaySamples = (float)p.sampleRate / std::max(20.0f, fc);
                const float fb = (p.type == Comb) ? juce::jlimit(0.0f, 0.98f, p.res * 0.98f)
                                                  : juce::jlimit(0.0f, 0.95f, p.res * 0.95f);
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
                // ★ 表示用の近似: N 段 1 次オールパスの位相 φ = -2N·atan(f/fc)。
                //   出力は dry と APF のブレンドなので
                //     |H| = |(1-mix) + mix·e^{jφ}|
                //   これで特徴的なノッチが正しく現れる。フィードバックによる
                //   ピークの鋭さは近似係数で補う。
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

                auto bandMag = [&](float centreF)
                {
                    const float w  = freqHz / std::max(10.0f, centreF);
                    const float w2 = w * w;
                    const float d  = 1.0f / vq;
                    const float den = std::sqrt((1.0f - w2) * (1.0f - w2) + (w * d) * (w * d));
                    return w / std::max(1.0e-4f, den);
                };
                return bandMag(f1) * 1.2f + bandMag(f2) * 1.0f + bandMag(f3) * 0.8f;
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
        // A, E, I, O, U の基本 3 フォルマント (Hz)
        static const float vowelFreqs[5][3] = {
            { 800.0f, 1150.0f, 2900.0f }, // A
            { 350.0f, 2000.0f, 2800.0f }, // E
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
            maxG = std::tan(juce::MathConstants<float>::pi * 0.49f);
            // ナイキストを超えると tan() が負になり発散するため、必ずここで頭打ちにする
            maxCutoff = juce::jmin(20000.0f, (float)sr * 0.49f);

            ladderL.prepare(sr);
            ladderR.prepare(sr);

            combDelay.prepare(spec);
            combDelay.setMaximumDelayInSamples((int)(sr * 0.05) + 8);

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

            combDelay.reset();
            counter = 0;
        }

        // ★ Ver2.6 (T1-5): 毎サンプル呼ばれるが、変調が掛かっていない項目は
        //   前サンプルと同じ値のまま。その場合は jlimit 6 回ぶんを丸ごと省ける。
        //   保存される値は同じなので出力はビット一致。
        inline void setTargets(int t, float cutoff, float res,
                               float formantAmt, float combWet, bool s24) noexcept
        {
            if (t == inT && cutoff == inCutoff && res == inRes
                && formantAmt == inFormant && combWet == inCombWet && s24 == inSlope24) return;
            inT = t; inCutoff = cutoff; inRes = res;
            inFormant = formantAmt; inCombWet = combWet; inSlope24 = s24;

            type      = juce::jlimit(0, (int)NumFilterTypes - 1, t);
            tgtCutoff = juce::jlimit(20.0f, maxCutoff, cutoff);
            tgtRes    = juce::jlimit(0.0f, 1.0f, res);
            formant   = juce::jlimit(0.0f, 1.0f, formantAmt);
            combMix   = juce::jlimit(0.0f, 1.0f, combWet);
            slope24   = s24;
        }

        // 16 サンプルごとに係数を再計算し、間は線形補間
        //
        // ★ 重要（発振対策）:
        //   h は g と R2 から一意に決まる従属変数なので、g/R2 と独立に線形補間すると
        //   補間中だけ h が「その g/R2 に対応しない値」になり、レゾナンスが高い状態で
        //   カットオフを大きく動かすとフィルターが発散してクリップする。
        //   そのため補間するのは g と R2 のみとし、h は毎サンプル両者から算出する。
        //   除算 1 回で済み、tan() を毎サンプル呼ぶより遥かに軽い。
        inline void tick() noexcept
        {
            if (counter <= 0)
            {
                recalcTargetsAndDeltas();
                counter = kCoefInterval;
            }
            else
            {
                g  += dG;
                R2 += dR2;
                fg[0] += dFg[0]; fg[1] += dFg[1]; fg[2] += dFg[2];
            }
            --counter;

            // ★ CPU: 従属係数は「そのタイプが実際に使うものだけ」を毎サンプル算出する。
            //   h      : SVF 系 (LPF/HPF/BPF/Notch) のみ
            //   ladderG: Phaser のみ
            //   → どのタイプでも除算は最大 1 回。
            if (type <= (int)Notch)
                h = 1.0f / (1.0f + R2 * g + g * g);   // g/R2 と必ず整合させる（安定性の要）
            else if (type == (int)Phaser)
                ladderG = g / (1.0f + g);
        }

        inline float process(int ch, float x) noexcept
        {
            switch (type)
            {
                case LadderLPF:
                    return (ch == 0) ? ladderL.processSample(x) : ladderR.processSample(x);

                case Comb:
                {
                    // BassSynth 互換のフィードバックコム（tanh 飽和あり）
                    combDelay.setDelay(combDelaySamples);
                    const float delayed = combDelay.popSample(ch);
                    const float out = std::tanh(x + delayed * (tgtRes * 0.98f));
                    combDelay.pushSample(ch, out);
                    return out;
                }

                case CombPlus:
                {
                    // PicoSampler 由来: 飽和なし + Wet Mix
                    combDelay.setDelay(combDelaySamples);
                    const float delayed = combDelay.popSample(ch);
                    combDelay.pushSample(ch, snapToZero(x + delayed * combFeedback));
                    return x * (1.0f - combMix) + delayed * combMix;
                }

                case Vowel:
                    return processVowel(ch, x);

                case Phaser:
                    return processPhaser(ch, x);

                case Notch:
                    // BassSynth 互換: x - BandPass
                    return x - svfStage(0, ch, x, (int)BPF);

                default:
                {
                    // 0=LPF, 1=HPF, 2=BPF
                    float out = svfStage(0, ch, x, type);
                    if (slope24) out = svfStage(1, ch, out, type);
                    return out;
                }
            }
        }

    private:
        // JUCE StateVariableTPTFilter と同じ形の TPT 1 段
        inline float svfStage(int stage, int ch, float x, int outMode) noexcept
        {
            float& z1 = s1[stage][ch];
            float& z2 = s2[stage][ch];

            const float yHP = h * (x - (R2 + g) * z1 - z2);
            const float yBP = yHP * g + z1;  z1 = yHP * g + yBP;
            const float yLP = yBP * g + z2;  z2 = yBP * g + yLP;

            // ★ 安全装置: 状態変数が異常値になった場合に確実に復帰させる。
            //   高レゾナンス + 急激なカットオフ変化での破綻を可聴レベルの前で止める。
            if (!std::isfinite(z1) || !std::isfinite(z2) ||
                std::abs(z1) > kStateLimit || std::abs(z2) > kStateLimit)
            {
                z1 = 0.0f; z2 = 0.0f;
                return 0.0f;
            }
            z1 = snapToZero(z1);
            z2 = snapToZero(z2);

            if (outMode == (int)HPF) return yHP;
            if (outMode == (int)BPF) return yBP;
            return yLP;
        }

        inline float processVowel(int ch, float x) noexcept
        {
            static const float bandGain[3] = { 1.2f, 1.0f, 0.8f };
            float out = 0.0f;

            // ★ バンドパスのピークゲインは Q 倍になるため、Q が高いと 3 バンド合計で
            //   20 倍以上になり確実にクリップする。中心利得 1.0 に正規化してから合成する。
            const float norm = 2.0f * fR; // = 1/Q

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

        // ★ Ver2.0: QuadMorphFilter "Model 8: All-Pass Phaser" を移植。
        //   1 次オールパスを多段カスケードし、出力をフィードバックして
        //   ノッチが動くフェイザー効果を作る。
        //   係数は既に補間済みの g をそのまま使えるので、追加コストは除算 1 回だけ。
        //     ladderG = g / (1 + g)     （QuadMorphFilter TptFilter.cpp と同一式）
        //     fb      = RESO * 0.95     （元は jmap(res 0.1..10 -> 0..0.95)）
        //     段数    = 4（24dB トグル ON で 8 段）
        //     出力    = dry と APF 出力のブレンド（COMB MIX ノブで比率可変。0.5 で原典と同一）
        inline float processPhaser(int ch, float x) noexcept
        {
            const float fb = juce::jlimit(0.0f, 0.95f, tgtRes * 0.95f);
            const int stages = slope24 ? 8 : 4;

            float inAp = std::tanh(x + fb * apPrev[ch]);

            for (int s = 0; s < stages; ++s)
            {
                float& z = apState[s][ch];
                const float v = (inAp - z) * ladderG;
                const float lp = v + z;
                z = lp + v;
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

        void snapCoefficientsToTarget() noexcept
        {
            recalcTargetsAndDeltas();
            g  += dG  * (float)kCoefInterval;
            R2 += dR2 * (float)kCoefInterval;
            for (int b = 0; b < 3; ++b) fg[b] += dFg[b] * (float)kCoefInterval;
            dG = dR2 = 0.0f;
            dFg[0] = dFg[1] = dFg[2] = 0.0f;
            h = 1.0f / (1.0f + R2 * g + g * g);
            ladderG = g / (1.0f + g);
        }

        void recalcTargetsAndDeltas() noexcept
        {
            const float inv = 1.0f / (float)kCoefInterval;

            if (type == (int)Vowel)
            {
                float f1 = 800.0f, f2 = 1150.0f, f3 = 2900.0f;
                getVowelFreqs(formant, tgtCutoff, (float)sampleRate, f1, f2, f3);
                fR = 1.0f / (2.0f * vowelQ(tgtRes));

                const float t[3] = { f1, f2, f3 };
                for (int b = 0; b < 3; ++b)
                {
                    const float gt = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * t[b]));
                    dFg[b] = (gt - fg[b]) * inv;
                }
                dG = dR2 = 0.0f;
                return;
            }

            if (type == (int)Comb || type == (int)CombPlus)
            {
                const float maxDelay = (float)(sampleRate * 0.05);
                combDelaySamples = juce::jlimit(2.0f, maxDelay, (float)sampleRate / std::max(20.0f, tgtCutoff));
                combFeedback = juce::jlimit(0.0f, 0.95f, tgtRes * 0.95f);
                dG = dR2 = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            if (type == (int)LadderLPF)
            {
                ladderL.setParameters(tgtCutoff, tgtRes);
                ladderR.setParameters(tgtCutoff, tgtRes);
                dG = dR2 = 0.0f;
                dFg[0] = dFg[1] = dFg[2] = 0.0f;
                return;
            }

            // SVF 系 (LPF/HPF/BPF/Notch)
            const float gt  = juce::jlimit(0.0001f, maxG, std::tan(piOverSr * tgtCutoff));
            const float R2t = 1.0f / resToQ(tgtRes);

            // カットオフが極端に飛んだ場合（プリセット切替やエンベロープの立ち上がりなど）は
            // 補間せずに即座に追従させる。中途半端な係数で数十サンプル走るほうが危険なため。
            const bool bigJump = (gt > g * 4.0f) || (g > gt * 4.0f);
            if (bigJump)
            {
                g = gt; R2 = R2t;
                dG = dR2 = 0.0f;
                // 状態変数もリセットして、直前の大きな内部値が増幅されないようにする
                for (int st = 0; st < 2; ++st)
                    for (int ch = 0; ch < 2; ++ch) { s1[st][ch] *= 0.25f; s2[st][ch] *= 0.25f; }
            }
            else
            {
                dG  = (gt  - g)  * inv;
                dR2 = (R2t - R2) * inv;
            }
            dFg[0] = dFg[1] = dFg[2] = 0.0f;
        }

        double sampleRate = 44100.0;
        float  piOverSr = juce::MathConstants<float>::pi / 44100.0f;
        float  maxG = 30.0f;
        float  maxCutoff = 20000.0f;

        // ★ Ver2.6 (T1-5): setTargets の重複呼び出し検出用（入力値そのもの）
        int   inT = -1; float inCutoff = -1.0f, inRes = -1.0f, inFormant = -1.0f, inCombWet = -1.0f;
        bool  inSlope24 = false;

        int   type = (int)LPF;
        float tgtCutoff = 20000.0f, tgtRes = 0.0f;
        float formant = 0.0f, combMix = 0.5f;
        bool  slope24 = false;

        // 補間中の係数（h / ladderG は g・R2 から毎サンプル算出するため補間しない）
        float g = 0.05f, h = 0.9f, R2 = 1.414f, ladderG = 0.05f;
        float dG = 0.0f, dR2 = 0.0f;
        int   counter = 0;

        // SVF 状態 [stage][channel]
        float s1[2][2] = {};
        float s2[2][2] = {};

        // Vowel 3 バンド状態 [band][channel]
        float fs1[3][2] = {};
        float fs2[3][2] = {};
        float fg[3] = { 0.05f, 0.05f, 0.05f };
        float dFg[3] = { 0.0f, 0.0f, 0.0f };
        float fR = 0.25f;

        // Comb
        float combDelaySamples = 100.0f;
        float combFeedback = 0.0f;

        // ★ Ver2.0: Phaser (QuadMorphFilter Model 8 移植) の状態
        float apState[8][2] = {};
        float apPrev[2] = { 0.0f, 0.0f };

        LadderFilter ladderL, ladderR;
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> combDelay;
    };

    double sampleRate = 44100.0;
    Section secA, secB;
    Routing currentRouting = Serial;
    float mix = 0.5f;
    bool onA = true, onB = true; // ★Ver2.0
};
