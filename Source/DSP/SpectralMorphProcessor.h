// ==============================================================================
// Source/DSP/SpectralMorphProcessor.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <complex>
#include <algorithm>

class SpectralMorphProcessor
{
public:
    SpectralMorphProcessor() : forwardFFT(fftOrder), inverseFFT(fftOrder), window(fftSize, juce::dsp::WindowingFunction<float>::hann)
    {
        reset();
    }

    void prepare(double sampleRate, int samplesPerBlock)
    {
        juce::ignoreUnused(sampleRate, samplesPerBlock);
        reset();
    }

    void reset()
    {
        inputFifoL.fill(0.0f); inputFifoR.fill(0.0f);
        outputFifoL.fill(0.0f); outputFifoR.fill(0.0f);
        fftWorkspaceL.fill(0.0f); fftWorkspaceR.fill(0.0f);
        fifoWritePos = 0;
        hopCounter = 0;

        // ★③ sine窓を生成: w(n) = sin(pi*(n+0.5)/N)
        for (size_t i = 0; i < fftSize; ++i)
            sineWindow[i] = std::sin(juce::MathConstants<float>::pi * ((float)i + 0.5f) / (float)fftSize);

        // ★ Ver2.0: Random Amp 用の固定乱数テーブル（毎フレーム振り直すとノイズになるため一度だけ）
        juce::Random rng(0x5EED1234);
        for (int i = 0; i < kRandTable; ++i) randTable[(size_t)i] = rng.nextFloat();
    }

    void process(juce::AudioBuffer<float>& buffer, int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        bool isSpA = (mA >= 8 && mA <= 13) && (std::abs(aA) > 0.001f);
        bool isSpB = (mB >= 8 && mB <= 13) && (std::abs(aB) > 0.001f);
        bool isSpC = (mC >= 8 && mC <= 13) && (std::abs(aC) > 0.001f);
        if (!isSpA && !isSpB && !isSpC) return;

        const int numSamples = buffer.getNumSamples();
        auto* chL = buffer.getWritePointer(0);
        auto* chR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i)
        {
            inputFifoL[(size_t)fifoWritePos] = chL[i];
            inputFifoR[(size_t)fifoWritePos] = chR[i];
            chL[i] = outputFifoL[(size_t)fifoWritePos];
            chR[i] = outputFifoR[(size_t)fifoWritePos];
            outputFifoL[(size_t)fifoWritePos] = 0.0f;
            outputFifoR[(size_t)fifoWritePos] = 0.0f;

            fifoWritePos = (fifoWritePos + 1) % fifoSize;
            if (++hopCounter >= hopSize)
            {
                hopCounter = 0;
                processSTFTFrame(mA, aA, sA, mB, aB, sB, mC, aC, sC);
            }
        }
    }

    void processSingleCycleForDisplay(std::array<float, 512>& buffer, int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        bool isSpA = (mA >= 8 && mA <= 13) && (std::abs(aA) > 0.001f);
        bool isSpB = (mB >= 8 && mB <= 13) && (std::abs(aB) > 0.001f);
        bool isSpC = (mC >= 8 && mC <= 13) && (std::abs(aC) > 0.001f);

        if (isSpA || isSpB || isSpC) {
            for (size_t i = 0; i < 512; ++i) dWS[i] = buffer[i];
            for (size_t i = 512; i < 1024; ++i) dWS[i] = 0.0f;
            dFFT.performRealOnlyForwardTransform(dWS.data());
            for (size_t k = 1; k < 256; ++k) {
                std::complex<float> c(dWS[k * 2], dWS[k * 2 + 1]);
                dMag[k] = std::abs(c); dPhase[k] = std::arg(c);
            }

            if (isSpA) applyMorphToSpectrum(dMag.data(), dPhase.data(), dTMag.data(), mA, aA, sA, 256);
            if (isSpB) applyMorphToSpectrum(dMag.data(), dPhase.data(), dTMag.data(), mB, aB, sB, 256);
            if (isSpC) applyMorphToSpectrum(dMag.data(), dPhase.data(), dTMag.data(), mC, aC, sC, 256);

            for (size_t k = 1; k < 256; ++k) {
                std::complex<float> c = std::polar(dMag[k], dPhase[k]);
                dWS[k * 2] = c.real(); dWS[k * 2 + 1] = c.imag();
            }
            dFFT.performRealOnlyInverseTransform(dWS.data());
            for (size_t i = 0; i < 512; ++i) buffer[i] = dWS[i];
        }
        float peak = 1e-9f;
        for (size_t i = 0; i < 512; ++i) peak = std::max(peak, std::abs(buffer[i]));
        float scale = 1.0f / peak;
        for (size_t i = 0; i < 512; ++i) buffer[i] *= scale;
    }

