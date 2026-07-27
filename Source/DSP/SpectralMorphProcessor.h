// ==============================================================================
// Source/DSP/SpectralMorphProcessor.h
//
// Ver 2.1
//  ★ CPU 最適化（音質の犠牲ゼロ）
//    従来は毎ビンで std::abs / std::arg（= atan2）で振幅と位相に分解し、
//    加工後に std::polar（= sin + cos）で複素数へ戻していた。
//    atan2 ≒ 50-100 サイクル、sin+cos ≒ 100 サイクル。
//    1023 ビン × 2ch × 47 フレーム/秒 × 24 ボイスでは、
//    FFT 本体よりも「極座標変換」のほうが重いという状態だった。
//
//    現在のモード（8..13）はすべて「振幅だけ」を書き換える。
//    そこで位相を一切求めず、
//        mag = sqrt(re^2 + im^2)          … sqrt 1 回のみ
//        g   = newMag / mag
//        re *= g ;  im *= g
//    と複素数へ直接ゲインを掛ける方式に変更した。
//    位相は元のまま完全に保存されるので、出力は数学的に等価。
//
//  ★ モード構成 (番号はプリセット互換のため据え置き)
//     8  Random Amp   : 帯域単位の固定乱数ゲイン
//     9  Vocode       : A-I-U-E-O フォルマント
//    10  Harm Stretch : マイナス=線形圧縮 / プラス=非整数倍音への伸長
//    11  Spec Cut     : スペクトル・ロー/ハイカット
//    12  Form Scale   : ピッチ非依存のフォルマント伸縮（時間平滑つき）
//    13  Spec Blur    : 振幅の時間方向ホールド（フリーズ／パッド化）
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <algorithm>

class SpectralMorphProcessor
{
public:
    SpectralMorphProcessor() : forwardFFT(fftOrder), inverseFFT(fftOrder)
    {
        buildTables();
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

        for (int c = 0; c < 2; ++c)
        {
            formGain[c].fill(1.0f);
            blurHeld[c].fill(0.0f);
        }
    }

    static bool isSpectralMode(int m) noexcept { return m >= 8 && m <= 13; }

