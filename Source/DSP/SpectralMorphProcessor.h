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
//
//  ★ Ver2.2 追加（14 / 15 は時間領域なので WavetableOscillator 側）
//    16  Harm Shift   : 倍音を非整数へずらす（複素スペクトルのビンシフト）
//    17  Spec Gate    : 大きい倍音だけ残す（振幅スレッショルド）
//    18  Spec Mirror  : ピボットを中心にスペクトルを折り返す
//
//    16 だけは「振幅にゲインを掛ける」方式では表現できない（倍音の位置そのものを
//    動かすため）。そこで振幅モーフとは別に、ゲイン適用後の複素データへ直接
//    ビンシフトを掛ける applyHarmShift() を用意している。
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
        juce::ignoreUnused(samplesPerBlock);
        currentSampleRate = (sampleRate > 1000.0) ? (float)sampleRate : 44100.0f;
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

    // ★ Ver2.2: 14 / 15 は時間領域のモードなので FFT パスには入れない
    static bool isSpectralMode(int m) noexcept { return (m >= 8 && m <= 13) || (m >= 16 && m <= 18); }

    // ==========================================================================
    // ★ Ver2.5 重大バグ修正: 処理サンプル数を「呼び出し側から明示的に受け取る」
    //
    //   従来は buffer.getNumSamples() を使っていたが、渡されるのは
    //   BassSynthVoice の作業バッファ (tempWavetableBuffer) で、
    //   これは prepareToPlay 時の maxBlockSize で確保されている。
    //   ホストが maxBlockSize より短いブロックを送ってくると
    //   （＝可変ブロックサイズのホストでは普通に起きる）、
    //   実際の音より多くのサンプルを FIFO へ流し込んでしまい、
    //   STFT のタイミングがずれて音が濁る / 尾を引くノイズになる。
    //
    //   numSamples を引数で受け取れば、バッファの確保サイズと無関係に必ず正しくなる。
    //   （既定引数 -1 のときのみ従来どおり getNumSamples() を使う）
    // ==========================================================================
    //   ★ Ver2.5: 「動かすかどうか」の判定は呼び出し側と必ず一致させる。
    //     従来はここで独自にしきい値を再計算していたため、呼び出し側と
    //     判定がずれると FIFO が途中で止まり、再開時に古い音が混ざって
    //     ノイズになる恐れがあった。forceActive で外の判断をそのまま受け取る。
    void process(juce::AudioBuffer<float>& buffer, int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC,
                 int numSamplesIn = -1, int forceActive = -1)
    {
        bool isSpA = isSpectralMode(mA) && (std::abs(aA) > 0.001f);
        bool isSpB = isSpectralMode(mB) && (std::abs(aB) > 0.001f);
        bool isSpC = isSpectralMode(mC) && (std::abs(aC) > 0.001f);
        if (forceActive >= 0) {
            isSpA = (forceActive & 1) != 0;
            isSpB = (forceActive & 2) != 0;
            isSpC = (forceActive & 4) != 0;
        }
        if (!isSpA && !isSpB && !isSpC) return;

        const int numSamples = (numSamplesIn >= 0) ? juce::jmin(numSamplesIn, buffer.getNumSamples())
                                                   : buffer.getNumSamples();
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

            fifoWritePos = (fifoWritePos + 1) & fifoMask; // ★ Ver2.6 (T1-1)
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
                const float g = (dSrc[k] > 1.0e-7f) ? juce::jlimit(0.0f, 16.0f, dMag[k] / dSrc[k]) : 0.0f;
                dWS[k * 2] *= g;
                dWS[k * 2 + 1] *= g;
            }

            auto applyComplexModesDisplay = [&](int m, float a, float s) {
                if (m == 10) applyComplexHarmStretch(dWS.data(), dnB, a, s);
                else if (m == 16) applyHarmShift(dWS.data(), dnB, a, s);
                else if (m == 18) applyComplexSpecMirror(dWS.data(), dnB, a, s);
            };
            applyComplexModesDisplay(mA, aA, sA);
            applyComplexModesDisplay(mB, aB, sB);
            applyComplexModesDisplay(mC, aC, sC);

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
    // ★ Ver2.6 (T1-1): fifoSize は 2 の冪なので剰余は AND で置き換えられる。
    //   符号付き整数の % は「負数の丸め」処理のため数命令に展開されるが、
    //   ここに来る添字は必ず非負なので値は完全に同一。
    //   STFT フレームごとに 4096 回 + 毎サンプル 1 回発生していた。
    static constexpr int fifoMask = fifoSize - 1;
    static constexpr float gainCorrection = 1.0f; // ★ COLA (Constant Overlap-Add) 50% 重なりで完全再構成

    float currentSampleRate = 44100.0f;

    // Random Amp 用の固定乱数テーブル（2 の冪）
    static constexpr int kRandTable = 512;

    juce::dsp::FFT forwardFFT, inverseFFT;
    std::array<float, fftSize> sineWindow{};
    std::array<float, kRandTable + 1> randTable{};

    std::array<float, fifoSize> inputFifoL, inputFifoR, outputFifoL, outputFifoR;
    std::array<float, fftSize * 2> fftWorkspaceL, fftWorkspaceR, tempWS;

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
        for (int i = 0; i < kRandTable; ++i) randTable[(size_t)i] = rng.nextFloat();
        randTable[(size_t)kRandTable] = randTable[0]; // 終端と始端を一致させて完全な円環にし、境界段差ノイズを防止
    }

    void processSTFTFrame(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        const int readPos = (fifoWritePos - (int)fftSize + fifoSize) & fifoMask; // ★ Ver2.6 (T1-1)

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t idx = (size_t)((readPos + (int)i) & fifoMask); // ★ Ver2.6 (T1-1)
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

        // ★ 複素数へ直接ゲインを掛ける（位相は完全に保存される、除算保護クランプ付き）
        for (size_t k = 1; k < nBins; ++k)
        {
            const float gL = (srcL[k] > 1.0e-7f) ? juce::jlimit(0.0f, 16.0f, magL[k] / srcL[k]) : 0.0f;
            const float gR = (srcR[k] > 1.0e-7f) ? juce::jlimit(0.0f, 16.0f, magR[k] / srcR[k]) : 0.0f;
            fftWorkspaceL[k * 2] *= gL; fftWorkspaceL[k * 2 + 1] *= gL;
            fftWorkspaceR[k * 2] *= gR; fftWorkspaceR[k * 2 + 1] *= gR;
        }

        // ★ 複素スペクトル直接転送モード (10: Harm Stretch, 16: Harm Shift, 18: Spec Mirror)
        //   倍音の移動・折り返しを複素バッファ上で直接行うことでゼロ除算・倍音消滅を根絶
        auto applyComplexModes = [&](int m, float a, float s) {
            if (m == 10) { applyComplexHarmStretch(fftWorkspaceL.data(), nBins, a, s); applyComplexHarmStretch(fftWorkspaceR.data(), nBins, a, s); }
            else if (m == 16) { applyHarmShift(fftWorkspaceL.data(), nBins, a, s); applyHarmShift(fftWorkspaceR.data(), nBins, a, s); }
            else if (m == 18) { applyComplexSpecMirror(fftWorkspaceL.data(), nBins, a, s); applyComplexSpecMirror(fftWorkspaceR.data(), nBins, a, s); }
        };
        applyComplexModes(mA, aA, sA);
        applyComplexModes(mB, aB, sB);
        applyComplexModes(mC, aC, sC);

        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceL.data());
        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceR.data());

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t wIdx = (size_t)((readPos + (int)i) & fifoMask); // ★ Ver2.6 (T1-1)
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

            // 各母音の Hz 単位フォルマント周波数 (F1, F2, F3)
            static const float fmtsHz[5][3] = {
                {  730.0f, 1090.0f, 2440.0f }, // A
                {  270.0f, 2290.0f, 3010.0f }, // I
                {  300.0f,  870.0f, 2240.0f }, // U
                {  530.0f, 1840.0f, 2480.0f }, // E
                {  510.0f,  800.0f, 2410.0f }  // O
            };
            // フォルマント帯域重み (F1: 0dB, F2: -4dB, F3: -10dB)
            static const float fmtWeights[3] = { 1.0f, 0.63f, 0.31f };

            float curFHz[3];
            for (int j = 0; j < 3; ++j)
                curFHz[j] = fmtsHz[seq[i0]][j] * (1.0f - frac) + fmtsHz[seq[i1]][j] * frac;

            const float sr = (currentSampleRate > 1000.0f) ? currentSampleRate : 44100.0f;
            const float binPerHz = (float)(nB * 2) / sr;
            const float a = std::abs(amt);

            for (size_t k = 1; k < nB; ++k)
            {
                float env = 0.001f;
                for (int j = 0; j < 3; ++j)
                {
                    const float target = curFHz[j] * binPerHz;
                    const float width = std::max(2.0f, target * 0.15f);
                    const float dist = std::abs((float)k - target);
                    const float x2 = (dist * dist) / (width * width);
                    env += (1.0f / (1.0f + x2 + 0.5f * x2 * x2)) * fmtWeights[j];
                }
                mag[k] = mag[k] * (1.0f - a) + (mag[k] * env * 4.0f) * a;
            }
        }
        else if (mode == 10)
        {
            // ★ Mode 10: Harm Stretch は複素スペクトル直接転送 (applyComplexHarmStretch) で完全処理
        }
        else if (mode == 11)
        {
            // Spec Cut: 対数周波数軸 (20Hz .. 20kHz) マッピング
            float mappedAmt = amt;
            if (mappedAmt < 0.0f) mappedAmt *= 0.08f;

            const float absAmt = std::abs(mappedAmt);
            if (absAmt < 0.001f) return;

            const bool isHighCut = (mappedAmt > 0.0f);
            const float sr = (currentSampleRate > 1000.0f) ? currentSampleRate : 44100.0f;
            const float minHz = 20.0f;
            const float maxHz = sr * 0.48f;
            const float cutHz = isHighCut ? (maxHz * std::pow(minHz / maxHz, absAmt))
                                          : (minHz * std::pow(maxHz / minHz, absAmt));
            const float cutBin = cutHz * ((float)(nB * 2) / sr);

            const float reso = std::abs(shift) * 4.0f;
            float rW = std::max(2.0f, cutBin * 0.15f);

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
        // ==================================================================
        // ★ Ver2.2 追加モード（16 = Harm Shift は applyHarmShift 側で処理）
        // ==================================================================
        else if (mode == 17)
        {
            // ------------------------------------------------------------
            // Spec Gate : 音量で倍音を選ぶ
            //   Spec Cut (11) が「帯域で切る」フィルターなのに対し、こちらは
            //   「小さい倍音を消す」。複雑なテーブルからガラスのように純粋な
            //   音を取り出せる。Amount をエンベロープで振ると
            //   「アタックだけ濁って、伸びると純粋になる」動きが作れる。
            //
            //     AMOUNT : 閾値（0 = 素通し / 1 = 最強の倍音だけ）
            //     SHIFT  : 閾値付近の滑らかさ（- でハード、+ でソフト）
            //
            //   ゲインは必ず 0..1 なので、増幅方向へ暴れる心配がない。
            // ------------------------------------------------------------
            const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
            if (a < 0.001f) return;

            float peak = 1.0e-9f;
            for (size_t k = 1; k < nB; ++k) peak = juce::jmax(peak, mag[k]);

            const float thr  = peak * a * a * 0.60f;
            const float knee = 0.06f + (shift + 1.0f) * 0.5f * 0.94f; // 0.06(ハード)..1.0(ソフト)
            const float lo   = thr * (1.0f - knee);
            const float inv  = 1.0f / juce::jmax(1.0e-9f, thr - lo);

            for (size_t k = 1; k < nB; ++k)
            {
                const float m = mag[k];
                float gg;
                if (m <= lo)       gg = 0.0f;
                else if (m >= thr) gg = 1.0f;
                else { const float u = (m - lo) * inv; gg = u * u * (3.0f - 2.0f * u); }
                mag[k] *= gg;
            }
        }
        else if (mode == 18)
        {
            // ★ Mode 18: Spec Mirror は複素スペクトル直接転送 (applyComplexSpecMirror) で完全処理
        }
    }

    // ==========================================================================
    // ★ Ver2.2 モード 16: Harm Shift（倍音を非整数へずらす）
    //
    //   複素スペクトルのビンを平行移動する。倍音列が f, 2f, 3f... から
    //   f+d, 2f+d, 3f+d... になるため、ピッチ感を保ったまま完全に非整数
    //   （＝金属・ガラス・ベル）の響きになる。Harm Stretch (10) が
    //   「掛け算」で間隔を変えるのに対し、こちらは「足し算」でずらす。
    //
    //   ★ シフト量を偶数ビンに量子化しているのが要点。
    //     hop = fftSize / 2 なので、d ビンずらすとフレームあたりの位相回転は
    //     pi * d になる。d が偶数なら 2pi の倍数＝位相が揃うため、
    //     オーバーラップ加算しても濁らない。奇数だと毎フレーム反転して
    //     ザラついた音になる。
    //
    //     AMOUNT : シフト量（± / 最大でスペクトル幅の 6%）
    //     SHIFT  : ずらし始めるビン（これより下は動かさないので基音が残る）
    // ==========================================================================
    void applyHarmShift(float* ws, size_t nB, float amt, float shift)
    {
        int d = juce::roundToInt(juce::jlimit(-1.0f, 1.0f, amt) * (float)nB * 0.06f);
        d &= ~1; // 偶数へ量子化
        if (d == 0) return;

        const int top   = (int)nB;
        const int pivot = juce::jlimit(1, top / 2,
                            1 + (int)((shift + 1.0f) * 0.5f * (float)nB * 0.20f));

        if (d > 0)
        {
            // 上へずらす: 添字の大きいほうから書けば読み元を壊さない
            for (int k = top - 1; k >= pivot; --k)
            {
                const int src = k - d;
                if (src >= 1) { ws[k * 2] = ws[src * 2]; ws[k * 2 + 1] = ws[src * 2 + 1]; }
                else          { ws[k * 2] = 0.0f;        ws[k * 2 + 1] = 0.0f; }
            }
        }
        else
        {
            // 下へずらす: 添字の小さいほうから書けば読み元を壊さない
            const int ad = -d;
            for (int k = pivot; k < top; ++k)
            {
                const int src = k + ad;
                if (src < top) { ws[k * 2] = ws[src * 2]; ws[k * 2 + 1] = ws[src * 2 + 1]; }
                else           { ws[k * 2] = 0.0f;        ws[k * 2 + 1] = 0.0f; }
            }
        }
    }

    // ★ 複素スペクトル直接転送による Harmonic Stretch（ゼロ除算・倍音消滅を完全排除）
    void applyComplexHarmStretch(float* ws, size_t nB, float amt, float shift)
    {
        const float a = std::abs(amt);
        if (a < 0.001f) return;

        for (size_t i = 0; i < nB * 2; ++i) tempWS[i] = 0.0f;
        const float top = (float)(nB - 1);

        if (amt < 0.0f)
        {
            const float str = std::exp2(amt); // 0.5 .. 1.0
            const float cnt = (shift + 1.0f) * 0.5f * (float)nB;
            const float inv = 1.0f / str;

            for (size_t k = 1; k < nB; ++k)
            {
                const float src = cnt + ((float)k - cnt) * inv;
                if (src >= 1.0f && src < top)
                {
                    const int k0 = (int)src;
                    const float f = src - (float)k0;
                    tempWS[k * 2]     = ws[k0 * 2]     * (1.0f - f) + ws[(k0 + 1) * 2]     * f;
                    tempWS[k * 2 + 1] = ws[k0 * 2 + 1] * (1.0f - f) + ws[(k0 + 1) * 2 + 1] * f;
                }
            }
        }
        else
        {
            const float B = amt * amt * 500.0f;
            const float gamma = std::exp2(shift);
            const float invGamma = 1.0f / gamma;
            const float eps = 1.0e-4f;

            for (size_t k = 1; k < nB; ++k)
            {
                const float t = (float)k / top;
                float src_t = t;
                if (B > eps)
                {
                    const float t_warp = std::pow(t, gamma);
                    const float t2 = t_warp * t_warp;
                    const float inner = 1.0f + 4.0f * B * t2;
                    const float num = std::sqrt(inner) - 1.0f;
                    const float u = std::sqrt(num / (2.0f * B));
                    src_t = std::pow(u, invGamma);
                }
                const float src = src_t * top;
                if (src >= 1.0f && src < top)
                {
                    const int k0 = (int)src;
                    const float f = src - (float)k0;
                    const int dom = (f < 0.5f) ? k0 : (k0 + 1);
                    const float re0 = ws[k0 * 2],     im0 = ws[k0 * 2 + 1];
                    const float re1 = ws[(k0 + 1) * 2], im1 = ws[(k0 + 1) * 2 + 1];
                    const float mag0 = std::sqrt(re0 * re0 + im0 * im0);
                    const float mag1 = std::sqrt(re1 * re1 + im1 * im1);
                    const float interpMag = mag0 * (1.0f - f) + mag1 * f;
                    const float domMag = (dom == k0) ? mag0 : mag1;
                    if (domMag > 1.0e-7f)
                    {
                        const float sc = interpMag / domMag;
                        tempWS[k * 2]     = ws[dom * 2]     * sc;
                        tempWS[k * 2 + 1] = ws[dom * 2 + 1] * sc;
                    }
                    else
                    {
                        tempWS[k * 2]     = 0.0f;
                        tempWS[k * 2 + 1] = 0.0f;
                    }
                }
            }
        }

        for (size_t k = 1; k < nB; ++k)
        {
            ws[k * 2]     = ws[k * 2]     * (1.0f - a) + tempWS[k * 2]     * a;
            ws[k * 2 + 1] = ws[k * 2 + 1] * (1.0f - a) + tempWS[k * 2 + 1] * a;
        }
    }

    // ★ 複素スペクトル直接転送による Spec Mirror（ピボット折り返しでの倍音消滅を完全排除）
    void applyComplexSpecMirror(float* ws, size_t nB, float amt, float shift)
    {
        const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
        if (a < 0.001f) return;

        for (size_t i = 0; i < nB * 2; ++i) tempWS[i] = 0.0f;
        const float pivot = (0.02f + (shift + 1.0f) * 0.5f * 0.18f) * (float)nB;

        for (size_t k = 1; k < nB; ++k)
        {
            const float src = 2.0f * pivot - (float)k;
            if (src >= 1.0f && src < (float)(nB - 1))
            {
                const int k0 = (int)src;
                const float f = src - (float)k0;
                const int dom = (f < 0.5f) ? k0 : (k0 + 1);
                const float re0 = ws[k0 * 2],     im0 = ws[k0 * 2 + 1];
                const float re1 = ws[(k0 + 1) * 2], im1 = ws[(k0 + 1) * 2 + 1];
                const float mag0 = std::sqrt(re0 * re0 + im0 * im0);
                const float mag1 = std::sqrt(re1 * re1 + im1 * im1);
                const float interpMag = mag0 * (1.0f - f) + mag1 * f;
                const float domMag = (dom == k0) ? mag0 : mag1;
                if (domMag > 1.0e-7f)
                {
                    const float sc = interpMag / domMag;
                    tempWS[k * 2]     = ws[dom * 2]     * sc;
                    tempWS[k * 2 + 1] = ws[dom * 2 + 1] * sc;
                }
                else
                {
                    tempWS[k * 2]     = 0.0f;
                    tempWS[k * 2 + 1] = 0.0f;
                }
            }
            else
            {
                tempWS[k * 2]     = ws[k * 2];
                tempWS[k * 2 + 1] = ws[k * 2 + 1];
            }
        }

        for (size_t k = 1; k < nB; ++k)
        {
            ws[k * 2]     = ws[k * 2]     * (1.0f - a) + tempWS[k * 2]     * a;
            ws[k * 2 + 1] = ws[k * 2 + 1] * (1.0f - a) + tempWS[k * 2 + 1] * a;
        }
    }
};
