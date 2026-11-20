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

    void setSampleRateNoAlloc(double sampleRate) noexcept
    {
        currentSampleRate = (sampleRate > 1000.0) ? (float)sampleRate : 44100.0f;
    }

    void reset()
    {
        inputFifoL.fill(0.0f); inputFifoR.fill(0.0f);
        outputFifoL.fill(0.0f); outputFifoR.fill(0.0f);
        fftWorkspaceL.fill(0.0f); fftWorkspaceR.fill(0.0f);
        fifoWritePos = 0;
        hopCounter = 0;
        stftFrameParity = 0;

        for (int c = 0; c < 2; ++c)
        {
            formGain[c].fill(1.0f);
            blurHeld[c].fill(0.0f);
        }
    }

    // ★ Ver2.2: 14 / 15 は時間領域のモードなので FFT パスには入れない
    static bool isSpectralMode(int m) noexcept { return (m >= 8 && m <= 13) || (m >= 16 && m <= 18); }
    static bool isMagDependentMode(int m) noexcept { return (m == 12 || m == 13 || m == 17); }
    static bool isPureGainFilterMode(int m) noexcept { return (m == 8 || m == 9 || m == 11); }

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

    // Form Scale / Spec Blur の包絡計算用（累積和）
    std::array<float, nBins + 1> prefix{};

    // Mode 8 (Random Amp) 用の対数寄りテーブル参照位置 (t^0.38) 事前計算
    std::array<float, nBins> randBasePos{};
    std::array<float, 256>   randBasePosDisp{};

    int fifoWritePos = 0, hopCounter = 0;
    int stftFrameParity = 0;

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

        for (size_t k = 0; k < nBins; ++k)
        {
            const float t = (float)k / (float)nBins;
            randBasePos[k] = std::pow(t, 0.38f) * (float)(kRandTable - 1);
        }
        for (size_t k = 0; k < 256; ++k)
        {
            const float t = (float)k / 256.0f;
            randBasePosDisp[k] = std::pow(t, 0.38f) * (float)(kRandTable - 1);
        }
    }

    void processSTFTFrame(int mA, float aA, float sA, int mB, float aB, float sB, int mC, float aC, float sC)
    {
        const int readPos = (fifoWritePos - (int)fftSize + fifoSize) & fifoMask;
        // ★ 正しい COLA 出力書き込み位置は現在の fifoWritePos（未来方向の [fifoWritePos, fifoWritePos + fftSize)）。
        //   ・今回フレームの前半 [0..1023] が前回フレームの後半 [1024..2047] と [fifoWritePos .. fifoWritePos+1023] で重なり、
        //     直後の process() ループで即座に読み出される（sin^2 + cos^2 = 1 の完全再構成）。
        //   ・今回フレームの後半 [1024..2047] は [fifoWritePos+1024 .. fifoWritePos+2047] に書かれ、1024サンプル後の次回フレーム前半と重なる。
        const int outWritePos = fifoWritePos & fifoMask;

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t idx = (size_t)((readPos + (int)i) & fifoMask);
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
        auto applyComplexModes = [&](int m, float a, float s) {
            if (m == 10) {
                applyComplexHarmStretch(fftWorkspaceL.data(), nBins, a, s);
                applyComplexHarmStretch(fftWorkspaceR.data(), nBins, a, s);
            }
            else if (m == 16) {
                applyHarmShift(fftWorkspaceL.data(), nBins, a, s);
                applyHarmShift(fftWorkspaceR.data(), nBins, a, s);
            }
            else if (m == 18) {
                applyComplexSpecMirror(fftWorkspaceL.data(), nBins, a, s);
                applyComplexSpecMirror(fftWorkspaceR.data(), nBins, a, s);
            }
        };
        applyComplexModes(mA, aA, sA);
        applyComplexModes(mB, aB, sB);
        applyComplexModes(mC, aC, sC);

        // ★ Phase 4: DC (k=0: [0,1]) と Nyquist (k=fftSize/2: [fftSize, fftSize+1]) を厳密ゼロ化し素通り漏れを防止
        fftWorkspaceL[0] = 0.0f; fftWorkspaceL[1] = 0.0f;
        fftWorkspaceR[0] = 0.0f; fftWorkspaceR[1] = 0.0f;
        fftWorkspaceL[fftSize] = 0.0f; fftWorkspaceL[fftSize + 1] = 0.0f;
        fftWorkspaceR[fftSize] = 0.0f; fftWorkspaceR[fftSize + 1] = 0.0f;

        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceL.data());
        inverseFFT.performRealOnlyInverseTransform(fftWorkspaceR.data());

        for (size_t i = 0; i < fftSize; ++i)
        {
            const size_t wIdx = (size_t)((outWritePos + (int)i) & fifoMask);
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
            // ★ Mode 8: Random Amp (Vital-grade Bipolar & Energy-Normalized)
            //   1) 旧実装の t^2 マッピング逆転バグ（1kHz以下の45ビンが同一乱数を参照）を
            //      事前計算テーブル randBasePos (t^0.38) で解決し、低域の各倍音を独立に動かす。
            //   2) amt の符号（±）を活かした真のバイポーラ動作：
            //      amt > 0 と amt < 0 でスペクトルの山（ブースト）と谷（ノッチ）が完全反転。
            //   3) エネルギー正規化係数 norm = 1 / sqrt(1 + 1.8 * a^2) で音量暴れを防止。
            // ------------------------------------------------------------
            const float a = juce::jlimit(-1.0f, 1.0f, amt);
            const float absA = std::abs(a);
            if (absA < 0.001f) return;

            const float off = (shift * 0.5f + 0.5f) * (float)(kRandTable - 1);
            const float norm = 1.0f / std::sqrt(1.0f + 1.8f * absA * absA);
            const float* basePosTbl = (nB == nBins) ? randBasePos.data() : randBasePosDisp.data();
            constexpr int randMask = kRandTable - 1;

            for (size_t k = 1; k < nB; ++k)
            {
                const float pos = basePosTbl[k] + off;
                const int   posInt = (int)pos;
                const float f  = pos - (float)posInt;
                const int   i0 = posInt & randMask;
                const float r  = randTable[(size_t)i0] * (1.0f - f) + randTable[(size_t)i0 + 1] * f;

                float g = 1.0f + a * (r * 2.0f - 1.0f);
                g = (g * g) * norm;
                mag[k] *= g;
            }
        }
        else if (mode == 9)
        {
            // ------------------------------------------------------------
            // ★ Mode 9: Vocode (A-I-U-E-O Formant Filter - Vital/Serum Talking Vowel)
            //   amt > 0: 明瞭なリード/ボコーダー母音 (Vocal Scale = 1.0x)
            //   amt < 0: 野太いスロート/グロウル母音 (Deep Growl: Formant 0.72x & High-Q)
            // ------------------------------------------------------------
            const float a = std::abs(amt);
            if (a < 0.001f) return;

            float s = shift;
            int seq[5];
            if (s >= 0.0f) { seq[0] = 0; seq[1] = 1; seq[2] = 2; seq[3] = 3; seq[4] = 4; }
            else           { seq[0] = 0; seq[1] = 3; seq[2] = 1; seq[3] = 4; seq[4] = 2; s = -s; }

            const float pos = juce::jlimit(0.0f, 3.9999f, s * 4.0f);
            const int i0 = (int)pos;
            const int i1 = i0 + 1;
            const float frac = pos - (float)i0;

            static constexpr float fmtsHz[5][3] = {
                {  730.0f, 1090.0f, 2440.0f }, // A
                {  270.0f, 2290.0f, 3010.0f }, // I
                {  300.0f,  870.0f, 2240.0f }, // U
                {  530.0f, 1840.0f, 2480.0f }, // E
                {  510.0f,  800.0f, 2410.0f }  // O
            };
            static constexpr float fmtWeights[3] = { 1.00f, 0.95f, 0.55f };

            const float sr = (currentSampleRate > 1000.0f) ? currentSampleRate : 44100.0f;
            const float binPerHz = (float)(nB * 2) / sr;

            const float vocalScale = (amt >= 0.0f) ? 1.0f : (1.0f - 0.28f * a);
            const float bwScale    = (amt >= 0.0f) ? 1.0f : (1.0f - 0.25f * a);

            float targetBin[3], invWidth2[3];
            for (int j = 0; j < 3; ++j)
            {
                const float fHz = (fmtsHz[seq[i0]][j] * (1.0f - frac) + fmtsHz[seq[i1]][j] * frac) * vocalScale;
                targetBin[j] = fHz * binPerHz;
                const float widthHz = (38.0f + fHz * 0.045f) * bwScale;
                const float widthBin = std::max(1.5f, widthHz * binPerHz);
                invWidth2[j] = 1.0f / (widthBin * widthBin);
            }

            const float subShelfBin = std::max(1.5f, 110.0f * binPerHz);
            const float invSubShelf2 = 1.0f / (subShelfBin * subShelfBin);
            const float subWeight = (amt >= 0.0f) ? 0.20f : 0.30f;

            for (size_t k = 1; k < nB; ++k)
            {
                const float fk = (float)k;
                const float subX2 = (fk * fk) * invSubShelf2;
                float env = 0.005f + (subX2 < 12.0f ? (subWeight / (1.0f + subX2)) : 0.0f);

                for (int j = 0; j < 3; ++j)
                {
                    const float dist = fk - targetBin[j];
                    const float x2 = (dist * dist) * invWidth2[j];
                    if (x2 < 16.0f)
                        env += (fmtWeights[j] / (1.0f + x2 + 0.5f * x2 * x2));
                }

                const float targetGain = env * 4.5f;
                mag[k] *= (1.0f - a) + targetGain * a;
            }
        }
        else if (mode == 10)
        {
            // ★ Mode 10: Harm Stretch は複素スペクトル直接転送 (applyComplexHarmStretch) で完全処理
        }
        else if (mode == 11)
        {
            // ------------------------------------------------------------
            // ★ Mode 11: Spec Cut: 対数周波数軸ローパス (amt > 0) / ハイパス (amt < 0)
            //   マイナス側の *= 0.08f バグによる死にパラメータ化を解消し、エルミート多項式で高速化
            // ------------------------------------------------------------
            const float absAmt = juce::jlimit(0.0f, 1.0f, std::abs(amt));
            if (absAmt < 0.001f) return;

            const bool isHighCut = (amt > 0.0f);
            float cutBin = 1.0f;

            if (ch == 2)
            {
                const float minB = 1.0f;
                const float maxB = (float)nB * 0.96f;
                const float maxLowCutB = (float)nB * 0.45f;
                cutBin = isHighCut ? (maxB * std::pow(minB / maxB, absAmt))
                                   : (minB * std::pow(maxLowCutB / minB, absAmt));
            }
            else
            {
                const float sr = (currentSampleRate > 1000.0f) ? currentSampleRate : 44100.0f;
                const float minHz = 20.0f;
                const float maxHz = sr * 0.48f;
                const float maxLowCutHz = juce::jmin(8000.0f, sr * 0.35f);
                const float cutHz = isHighCut ? (maxHz * std::pow(minHz / maxHz, absAmt))
                                              : (minHz * std::pow(maxLowCutHz / minHz, absAmt));
                cutBin = cutHz * ((float)(nB * 2) / sr);
            }

            const float reso = (shift > 0.0f) ? (shift * 4.0f) : 0.0f;
            const float slopeScale = (shift < 0.0f) ? (1.0f - shift * 2.5f) : 1.0f;
            const float rW = std::max(1.5f, cutBin * 0.15f * slopeScale);
            const float invRW = 1.0f / rW;
            const float invRW2 = 0.5f * invRW;

            for (size_t k = 1; k < nB; ++k)
            {
                const float dist = isHighCut ? ((float)k - cutBin) : (cutBin - (float)k);
                if (dist > 0.0f)
                {
                    if (dist >= rW)
                    {
                        mag[k] = 0.0f;
                    }
                    else
                    {
                        const float u = dist * invRW;
                        mag[k] *= (1.0f - u * u * (3.0f - 2.0f * u));
                    }
                }
                else if (reso > 0.0f)
                {
                    const float ad = -dist;
                    if (ad < rW * 2.0f)
                        mag[k] *= (1.0f + (1.0f - ad * invRW2) * reso);
                }
            }
        }
        else if (mode == 12)
        {
            // ------------------------------------------------------------
            // ★ Mode 12: Form Scale: スペクトル包絡の伸縮とフォルマントQ制御
            //   ・増幅上限を 4.0 (+12dB) に抑え、時間平滑 (smooth = 0.65) とフロア保護でフレーム間のチリチリノイズを完全防止
            //   ・減衰下限を 0.05 (-26dB) にすることで元のフォルマントの居座りを解消
            // ------------------------------------------------------------
            const float scale = std::exp2(amt);
            const float shiftNorm = (-shift + 1.0f) * 0.5f;
            const int rad = juce::jlimit(2, (int)nB / 8,
                              (int)((float)nB * (0.010f + shiftNorm * 0.045f)));

            prefix[0] = 0.0f;
            for (size_t k = 0; k < nB; ++k) prefix[k + 1] = prefix[k] + mag[k];

            const float meanMag = prefix[nB] * invNB;
            const float floorEnv = juce::jmax(1.0e-7f, meanMag * 0.025f);

            auto envAt = [&](int c)
            {
                const int lo = juce::jlimit(0, (int)nB - 1, c - rad);
                const int hi = juce::jlimit(0, (int)nB - 1, c + rad);
                return (prefix[(size_t)hi + 1] - prefix[(size_t)lo]) / (float)(hi - lo + 1);
            };

            for (size_t k = 1; k < nB; ++k) tMag[k] = envAt((int)k);

            const float invScale = 1.0f / scale;
            const bool  useSmoothing = (ch == 0 || ch == 1);
            constexpr float smooth = 0.65f;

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
                float g = juce::jlimit(0.05f, 4.0f, juce::jmax(newEnv, floorEnv * 0.05f) / oldEnv);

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
            // ★ Mode 13: Spec Blur
            //   ・STFT側 (ch == 0, 1): サイドローブの谷間ビンを過大ブーストしてチリチリ音が出ないよう、
            //     純粋な時間方向ホールド + 緩やかな上限保護で滑らかにフリーズ/パッド化。
            //   ・GUI表示側 (ch == 2): 単一サイクル上で定Q周波数ブラーを計算し、ノブ操作を波形表示へ反映。
            // ------------------------------------------------------------
            const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
            if (a < 0.001f) return;

            if (ch == 0 || ch == 1)
            {
                const float decay = 0.55f + a * 0.445f; // 0.55 .. 0.995
                auto& held = blurHeld[(size_t)ch];

                for (size_t k = 1; k < nB; ++k)
                {
                    const float t = (float)k * invNB;
                    const float w = a * juce::jlimit(0.0f, 1.0f, 1.0f + shift * (2.0f * t - 1.0f));

                    float h = held[k] * decay;
                    if (mag[k] > h) h = mag[k];
                    held[k] = h;

                    // 現在のビン振幅が極小（サイドローブの谷）のときに最大16倍ブーストされてチリチリ鳴るのを防ぐ上限保護
                    const float safeH = juce::jmin(h, mag[k] * 4.0f);
                    mag[k] = mag[k] * (1.0f - w) + safeH * w;
                }
            }
            else
            {
                // 表示用 (ch == 2): 単一サイクル倍音列に対する定Q移動平均ブラー
                prefix[0] = 0.0f;
                for (size_t k = 0; k < nB; ++k) prefix[k + 1] = prefix[k] + mag[k];

                const float maxRadScale = 0.02f + a * 0.12f;
                for (size_t k = 1; k < nB; ++k)
                {
                    const int rad = juce::jlimit(1, (int)nB / 6, (int)((float)k * maxRadScale + 1.0f));
                    const int lo = juce::jlimit(1, (int)nB - 1, (int)k - rad);
                    const int hi = juce::jlimit(1, (int)nB - 1, (int)k + rad);
                    tMag[k] = (prefix[(size_t)hi + 1] - prefix[(size_t)lo]) / (float)(hi - lo + 1);
                }
                for (size_t k = 1; k < nB; ++k)
                {
                    const float t = (float)k * invNB;
                    const float w = a * juce::jlimit(0.0f, 1.0f, 1.0f + shift * (2.0f * t - 1.0f));
                    mag[k] = mag[k] * (1.0f - w) + tMag[k] * w;
                }
            }
        }
        else if (mode == 17)
        {
            // ------------------------------------------------------------
            // ★ Mode 17: Spec Gate: 双方向スペクトル・ダイナミクス
            //   amt > 0 (Spectral Gate): 弱い倍音を消して純粋な主要倍音のみ残す
            //   amt < 0 (Spectral Comp / Inverse Gate): 強い倍音を抑えて微細倍音を引き出す
            // ------------------------------------------------------------
            const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
            if (a < 0.001f) return;

            float peak = 1.0e-9f;
            for (size_t k = 1; k < nB; ++k) peak = juce::jmax(peak, mag[k]);

            const float knee = 0.06f + (shift + 1.0f) * 0.5f * 0.94f;

            if (amt > 0.0f)
            {
                const float thr = peak * a * a * 0.60f;
                const float lo  = thr * (1.0f - knee);
                const float inv = 1.0f / juce::jmax(1.0e-9f, thr - lo);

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
            else
            {
                const float thr = peak * (1.0f - a * 0.82f);
                const float lo  = thr * (1.0f - knee * 0.5f);
                const float inv = 1.0f / juce::jmax(1.0e-9f, thr - lo);
                const float noiseFloor = peak * 0.002f;
                const float makeup = 1.0f + a * 2.5f;
                const float maxDuck = 1.0f - a * 0.85f;

                for (size_t k = 1; k < nB; ++k)
                {
                    const float m = mag[k];
                    if (m <= noiseFloor) continue;

                    float over;
                    if (m <= lo)       over = 0.0f;
                    else if (m >= thr) over = 1.0f;
                    else { const float u = (m - lo) * inv; over = u * u * (3.0f - 2.0f * u); }

                    const float gg = makeup * (1.0f - over * (1.0f - maxDuck / makeup));
                    mag[k] *= gg;
                }
            }
        }
        else if (mode == 18)
        {
            // ★ Mode 18: Spec Mirror は複素スペクトル直接転送 (applyComplexSpecMirror) で完全処理
        }
    }

    // ==========================================================================
    // ★ Mode 16: Harm Shift（偶数ビン量子化により 50% 重なり STFT での位相反転・ザラつきを完全防止）
    // ==========================================================================
    void applyHarmShift(float* ws, size_t nB, float amt, float shift)
    {
        int d = juce::roundToInt(juce::jlimit(-1.0f, 1.0f, amt) * (float)nB * 0.06f);
        d &= ~1; // ★ hop = fftSize/2 の STFT でフレーム間位相回転 pi*d を 2*pi の整数倍に揃え、ザラつきを根絶
        if (d == 0) return;

        const int top = (int)nB;
        const float uShift = juce::jlimit(0.0f, 1.0f, (shift + 1.0f) * 0.5f);
        const int pivot = juce::jlimit(1, top / 4, 1 + (int)(uShift * uShift * (float)nB * 0.12f));

        if (d > 0)
        {
            for (int k = top - 1; k >= pivot; --k)
            {
                const int src = k - d;
                if (src >= pivot) { ws[k * 2] = ws[src * 2]; ws[k * 2 + 1] = ws[src * 2 + 1]; }
                else              { ws[k * 2] = 0.0f;        ws[k * 2 + 1] = 0.0f; }
            }
        }
        else
        {
            const int ad = -d;
            for (int k = pivot; k < top; ++k)
            {
                const int src = k + ad;
                if (src < top) { ws[k * 2] = ws[src * 2]; ws[k * 2 + 1] = ws[src * 2 + 1]; }
                else           { ws[k * 2] = 0.0f;        ws[k * 2 + 1] = 0.0f; }
            }
        }
    }

    // ★ Mode 10: 複素スペクトル直接転送による Harmonic Stretch
    //   ・k0 と k0+1 のうち出力ビン k と同じ偶奇（移動距離 k - dom が必ず偶数）のビンの位相を優先採用することで、
    //     50% オーバーラップ STFT におけるフレーム間位相反転（ジリジリ・ザラつきノイズ）を根絶！
    //   ・amt > 0: 有理分散関数により毎ビンの std::pow を完全ゼロ化
    //   ・amt < 0: 低域ピボットにより 5.5kHz 以下消失バグを解消
    void applyComplexHarmStretch(float* ws, size_t nB, float amt, float shift)
    {
        const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
        if (a < 0.001f) return;

        for (size_t i = 0; i < nB * 2; ++i) tempWS[i] = 0.0f;
        const float top = (float)(nB - 1);
        const float uShift = juce::jlimit(0.0f, 1.0f, (shift + 1.0f) * 0.5f);

        for (size_t k = 1; k < nB; ++k)
        {
            const float re = ws[k * 2], im = ws[k * 2 + 1];
            tempMag[k] = std::sqrt(re * re + im * im);
        }

        auto transferEvenPhase = [&](size_t k, float src) noexcept
        {
            if (src < 1.0f || src >= top) return;
            const int k0 = (int)src;
            const int k1 = k0 + 1;
            const float f = src - (float)k0;
            const float mag0 = tempMag[(size_t)k0];
            const float mag1 = tempMag[(size_t)k1];
            const float interpMag = mag0 * (1.0f - f) + mag1 * f;

            // k0 と k1 は連続する2整数なので、必ず片方は出力ビン k と同じ偶奇（移動距離が偶数＝STFT位相回転差 0 mod 2pi）を持つ
            const int evenDom = ((((int)k ^ k0) & 1) == 0) ? k0 : k1;
            const int oddDom  = (evenDom == k0) ? k1 : k0;
            const float evenMag = (evenDom == k0) ? mag0 : mag1;
            const float oddMag  = (evenDom == k0) ? mag1 : mag0;

            // 同パリティ側に有効な振幅があればそちらの位相を使い、フレーム間位相反転ノイズを完全防止
            const int dom = (evenMag >= oddMag * 0.2f && evenMag > 1.0e-7f) ? evenDom : oddDom;
            const float domMag = (dom == k0) ? mag0 : mag1;
            if (domMag > 1.0e-7f)
            {
                const float sc = interpMag / domMag;
                tempWS[k * 2]     = ws[dom * 2]     * sc;
                tempWS[k * 2 + 1] = ws[dom * 2 + 1] * sc;
            }
        };

        if (amt < 0.0f)
        {
            const float str = std::exp2(juce::jlimit(-1.0f, 0.0f, amt)); // 0.5 .. 1.0
            const float pivot = 1.0f + uShift * uShift * (float)nB * 0.08f;
            const float inv = 1.0f / str;

            for (size_t k = 1; k < nB; ++k)
            {
                const float fk = (float)k;
                const float src = (fk <= pivot) ? fk : (pivot + (fk - pivot) * inv);
                transferEvenPhase(k, src);
            }
        }
        else
        {
            const float S = a * (1.0f + 3.0f * a); // 0 .. 4.0
            const float kc = (0.008f + 0.18f * uShift * uShift) * (float)nB;
            const float onePlusS = 1.0f + S;

            for (size_t k = 1; k < nB; ++k)
            {
                const float d = (float)k - 1.0f;
                const float src = 1.0f + (d * (d + kc)) / (d * onePlusS + kc);
                transferEvenPhase(k, src);
            }
        }

        for (size_t k = 1; k < nB; ++k)
        {
            ws[k * 2]     = ws[k * 2]     * (1.0f - a) + tempWS[k * 2]     * a;
            ws[k * 2 + 1] = ws[k * 2 + 1] * (1.0f - a) + tempWS[k * 2 + 1] * a;
        }
    }

    // ★ Mode 18: 複素スペクトル直接転送による Spec Mirror
    //   ・整数ピボット P による鏡面反射距離 2*(k - P) は常に偶数ビン（STFTフレーム間位相反転ゼロ）
    //   ・2つの異なるビンの複素数を直接足し算することによる位相干渉を排除し、振幅補間＋偶数距離ビンの位相保持に統一
    void applyComplexSpecMirror(float* ws, size_t nB, float amt, float shift)
    {
        const float a = juce::jlimit(0.0f, 1.0f, std::abs(amt));
        if (a < 0.001f) return;

        for (size_t i = 0; i < nB * 2; ++i) tempWS[i] = 0.0f;
        for (size_t k = 1; k < nB; ++k)
        {
            const float re = ws[k * 2], im = ws[k * 2 + 1];
            tempMag[k] = std::sqrt(re * re + im * im);
        }

        const int maxB = (int)nB - 1;
        const float pivotF = juce::jlimit(2.0f, (float)(maxB / 2),
                               (0.02f + (shift + 1.0f) * 0.5f * 0.18f) * (float)nB);
        const int p0 = (int)pivotF;
        const int p1 = juce::jmin(maxB / 2, p0 + 1);
        const float pf = pivotF - (float)p0;

        auto reflectKaleidoscope = [&](int k, int P) noexcept -> int
        {
            const int span = juce::jmax(1, P - 1);
            int d = k - P;
            const int period = 2 * span;
            d = d % period;
            if (d < 0) d += period;
            const int offset = (d <= span) ? d : (period - d);
            return juce::jlimit(1, maxB, P - offset);
        };

        if (amt > 0.0f)
        {
            for (int k = 1; k <= maxB; ++k)
            {
                if (k <= p0)
                {
                    tempWS[k * 2]     = ws[k * 2];
                    tempWS[k * 2 + 1] = ws[k * 2 + 1];
                }
                else
                {
                    const int src0 = reflectKaleidoscope(k, p0);
                    const int src1 = reflectKaleidoscope(k, p1);
                    const float mag0 = tempMag[(size_t)src0];
                    const float mag1 = tempMag[(size_t)src1];
                    const float atten = 1.0f / (1.0f + (float)(k - p0) / (float)juce::jmax(4, p0 * 2));
                    const float interpMag = (mag0 * (1.0f - pf) + mag1 * pf) * atten;
                    const int dom = (pf < 0.5f) ? src0 : src1;
                    const float domMag = (dom == src0) ? mag0 : mag1;
                    if (domMag > 1.0e-7f)
                    {
                        const float sc = interpMag / domMag;
                        tempWS[k * 2]     = ws[dom * 2]     * sc;
                        tempWS[k * 2 + 1] = ws[dom * 2 + 1] * sc;
                    }
                }
            }
        }
        else
        {
            for (int k = 1; k <= maxB; ++k)
            {
                const int src0 = 2 * p0 - k;
                const int src1 = 2 * p1 - k;
                const float mag0 = (src0 >= 1 && src0 <= maxB) ? tempMag[(size_t)src0] : 0.0f;
                const float mag1 = (src1 >= 1 && src1 <= maxB) ? tempMag[(size_t)src1] : 0.0f;
                const float interpMag = mag0 * (1.0f - pf) + mag1 * pf;
                const int dom = (pf < 0.5f) ? src0 : src1;
                const float domMag = (dom == src0) ? mag0 : mag1;
                if (dom >= 1 && dom <= maxB && domMag > 1.0e-7f)
                {
                    const float sc = interpMag / domMag;
                    tempWS[k * 2]     = ws[dom * 2]     * sc;
                    tempWS[k * 2 + 1] = ws[dom * 2 + 1] * sc;
                }
            }
        }

        for (size_t k = 1; k < nB; ++k)
        {
            ws[k * 2]     = ws[k * 2]     * (1.0f - a) + tempWS[k * 2]     * a;
            ws[k * 2 + 1] = ws[k * 2 + 1] * (1.0f - a) + tempWS[k * 2 + 1] * a;
        }
    }
};
