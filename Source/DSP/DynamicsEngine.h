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
                e = (peak > e) ? (atkCoef * e + (1.0f - atkCoef) * peak)
                               : (relCoef * e + (1.0f - relCoef) * peak);

                const float gr = computeGain(e, b);
                *bL[b] *= gr * bandGain[b];
                *bR[b] *= gr * bandGain[b];

                lastGain[b] = gr; // 表示用（ブロック末の値を後でまとめて公開）
            }

            const float wetL = (lowL + midL + highL) * outGainLinear;
            const float wetR = (lowR + midR + highR) * outGainLinear;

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
    inline float computeGain(float env, int band) const noexcept
    {
        if (env <= 1.0e-5f) return 1.0f;

        const float ratio = env / kOttThreshold;
        float gain = 1.0f;

        if (ratio > 1.0f)
        {
            // Downward 4:1 -> gain = ratio^(1/4 - 1) = ratio^-0.75
            const float f = std::pow(ratio, -0.75f);
            gain *= (1.0f - down[band]) + down[band] * f;
        }
        else
        {
            // ★ Upward 1:2 -> gain = ratio^(1/2 - 1) = ratio^-0.5  (NGK2 の符号バグを修正)
            float f = std::pow(ratio, -0.5f);
            f = juce::jmin(f, 7.94f); // 最大 +18dB

            // スマート・ノイズゲート: フロア以下では引き上げ量を線形にフェードアウト
            if (env < noiseFloorLinear)
            {
                float gate = (env - gateBottomLinear) / juce::jmax(1.0e-9f, noiseFloorLinear - gateBottomLinear);
                gate = juce::jlimit(0.0f, 1.0f, gate);
                f = 1.0f + (f - 1.0f) * gate;
            }
            gain *= (1.0f - up[band]) + up[band] * f;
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
        atkCoef = std::exp(-1.0f / (0.010f * timeMult * sr));
        relCoef = std::exp(-1.0f / (0.100f * timeMult * sr));
    }

    void updateGateThresholds()
    {
        noiseFloorLinear = std::pow(10.0f, gateFloorDb / 20.0f);
        gateBottomLinear = std::pow(10.0f, (gateFloorDb - 9.0f) / 20.0f);
    }

    static constexpr float kOttThreshold = 0.0316227766f; // -30 dBFS

    double sampleRate = 44100.0;
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap2;

    float depth = 0.5f, outGainLinear = 1.0f, timeMult = 1.0f;
    float xLo = 140.0f, xHi = 3800.0f;
    float atkCoef = 0.99f, relCoef = 0.999f;
    float gateFloorDb = -45.0f, noiseFloorLinear = 0.0f, gateBottomLinear = 0.0f;

    float up[3]   = { 0.30f, 0.20f, 0.08f };
    float down[3] = { 0.38f, 0.35f, 0.30f };
    float bandGain[3] = { 1.0f, 1.0f, 1.0f };

    float envL[3] = { 0.0f, 0.0f, 0.0f };
    float envR[3] = { 0.0f, 0.0f, 0.0f };

    // ★ Ver2.0: GUI メーター用
    float lastGain[3] = { 1.0f, 1.0f, 1.0f };
    std::atomic<float> visGain[3] { 1.0f, 1.0f, 1.0f };
    std::atomic<float> visEnv[3]  { 0.0f, 0.0f, 0.0f };
};

// ==============================================================================
// Soothe 系レゾナンス抑制
//
//   1. 12 バンドのバンドパスで信号を解析（対数配置 200Hz .. 12.8kHz）
//   2. 各バンドのエンベロープと「隣接バンドの平均（＝スペクトルの地の高さ）」を比較
//   3. 平均から突出したバンドだけを減衰させる
//   4. 減算方式で本線へ適用: out = in - Σ bandpass_b * (1 - gain_b)
//
//   Depth  : 抑制の強さ
//   Select : 何dB突出したら反応するか（高いほど広く反応）
//   Sharp  : 解析バンドの Q（狭さ）
//   Focus  : -1 = 低域重視 / +1 = 高域重視
// ==============================================================================
class SootheResonance
{
public:
    static constexpr int kNumBands = 12;

    void prepare(double sr)
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;
        piOverSr = juce::MathConstants<float>::pi / (float)sampleRate;

        // 200Hz から 0.5 オクターブ刻みで 12 バンド
        for (int b = 0; b < kNumBands; ++b)
            centre[b] = 200.0f * std::pow(2.0f, 0.5f * (float)b);

        const float nyq = (float)sampleRate * 0.45f;
        for (int b = 0; b < kNumBands; ++b)
            centre[b] = juce::jmin(centre[b], nyq);

        setSharpness(0.5f);
        reset();