    void process(juce::AudioBuffer<float>& buffer, int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        const bool isSpA = isSpectralMode(mA) && (std::abs(aA) > 0.001f);
        const bool isSpB = isSpectralMode(mB) && (std::abs(aB) > 0.001f);
        const bool isSpC = isSpectralMode(mC) && (std::abs(aC) > 0.001f);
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

    // 表示用（単一サイクル 512 点）。こちらも極座標変換なしで処理する。
    void processSingleCycleForDisplay(std::array<float, 512>& buffer, int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        const bool isSpA = isSpectralMode(mA) && (std::abs(aA) > 0.001f);
        const bool isSpB = isSpectralMode(mB) && (std::abs(aB) > 0.001f);
        const bool isSpC = isSpectralMode(mC) && (std::abs(aC) > 0.001f);

        if (isSpA || isSpB || isSpC)
        {
            for (size_t i = 0; i < 512; ++i) dWS[i] = buffer[i];
            for (size_t i = 512; i < 1024; ++i) dWS[i] = 0.0f;
            dFFT.performRealOnlyForwardTransform(dWS.data());

            constexpr size_t dnB = 256;
            for (size_t k = 1; k < dnB; ++k)
            {
                const float re = dWS[k * 2], im = dWS[k * 2 + 1];
                dMag[k] = std::sqrt(re * re + im * im);
            }
            for (size_t k = 1; k < dnB; ++k) dSrc[k] = dMag[k];

            // 表示は時間平滑を使わないため ch = 2（状態を持たない専用スロット）
            if (isSpA) applyMorph(dMag.data(), dTMag.data(), 2, mA, aA, sA, dnB);
            if (isSpB) applyMorph(dMag.data(), dTMag.data(), 2, mB, aB, sB, dnB);
            if (isSpC) applyMorph(dMag.data(), dTMag.data(), 2, mC, aC, sC, dnB);

            for (size_t k = 1; k < dnB; ++k)
            {
                const float g = (dSrc[k] > 1.0e-9f) ? (dMag[k] / dSrc[k]) : 0.0f;
                dWS[k * 2] *= g;
                dWS[k * 2 + 1] *= g;
            }
            dFFT.performRealOnlyInverseTransform(dWS.data());
            for (size_t i = 0; i < 512; ++i) buffer[i] = dWS[i];
        }

        float peak = 1.0e-9f;
        for (size_t i = 0; i < 512; ++i) peak = std::max(peak, std::abs(buffer[i]));
        const float scale = 1.0f / peak;
        for (size_t i = 0; i < 512; ++i) buffer[i] *= scale;
    }

private:
    static constexpr int fftOrder = 11;
    static constexpr size_t fftSize = 2048;
    static constexpr size_t nBins = fftSize / 2;
    static constexpr int hopSize = 1024; // 2 倍オーバーラップ。sine 窓で COLA。
    static constexpr int fifoSize = 4096;
    static constexpr float gainCorrection = 0.75f;

    // Random Amp 用の固定乱数テーブル（2 の冪）
    static constexpr int kRandTable = 512;

    juce::dsp::FFT forwardFFT, inverseFFT;
    std::array<float, fftSize> sineWindow{};
    std::array<float, kRandTable + 1> randTable{};

    std::array<float, fifoSize> inputFifoL, inputFifoR, outputFifoL, outputFifoR;
    std::array<float, fftSize * 2> fftWorkspaceL, fftWorkspaceR;

    // 加工前の振幅（ゲイン算出用）と加工後の振幅
    std::array<float, nBins> magL{}, magR{}, srcL{}, srcR{}, tempMag{};

    // 時間方向の状態（[0]=L, [1]=R）。Form Scale / Spec Blur が使う。
    std::array<std::array<float, nBins>, 2> formGain{};
    std::array<std::array<float, nBins>, 2> blurHeld{};

    // Form Scale の包絡計算用（累積和）
    std::array<float, nBins + 1> prefix{};

    int fifoWritePos = 0, hopCounter = 0;

    juce::dsp::FFT dFFT{ 9 };
    std::array<float, 1024> dWS{};
    std::array<float, 256> dMag{}, dSrc{}, dTMag{};

    void buildTables()
    {
        for (size_t i = 0; i < fftSize; ++i)
            sineWindow[i] = std::sin(juce::MathConstants<float>::pi * ((float)i + 0.5f) / (float)fftSize);

        // 毎フレーム振り直すとノイズになるため、テーブルは一度だけ作る
        juce::Random rng(0x5EED1234);
        for (int i = 0; i <= kRandTable; ++i) randTable[(size_t)i] = rng.nextFloat();
    }

    void processSTFTFrame(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        const int readPos = (fifoWritePos - (int)fftSize + fifoSize) % fifoSize;

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t idx = (size_t)((readPos + (int)i) % fifoSize);
            fftWorkspaceL[i] = inputFifoL[idx] * sineWindow[i];
            fftWorkspaceR[i] = inputFifoR[idx] * sineWindow[i];
        }
        for (size_t i = fftSize; i < fftSize * 2; ++i) { fftWorkspaceL[i] = 0.0f; fftWorkspaceR[i] = 0.0f; }

        forwardFFT.performRealOnlyForwardTransform(fftWorkspaceL.data());
        forwardFFT.performRealOnlyForwardTransform(fftWorkspaceR.data());

        // ★ 位相は一切求めない。振幅のみ sqrt で取り出す。
        for (size_t k = 1; k < nBins; ++k)
        {
            const float reL = fftWorkspaceL[k * 2], imL = fftWorkspaceL[k * 2 + 1];
            const float reR = fftWorkspaceR[k * 2], imR = fftWorkspaceR[k * 2 + 1];
            srcL[k] = magL[k] = std::sqrt(reL * reL + imL * imL);
            srcR[k] = magR[k] = std::sqrt(reR * reR + imR * imR);
        }

        if (isSpectralMode(mA)) { applyMorph(magL.data(), tempMag.data(), 0, mA, aA, sA, nBins); applyMorph(magR.data(), tempMag.data(), 1, mA, aA, sA, nBins); }
        if (isSpectralMode(mB)) { applyMorph(magL.data(), tempMag.data(), 0, mB, aB, sB, nBins); applyMorph(magR.data(), tempMag.data(), 1, mB, aB, sB, nBins); }
        if (isSpectralMode(mC)) { applyMorph(magL.data(), tempMag.data(), 0, mC, aC, sC, nBins); applyMorph(magR.data(), tempMag.data(), 1, mC, aC, sC, nBins); }

        // ★ 複素数へ直接ゲインを掛ける（位相は完全に保存される）
        for (size_t k = 1; k < nBins; ++k)
        {
            const float gL = (srcL[k] > 1.0e-9f) ? (magL[k] / srcL[k]) : 0.0f;
            const float gR = (srcR[k] > 1.0e-9f) ? (magR[k] / srcR[k]) : 0.0f;
            fftWorkspaceL[k * 2] *= gL; fftWorkspaceL[k * 2 + 1] *= gL;
            fftWorkspaceR[k * 2] *= gR; fftWorkspaceR[k * 2 + 1] *= gR;
        }

        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceL.data());
        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceR.data());

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t wIdx = (size_t)((readPos + (int)i) % fifoSize);
            outputFifoL[wIdx] += fftWorkspaceL[i] * sineWindow[i] * gainCorrection;
            outputFifoR[wIdx] += fftWorkspaceR[i] * sineWindow[i] * gainCorrection;
        }
    }

    // ch: 0 = L, 1 = R, 2 = 表示用（時間方向の状態を持たない）
    void applyMorph(float* mag, float* tMag, int ch, int mode, float amt, float shift, size_t nB)
    {
        const float invNB = 1.0f / (float)nB;

        if (mode == 8)
        {
            // ------------------------------------------------------------
            // Random Amp
            //   旧実装はビン単位で 1 ± amt（0..2 倍）の緩い乱数を掛けるだけで、
            //   倍音の並びが変わる感じが出なかった。
            //   ・帯域単位（テーブルを低域寄りに引き伸ばして参照）に変更
            //   ・帯域間は線形補間して段差ノイズを防止
            //   ・ゲインを二乗してレンジを 0..4 倍へ拡大（無音〜+12dB）
            // ------------------------------------------------------------
            const float a = std::abs(amt);
            const float off = (shift * 0.5f + 0.5f) * (float)(kRandTable - 1);

            for (size_t k = 1; k < nB; ++k)
            {
                const float t = (float)k * invNB;
                float pos = t * t * (float)(kRandTable - 1) + off;   // 低域に分解能を寄せる
                pos -= std::floor(pos * (1.0f / (float)kRandTable)) * (float)kRandTable;

                const int   i0 = juce::jlimit(0, kRandTable - 1, (int)pos);
                const float f  = pos - (float)i0;
                const float r  = randTable[(size_t)i0] * (1.0f - f) + randTable[(size_t)i0 + 1] * f;

                float g = 1.0f + a * (r * 2.0f - 1.0f); // 0..2
                g *= g;                                 // 0..4（変化を誇張）
                mag[k] *= g;
            }
        }
        else if (mode == 9)
        {
            // Vocode (A-I-U-E-O Formant Filter)
            float s = shift;
            int seq[5];
            if (s >= 0.0f) { seq[0] = 0; seq[1] = 1; seq[2] = 2; seq[3] = 3; seq[4] = 4; }
            else { seq[0] = 0; seq[1] = 3; seq[2] = 1; seq[3] = 4; seq[4] = 2; s = -s; }

            const float pos = s * 4.0f;
            const int i0 = juce::jlimit(0, 3, (int)pos);
            const int i1 = i0 + 1;
            const float frac = pos - (float)i0;

            static const float fmts[5][3] = {
                { 32.0f,  55.0f, 120.0f }, // A
                { 14.0f, 102.0f, 139.0f }, // I
                { 14.0f,  41.0f, 116.0f }, // U
                { 18.0f,  74.0f, 111.0f }, // E
                { 18.0f,  37.0f, 120.0f }  // O
            };

            float curF[3];
            for (int j = 0; j < 3; ++j)
                curF[j] = fmts[seq[i0]][j] * (1.0f - frac) + fmts[seq[i1]][j] * frac;

            const float scale = (float)nB / 1024.0f;
            const float a = std::abs(amt);

            for (size_t k = 1; k < nB; ++k)
            {
                float env = 0.001f;
                for (int j = 0; j < 3; ++j)
                {
                    const float target = curF[j] * scale;
                    const float width = target * 0.15f + 4.0f * scale;
                    const float dist = std::abs((float)k - target);
                    const float x2 = (dist * dist) / (width * width);
                    env += 1.0f / (1.0f + x2 + 0.5f * x2 * x2);
                }
                mag[k] = mag[k] * (1.0f - a) + (mag[k] * env * 4.0f) * a;
            }
        }
        else if (mode == 10)
        {
            // ------------------------------------------------------------
            // Harmonic Stretch
            //   マイナス方向（好評だった線形圧縮）はそのまま維持。
            //   プラス方向は「線形に広げるだけ」で面白みが無かったため、
            //   べき乗マッピングによる非整数倍音（ストレッチ弦・ベル系）へ変更。
            //     src = (nB-1) * (k/(nB-1))^(1 + amt)
            //   指数 > 1 で高次ほど間隔が開き、金属的な倍音配置になる。
            // ------------------------------------------------------------
            if (amt < 0.0f)
            {
                const float str = std::exp2(amt);           // 0.5 .. 1.0
                const float cnt = (shift + 1.0f) * 0.5f * (float)nB;
                const float inv = 1.0f / str;

                for (size_t k = 1; k < nB; ++k)
                {
                    const float src = cnt + ((float)k - cnt) * inv;
                    if (src < 1.0f || src >= (float)(nB - 1)) { tMag[k] = 0.0f; continue; }
                    const int   k0 = (int)src;
                    const float f  = src - (float)k0;
                    tMag[k] = mag[(size_t)k0] * (1.0f - f) + mag[(size_t)(k0 + 1)] * f;
                }
            }
            else
            {
                const float e = 1.0f + amt * 1.5f;          // 1.0 .. 2.5
                const float invE = 1.0f / e;
                const float top = (float)(nB - 1);
                // shift は基準点（ここより下は動かさない）
                const float pivot = juce::jlimit(0.0f, 0.9f, (shift + 1.0f) * 0.45f);

                for (size_t k = 1; k < nB; ++k)
                {
                    const float t = (float)k / top;
                    float src;
                    if (t <= pivot) { src = (float)k; }
                    else
                    {
                        const float u = (t - pivot) / juce::jmax(1.0e-4f, 1.0f - pivot);
                        const float w = std::pow(u, e);      // 高次ほど元の低い位置から取る
                        src = (pivot + w * (1.0f - pivot)) * top;
                    }
                    juce::ignoreUnused(invE);

                    if (src < 1.0f || src >= top) { tMag[k] = 0.0f; continue; }
                    const int   k0 = (int)src;
                    const float f  = src - (float)k0;
                    tMag[k] = mag[(size_t)k0] * (1.0f - f) + mag[(size_t)(k0 + 1)] * f;
                }
            }
            for (size_t k = 1; k < nB; ++k) mag[k] = tMag[k];
        }
        else if (mode == 11)
        {
            // Spec Cut
            float mappedAmt = amt;
            if (mappedAmt < 0.0f) mappedAmt *= 0.08f;

            const float absAmt = std::abs(mappedAmt);
            if (absAmt < 0.001f) return;

            const bool isHighCut = (mappedAmt > 0.0f);
            const float cutBin = isHighCut ? (float)nB * (1.0f - absAmt) : (float)nB * absAmt;

            const float reso = std::abs(shift) * 4.0f;
            float rW = 10.0f * ((float)nB / 1024.0f);
            if (rW < 2.0f) rW = 2.0f;

            for (size_t k = 1; k < nB; ++k)
            {
                const float dist = isHighCut ? ((float)k - cutBin) : (cutBin - (float)k);
                float g = 1.0f;
                if (dist > 0.0f)
                    g = (dist > rW) ? 0.0f : 0.5f * (1.0f + std::cos(juce::MathConstants<float>::pi * (dist / rW)));
                mag[k] *= g;

                if (reso > 0.0f && std::abs(dist) < rW * 2.0f && dist <= 0.0f)
                    mag[k] *= (1.0f + (1.0f - std::abs(dist) / (rW * 2.0f)) * reso);
            }
        }
        else if (mode == 12)
        {
            // ------------------------------------------------------------
            // Form Scale
            //   旧実装は毎フレームの生の包絡比をそのままゲインにしていたため、
            //   包絡がフレーム間で揺れるとゲインが跳ね、ブツブツというノイズが出た。
            //   対策:
            //     1) ゲインの上下限を 0.25 .. 4.0 に制限（旧: 0 .. 8）
            //     2) 分母の下限をフレーム平均に対する相対値にする（微小値での暴れ防止）
            //     3) ゲインをビン毎に時間方向へ一次平滑（これが決定的）
            // ------------------------------------------------------------
            const float scale = std::exp2(amt);
            const int rad = juce::jlimit(2, (int)nB / 8,
                              (int)((float)nB * (0.010f + std::abs(shift) * 0.045f)));

            prefix[0] = 0.0f;
            for (size_t k = 0; k < nB; ++k) prefix[k + 1] = prefix[k] + mag[k];

            const float meanMag = prefix[nB] * invNB;
            const float floorEnv = juce::jmax(1.0e-7f, meanMag * 0.02f);

            auto envAt = [&](int c)
            {
                const int lo = juce::jlimit(0, (int)nB - 1, c - rad);
                const int hi = juce::jlimit(0, (int)nB - 1, c + rad);
                return (prefix[(size_t)hi + 1] - prefix[(size_t)lo]) / (float)(hi - lo + 1);
            };

            for (size_t k = 1; k < nB; ++k) tMag[k] = envAt((int)k);

            const float invScale = 1.0f / scale;
            const bool  useSmoothing = (ch == 0 || ch == 1);
            constexpr float smooth = 0.6f; // 前フレームの重み

            for (size_t k = 1; k < nB; ++k)
            {
                const float src = (float)k * invScale;
                float newEnv = 0.0f;
                if (src >= 1.0f && src < (float)(nB - 1))
                {
                    const int   k0 = (int)src;
                    const float f  = src - (float)k0;
                    newEnv = tMag[(size_t)k0] * (1.0f - f) + tMag[(size_t)(k0 + 1)] * f;
                }

                const float oldEnv = juce::jmax(floorEnv, tMag[k]);
                float g = juce::jlimit(0.25f, 4.0f, juce::jmax(newEnv, floorEnv * 0.25f) / oldEnv);

                if (useSmoothing)
                {
                    float& st = formGain[(size_t)ch][k];
                    st = st * smooth + g * (1.0f - smooth);
                    g = st;
                }
                mag[k] *= g;
            }
        }
        else if (mode == 13)
        {
            // ------------------------------------------------------------
            // Spec Blur （旧 Time Skew を廃止して差し替え）
            //   振幅スペクトルを時間方向にホールドして、パッド／フリーズ的に
            //   にじませる。位相は元のままなので芯は残る。
            //     AMOUNT : ホールドの強さと減衰時間
            //     SHIFT  : 効かせる帯域（- 低域寄り / + 高域寄り）
            // ------------------------------------------------------------
            if (ch != 0 && ch != 1)
                return; // 表示用は状態を持たないので素通し

            const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
            const float decay = 0.55f + a * 0.445f;   // 0.55 .. 0.995（フレーム毎）
            auto& held = blurHeld[(size_t)ch];

            for (size_t k = 1; k < nB; ++k)
            {
                const float t = (float)k * invNB;
                // shift で効かせる帯域を傾ける
                const float w = a * juce::jlimit(0.0f, 1.0f, 1.0f + shift * (2.0f * t - 1.0f));

                float h = held[k] * decay;
                if (mag[k] > h) h = mag[k];
                held[k] = h;

                mag[k] = mag[k] * (1.0f - w) + h * w;
            }
        }
    }
};
