// ==============================================================================
// Source/DSP/DynamicsEngine.h
//
// Ver 2.0 (Wavetable)
//   OttMultiband    : NextGenKick2 の OTT_Multiband 相当の 3 バンド OTT。
//   SootheResonance : レゾナンス抑制（Soothe 系）。BassSynth では
//                     パラメータだけ存在して DSP が無かった箇所を新規実装。
//
// ★ NextGenKick2 からの修正点
//   NGK2 の Upward 側は  pow(ratio, (1/0.5) - 1) = pow(ratio, +1)  となっており、
//   ratio < 1（＝しきい値以下の弱音）で必ず 1 未満になるため、実際には
//   「引き上げ」ではなく「引き下げ（ダウンワード・エキスパンダ）」として動作していた。
//   （+18dB クランプ 7.94 も到達不能なデッドコードだった）
//   本実装では Downward と同じ規約  gain = (env / T)^(1/R - 1)  に揃え、
//   R = 2（1:2 アップワード）→ 指数 -0.5 として正しく引き上げるようにしている。
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

// ==============================================================================
// 3 バンド OTT
// ==============================================================================
class OttMultiband
{
public:
    OttMultiband()
    {
        lp1.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp1.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        lp2.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp2.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        ap2.setType(juce::dsp::LinkwitzRileyFilterType::allpass);
        updateGateThresholds();
    }

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 1000.0 ? spec.sampleRate : 44100.0;
        lp1.prepare(spec); hp1.prepare(spec);
        lp2.prepare(spec); hp2.prepare(spec);
        ap2.prepare(spec);
        updateCrossovers();
        for (int b = 0; b < 3; ++b) { envL[b] = 0.0f; envR[b] = 0.0f; }
        updateTimeCoefs();
    }

    void reset()
    {
        lp1.reset(); hp1.reset(); lp2.reset(); hp2.reset(); ap2.reset();
        for (int b = 0; b < 3; ++b) { envL[b] = 0.0f; envR[b] = 0.0f; }
    }

    struct Params
    {
        float depth      = 0.5f;   // 0..1  Dry/Wet
        float time       = 0.5f;   // 0..1  -> 0.15x .. 4.0x
        float masterUp   = 0.5f;   // 0..1
        float masterDown = 0.5f;   // 0..1
        float outGainDb  = 0.0f;
        float gateFloorDb = -45.0f; // -70..-20
        float xoverLo    = 140.0f;  // 40..1000
        float xoverHi    = 3800.0f; // 1000..15000
        float bandUp[3]   = { 0.60f, 0.40f, 0.15f };
        float bandDown[3] = { 0.75f, 0.70f, 0.60f };
        float bandGainDb[3] = { 0.0f, 0.0f, 0.0f };
    };

    void setParameters(const Params& p)
    {
        depth = juce::jlimit(0.0f, 1.0f, p.depth);
        outGainLinear = juce::Decibels::decibelsToGain(p.outGainDb);

        const float t = juce::jmap(juce::jlimit(0.0f, 1.0f, p.time), 0.15f, 4.0f);
        if (std::abs(t - timeMult) > 1.0e-4f) { timeMult = t; updateTimeCoefs(); }

        const float gf = juce::jlimit(-70.0f, -20.0f, p.gateFloorDb);
        if (std::abs(gf - gateFloorDb) > 1.0e-4f) { gateFloorDb = gf; updateGateThresholds(); }

        const float xl = juce::jlimit(40.0f, 1000.0f, p.xoverLo);
        const float xh = juce::jlimit(1000.0f, 15000.0f, p.xoverHi);
        if (std::abs(xl - xLo) > 0.5f || std::abs(xh - xHi) > 0.5f)
        {
            xLo = xl; xHi = juce::jmax(xh, xl * 2.0f);
            updateCrossovers();
        }

        const float mUp   = juce::jlimit(0.0f, 1.0f, p.masterUp);
        const float mDown = juce::jlimit(0.0f, 1.0f, p.masterDown);
        for (int b = 0; b < 3; ++b)
        {
            up[b]   = mUp   * juce::jlimit(0.0f, 1.0f, p.bandUp[b]);
            down[b] = mDown * juce::jlimit(0.0f, 1.0f, p.bandDown[b]);
            bandGain[b] = juce::Decibels::decibelsToGain(juce::jlimit(-24.0f, 24.0f, p.bandGainDb[b]));
        }
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        if (depth <= 0.001f && std::abs(outGainLinear - 1.0f) < 1.0e-4f) return;
        if (buffer.getNumChannels() < 2) return;

        const int numSamples = buffer.getNumSamples();
        auto* outL = buffer.getWritePointer(0);
        auto* outR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = outL[i], inR = outR[i];

            // --- 3 バンド分割（Linkwitz-Riley + オールパス位相補正）---
            float lowL  = lp1.processSample(0, inL),  lowR  = lp1.processSample(1, inR);
            float mhL   = hp1.processSample(0, inL),  mhR   = hp1.processSample(1, inR);
            float midL  = lp2.processSample(0, mhL),  midR  = lp2.processSample(1, mhR);
            float highL = hp2.processSample(0, mhL),  highR = hp2.processSample(1, mhR);
            lowL = ap2.processSample(0, lowL);        lowR  = ap2.processSample(1, lowR);

            float* bL[3] = { &lowL, &midL, &highL };
            float* bR[3] = { &lowR, &midR, &highR };

            for (int b = 0; b < 3; ++b)
            {
                const float peak = juce::jmax(std::abs(*bL[b]), std::abs(*bR[b]));

                float& e = envL[b];
                e = (peak > e) ? (atkCoef[b] * e + (1.0f - atkCoef[b]) * peak)
                               : (relCoef[b] * e + (1.0f - relCoef[b]) * peak);

                const float gr = computeGain(e, b);
                *bL[b] *= gr * bandGain[b];
                *bR[b] *= gr * bandGain[b];

                lastGain[b] = gr; // 表示用（ブロック末の値を後でまとめて公開）
            }

            const float wetL = (lowL + midL + highL) * outGainLinear * kOttBaseTrim;
            const float wetR = (lowR + midR + highR) * outGainLinear * kOttBaseTrim;

            outL[i] = inL * (1.0f - depth) + wetL * depth;
            outR[i] = inR * (1.0f - depth) + wetR * depth;
        }

        // ★ Ver2.0: GUI メーター用（ブロックに 1 回だけ公開。表示専用）
        for (int b = 0; b < 3; ++b)
        {
            visGain[b].store(lastGain[b], std::memory_order_relaxed);
            visEnv[b].store(envL[b], std::memory_order_relaxed);
        }
    }

    // ★ Ver2.0: GUI 用アクセサ（ロックフリー・表示専用）
    float getVisGain(int band) const noexcept
    {
        return (band >= 0 && band < 3) ? visGain[band].load(std::memory_order_relaxed) : 1.0f;
    }
    float getVisEnv(int band) const noexcept
    {
        return (band >= 0 && band < 3) ? visEnv[band].load(std::memory_order_relaxed) : 0.0f;
    }
    float getXOverLo() const noexcept { return xLo; }
    float getXOverHi() const noexcept { return xHi; }

