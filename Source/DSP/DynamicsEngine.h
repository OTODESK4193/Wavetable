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
        lp2.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        ap2.setType(juce::dsp::LinkwitzRileyFilterType::allpass);
        updateGateThresholds();
    }

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 1000.0 ? spec.sampleRate : 44100.0;
        lp1.prepare(spec);
        lp2.prepare(spec);
        ap2.prepare(spec);
        smXLo = tgtXLo;
        smXHi = tgtXHi;
        updateCrossovers();
        for (int b = 0; b < 3; ++b) {
            envL[b] = 0.0f; envR[b] = 0.0f;
            smUp[b] = tgtUp[b];
            smDown[b] = tgtDown[b];
            smBandGain[b] = tgtBandGain[b];
        }
        smDepth = tgtDepth;
        smOutGain = tgtOutGain;
        paramAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, (float)(sampleRate * 0.008))); // 8ms
        xoverAlpha = 1.0f - std::exp(-16.0f / std::max(1.0f, (float)(sampleRate * 0.015))); // 15ms (16サンプル更新)
        xoverCounter = 0;
        updateTimeCoefs();
    }

    void reset()
    {
        lp1.reset(); lp2.reset(); ap2.reset();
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
        tgtDepth = std::isfinite(p.depth) ? juce::jlimit(0.0f, 1.0f, p.depth) : 0.0f;
        const float safeOutDb = std::isfinite(p.outGainDb) ? juce::jlimit(-24.0f, 24.0f, p.outGainDb) : 0.0f;
        tgtOutGain = juce::Decibels::decibelsToGain(safeOutDb);

        const float safeTime = std::isfinite(p.time) ? juce::jlimit(0.0f, 1.0f, p.time) : 0.5f;
        const float t = juce::jmap(safeTime, 0.15f, 4.0f);
        if (std::abs(t - timeMult) > 1.0e-4f) { timeMult = t; updateTimeCoefs(); }

        const float gf = std::isfinite(p.gateFloorDb) ? juce::jlimit(-70.0f, -20.0f, p.gateFloorDb) : -45.0f;
        if (std::abs(gf - gateFloorDb) > 1.0e-4f) { gateFloorDb = gf; updateGateThresholds(); }

        const float nyqMax = std::max(1200.0f, (float)sampleRate * 0.44f);
        const float xl = std::isfinite(p.xoverLo) ? juce::jlimit(40.0f, std::min(1000.0f, nyqMax * 0.45f), p.xoverLo) : 140.0f;
        const float xh = std::isfinite(p.xoverHi) ? juce::jlimit(std::max(1000.0f, xl * 2.0f), std::min(15000.0f, nyqMax), p.xoverHi) : 3800.0f;
        tgtXLo = xl;
        tgtXHi = xh;

        const float mUp   = std::isfinite(p.masterUp)   ? juce::jlimit(0.0f, 1.0f, p.masterUp)   : 0.5f;
        const float mDown = std::isfinite(p.masterDown) ? juce::jlimit(0.0f, 1.0f, p.masterDown) : 0.5f;
        for (int b = 0; b < 3; ++b)
        {
            const float bu = std::isfinite(p.bandUp[b])   ? juce::jlimit(0.0f, 1.0f, p.bandUp[b])   : 0.0f;
            const float bd = std::isfinite(p.bandDown[b]) ? juce::jlimit(0.0f, 1.0f, p.bandDown[b]) : 0.0f;
            const float bg = std::isfinite(p.bandGainDb[b]) ? juce::jlimit(-24.0f, 24.0f, p.bandGainDb[b]) : 0.0f;
            tgtUp[b]       = mUp   * bu;
            tgtDown[b]     = mDown * bd;
            tgtBandGain[b] = juce::Decibels::decibelsToGain(bg);
        }
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        if (buffer.getNumChannels() < 2) return;

        const int numSamples = buffer.getNumSamples();
        auto* outL = buffer.getWritePointer(0);
        auto* outR = buffer.getWritePointer(1);
        const float pAlpha = paramAlpha;

        for (int i = 0; i < numSamples; ++i)
        {
            // ★ Phase 4: 毎サンプルのパラメータ平滑化（ModMatrix dest 43 変調・ノブ操作ジッパーゼロ）
            smDepth   += pAlpha * (tgtDepth   - smDepth);
            smOutGain += pAlpha * (tgtOutGain - smOutGain);
            for (int b = 0; b < 3; ++b)
            {
                smUp[b]       += pAlpha * (tgtUp[b]       - smUp[b]);
                smDown[b]     += pAlpha * (tgtDown[b]     - smDown[b]);
                smBandGain[b] += pAlpha * (tgtBandGain[b] - smBandGain[b]);
            }

            if ((xoverCounter++ & 15) == 0)
            {
                if (std::abs(tgtXLo - smXLo) > 0.1f || std::abs(tgtXHi - smXHi) > 0.1f)
                {
                    smXLo += xoverAlpha * (tgtXLo - smXLo);
                    smXHi += xoverAlpha * (tgtXHi - smXHi);
                    updateCrossovers();
                }
            }

            const float inL = std::isfinite(outL[i]) ? outL[i] : 0.0f;
            const float inR = std::isfinite(outR[i]) ? outR[i] : 0.0f;

            // --- 3 バンド分割（2出力 LR4 クロスオーバー + オールパス位相整合）---
            //   lp1 の 2出力オーバーロードにより LP4+HP4 == AP(xLo) を厳密保存かつフィルタ負荷半減
            float lowL = 0.0f, mhL = 0.0f, lowR = 0.0f, mhR = 0.0f;
            lp1.processSample(0, inL, lowL, mhL);
            lp1.processSample(1, inR, lowR, mhR);

            float midL = 0.0f, highL = 0.0f, midR = 0.0f, highR = 0.0f;
            lp2.processSample(0, mhL, midL, highL);
            lp2.processSample(1, mhR, midR, highR);

            lowL = ap2.processSample(0, lowL);
            lowR = ap2.processSample(1, lowR);

            // ★ Phase 4: LR4 オールパス位相に厳密一致した Dry を生成
            //   これにより depth=0.5 付近の 140Hz / 3.8kHz 180°逆相キャンセルノッチが数学的に完全ゼロ！
            const float dryAlignedL = lowL + midL + highL;
            const float dryAlignedR = lowR + midR + highR;

            float* bL[3] = { &lowL, &midL, &highL };
            float* bR[3] = { &lowR, &midR, &highR };

            for (int b = 0; b < 3; ++b)
            {
                const float peak = juce::jmax(std::abs(*bL[b]), std::abs(*bR[b]));

                float& e = envL[b];
                e = (peak > e) ? (atkCoef[b] * e + (1.0f - atkCoef[b]) * peak)
                               : (relCoef[b] * e + (1.0f - relCoef[b]) * peak);
                if (e < 1.0e-15f) e = 0.0f;

                const float gr = computeGain(e, b);
                const float totalG = gr * smBandGain[b];
                *bL[b] *= totalG;
                *bR[b] *= totalG;

                lastGain[b] = gr; // 表示用（ブロック末の値を後でまとめて公開）
            }

            const float wetL = (lowL + midL + highL) * smOutGain * kOttBaseTrim;
            const float wetR = (lowR + midR + highR) * smOutGain * kOttBaseTrim;

            outL[i] = dryAlignedL * (1.0f - smDepth) + wetL * smDepth;
            outR[i] = dryAlignedR * (1.0f - smDepth) + wetR * smDepth;
        }

        lp1.snapToZero();
        lp2.snapToZero();
        ap2.snapToZero();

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
    float getXOverLo() const noexcept { return tgtXLo; }
    float getXOverHi() const noexcept { return tgtXHi; }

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
            gain = std::pow(f, smDown[band]);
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
            gain = std::pow(f, smUp[band]);
        }
        return gain;
    }

    void updateCrossovers()
    {
        const float nyqMax = std::max(1200.0f, (float)sampleRate * 0.44f);
        const float cLo = juce::jlimit(40.0f, std::min(1000.0f, nyqMax * 0.45f), smXLo);
        const float cHi = juce::jlimit(std::max(1000.0f, cLo * 2.0f), std::min(15000.0f, nyqMax), smXHi);
        lp1.setCutoffFrequency(cLo);
        lp2.setCutoffFrequency(cHi);
        ap2.setCutoffFrequency(cHi);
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
    juce::dsp::LinkwitzRileyFilter<float> lp1, lp2, ap2;

    float tgtDepth = 0.5f, smDepth = 0.5f;
    float tgtOutGain = 1.0f, smOutGain = 1.0f;
    float timeMult = 1.0f;
    float tgtXLo = 140.0f, smXLo = 140.0f;
    float tgtXHi = 3800.0f, smXHi = 3800.0f;
    float paramAlpha = 0.0028f, xoverAlpha = 0.024f;
    int   xoverCounter = 0;
    float atkCoef[3] = { 0.99f, 0.99f, 0.99f };
    float relCoef[3] = { 0.999f, 0.999f, 0.999f };
    float gateFloorDb = -45.0f, noiseFloorLinear = 0.0f, gateBottomLinear = 0.0f;

    float tgtUp[3]       = { 0.30f, 0.20f, 0.08f };
    float tgtDown[3]     = { 0.38f, 0.35f, 0.30f };
    float tgtBandGain[3] = { 1.0f,  1.0f,  1.0f  };
    float smUp[3]        = { 0.30f, 0.20f, 0.08f };
    float smDown[3]      = { 0.38f, 0.35f, 0.30f };
    float smBandGain[3]  = { 1.0f,  1.0f,  1.0f  };

    float envL[3] = { 0.0f, 0.0f, 0.0f };
    float envR[3] = { 0.0f, 0.0f, 0.0f };

    // ★ Ver2.0: GUI メーター用
    float lastGain[3] = { 1.0f, 1.0f, 1.0f };
    std::array<std::atomic<float>, 3> visGain { 1.0f, 1.0f, 1.0f };
    std::array<std::atomic<float>, 3> visEnv  { 0.0f, 0.0f, 0.0f };
};