        const float sr32 = (float)sampleRate;
        envAtk = std::exp(-1.0f / (0.005f * sr32));
        envRel = std::exp(-1.0f / (0.080f * sr32));
        gainSmooth = std::exp(-1.0f / (0.010f * sr32));
    }

    void reset()
    {
        for (int b = 0; b < kNumBands; ++b)
            for (int ch = 0; ch < 2; ++ch) { s1[b][ch] = 0.0f; s2[b][ch] = 0.0f; }

        for (int b = 0; b < kNumBands; ++b) { env[b] = 0.0f; curGain[b] = 1.0f; }
    }

    void setParameters(float depth01, float select01, float sharp01, float focus) noexcept
    {
        depth = juce::jlimit(0.0f, 1.0f, depth01);
        // Select が高いほど閾値が下がり、より多くのバンドが反応する
        excessThreshold = juce::jmap(juce::jlimit(0.0f, 1.0f, select01), 3.2f, 1.08f);

        const float sh = juce::jlimit(0.0f, 1.0f, sharp01);
        if (std::abs(sh - sharpness) > 1.0e-4f) setSharpness(sh);

        const float f = juce::jlimit(-1.0f, 1.0f, focus);
        if (std::abs(f - focusAmt) > 1.0e-4f)
        {
            focusAmt = f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float t = (float)b / (float)(kNumBands - 1); // 0=低域 .. 1=高域
                // focus>0 で高域を重く、focus<0 で低域を重く
                focusWeight[b] = juce::jlimit(0.15f, 1.0f, 1.0f + focusAmt * (2.0f * t - 1.0f));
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
            float sum = 0.0f;

            // --- 1) バンドパス解析 ---
            for (int b = 0; b < kNumBands; ++b)
            {
                bandL[b] = bandpass(b, 0, dL[i]);
                bandR[b] = bandpass(b, 1, dR[i]);

                const float peak = juce::jmax(std::abs(bandL[b]), std::abs(bandR[b]));
                float& e = env[b];
                e = (peak > e) ? (envAtk * e + (1.0f - envAtk) * peak)
                               : (envRel * e + (1.0f - envRel) * peak);
                sum += e;
            }

            // --- 2) 突出量の判定と 3) ゲイン算出 ---
            const float mean = sum / (float)kNumBands + 1.0e-9f;

            float corrL = 0.0f, corrR = 0.0f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float excess = env[b] / mean;

                float target = 1.0f;
                if (excess > excessThreshold)
                {
                    const float over = excessThreshold / excess;              // 0..1
                    target = std::pow(over, depth * focusWeight[b] * 1.5f);
                    target = juce::jlimit(0.05f, 1.0f, target);
                }

                curGain[b] = gainSmooth * curGain[b] + (1.0f - gainSmooth) * target;

                const float cut = 1.0f - curGain[b];
                if (cut > 1.0e-4f)
                {
                    corrL += bandL[b] * cut;
                    corrR += bandR[b] * cut;
                }
            }

            // --- 4) 減算方式で適用 ---
            dL[i] -= corrL;
            dR[i] -= corrR;
        }

        // ★ Ver2.0: GUI メーター用（ブロックに 1 回だけ公開。表示専用）
        for (int b = 0; b < kNumBands; ++b)
        {
            visEnv[(size_t)b].store(env[(size_t)b], std::memory_order_relaxed);
            visGain[(size_t)b].store(curGain[(size_t)b], std::memory_order_relaxed);
        }
    }

    // ★ Ver2.0: GUI 用アクセサ（ロックフリー・表示専用）
    float getVisEnv(int b) const noexcept
    {
        return (b >= 0 && b < kNumBands) ? visEnv[(size_t)b].load(std::memory_order_relaxed) : 0.0f;
    }
    float getVisGain(int b) const noexcept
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
        const float gb = g[b];
        const float hb = h[b];
        float& z1 = s1[b][ch];
        float& z2 = s2[b][ch];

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
        const float q = juce::jmap(sh, 2.0f, 14.0f);
        R2 = 1.0f / q;

        for (int b = 0; b < kNumBands; ++b)
        {
            g[b] = juce::jlimit(0.0001f, 30.0f, std::tan(piOverSr * centre[b]));
            h[b] = 1.0f / (1.0f + R2 * g[b] + g[b] * g[b]);
        }
    }

    double sampleRate = 44100.0;
    float  piOverSr = juce::MathConstants<float>::pi / 44100.0f;

    float depth = 0.0f, excessThreshold = 2.0f, sharpness = -1.0f, focusAmt = -99.0f;
    float envAtk = 0.99f, envRel = 0.999f, gainSmooth = 0.99f;
    float R2 = 0.25f;

    std::array<float, kNumBands> centre {};
    std::array<float, kNumBands> g {};
    std::array<float, kNumBands> h {};
    std::array<float, kNumBands> env {};
    std::array<float, kNumBands> curGain {};
    std::array<float, kNumBands> focusWeight { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                               1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

    float s1[kNumBands][2] = {};
    float s2[kNumBands][2] = {};

    // ★ Ver2.0: GUI メーター用
    std::array<std::atomic<float>, kNumBands> visEnv {};
    std::array<std::atomic<float>, kNumBands> visGain {};
};