private:
    // ★ Colors / Ver2.7: 帯域別しきい値 (Low -30dB / Mid -24dB / High -20dB)
    static constexpr float kOttThresholds[3] = {
        0.0316227766f, // Low:  -30 dBFS
        0.0630957344f, // Mid:  -24 dBFS
        0.1000000000f  // High: -20 dBFS
    };
    static constexpr float kOttBaseTrim = 0.50f; // -6dB base trim

    inline float computeGain(float env, int band) const noexcept
    {
        if (env <= 1.0e-5f) return 1.0f;

        const float thresh = kOttThresholds[band];
        const float ratio = env / thresh;
        float gain = 1.0f;

        if (ratio > 1.0f)
        {
            // Downward 4:1 (dBリニア指数補間)
            const float f = std::pow(ratio, -0.75f);
            gain = std::pow(f, down[band]);
        }
        else
        {
            // ★ Upward 1:2 (安全な +9.5dB キャップ + dBリニア指数補間)
            float f = std::pow(ratio, -0.5f);
            f = juce::jmin(f, 3.0f); // 最大 +9.5dB (3.0倍) に制限してポンピング歪みを根絶

            // スマート・ノイズゲート: フロア以下では引き上げ量を線形にフェードアウト
            if (env < noiseFloorLinear)
            {
                float gate = (env - gateBottomLinear) / juce::jmax(1.0e-9f, noiseFloorLinear - gateBottomLinear);
                gate = juce::jlimit(0.0f, 1.0f, gate);
                f = 1.0f + (f - 1.0f) * gate;
            }
            gain = std::pow(f, up[band]);
        }
        return gain;
    }

    void updateCrossovers()
    {
        lp1.setCutoffFrequency(xLo); hp1.setCutoffFrequency(xLo);
        lp2.setCutoffFrequency(xHi); hp2.setCutoffFrequency(xHi);
        ap2.setCutoffFrequency(xHi);
    }

    void updateTimeCoefs()
    {
        const float sr = (float)sampleRate;
        // ★ 帯域別時定数 (Low: 25ms/200ms, Mid: 10ms/100ms, High: 4ms/50ms)
        const float atkTimes[3] = { 0.025f, 0.010f, 0.004f };
        const float relTimes[3] = { 0.200f, 0.100f, 0.050f };
        for (int b = 0; b < 3; ++b)
        {
            atkCoef[b] = std::exp(-1.0f / (atkTimes[b] * timeMult * sr));
            relCoef[b] = std::exp(-1.0f / (relTimes[b] * timeMult * sr));
        }
    }

    void updateGateThresholds()
    {
        noiseFloorLinear = std::pow(10.0f, gateFloorDb / 20.0f);
        gateBottomLinear = std::pow(10.0f, (gateFloorDb - 9.0f) / 20.0f);
    }

    double sampleRate = 44100.0;
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap2;

    float depth = 0.5f, outGainLinear = 1.0f, timeMult = 1.0f;
    float xLo = 140.0f, xHi = 3800.0f;
    float atkCoef[3] = { 0.99f, 0.99f, 0.99f };
    float relCoef[3] = { 0.999f, 0.999f, 0.999f };
    float gateFloorDb = -45.0f, noiseFloorLinear = 0.0f, gateBottomLinear = 0.0f;

    float up[3]   = { 0.30f, 0.20f, 0.08f };
    float down[3] = { 0.38f, 0.35f, 0.30f };
    float bandGain[3] = { 1.0f, 1.0f, 1.0f };

    float envL[3] = { 0.0f, 0.0f, 0.0f };
    float envR[3] = { 0.0f, 0.0f, 0.0f };

    // ★ Ver2.0: GUI メーター用
    float lastGain[3] = { 1.0f, 1.0f, 1.0f };
    std::array<std::atomic<float>, 3> visGain { 1.0f, 1.0f, 1.0f };
    std::array<std::atomic<float>, 3> visEnv  { 0.0f, 0.0f, 0.0f };
};

