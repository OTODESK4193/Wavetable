#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <numbers>
#include <algorithm>

class LadderFilter
{
public:
    LadderFilter() = default;

    void prepare(double sampleRate)
    {
        currentSampleRate = std::max(1.0, sampleRate);
        // 10msの時定数で正確にスムージングするための係数を計算（SampleRate非依存）
        driftAlpha = 1.0f - std::exp(-1.0f / (0.01f * (float)currentSampleRate));
        reset();
    }

    void reset()
    {
        s1 = s2 = s3 = s4 = 0.0f;
        driftState = 20000.0f;
    }

    void setParameters(float cutoffHz, float resonance)
    {
        if (cutoffHz >= 19900.0f) {
            isBypassed = true;
            return;
        }
        isBypassed = false;

        // サンプルレートに依存しない滑らかな追従
        driftState += driftAlpha * (cutoffHz - driftState);
        float actualCutoff = driftState;

        float wc = 2.0f * std::numbers::pi_v<float> *actualCutoff / (float)currentSampleRate;
        wc = std::clamp(wc, 0.0f, std::numbers::pi_v<float> *0.99f);
        g = std::tan(wc * 0.5f);

        k = 4.0f * std::clamp(resonance, 0.0f, 0.98f);
        bassComp = 1.0f + (k * 0.75f);

        // ★ Ver2.5 CPU: 毎サンプル計算し直していた係数をここへ移動する。
        //   g / k はサンプル間で変わらないので、まったく同じ式をここで一度だけ
        //   評価すればよい（値はビット単位で従来と同一）。
        //   毎サンプルの除算が 10 回 -> 8 回に減り、3 乗・4 乗の乗算も消える。
        G  = g / (1.0f + g);
        G2 = G * G;
        G3 = G2 * G;
        G4 = G3 * G;
        D  = 1.0f / (1.0f + k * G * G * G * G);
    }

    inline float processSample(float input)
    {
        if (isBypassed) return input;

        float x = input * bassComp;

        float S1 = s1 / (1.0f + g);
        float S2 = s2 / (1.0f + g);
        float S3 = s3 / (1.0f + g);
        float S4 = s4 / (1.0f + g);

        float S = G3 * S1 + G2 * S2 + G * S3 + S4;

        float y4 = (G4 * x + S) * D;
        // ★ Ver2.5: ここは元の std::tanh のまま（承認範囲は ADAA のみ）。
        //   SineShaper::fastTanh に置き換えると -145dB 程度の差が出るため、
        //   フィルターは従来どおりビット一致を維持する。
        float u = x - k * std::tanh(y4);

        float v1 = (g * u + s1) / (1.0f + g);
        float v2 = (g * v1 + s2) / (1.0f + g);
        float v3 = (g * v2 + s3) / (1.0f + g);
        float v4 = (g * v3 + s4) / (1.0f + g);

        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        s3 = 2.0f * v3 - s3;
        s4 = 2.0f * v4 - s4;

        return v4;
    }

private:
    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;
    float driftState = 20000.0f, driftAlpha = 0.1f;
    float g = 0.0f, k = 0.0f, bassComp = 1.0f;
    // ★ Ver2.5: setParameters() で 1 回だけ求める係数（元は毎サンプル計算していた）
    float G = 0.0f, G2 = 0.0f, G3 = 0.0f, G4 = 0.0f, D = 1.0f;
    double currentSampleRate = 44100.0;
    bool isBypassed = false;
};