private:
    static constexpr int fftOrder = 11;
    static constexpr size_t fftSize = 2048;
    static constexpr int hopSize = 1024; // ★③ 2倍オーバーラップ（CPU約半減）。sine窓で波打ち(振幅変調)を防止。
    static constexpr int fifoSize = 4096;

    // ★③ sine窓: 分析・合成の両方に掛けると積が sin^2(=Hann) となり、
    //    50%オーバーラップで総和が一定(COLA)になるため、4→2倍にしても振幅の波打ちが出ない。
    // 旧設定(Hann窓×2, 4倍overlap, 補正0.5; 窓積総和Σ≈1.5)と同じ音量を保つための補正:
    //   新Σ(sin^2, 2倍overlap)=1.0 なので 0.5 × (1.5/1.0) = 0.75。
    //   ※もしSpecC/SpecCut系が以前より大きい/小さい場合はこの値を増減して調整可能。
    static constexpr float gainCorrection = 0.75f;

    juce::dsp::FFT forwardFFT, inverseFFT;
    juce::dsp::WindowingFunction<float> window; // (未使用: 旧Hann窓。互換のため残置)
    std::array<float, fftSize> sineWindow{};
    std::array<float, fifoSize> inputFifoL, inputFifoR, outputFifoL, outputFifoR;
    std::array<float, fftSize * 2> fftWorkspaceL, fftWorkspaceR;
    std::array<float, fftSize / 2> magL, magR, phaseL, phaseR, tempMag;
    // ★ Ver2.0: Form Scale の包絡計算用（累積和）と Random Amp 用の固定乱数テーブル
    std::array<float, fftSize / 2 + 1> prefix{};
    static constexpr int kRandTable = 1024; // 2 の冪（& でマスクするため）
    std::array<float, kRandTable> randTable{};
    int fifoWritePos = 0, hopCounter = 0;
    juce::dsp::FFT dFFT{ 9 };
    std::array<float, 1024> dWS{};
    std::array<float, 256> dMag{}, dPhase{}, dTMag{};

    void processSTFTFrame(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        int readPos = (fifoWritePos - (int)fftSize + fifoSize) % fifoSize;
        for (size_t i = 0; i < fftSize; ++i) {
            size_t idx = (size_t)((readPos + i) % fifoSize);
            fftWorkspaceL[i] = inputFifoL[idx]; fftWorkspaceR[i] = inputFifoR[idx];
        }
        for (size_t i = 0; i < fftSize; ++i) { fftWorkspaceL[i] *= sineWindow[i]; fftWorkspaceR[i] *= sineWindow[i]; } // ★③ 分析sine窓
        for (size_t i = fftSize; i < fftSize * 2; ++i) { fftWorkspaceL[i] = 0; fftWorkspaceR[i] = 0; }

        forwardFFT.performRealOnlyForwardTransform(fftWorkspaceL.data());
        forwardFFT.performRealOnlyForwardTransform(fftWorkspaceR.data());

        size_t nB = fftSize / 2;
        for (size_t k = 1; k < nB; ++k) {
            std::complex<float> cL(fftWorkspaceL[k * 2], fftWorkspaceL[k * 2 + 1]);
            magL[k] = std::abs(cL); phaseL[k] = std::arg(cL);
            std::complex<float> cR(fftWorkspaceR[k * 2], fftWorkspaceR[k * 2 + 1]);
            magR[k] = std::abs(cR); phaseR[k] = std::arg(cR);
        }

        if (mA >= 8 && mA <= 13) { applyMorphToSpectrum(magL.data(), phaseL.data(), tempMag.data(), mA, aA, sA, nB); applyMorphToSpectrum(magR.data(), phaseR.data(), tempMag.data(), mA, aA, sA, nB); }
        if (mB >= 8 && mB <= 13) { applyMorphToSpectrum(magL.data(), phaseL.data(), tempMag.data(), mB, aB, sB, nB); applyMorphToSpectrum(magR.data(), phaseR.data(), tempMag.data(), mB, aB, sB, nB); }
        if (mC >= 8 && mC <= 13) { applyMorphToSpectrum(magL.data(), phaseL.data(), tempMag.data(), mC, aC, sC, nB); applyMorphToSpectrum(magR.data(), phaseR.data(), tempMag.data(), mC, aC, sC, nB); }

        for (size_t k = 1; k < nB; ++k) {
            std::complex<float> cL = std::polar(magL[k], phaseL[k]);
            fftWorkspaceL[k * 2] = cL.real(); fftWorkspaceL[k * 2 + 1] = cL.imag();
            std::complex<float> cR = std::polar(magR[k], phaseR[k]);
            fftWorkspaceR[k * 2] = cR.real(); fftWorkspaceR[k * 2 + 1] = cR.imag();
        }

        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceL.data());
        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceR.data());
        for (size_t i = 0; i < fftSize; ++i) { fftWorkspaceL[i] *= sineWindow[i]; fftWorkspaceR[i] *= sineWindow[i]; } // ★③ 合成sine窓

        for (size_t i = 0; i < fftSize; ++i) {
            size_t wIdx = (size_t)((readPos + i) % fifoSize);
            outputFifoL[wIdx] += fftWorkspaceL[i] * gainCorrection;
            outputFifoR[wIdx] += fftWorkspaceR[i] * gainCorrection;
        }
    }

    // ★ Ver2.0: Time Skew が位相を操作するため、位相配列も受け取るように拡張
    void applyMorphToSpectrum(float* mag, float* phase, float* tMag, int mode, float amt, float shift, size_t nB)
    {
        if (mode == 8) { // ★Ver2.0: Random Amp (Vital 系)
            // 旧 "Smear" は位相を触らない移動平均で効果が薄く、
            // 24 ボイスで毎秒 7,500 万回規模の加算が走る割に見合わなかったため差し替え。
            //
            // 倍音ごとに固定の乱数ゲインを掛ける。テーブルは reset() で一度だけ作るので
            // フレーム毎に揺れてノイズになることはない。SHIFT でテーブルを回して
            // 別の「当たり外れ」パターンを選べる。
            const float a = std::abs(amt);
            const int   off = (int)((shift * 0.5f + 0.5f) * (float)(kRandTable - 1));
            for (size_t k = 1; k < nB; ++k) {
                const float r = randTable[(size_t)(((int)k + off) & (kRandTable - 1))]; // 0..1
                const float g = 1.0f + a * (r * 2.0f - 1.0f);
                mag[k] *= (g > 0.0f) ? g : 0.0f;
            }
        }
        else if (mode == 9) { // Vocode (A-I-U-E-O Formant Filter)
            float s = shift;
            int seq[5];
            if (s >= 0.0f) { seq[0] = 0; seq[1] = 1; seq[2] = 2; seq[3] = 3; seq[4] = 4; } // A, I, U, E, O
            else { seq[0] = 0; seq[1] = 3; seq[2] = 1; seq[3] = 4; seq[4] = 2; s = -s; } // A, E, I, O, U

            float pos = s * 4.0f;
            int i0 = std::clamp((int)pos, 0, 3);
            int i1 = i0 + 1;
            float frac = pos - i0;

            const float fmts[5][3] = {
                { 32.0f, 55.0f, 120.0f }, // A
                { 14.0f, 102.0f, 139.0f }, // I
                { 14.0f, 41.0f, 116.0f }, // U
                { 18.0f, 74.0f, 111.0f }, // E
                { 18.0f, 37.0f, 120.0f }  // O
            };

            float curF[3];
            for (int j = 0; j < 3; ++j) curF[j] = fmts[seq[i0]][j] * (1.0f - frac) + fmts[seq[i1]][j] * frac;

            float scale = (float)nB / 1024.0f;

            for (size_t k = 1; k < nB; ++k) {
                float env = 0.001f;
                for (int j = 0; j < 3; ++j) {
                    float target = curF[j] * scale;
                    float width = target * 0.15f + 4.0f * scale;
                    float dist = std::abs((float)k - target);
                    float x2 = (dist * dist) / (width * width);
                    env += 1.0f / (1.0f + x2 + 0.5f * x2 * x2);
                }
                mag[k] = mag[k] * (1.0f - std::abs(amt)) + (mag[k] * env * 4.0f) * std::abs(amt);
            }
        }
        else if (mode == 10) { // ★Ver2.0: Harmonic Stretch (Vital 系)
            // 旧実装は amt * 0.10 で伸縮が ±10% しかなく、ほぼ聴き取れなかった。
            // 0.5 倍 〜 2.0 倍の実用レンジへ拡張。SHIFT が伸縮の支点。
            const float str = std::exp2(amt);            // 0.5 .. 2.0
            const float cnt = (shift + 1.0f) * 0.5f * (float)nB;
            const float inv = 1.0f / str;

            for (size_t k = 1; k < nB; ++k) {
                const float src = cnt + ((float)k - cnt) * inv;
                if (src < 1.0f || src >= (float)(nB - 1)) { tMag[k] = 0.0f; continue; }
                const int   k0 = (int)src;
                const float f  = src - (float)k0;
                tMag[k] = mag[(size_t)k0] * (1.0f - f) + mag[(size_t)(k0 + 1)] * f;
            }
            for (size_t k = 1; k < nB; ++k) mag[k] = tMag[k];
        }
        else if (mode == 11) { // SpecCut (Perfect Low/High Pass logic)
            // UI Amt (-1.0 to 1.0) を (-0.08 to 1.0) にスケーリング
            float mappedAmt = amt;
            if (mappedAmt < 0.0f) mappedAmt *= 0.08f;

            float absAmt = std::abs(mappedAmt);
            if (absAmt < 0.001f) return;

            bool isHighCut = (mappedAmt > 0.0f);
            float cutBin = isHighCut ? (float)nB * (1.0f - absAmt) : (float)nB * absAmt;

            float reso = std::abs(shift) * 4.0f;
            float rW = 10.0f * ((float)nB / 1024.0f);
            if (rW < 2.0f) rW = 2.0f;

            for (size_t k = 1; k < nB; ++k) {
                float dist = isHighCut ? ((float)k - cutBin) : (cutBin - (float)k);
                float g = 1.0f;
                if (dist > 0.0f) {
                    g = (dist > rW) ? 0.0f : 0.5f * (1.0f + std::cos(juce::MathConstants<float>::pi * (dist / rW)));
                }
                mag[k] *= g;

                if (reso > 0.0f && std::abs(dist) < rW * 2.0f && dist <= 0.0f) {
                    mag[k] *= (1.0f + (1.0f - std::abs(dist) / (rW * 2.0f)) * reso);
                }
            }
        }
        else if (mode == 12) { // ★Ver2.0: Form Scale (Vital 系)
            // 旧 "Shepard" は静的な窓を掛けるだけで時間変化が無く、
            // シェパード効果になっていなかったため差し替え。
            //
            // スペクトル包絡（フォルマント）だけをピッチと独立に伸縮する。
            //   1) 移動平均で包絡を取り出す（累積和で O(nB)）
            //   2) 包絡を scale 倍の位置から読み直す
            //   3) 元の包絡で割って新しい包絡を掛ける
            const float scale = std::exp2(amt);   // 0.5 .. 2.0
            const int   rad = juce::jlimit(2, (int)nB / 8,
                                (int)((float)nB * (0.010f + std::abs(shift) * 0.045f)));

            // 累積和 -> 移動平均（包絡）
            prefix[0] = 0.0f;
            for (size_t k = 0; k < nB; ++k) prefix[k + 1] = prefix[k] + mag[k];

            auto envAt = [&](int c) {
                const int lo = juce::jlimit(0, (int)nB - 1, c - rad);
                const int hi = juce::jlimit(0, (int)nB - 1, c + rad);
                return (prefix[(size_t)hi + 1] - prefix[(size_t)lo]) / (float)(hi - lo + 1);
            };

            for (size_t k = 1; k < nB; ++k) tMag[k] = envAt((int)k);

            const float invScale = 1.0f / scale;
            for (size_t k = 1; k < nB; ++k) {
                const float src = (float)k * invScale;
                float newEnv = 0.0f;
                if (src >= 1.0f && src < (float)(nB - 1)) {
                    const int   k0 = (int)src;
                    const float f  = src - (float)k0;
                    newEnv = tMag[(size_t)k0] * (1.0f - f) + tMag[(size_t)(k0 + 1)] * f;
                }
                const float oldEnv = tMag[k];
                const float g = (oldEnv > 1.0e-9f) ? juce::jlimit(0.0f, 8.0f, newEnv / oldEnv) : 0.0f;
                mag[k] *= g;
            }
        }
        else if (mode == 13) { // ★Ver2.0: Spectral Time Skew (Vital 系)
            // 旧 "Comb" は動作こそ正しかったが FILTER の Comb / Comb+ と役割が重複していた。
            // 周波数ごとに位相（＝到達時間）をずらす分散処理へ差し替え。
            // 低域と高域で時間差が生まれ、金属的な "ウォッシュ" が得られる。
            // SHIFT で曲線の形。0.25..4.0 の正値に収める
            // （1 + shift*2 のままだと shift=-1 で指数が負になり t^-1 が発散するため）
            const float curveExp = std::exp2(shift * 2.0f);
            const float depth = amt * juce::MathConstants<float>::twoPi * 8.0f;
            const float invN = 1.0f / (float)(nB - 1);

            for (size_t k = 1; k < nB; ++k) {
                const float t = (float)k * invN;
                const float curve = std::pow(t, curveExp);
                phase[k] += depth * curve;
            }
        }
    }
};