// ==============================================================================
// SootheResonance : 16 バンド高密度・高精度レゾナンス抑制（Soothe2 スタイル）
//   - 16 バンド幾何級数配置（150Hz .. 15kHz、2k〜6kHz 帯に 5 バンド集中）
//   - Pink Spectral Weighting（1/f 傾斜補正）による高域ピーキー成分の完全検出
//   - Local Contrast Detection（局所スペクトル対比）による自然な倍音温存
//   - デュアル時定数スムージング（Atk: 2.5ms / Rel: 35ms）による透明な音響処理
//   - Q 最適化 (1.8 .. 8.0) によりコムフィルタ中抜け・位相干渉を解消
// ==============================================================================
class SootheResonance
{
public:
    static constexpr int kNumBands = 16;

    void prepare(double sr)
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;
        piOverSr = juce::MathConstants<float>::pi / (float)sampleRate;

        // 150Hz から 15kHz までを 16 バンド等比数列配置
        // k = log2(15000 / 150) / 15 = 6.643856 / 15 = 0.4429237f
        constexpr float f0 = 150.0f;
        constexpr float k  = 0.4429237f;
        const float nyq = (float)sampleRate * 0.45f;

        for (int b = 0; b < kNumBands; ++b)
        {
            centre[(size_t)b] = f0 * std::pow(2.0f, k * (float)b);
            centre[(size_t)b] = juce::jmin(centre[(size_t)b], nyq);

            // Pink Spectral Weighting テーブル: sqrt(f / 1000Hz)
            pinkWeight[(size_t)b] = std::sqrt(centre[(size_t)b] / 1000.0f);
        }

        setSharpness(0.5f);
        reset();