// ==============================================================================
// SootheResonance : 16 バンド高密度・高精度レゾナンス抑制（Soothe2 スタイル）
//   - ★ Phase 4: 隣接バンド重複減算の局所厳密正規化（低Sharpness時の -0.85 逆相漏れ根絶）
//   - ★ Phase 4: 全パラメータ (Depth/Select/Sharpness/Focus) のスムージング＆NaN/デノーマル保護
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
            centre[(size_t)b] = juce::jmin(f0 * std::pow(2.0f, k * (float)b), nyq);
            pinkWeight[(size_t)b] = std::sqrt(centre[(size_t)b] / 1000.0f);
            g[(size_t)b] = juce::jlimit(0.0001f, 30.0f, std::tan(piOverSr * centre[(size_t)b]));
            tgtFocusWeight[(size_t)b] = 1.0f;
            smFocusWeight[(size_t)b]  = 1.0f;
        }

        tgtSharpness = 0.5f;
        smSharpness  = 0.5f;
        applySharpness(smSharpness);
        smDepth = tgtDepth;
        smThreshold = tgtThreshold;
        reset();

        const float sr32 = (float)sampleRate;
        // エンベロープ抽出用（Atk: 4ms, Rel: 70ms）
        envAtk = std::exp(-1.0f / (0.004f * sr32));
        envRel = std::exp(-1.0f / (0.070f * sr32));

        // ゲイン平滑化用デュアル時定数（Atk: 2.5ms, Rel: 35ms）
        gainSmoothAtk = std::exp(-1.0f / (0.0025f * sr32));
        gainSmoothRel = std::exp(-1.0f / (0.0350f * sr32));

        // パラメータ平滑化 (8ms)
        paramAlpha = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.008f * sr32));
        sharpAlpha = 1.0f - std::exp(-16.0f / std::max(1.0f, 0.012f * sr32));
        sharpCounter = 0;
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
        tgtDepth = std::isfinite(depth01) ? juce::jlimit(0.0f, 1.0f, depth01) : 0.0f;

        const float s01 = std::isfinite(select01) ? juce::jlimit(0.0f, 1.0f, select01) : 0.5f;
        tgtThreshold = juce::jmap(s01, 2.40f, 1.08f);

        tgtSharpness = std::isfinite(sharp01) ? juce::jlimit(0.0f, 1.0f, sharp01) : 0.5f;

        const float f = std::isfinite(focus) ? juce::jlimit(-1.0f, 1.0f, focus) : 0.0f;
        if (std::abs(f - focusAmt) > 1.0e-4f)
        {
            focusAmt = f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float t = (float)b / (float)(kNumBands - 1);
                tgtFocusWeight[(size_t)b] = juce::jlimit(0.15f, 1.0f, 1.0f + focusAmt * (2.0f * t - 1.0f));
            }
        }
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        if (buffer.getNumChannels() < 2) return;
        if (tgtDepth <= 0.0001f && smDepth <= 0.0001f)
        {
            smDepth = 0.0f;
            return;
        }

        const int numSamples = buffer.getNumSamples();
        auto* dL = buffer.getWritePointer(0);
        auto* dR = buffer.getWritePointer(1);
        const float pAlpha = paramAlpha;

        for (int i = 0; i < numSamples; ++i)
        {
            smDepth     += pAlpha * (tgtDepth     - smDepth);
            smThreshold += pAlpha * (tgtThreshold - smThreshold);
            for (int b = 0; b < kNumBands; ++b)
                smFocusWeight[(size_t)b] += pAlpha * (tgtFocusWeight[(size_t)b] - smFocusWeight[(size_t)b]);

            if ((sharpCounter++ & 15) == 0 && std::abs(tgtSharpness - smSharpness) > 1.0e-4f)
            {
                smSharpness += sharpAlpha * (tgtSharpness - smSharpness);
                applySharpness(smSharpness);
            }

            const float inL = std::isfinite(dL[i]) ? dL[i] : 0.0f;
            const float inR = std::isfinite(dR[i]) ? dR[i] : 0.0f;

            float bandL[kNumBands], bandR[kNumBands];
            float normEnv[kNumBands];
            float rawCut[kNumBands];
            float sumNorm = 0.0f;

            // --- 1) 16 バンド TPT バンドパス解析 & エンベロープ更新 ---
            for (int b = 0; b < kNumBands; ++b)
            {
                bandL[b] = bandpass(b, 0, inL);
                bandR[b] = bandpass(b, 1, inR);

                const float peak = juce::jmax(std::abs(bandL[b]), std::abs(bandR[b]));
                float& e = env[(size_t)b];
                e = (peak > e) ? (envAtk * e + (1.0f - envAtk) * peak)
                               : (envRel * e + (1.0f - envRel) * peak);
                if (e < 1.0e-15f) e = 0.0f;

                normEnv[b] = e * pinkWeight[(size_t)b];
                sumNorm += normEnv[b];
            }

            // --- 2) 全体平均と Local Contrast（局所対比）によるターゲット減衰算出 ---
            const float meanNorm = sumNorm / (float)kNumBands;
            for (int b = 0; b < kNumBands; ++b)
            {
                float localFloor;
                if (b == 0)                  localFloor = normEnv[1];
                else if (b == kNumBands - 1) localFloor = normEnv[kNumBands - 2];
                else                         localFloor = 0.5f * (normEnv[b - 1] + normEnv[b + 1]);

                const float refLevel = 0.65f * localFloor + 0.35f * meanNorm + 1.0e-7f;
                const float excess   = normEnv[b] / refLevel;

                float target = 1.0f;
                if (excess > smThreshold && smDepth > 1.0e-5f)
                {
                    const float over = smThreshold / excess; // 0..1
                    target = std::pow(over, smDepth * smFocusWeight[(size_t)b] * 1.6f);
                    target = juce::jlimit(0.02f, 1.0f, target); // 最大 -34dB 抑制
                }

                float& gCur = curGain[(size_t)b];
                const float coef = (target < gCur) ? gainSmoothAtk : gainSmoothRel;
                gCur = coef * gCur + (1.0f - coef) * target;
                rawCut[b] = std::max(0.0f, 1.0f - gCur);
            }

            // --- 3) ★ Phase 4: 隣接バンド重複応答の局所厳密正規化 ---
            //   低 Sharpness (Q=1.8) で隣接バンド同士が重なって合計減算率が 1.0 を超過し
            //   逆相漏れ (-0.85)・金属的位相歪みを起こす問題を、近傍アクティブ減算量の
            //   実部重み和 localSum で上界 0.98 に正規化して完全根絶（単一帯域カットは100%深度維持）。
            float corrL = 0.0f, corrR = 0.0f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float rc = rawCut[b];
                if (rc <= 1.0e-5f) continue;

                float localSum = rc;
                if (b >= 1)            localSum += overlap1 * rawCut[b - 1];
                if (b + 1 < kNumBands) localSum += overlap1 * rawCut[b + 1];
                if (b >= 2)            localSum += overlap2 * rawCut[b - 2];
                if (b + 2 < kNumBands) localSum += overlap2 * rawCut[b + 2];
                if (b >= 3)            localSum += overlap3 * rawCut[b - 3];
                if (b + 3 < kNumBands) localSum += overlap3 * rawCut[b + 3];

                const float effCut = (localSum > 0.94f) ? (rc * (0.94f / localSum)) : rc;
                const float cut = effCut * R2;
                corrL += bandL[b] * cut;
                corrR += bandR[b] * cut;
            }

            dL[i] = inL - corrL;
            dR[i] = inR - corrR;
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
    bool isActive() const noexcept { return tgtDepth > 0.001f || smDepth > 0.001f; }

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

        if (!std::isfinite(z1) || std::abs(z1) < 1.0e-15f) z1 = 0.0f;
        if (!std::isfinite(z2) || std::abs(z2) < 1.0e-15f) z2 = 0.0f;
        return std::isfinite(bp) ? bp : 0.0f;
    }

    void applySharpness(float sh) noexcept
    {
        const float q = juce::jmap(juce::jlimit(0.0f, 1.0f, sh), 1.8f, 8.0f);
        R2 = 1.0f / q;
        // 幾何級数比 r = 2^0.4429237 = 1.3593564 における k=±1, ±2, ±3 隣接バンドの実部重複係数
        const float q2 = q * q;
        overlap1 = 1.0f / (1.0f + q2 * 0.389019f);
        overlap2 = 1.0f / (1.0f + q2 * 1.707107f);
        overlap3 = 1.0f / (1.0f + q2 * 4.467811f);

        for (int b = 0; b < kNumBands; ++b)
        {
            h[(size_t)b] = 1.0f / (1.0f + R2 * g[(size_t)b] + g[(size_t)b] * g[(size_t)b]);
        }
    }

    double sampleRate = 44100.0;
    float  piOverSr = juce::MathConstants<float>::pi / 44100.0f;

    float tgtDepth = 0.0f, smDepth = 0.0f;
    float tgtThreshold = 2.0f, smThreshold = 2.0f;
    float tgtSharpness = 0.5f, smSharpness = 0.5f;
    float focusAmt = -99.0f;
    float envAtk = 0.99f, envRel = 0.999f;
    float gainSmoothAtk = 0.99f, gainSmoothRel = 0.999f;
    float paramAlpha = 0.0028f, sharpAlpha = 0.03f;
    int   sharpCounter = 0;
    float R2 = 0.25f;
    float overlap1 = 0.1f, overlap2 = 0.02f, overlap3 = 0.005f;

    std::array<float, kNumBands> centre {};
    std::array<float, kNumBands> pinkWeight {};
    std::array<float, kNumBands> g {};
    std::array<float, kNumBands> h {};
    std::array<float, kNumBands> env {};
    std::array<float, kNumBands> curGain {};
    std::array<float, kNumBands> tgtFocusWeight {};
    std::array<float, kNumBands> smFocusWeight {};

    float s1[kNumBands][2] = {};
    float s2[kNumBands][2] = {};

    std::array<std::atomic<float>, kNumBands> visEnv {};
    std::array<std::atomic<float>, kNumBands> visGain {};
};