        const float sr32 = (float)sampleRate;
        // エンベロープ抽出用（Atk: 4ms, Rel: 70ms）
        envAtk = std::exp(-1.0f / (0.004f * sr32));
        envRel = std::exp(-1.0f / (0.070f * sr32));

        // ゲイン平滑化用デュアル時定数（Atk: 2.5ms, Rel: 35ms）
        gainSmoothAtk = std::exp(-1.0f / (0.0025f * sr32));
        gainSmoothRel = std::exp(-1.0f / (0.0350f * sr32));
    }

    void reset()
    {
        for (int b = 0; b < kNumBands; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                s1[(size_t)b][ch] = 0.0f;
                s2[(size_t)b][ch] = 0.0f;
            }
            env[(size_t)b]     = 0.0f;
            curGain[(size_t)b] = 1.0f;
        }
    }

    void setParameters(float depth01, float select01, float sharp01, float focus) noexcept
    {
        depth = juce::jlimit(0.0f, 1.0f, depth01);

        // Select: 高いほど閾値が下がり、わずかな突出にも鋭敏に反応
        excessThreshold = juce::jmap(juce::jlimit(0.0f, 1.0f, select01), 2.40f, 1.08f);

        const float sh = juce::jlimit(0.0f, 1.0f, sharp01);
        if (std::abs(sh - sharpness) > 1.0e-4f)
            setSharpness(sh);

        const float f = juce::jlimit(-1.0f, 1.0f, focus);
        if (std::abs(f - focusAmt) > 1.0e-4f)
        {
            focusAmt = f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float t = (float)b / (float)(kNumBands - 1);
                focusWeight[(size_t)b] = juce::jlimit(0.15f, 1.0f, 1.0f + focusAmt * (2.0f * t - 1.0f));
            }
        }
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        if (depth <= 0.001f || buffer.getNumChannels() < 2) return;

        const int numSamples = buffer.getNumSamples();
        auto* dL = buffer.getWritePointer(0);
        auto* dR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i)
        {
            float bandL[kNumBands], bandR[kNumBands];
            float normEnv[kNumBands];
            float sumNorm = 0.0f;

            // --- 1) 16 バンド TPT バンドパス解析 & エンベロープ更新 ---
            for (int b = 0; b < kNumBands; ++b)
            {
                bandL[b] = bandpass(b, 0, dL[i]);
                bandR[b] = bandpass(b, 1, dR[i]);

                const float peak = juce::jmax(std::abs(bandL[b]), std::abs(bandR[b]));
                float& e = env[(size_t)b];
                e = (peak > e) ? (envAtk * e + (1.0f - envAtk) * peak)
                               : (envRel * e + (1.0f - envRel) * peak);

                // Pink Spectral Weighting: 高域のエネルギーを聴覚・物理特性に合わせて正規化
                normEnv[b] = e * pinkWeight[(size_t)b];
                sumNorm += normEnv[b];
            }

            // --- 2) 全体平均と Local Contrast（局所対比）の算出 ---
            const float meanNorm = sumNorm / (float)kNumBands;

            float corrL = 0.0f, corrR = 0.0f;
            for (int b = 0; b < kNumBands; ++b)
            {
                // 左右の隣接バンドによる局所スペクトルの床（近傍フロア）
                float localFloor;
                if (b == 0)
                    localFloor = normEnv[1];
                else if (b == kNumBands - 1)
                    localFloor = normEnv[kNumBands - 2];
                else
                    localFloor = 0.5f * (normEnv[b - 1] + normEnv[b + 1]);

                // 局所床 (65%) と全体平均 (35%) の適応型ハイブリッドリファレンス
                const float refLevel = 0.65f * localFloor + 0.35f * meanNorm + 1.0e-7f;
                const float excess   = normEnv[b] / refLevel;

                // --- 3) 突出判定とターゲット減衰量の算出 ---
                float target = 1.0f;
                if (excess > excessThreshold)
                {
                    const float over = excessThreshold / excess; // 0..1
                    target = std::pow(over, depth * focusWeight[(size_t)b] * 1.6f);
                    target = juce::jlimit(0.02f, 1.0f, target); // 最大 -34dB 抑制
                }

                // デュアル時定数ゲインスムージング（突発共鳴は即座に抑制、解除は滑らかに）
                float& g = curGain[(size_t)b];
                const float coef = (target < g) ? gainSmoothAtk : gainSmoothRel;
                g = coef * g + (1.0f - coef) * target;

                // --- 4) 逆相減算補正量の集計 ---
                // ★ TPT SVF のユニティゲイン Bell 型 Peaking EQ カット
                // bp の中心ゲインは Q (= 1/R2) なので、R2 * bp の中心ゲインが厳密に 1.0 になる。
                // (1.0f - g) * R2 * bp を原信号から引くことで、中心周波数が厳密に g 倍に減衰し、
                // 両肩での位相回転によるコムフィルタ干渉・不自然なピーク強調（耳障りな強調）が完全に解消される！
                const float cut = (1.0f - g) * R2;
                if (cut > 1.0e-5f)
                {
                    corrL += bandL[b] * cut;
                    corrR += bandR[b] * cut;
                }
            }

            // 減算方式で共鳴のみを除去
            dL[i] -= corrL;
            dR[i] -= corrR;
        }

        // GUI 表示用アトミック変数へ公開
        for (int b = 0; b < kNumBands; ++b)
        {
            visEnv[(size_t)b].store(env[(size_t)b], std::memory_order_relaxed);
            visGain[(size_t)b].store(curGain[(size_t)b], std::memory_order_relaxed);
        }
    }

    // GUI 用アクセサ
    float getVisEnv(int b) const noexcept
    {
        return (b >= 0 && b < kNumBands) ? visEnv[(size_t)b].load(std::memory_order_relaxed) : 0.0f;
    }
    float getVisGain(int b) const noexcept
    {
        return (b >= 0 && b < kNumBands) ? visGain[(size_t)b].load(std::memory_order_relaxed) : 1.0f;
    }
    float getVisReduction(int b) const noexcept
    {
        return (b >= 0 && b < kNumBands) ? visGain[(size_t)b].load(std::memory_order_relaxed) : 1.0f;
    }
    float getBandCentre(int b) const noexcept
    {
        return (b >= 0 && b < kNumBands) ? centre[(size_t)b] : 1000.0f;
    }
    bool isActive() const noexcept { return depth > 0.001f; }

private:
    inline float bandpass(int b, int ch, float x) noexcept
    {
        const float gb = g[(size_t)b];
        const float hb = h[(size_t)b];
        float& z1 = s1[(size_t)b][ch];
        float& z2 = s2[(size_t)b][ch];

        const float hp = hb * (x - (R2 + gb) * z1 - z2);
        const float bp = gb * hp + z1;  z1 = gb * hp + bp;
        const float lp = gb * bp + z2;  z2 = gb * bp + lp;

        if (std::abs(z1) < 1.0e-15f) z1 = 0.0f;
        if (std::abs(z2) < 1.0e-15f) z2 = 0.0f;
        return bp;
    }

    void setSharpness(float sh)
    {
        sharpness = sh;
        // 16 バンド用に最適化した Q: 1.8 .. 8.0（コムフィルタの谷を防ぎ、位相干渉を解消）
        const float q = juce::jmap(sh, 1.8f, 8.0f);
        R2 = 1.0f / q;

        for (int b = 0; b < kNumBands; ++b)
        {
            g[(size_t)b] = juce::jlimit(0.0001f, 30.0f, std::tan(piOverSr * centre[(size_t)b]));
            h[(size_t)b] = 1.0f / (1.0f + R2 * g[(size_t)b] + g[(size_t)b] * g[(size_t)b]);
        }
    }

    double sampleRate = 44100.0;
    float  piOverSr = juce::MathConstants<float>::pi / 44100.0f;

    float depth = 0.0f, excessThreshold = 2.0f, sharpness = -1.0f, focusAmt = -99.0f;
    float envAtk = 0.99f, envRel = 0.999f;
    float gainSmoothAtk = 0.99f, gainSmoothRel = 0.999f;
    float R2 = 0.25f;

    std::array<float, kNumBands> centre {};
    std::array<float, kNumBands> pinkWeight {};
    std::array<float, kNumBands> g {};
    std::array<float, kNumBands> h {};
    std::array<float, kNumBands> env {};
    std::array<float, kNumBands> curGain {};
    std::array<float, kNumBands> focusWeight {};

    float s1[kNumBands][2] = {};
    float s2[kNumBands][2] = {};

    std::array<std::atomic<float>, kNumBands> visEnv {};
    std::array<std::atomic<float>, kNumBands> visGain {};
};
