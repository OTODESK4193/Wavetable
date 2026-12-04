// ==========================================
// File: Panels.cpp
// ==========================================
#include "Panels.h"
#include <cmath>

using namespace WTUI;

namespace
{
    // ★ Ver2.2b: Sync の拍。内部値（= Lfo::beatsPerCycleFor の引数）はプリセット互換のため
    //   従来の 0..8 を据え置き、超低速側の 2/1・4/1・8/1・16/1 を 9..12 として追加した。
    //   表示は「遅い → 速い」の音楽的な順に並べ替える（addOrderedCombo が値と順序を分離する）。
    const juce::StringArray kBeatNames { "16/1", "8/1", "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                         "1/4T", "1/8T", "1/16T" };
    const juce::Array<int>  kBeatValues {  12,     11,    10,    9,     0,     1,     2,     3,     4,      5,
                                            6,      7,     8 };
    const juce::StringArray kTrigs  { "Free", "Retrig", "OneShot" };
    const juce::StringArray kLfoWav { "Sine", "Saw", "Pulse", "Random", "Triangle" };
    const juce::StringArray kFmWav  { "Sine", "Saw", "Pulse", "Triangle" };

    // ★ Ver2.3: ROUTING 表の並び（＝実際の信号順）。ID は APVTS の "rt_<id>_osc/sub"。
    const char* kRouteIds[8]   = { "dst",  "flt",  "ott", "sth",    "cho",    "dly",   "rev",    "amp" };
    const char* kRouteNames[8] = { "DIST", "FILT", "OTT", "SOOTHE", "CHORUS", "DELAY", "REVERB", "AMP" };

    // ★ FX カードの列位置 (横幅2/3化レイアウト)
    constexpr int kFxColOn  = 104;
    constexpr int kFxCol2   = 104;
    constexpr int kFxKnobX  = 200; // ノブの開始 x
    constexpr int kFxVisX   = 788; // ビジュアル表示の左端 (横幅 2/3 カード + 1/3 ビジュアル)
    constexpr int kRouteX      = 648; // 表の左端
    constexpr int kRouteLabelW = 42;  // "OSC" / "SUB" の行見出し幅
    constexpr int kRoutePitch  = 61;  // 1 列の幅
    constexpr int kRouteW      = kRouteLabelW + 8 * kRoutePitch; // = 480
    const juce::StringArray kSubWav { "Sine", "Triangle", "Pulse", "Saw" };
    // ★ Ver2.0: 6=Vowel / 7=Comb+ / 8=Phaser を追加（0..5 は BassSynth と同じ並び＝プリセット互換）
    // ★ Ver2.6: 9=Diode Acid / 10=Sample & Hold / 11=Drive SVF を追加（既存 0..8 は完全不変）
    const juce::StringArray kFltTyp { "LPF", "HPF", "BPF", "Notch", "Comb", "Analog LPF", "Vowel", "Comb+", "Phaser", "Diode Acid", "Sample & Hold", "Drive SVF" };
    // ★ Ver2.0: 効果の薄かったモードを同じ番号のまま実効性のあるものへ差し替え
    //   5  Flip    -> Fold          (本物のウェーブフォルダ)
    //   7  Remap   -> Saturate      (Amount ブレンドを修正。実体は飽和)
    //   8  Smear   -> Random Amp    (Vital 系)
    //   10 Stretch -> Harm Stretch  (伸縮レンジを ±10% から 0.5-2.0 倍へ)
    //   12 Shepard -> Form Scale    (Vital 系)
    //   13 Comb    -> Spec Blur     (振幅の時間方向ホールド)
    // ★ Ver2.2: 14 以降を末尾に追加（既存プリセットの番号は不変）
    //   14 Odd/Even    位相領域。偶数 / 奇数倍音のバランス（FFT 不要）
    //   15 Ring Lock   位相領域。音程に同期したリングモジュレーション（FFT 不要）
    //   16 Harm Shift  スペクトル。倍音を非整数へ平行移動
    //   17 Spec Gate   スペクトル。大きい倍音だけ残す
    //   18 Spec Mirror スペクトル。ピボットで折り返す
    const juce::StringArray kMorph  { "None", "Bend (+/-)", "PWM", "Sync", "Mirror", "Fold", "Quantize",
                                      "Saturate", "Random Amp", "Vocode", "Harm Stretch", "Spec Cut",
                                      "Form Scale", "Spec Blur",
                                      "Odd/Even", "Ring Lock", "Harm Shift", "Spec Gate", "Spec Mirror" };
}

// ==========================================================================
// MainPanel
// ==========================================================================
MainPanel::MainPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    auto osc    = [] { return WTColors::accentOsc; };
    auto env    = [] { return WTColors::accentEnv; };
    auto master = [] { return WTColors::accentMaster; };

    addToggle(oscOn, "osc_on", osc);

    addKnob(levelK,  levelL,  "LEVEL",   "osc_level",       osc);
    addKnob(posK,    posL,    "POS",     "osc_pos",         osc);
    addKnob(pitchK,  pitchL,  "PITCH",   "osc_pitch",       osc);
    addKnob(pDecayK, pDecayL, "P.DECAY", "osc_pdecay_amt",  osc);
    addKnob(pTimeK,  pTimeL,  "P.TIME",  "osc_pdecay_time", osc);
    addKnob(driftK,  driftL,  "DRIFT",   "osc_drift",       osc);
    addKnob(uniK,    uniL,    "UNISON",  "osc_uni",         osc);
    addKnob(detuneK, detuneL, "DETUNE",  "osc_detune",      osc);
    addKnob(widthK,  widthL,  "WIDTH",   "osc_width",       osc);
    addKnob(fmAmtK,  fmAmtL,  "FM AMT",  "osc_fm",          osc);
    addKnob(fmRatioK, fmRatioL, "FM RATIO", "osc_fm_ratio", osc); // ★ Ver2.2f: CONFIG から移設
    addCombo(fmWaveC, fmWaveL, "FM MOD", kFmWav, "osc_fm_wave");
    // ★ Ver2.0: SPECTRA8 ExcitationEngine のデチューン分散モード
    addCombo(detModeC, detModeL, "DET MODE",
             { "Classic", "Linear", "Exp", "Drift", "Chorus" }, "osc_detune_mode");

    const char* mIds[3][3] = {
        { "osc_morph_a_mode", "osc_morph_a_amt", "osc_morph_a_shift" },
        { "osc_morph_b_mode", "osc_morph_b_amt", "osc_morph_b_shift" },
        { "osc_morph_c_mode", "osc_morph_c_amt", "osc_morph_c_shift" }
    };
    const char* mNames[3] = { "MORPH A", "MORPH B", "MORPH C" };
    for (int i = 0; i < 3; ++i)
    {
        addCombo(morphModeC[(size_t)i], morphModeL[(size_t)i], mNames[i], kMorph, mIds[i][0]);
        addKnob(morphAmtK[(size_t)i],   morphAmtL[(size_t)i],   "AMT",   mIds[i][1], osc);
        addKnob(morphShiftK[(size_t)i], morphShiftL[(size_t)i], "SHIFT", mIds[i][2], osc);
    }

    addToggle(subOn, "sub_on", env);
    // ★ Ver2.0: ON でサブがフィルター / COLOR / OTT / Soothe / FX をすべて迂回する
    // ★ Ver2.3: ROUTING 表。エフェクトの ON/OFF はここには置かない
    //   （FX / DYN タブのカード側だけで操作する）。
    {
        auto rtCol = [] { return WTColors::accentMaster; };
        for (int i = 0; i < kNumRoutes; ++i)
            addRoutePair(routes[(size_t)i], kRouteIds[i], rtCol);
    }
    addCombo(subWaveC, subWaveL, "WAVE", kSubWav, "sub_wave");
    addKnob(subVolK,   subVolL,   "LEVEL", "sub_vol",   env);
    addKnob(subPitchK, subPitchL, "PITCH", "sub_pitch", env);

    // ★ Ver2.0: DISTORTION / AMP ENVELOPE を FILTER タブから移設
    auto fxCol = [] { return WTColors::accentFx; };
    addKnob(driveK,  driveL,  "DRIVE",  "dist_drive", fxCol);
    addKnob(shaperK, shaperL, "SHAPER", "shp_amt",    fxCol);
    addKnob(rateK,   rateL,   "RATE",   "shp_rate",   fxCol);
    addKnob(bitK,    bitL,    "BITS",   "shp_bit",    fxCol);

    addKnob(ampAK, ampAL, "A", "a_atk", env);
    addKnob(ampDK, ampDL, "D", "a_dec", env);
    addKnob(ampSK, ampSL, "S", "a_sus", env);
    addKnob(ampRK, ampRL, "R", "a_rel", env);

    addKnob(gainK,    gainL,    "GAIN",     "m_gain",     master);
    addKnob(mPitchK,  mPitchL,  "M.PITCH",  "m_pitch",    master);
    addKnob(vibK,     vibL,     "VIB",      "m_vib",      master);
    addKnob(polyK,    polyL,    "POLY",     "max_voices", master);
    addKnob(velSensK, velSensL, "VEL.SENS", "m_velsens",  master);
    addKnob(glideK,   glideL,   "GLIDE",    "m_glide",    master);
    addKnob(ceilK,    ceilL,    "CEILING",  "limit_ceil", master);
    addToggle(legatoOn, "m_legato", master);
    addToggle(limitOn,  "limit_on", master);

    // ★ Ver2.3: エフェクトの ON / OFF は FX / DYN タブのカードだけで操作する。
    //   MAIN に置くのは「どのバスへ掛けるか」の ROUTING 表のみ。
    juce::ignoreUnused(fxCol);
}

namespace
{
    // ★ Ver2.0: MAIN は 4 行編成。行ピッチ 110px（見出し 20px + セル 81px + 余白 9px）
    constexpr int kMainHeadY[4] = { 6, 116, 226, 336 };
    constexpr int kMainRowY[4]  = { 26, 136, 246, 356 };
}

void MainPanel::paint(juce::Graphics& g)
{
    // ★ Ver2.2f: FM RATIO を FM AMT の右隣へ入れたぶん、見出し線を右へ伸ばす
    drawSection(g, "WAVETABLE",  20, kMainHeadY[0], 1020, WTColors::accentOsc);
    drawSection(g, "MORPH",      20, kMainHeadY[1], 940, WTColors::accentOsc);

    // ★ Ver2.3: DIST と AMP ENV を詰めて、右の ROUTING 表に余裕を持たせた。
    //   旧 "FX BYPASS (GLOBAL)" の見出しは ROUTING と重なっていたので削除。
    drawSection(g, "DISTORTION & SHAPER", 20, kMainHeadY[2], 300, WTColors::accentFx);
    drawSection(g, "AMP ENVELOPE",       334, kMainHeadY[2], 300, WTColors::accentEnv);

    // ★ Ver2.3: SUB は元の幅に戻し、4 行目の右は PERFORMANCE
    drawSection(g, "SUB OSC",     20, kMainHeadY[3], 320, WTColors::accentEnv);
    drawSection(g, "PERFORMANCE", 390, kMainHeadY[3], 770, WTColors::accentMaster);

    // ==================================================================
    // ★ Ver2.3: ROUTING 表（3 行目の右）
    //   列 = エフェクト（実際の信号順）／ 行 = OSC / SUB
    //   点灯しているバスにだけ、そのエフェクトが掛かる。
    //   エフェクト自体の ON / OFF は FX / DYN タブのカードにしか無い。
    // ==================================================================
    {
        const int hx = kRouteX, hy = kMainHeadY[2];
        drawSection(g, "ROUTING", hx, hy, kRouteW, WTColors::accentMaster);

        g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
        for (int i = 0; i < kNumRoutes; ++i)
        {
            const int cx = hx + kRouteLabelW + i * kRoutePitch;
            const bool anyOn = apvts.getRawParameterValue(juce::String("rt_") + kRouteIds[i] + "_osc")->load() > 0.5f
                            || apvts.getRawParameterValue(juce::String("rt_") + kRouteIds[i] + "_sub")->load() > 0.5f;
            g.setColour(anyOn ? WTColors::text : WTColors::textDim.withAlpha(0.55f));
            g.drawText(kRouteNames[i], cx, kMainRowY[2] + 2, kRoutePitch - 4, 12,
                       juce::Justification::centred, false);
        }

        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(WTColors::accentOsc);
        g.drawText("OSC", hx, kMainRowY[2] + 18, kRouteLabelW - 6, 22, juce::Justification::centredRight, false);
        g.setColour(WTColors::accentEnv);
        g.drawText("SUB", hx, kMainRowY[2] + 44, kRouteLabelW - 6, 22, juce::Justification::centredRight, false);
    }
}

void MainPanel::resized()
{
    // --- Row 1: WAVETABLE ---
    const int r1 = kMainRowY[0];
    oscOn.setBounds(20, r1 + 22, 62, 24);

    int x = 90;
    placeKnob(levelK,  levelL,  x, r1); x += kKnobW;
    placeKnob(posK,    posL,    x, r1); x += kKnobW;
    placeKnob(pitchK,  pitchL,  x, r1); x += kKnobW;
    placeKnob(pDecayK, pDecayL, x, r1); x += kKnobW;
    placeKnob(pTimeK,  pTimeL,  x, r1); x += kKnobW;
    placeKnob(driftK,  driftL,  x, r1); x += kKnobW;
    placeKnob(uniK,    uniL,    x, r1); x += kKnobW;
    placeKnob(detuneK, detuneL, x, r1); x += kKnobW;
    placeKnob(widthK,  widthL,  x, r1); x += kKnobW;
    placeKnob(fmAmtK,   fmAmtL,   x, r1); x += kKnobW;
    placeKnob(fmRatioK, fmRatioL, x, r1); x += kKnobW; // ★ Ver2.2f
    placeCombo(fmWaveL,  fmWaveC,  x, r1 - 4,  86);
    placeCombo(detModeL, detModeC, x, r1 + 38, 86);

    // --- Row 2: MORPH : [combo | AMT | SHIFT] × 3 ---
    const int r2 = kMainRowY[1];
    for (int i = 0; i < 3; ++i)
    {
        const int gx = 20 + i * 306;
        placeCombo(morphModeL[(size_t)i], morphModeC[(size_t)i], gx, r2 + 18, 128);
        placeKnob(morphAmtK[(size_t)i],   morphAmtL[(size_t)i],   gx + 140, r2);
        placeKnob(morphShiftK[(size_t)i], morphShiftL[(size_t)i], gx + 140 + kKnobW, r2);
    }

    // --- Row 3: DISTORTION / AMP ENVELOPE / ROUTING（★Ver2.3） ---
    const int r3 = kMainRowY[2];
    x = 20;
    placeKnob(driveK,  driveL,  x, r3); x += kKnobW;
    placeKnob(shaperK, shaperL, x, r3); x += kKnobW;
    placeKnob(rateK,   rateL,   x, r3); x += kKnobW;
    placeKnob(bitK,    bitL,    x, r3);

    x = 334;
    placeKnob(ampAK, ampAL, x, r3); x += kKnobW;
    placeKnob(ampDK, ampDL, x, r3); x += kKnobW;
    placeKnob(ampSK, ampSL, x, r3); x += kKnobW;
    placeKnob(ampRK, ampRL, x, r3);

    // ★ Ver2.3: ROUTING 表（列 = エフェクト / 行 = OSC・SUB）
    for (int i = 0; i < kNumRoutes; ++i)
        placeRoutePair(routes[(size_t)i],
                       kRouteX + kRouteLabelW + i * kRoutePitch, r3 + 18,
                       kRoutePitch - 6, 22, 4);

    // --- Row 4: SUB OSC / PERFORMANCE ---
    const int r4 = kMainRowY[3];
    subOn.setBounds(20, r4 + 22, 62, 24);
    placeCombo(subWaveL, subWaveC, 92, r4 + 18, 82);
    placeKnob(subVolK,   subVolL,   186, r4);
    placeKnob(subPitchK, subPitchL, 186 + kKnobW, r4);

    int px = 390;
    placeKnob(gainK,    gainL,    px, r4); px += kKnobW;
    placeKnob(mPitchK,  mPitchL,  px, r4); px += kKnobW;
    placeKnob(vibK,     vibL,     px, r4); px += kKnobW;
    placeKnob(polyK,    polyL,    px, r4); px += kKnobW;
    placeKnob(velSensK, velSensL, px, r4); px += kKnobW;
    placeKnob(glideK,   glideL,   px, r4); px += kKnobW;
    placeKnob(ceilK,    ceilL,    px, r4); px += kKnobW;

    legatoOn.setBounds(px + 6, r4 + 8,  88, 24);
    limitOn .setBounds(px + 6, r4 + 38, 88, 24);
}

void MainPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(posK, mn[1], mx[1], lv[1]);
    WTUI::applyModRing(fmAmtK, mn[2], mx[2], lv[2]);
    WTUI::applyModRing(fmRatioK, mn[26], mx[26], lv[26]); // ★ Ver2.2f: CONFIG から移設
    WTUI::applyModRing(morphAmtK[0], mn[3], mx[3], lv[3]);
    WTUI::applyModRing(morphShiftK[0], mn[4], mx[4], lv[4]);
    WTUI::applyModRing(morphAmtK[1], mn[5], mx[5], lv[5]);
    WTUI::applyModRing(morphShiftK[1], mn[6], mx[6], lv[6]);
    WTUI::applyModRing(morphAmtK[2], mn[7], mx[7], lv[7]);
    WTUI::applyModRing(morphShiftK[2], mn[8], mx[8], lv[8]);
    WTUI::applyModRing(gainK, mn[13], mx[13], lv[13]);
    WTUI::applyModRing(pitchK, mn[14], mx[14], lv[14]);
    WTUI::applyModRing(mPitchK, mn[23], mx[23], lv[23]);
    WTUI::applyModRing(pDecayK, mn[24], mx[24], lv[24]);
    WTUI::applyModRing(pTimeK, mn[25], mx[25], lv[25]);
    // ★ Ver2.0: FILTER タブから移設した DISTORTION 系
    WTUI::applyModRing(driveK,  mn[15], mx[15], lv[15]);
    WTUI::applyModRing(shaperK, mn[16], mx[16], lv[16]);
    WTUI::applyModRing(rateK,   mn[17], mx[17], lv[17]);
    WTUI::applyModRing(bitK,    mn[18], mx[18], lv[18]);
    // ★ Ver2.8: SUB Vol, OSC Detune, OSC Width
    WTUI::applyModRing(subVolK, mn[45], mx[45], lv[45]);
    WTUI::applyModRing(detuneK, mn[46], mx[46], lv[46]);
    WTUI::applyModRing(widthK,  mn[47], mx[47], lv[47]);
    // ★ V1.1.0B041: WT Level
    WTUI::applyModRing(levelK,  mn[51], mx[51], lv[51]);
}

// ==========================================================================
// FilterPanel
// ==========================================================================
FilterPanel::FilterPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    auto flt = [] { return WTColors::accentFilter; };
    auto env = [] { return WTColors::accentEnv; };

    // ★ Ver2.0: DISTORTION / AMP ENVELOPE は MAIN タブへ移設した
    addCombo(routingC, routingL, "ROUTING", { "Serial", "Parallel" }, "flt_routing");
    addKnob(fltMixK, fltMixL, "MIX (B)", "flt_mix", flt);
    addRoutePair(fltRoute, "flt", flt); // ★ Ver2.3

    const char* ids[2][12] = {
        { "flt_a_type", "flt_a_cutoff", "flt_a_res", "flt_a_env_amt", "f_a_atk", "f_a_dec", "f_a_sus", "f_a_rel",
          "flt_a_formant", "flt_a_combmix", "flt_a_slope", "flt_a_on" },
        { "flt_b_type", "flt_b_cutoff", "flt_b_res", "flt_b_env_amt", "f_b_atk", "f_b_dec", "f_b_sus", "f_b_rel",
          "flt_b_formant", "flt_b_combmix", "flt_b_slope", "flt_b_on" }
    };

    for (int i = 0; i < 2; ++i)
    {
        const size_t s = (size_t)i;
        addCombo(typeC[s], typeL[s], "TYPE", kFltTyp, ids[i][0]);
        addKnob(cutoffK[s], cutoffL[s], "CUTOFF", ids[i][1], flt);
        addKnob(resoK[s],   resoL[s],   "RESO",   ids[i][2], flt);
        addKnob(envAmtK[s], envAmtL[s], "ENV AMT", ids[i][3], flt);
        addKnob(atkK[s], atkL[s], "A", ids[i][4], env);
        addKnob(decK[s], decL[s], "D", ids[i][5], env);
        addKnob(susK[s], susL[s], "S", ids[i][6], env);
        addKnob(relK[s], relL[s], "R", ids[i][7], env);

        // ★ Ver2.0 追加ノブ
        addKnob(vowelK[s],   vowelL[s],   "VOWEL",    ids[i][8], flt);
        addKnob(combMixK[s], combMixL[s], "COMB MIX", ids[i][9], flt);

        slopeBtn[s] = std::make_unique<GlowToggle>("24dB");
        addToggle(*slopeBtn[s], ids[i][10], flt);

        onBtn[s] = std::make_unique<GlowToggle>("ON");
        addToggle(*onBtn[s], ids[i][11], flt);
    }

    updateControlStates();
}

void FilterPanel::paint(juce::Graphics& g)
{
    // ★ Ver2.0: DISTORTION / AMP ENVELOPE は MAIN タブへ移り、その分ゆったり配置できるようになった
    // ★ Ver2.2: ROUTING セクションを広げ、右側に信号経路の図を置く
    drawSection(g, "ROUTING",   20,   6, 540, WTColors::accentFilter);
    drawSection(g, "FILTER A",  20, 116, 940, WTColors::accentFilter);
    drawSection(g, "FILTER B",  20, 252, 940, WTColors::accentFilter);

    drawRoutingDiagram(g, { 296, 24, 264, 82 });

    g.setColour(WTColors::textDim.withAlpha(0.7f));
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText("VOWEL: Vowel only  |  COMB MIX / WET MIX: Comb+ & Phaser  |  24dB / 8-STG: SVF, Phaser, DriveSVF.",
               580, 30, 580, 14, juce::Justification::centredLeft);
    g.drawText("CUTOFF uses true log scaling (20Hz-20kHz, synced 1:1 with the Filter Curve).",
               580, 46, 580, 14, juce::Justification::centredLeft);
    g.drawText("Serial: MIX = B wet amount. Parallel: MIX = A/B balance. Single active filter outputs 100%.",
               580, 62, 580, 14, juce::Justification::centredLeft);
}

// ==========================================================================
// ★ Ver2.2: Serial / Parallel の信号経路を図示する
//
//   Serial                          Parallel
//     IN -[A]-+-[B]-+- OUT                 +-[A]-+
//             |     |                  IN -+     +- OUT
//             +-MIX-+                      +-[B]-+
//
//   - 通っている経路はフィルター色、通らない経路はグリッド色
//   - FILTER A / B の ON ボタンが OFF のブロックはグレーアウト
//   - MIX (B) の値で A 側 / B 側の線の太さが変わる
//   描画のみで完結するため、DSP・パラメータには一切影響しない。
// ==========================================================================
void FilterPanel::drawRoutingDiagram(juce::Graphics& g, juce::Rectangle<int> area) const
{
    const bool  parallel = routingC.getSelectedItemIndex() == 1;
    const bool  aOn = apvts.getRawParameterValue("flt_a_on")->load() > 0.5f;
    const bool  bOn = apvts.getRawParameterValue("flt_b_on")->load() > 0.5f;
    const float mix = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue("flt_mix")->load());

    const auto onCol   = WTColors::accentFilter;
    const auto offCol  = WTColors::grid;
    const auto dimText = WTColors::textDim;

    const auto r  = area.toFloat();
    const float cy = r.getCentreY();
    const float boxW = 46.0f, boxH = 24.0f;

    const bool bothOn = (aOn && bOn);

    // 線の太さ: 両方 ON のときは MIX が振れているほうを太くする（片方のみ ON は 100% 出力）
    const float wA = bothOn ? (1.2f + (1.0f - mix) * 1.6f) : (aOn ? 2.6f : 1.0f);
    const float wB = bothOn ? (1.2f + mix * 1.6f)          : (bOn ? 2.6f : 1.0f);

    auto block = [&](float x, float y, const char* txt, bool enabled)
    {
        juce::Rectangle<float> b(x, y, boxW, boxH);
        g.setColour((enabled ? onCol : offCol).withAlpha(enabled ? 0.20f : 0.10f));
        g.fillRoundedRectangle(b, 5.0f);
        g.setColour(enabled ? onCol : offCol);
        g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.setColour(enabled ? WTColors::text : dimText.withAlpha(0.5f));
        g.drawText(txt, b, juce::Justification::centred, false);
    };

    auto wire = [&](float x1, float y1, float x2, float y2, bool live, float thick)
    {
        g.setColour(live ? onCol.withAlpha(0.85f) : offCol);
        g.drawLine(x1, y1, x2, y2, live ? thick : 1.0f);
    };

    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(dimText);
    g.drawText("IN",  (int)r.getX(),        (int)cy - 7, 20, 14, juce::Justification::centredLeft);
    g.drawText("OUT", (int)r.getRight() - 26, (int)cy - 7, 26, 14, juce::Justification::centredRight);

    if (!parallel)
    {
        // ---------------- Serial : IN -> A -> B -> OUT ----------------
        const float ax = r.getX() + 30.0f;
        const float bx = ax + boxW + 46.0f;
        const float tapX = ax + boxW + 22.0f;            // A の出口から分岐する点
        const float sumX = bx + boxW + 22.0f;            // B の出力と合流する点
        const float byp  = cy + 26.0f;                   // MIX のバイパス経路

        wire(r.getX() + 20.0f, cy, ax, cy, aOn || bOn, 2.0f);
        block(ax, cy - boxH * 0.5f, "A", aOn);
        wire(ax + boxW, cy, bx, cy, bOn, bOn ? 2.0f : 1.0f);
        block(bx, cy - boxH * 0.5f, "B", bOn);
        const bool bOutLive = (!bothOn && bOn) || (bothOn && mix > 0.001f);
        wire(bx + boxW, cy, sumX, cy, bOutLive, wB);
        wire(sumX, cy, r.getRight() - 28.0f, cy, aOn || bOn, 2.0f);

        // B をバイパスする経路: A のみ ON のとき、または両方 ON で MIX < 100% のとき点灯
        const bool dryLive = (aOn && !bOn) || (bothOn && mix < 0.999f);
        wire(tapX, cy, tapX, byp, dryLive, wA);
        wire(tapX, byp, sumX, byp, dryLive, wA);
        wire(sumX, byp, sumX, cy, dryLive, wA);

        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(bothOn && dryLive ? onCol : (dryLive ? dimText : offCol));
        g.drawText(bothOn ? "MIX" : (aOn && !bOn ? "BYPASS B" : "BYPASS A"),
                   (int)tapX - 8, (int)byp + 2, (int)(sumX - tapX) + 16, 12,
                   juce::Justification::centred, false);

        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(onCol);
        g.drawText("SERIAL", (int)r.getX(), (int)r.getY() - 2, (int)r.getWidth(), 12,
                   juce::Justification::centred, false);
    }
    else
    {
        // ---------------- Parallel : IN -> A / B -> OUT ----------------
        const float bxs = r.getX() + 54.0f;
        const float yA = cy - 20.0f, yB = cy + 20.0f;
        const float splitX = r.getX() + 34.0f;
        const float joinX  = bxs + boxW + 20.0f;

        wire(r.getX() + 20.0f, cy, splitX, cy, aOn || bOn, 2.0f);

        // 分岐
        wire(splitX, yA, splitX, yB, aOn || bOn, 2.0f);
        wire(splitX, yA, bxs, yA, aOn, wA);
        wire(splitX, yB, bxs, yB, bOn, wB);

        block(bxs, yA - boxH * 0.5f, "A", aOn);
        block(bxs, yB - boxH * 0.5f, "B", bOn);

        // 合流
        wire(bxs + boxW, yA, joinX, yA, aOn, wA);
        wire(bxs + boxW, yB, joinX, yB, bOn, wB);
        wire(joinX, yA, joinX, yB, aOn || bOn, 2.0f);
        wire(joinX, cy, r.getRight() - 28.0f, cy, aOn || bOn, 2.0f);

        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(bothOn ? onCol : dimText.withAlpha(0.7f));
        const juce::String mixTxt = bothOn
            ? ("MIX " + juce::String(juce::roundToInt(mix * 100.0f)) + "%")
            : (aOn ? "A 100%" : (bOn ? "B 100%" : "BYPASS"));
        g.drawText(mixTxt,
                   (int)joinX + 4, (int)cy - 6, 62, 12, juce::Justification::centredLeft, false);

        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(onCol);
        g.drawText("PARALLEL", (int)r.getX(), (int)r.getY() - 2, (int)r.getWidth(), 12,
                   juce::Justification::centred, false);
    }
}

// ★ V1.1.4: テーマ切替後も非活性コントロールのグレーアウト状態を維持
void FilterPanel::refreshTheme()
{
    WTPanel::refreshTheme();
    updateControlStates();
}

// ★ V1.1.3: 各アルゴリズムで使用しないノブ/ボタンを自動非活性化し、ラベルも適正化する
void FilterPanel::updateControlStates()
{
    const bool aOn = apvts.getRawParameterValue("flt_a_on")->load() > 0.5f;
    const bool bOn = apvts.getRawParameterValue("flt_b_on")->load() > 0.5f;
    const bool bothOn = (aOn && bOn);

    // MIX ノブは A と B が両方 ON のときのみ機能する
    fltMixK.setEnabled(bothOn);
    fltMixL.setColour(juce::Label::textColourId,
                      bothOn ? WTColors::textDim : WTColors::textDim.withAlpha(0.30f));
    fltMixK.repaint();

    const char* typeIds[2] = { "flt_a_type", "flt_b_type" };
    for (int i = 0; i < 2; ++i)
    {
        const size_t s = (size_t)i;
        const int t = (int)apvts.getRawParameterValue(typeIds[i])->load();

        // VOWEL: Type 6 (Vowel) のみ有効
        const bool useVowel = (t == 6);
        vowelK[s].setEnabled(useVowel);
        vowelL[s].setColour(juce::Label::textColourId,
                            useVowel ? WTColors::textDim : WTColors::textDim.withAlpha(0.30f));
        vowelK[s].repaint();

        // COMB MIX: Type 7 (Comb+) および Type 8 (Phaser) のみ有効
        const bool useCombMix = (t == 7 || t == 8);
        combMixK[s].setEnabled(useCombMix);
        combMixL[s].setText(t == 8 ? "WET MIX" : "COMB MIX", juce::dontSendNotification);
        combMixL[s].setColour(juce::Label::textColourId,
                              useCombMix ? WTColors::textDim : WTColors::textDim.withAlpha(0.30f));
        combMixK[s].repaint();

        // 24dB / 8-STG スロープ切替: LPF(0), HPF(1), BPF(2), Notch(3), Phaser(8), DriveSVF(11) のみ有効
        const bool useSlope = (t <= 3 || t == 8 || t == 11);
        slopeBtn[s]->setEnabled(useSlope);
        slopeBtn[s]->setButtonText(t == 8 ? "8-STG" : "24dB");
        slopeBtn[s]->repaint();
    }
}

// ★ Ver2.2 / V1.1.3: ROUTING / ON / MIX / TYPE の変化を検出してラベル・活性状態・図を更新する
void FilterPanel::panelTimerTick()
{
    const int   routing = routingC.getSelectedItemIndex();
    const bool  aOn = apvts.getRawParameterValue("flt_a_on")->load() > 0.5f;
    const bool  bOn = apvts.getRawParameterValue("flt_b_on")->load() > 0.5f;
    const float mix = apvts.getRawParameterValue("flt_mix")->load();
    const int   typeA = (int)apvts.getRawParameterValue("flt_a_type")->load();
    const int   typeB = (int)apvts.getRawParameterValue("flt_b_type")->load();

    bool dirtyDiagram = false;
    bool dirtyControls = false;

    if (routing != lastRouting)
    {
        lastRouting = routing;
        dirtyDiagram = true;
        fltMixL.setText(routing == 1 ? "A/B MIX" : "B WET", juce::dontSendNotification);
    }

    if (aOn != lastAOn || bOn != lastBOn)
    {
        lastAOn = aOn; lastBOn = bOn;
        dirtyDiagram = true;
        dirtyControls = true;
    }

    if (std::abs(mix - lastMix) > 0.005f)
    {
        lastMix = mix;
        dirtyDiagram = true;
    }

    if (typeA != lastType[0] || typeB != lastType[1])
    {
        lastType[0] = typeA;
        lastType[1] = typeB;
        dirtyControls = true;
    }

    if (dirtyControls) updateControlStates();
    if (dirtyDiagram)  repaint(290, 6, 280, 108);
}

void FilterPanel::resized()
{
    // --- ROUTING ---
    const int r1 = 26;
    placeCombo(routingL, routingC, 20, r1 + 18, 120);
    placeKnob(fltMixK, fltMixL, 160, r1);
    placeRoutePair(fltRoute, 236, r1 + 14, 56, 22, 4); // ★ Ver2.3

    // --- FILTER A / B バンド ---
    const int bandY[2] = { 140, 276 };
    for (int i = 0; i < 2; ++i)
    {
        const size_t s = (size_t)i;
        const int y = bandY[i];
        onBtn[s]->setBounds(20, y + 2, 58, 22);
        slopeBtn[s]->setBounds(86, y + 2, 58, 22);
        placeCombo(typeL[s], typeC[s], 20, y + 30, 124);

        int kx = 164;
        placeKnob(cutoffK[s],  cutoffL[s],  kx, y); kx += kKnobW;
        placeKnob(resoK[s],    resoL[s],    kx, y); kx += kKnobW;
        placeKnob(envAmtK[s],  envAmtL[s],  kx, y); kx += kKnobW;
        placeKnob(vowelK[s],   vowelL[s],   kx, y); kx += kKnobW;
        placeKnob(combMixK[s], combMixL[s], kx, y);

        kx = 620;
        placeKnob(atkK[s], atkL[s], kx, y); kx += kKnobW;
        placeKnob(decK[s], decL[s], kx, y); kx += kKnobW;
        placeKnob(susK[s], susL[s], kx, y); kx += kKnobW;
        placeKnob(relK[s], relL[s], kx, y);
    }
}

void FilterPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(cutoffK[0],  mn[9],  mx[9],  lv[9]);
    WTUI::applyModRing(resoK[0],    mn[10], mx[10], lv[10]);
    WTUI::applyModRing(cutoffK[1],  mn[11], mx[11], lv[11]);
    WTUI::applyModRing(resoK[1],    mn[12], mx[12], lv[12]);
    // ★ Ver2.0: DIST 系は MAIN タブへ移設
    WTUI::applyModRing(vowelK[0],   mn[27], mx[27], lv[27]);
    WTUI::applyModRing(vowelK[1],   mn[28], mx[28], lv[28]);
    WTUI::applyModRing(fltMixK,     mn[29], mx[29], lv[29]); // ★Ver2.1
    // ★ V1.1.0B041: Env Amt / Comb Mix
    WTUI::applyModRing(envAmtK[0],  mn[52], mx[52], lv[52]);
    WTUI::applyModRing(envAmtK[1],  mn[53], mx[53], lv[53]);
    WTUI::applyModRing(combMixK[0], mn[57], mx[57], lv[57]);
    WTUI::applyModRing(combMixK[1], mn[58], mx[58], lv[58]);
}

// ==========================================================================
// LfoPanel
// ==========================================================================
LfoPanel::LfoPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    auto mod = [] { return WTColors::accentMod; };

    for (int i = 0; i < 3; ++i)
    {
        auto& u = lfos[(size_t)i];
        const juce::String pfx = "lfo" + juce::String(i + 1) + "_";

        // ★ Ver2.0: Uni/Bip は MATRIX のレーン毎設定へ移設したためここからは削除
        u.onBtn   = std::make_unique<GlowToggle>("ON");
        u.syncBtn = std::make_unique<GlowToggle>("SYNC");
        addToggle(*u.onBtn,   pfx + "on",   mod);
        addToggle(*u.syncBtn, pfx + "sync", mod);

        addCombo(u.wave, u.waveL, "WAVE", kLfoWav, pfx + "wave");
        addCombo(u.trig, u.trigL, "TRIG", kTrigs,  pfx + "trig");
        addOrderedCombo(u.beat, u.beatL, "BEAT", kBeatNames, kBeatValues, pfx + "beat");

        addKnob(u.rate, u.rateL, "RATE (Hz)", pfx + "rate", mod);
        addKnob(u.amt,  u.amtL,  "AMOUNT",    pfx + "amt",  mod);
        // ★ Ver2.4: SMOOTH（なめらかさ）/ DELAY（かかり始め）を追加
        addKnob(u.smooth, u.smoothL, "SMOOTH", pfx + "smooth", mod);
        addKnob(u.delay,  u.delayL,  "DELAY",  pfx + "delay",  mod);

        addAndMakeVisible(u.curve); // ★ Ver2.2b
    }
}

// ★ Ver2.4: カード高さを拡張し、Wave/Trig と Sync/Beat を縦二段に配置し直した
static constexpr int kLfoCardH = 138;
static constexpr int kLfoCardStep = 156;

void LfoPanel::paint(juce::Graphics& g)
{
    for (int i = 0; i < 3; ++i)
    {
        const int y = 10 + i * kLfoCardStep;
        drawCard(g, { 16, y, getWidth() - 32, kLfoCardH });
        g.setColour(WTColors::accentMod);
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.drawText("LFO " + juce::String(i + 1), 34, y + 12, 70, 20, juce::Justification::centredLeft);
    }
}

void LfoPanel::resized()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& u = lfos[(size_t)i];
        const int y = 10 + i * kLfoCardStep;

        // 名称の下に ON/OFF
        u.onBtn->setBounds(34, y + 38, 90, 24);

        // 1段目: WAVE / TRIG
        const int row1 = y + 14;
        placeCombo(u.waveL, u.wave, 150, row1, 108);
        placeCombo(u.trigL, u.trig, 268, row1, 108);

        // 2段目: SYNC / BEAT（SYNC の幅は 1段目 WAVE と揃える）
        const int row2 = row1 + 44;
        u.syncBtn->setBounds(150, row2 + 16, 108, 24);
        placeCombo(u.beatL, u.beat, 268, row2, 108);

        // ノブ (RATE / AMOUNT / SMOOTH / DELAY): カードの縦幅でセンタリング
        const int knobY = y + (kLfoCardH - kCellH) / 2;
        int kx = 420;
        placeKnob(u.rate,   u.rateL,   kx, knobY); kx += kKnobW;
        placeKnob(u.amt,    u.amtL,    kx, knobY); kx += kKnobW;
        placeKnob(u.smooth, u.smoothL, kx, knobY); kx += kKnobW;
        placeKnob(u.delay,  u.delayL,  kx, knobY); kx += kKnobW;

        // ★ Ver2.2b: 右側の余白へ波形と再生位置を表示
        u.curve.setBounds(kx + 12, y + 12, getWidth() - kx - 42, kLfoCardH - 24);
    }
}

void LfoPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    for (int i = 0; i < 3; ++i)
    {
        WTUI::applyModRing(lfos[(size_t)i].rate, mn[20 + i], mx[20 + i], lv[20 + i]);
        WTUI::applyModRing(lfos[(size_t)i].amt,  mn[48 + i], mx[48 + i], lv[48 + i]);
    }
}

// ★ Ver2.2b: カーブ表示の更新（エディタのタイマーから毎フレーム）
void LfoPanel::updateCurves(const float* phases)
{
    if (!isVisible()) return;

    for (int i = 0; i < 3; ++i)
    {
        const juce::String pfx = "lfo" + juce::String(i + 1) + "_";
        lfos[(size_t)i].curve.setState(
            (int)apvts.getRawParameterValue(pfx + "wave")->load(),
            phases[i],
            apvts.getRawParameterValue(pfx + "amt")->load(),
            apvts.getRawParameterValue(pfx + "on")->load() > 0.5f);
    }
}

// ==========================================================================
// LfoCurveDisplay
// ==========================================================================
float LfoCurveDisplay::waveValue(int waveform, float p)
{
    p -= std::floor(p);
    switch (waveform)
    {
        case 0: return -std::cos(p * juce::MathConstants<float>::twoPi);
        case 1: return 1.0f - 2.0f * p;
        case 2: return p < 0.5f ? 1.0f : -1.0f;
        case 3: // Random は実際の乱数列を持てないので、S&H であることが分かる階段を描く
        {
            static const float steps[8] = { 0.62f, -0.35f, 0.88f, -0.72f, 0.15f, -0.95f, 0.45f, -0.18f };
            return steps[juce::jlimit(0, 7, (int)(p * 8.0f))];
        }
        case 4: return (p < 0.5f) ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p);
        default: return 0.0f;
    }
}

void LfoCurveDisplay::setState(int waveform, float phase01, float depth, bool isOn)
{
    phase01 -= std::floor(phase01);
    const bool moved = std::abs(phase01 - phase) > 0.002f;
    if (waveform == wave && !moved && std::abs(depth - amt) < 0.002f && isOn == on) return;

    wave = waveform; phase = phase01; amt = depth; on = isOn;
    repaint();
}

void LfoCurveDisplay::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    if (r.getWidth() < 20.0f || r.getHeight() < 16.0f) return;

    const auto accent = on ? WTColors::accentMod : WTColors::grid;

    // 枠と中心線
    g.setColour(WTColors::text.withAlpha(0.035f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);

    auto plot = r.reduced(6.0f, 8.0f);
    const float cy = plot.getCentreY();
    const float halfH = plot.getHeight() * 0.5f;

    g.setColour(WTColors::text.withAlpha(0.14f));
    g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());

    // AMOUNT で実際に届く範囲を薄く塗る
    const float d = juce::jlimit(0.0f, 1.0f, amt);
    if (d > 0.001f)
    {
        g.setColour(accent.withAlpha(0.07f));
        g.fillRect(plot.getX(), cy - halfH * d, plot.getWidth(), halfH * d * 2.0f);
    }

    // 波形（Pulse だけは縦の段差も描きたいので直線でつなぐ）
    const int n = juce::jlimit(48, 256, (int)plot.getWidth());
    juce::Path path;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float)i / (float)(n - 1);
        const float y = cy - waveValue(wave, t) * halfH * 0.92f;
        const float x = plot.getX() + t * plot.getWidth();
        if (i == 0) path.startNewSubPath(x, y);
        else        path.lineTo(x, y);
    }
    g.setColour(accent.withAlpha(0.22f));
    g.strokePath(path, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(accent.withAlpha(on ? 0.95f : 0.5f));
    g.strokePath(path, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 再生ヘッド
    const float px = plot.getX() + phase * plot.getWidth();
    const float v  = waveValue(wave, phase);
    const float py = cy - v * halfH * 0.92f;

    const auto headCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
    g.setColour(headCol.withAlpha(0.22f));
    g.drawVerticalLine((int)px, plot.getY(), plot.getBottom());
    g.setColour(headCol.withAlpha(0.30f));
    g.fillEllipse(px - 5.0f, py - 5.0f, 10.0f, 10.0f);
    g.setColour(headCol);
    g.fillEllipse(px - 2.6f, py - 2.6f, 5.2f, 5.2f);

    // 現在値（AMOUNT 込みの実効値）
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(WTColors::text.withAlpha(0.85f));
    g.drawText(juce::String(v * d, 2), (int)r.getX() + 6, (int)r.getY() + 3, 46, 12,
               juce::Justification::centredLeft, false);
}

// ==========================================================================
// MsegEditorComponent
// ==========================================================================
MsegEditorComponent::MsegEditorComponent(Mseg& engine, MsegState& linkedState)
    : msegEngine(engine), state(linkedState) {}

float MsegEditorComponent::getXPos(float x) const { return 10.0f + x * ((float)getWidth() - 20.0f); }
float MsegEditorComponent::getYPos(float y) const { return (float)getHeight() / 2.0f - y * ((float)getHeight() / 2.0f - 10.0f); }
float MsegEditorComponent::getXValue(float xPos) const { return juce::jlimit(0.0f, 1.0f, (xPos - 10.0f) / ((float)getWidth() - 20.0f)); }
float MsegEditorComponent::getYValue(float yPos) const { return juce::jlimit(-1.0f, 1.0f, ((float)getHeight() / 2.0f - yPos) / ((float)getHeight() / 2.0f - 10.0f)); }

int MsegEditorComponent::hitTestNode(const juce::Point<float>& pos) const
{
    for (int i = 0; i < state.numPoints; ++i)
    {
        const float nx = getXPos(state.points[i].x);
        const float ny = getYPos(state.points[i].y);
        if (pos.getDistanceFrom(juce::Point<float>(nx, ny)) < 8.0f) return i;
    }
    return -1;
}

void MsegEditorComponent::loadState(const MsegState& newState) { state = newState; repaint(); }
void MsegEditorComponent::updateDSP() {
    if (onStateChanged) onStateChanged(state);
    else                msegEngine.pushNewState(state);
    repaint();
}

void MsegEditorComponent::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(WTColors::bg.darker(0.25f));
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);

    g.setColour(WTColors::grid);
    g.drawLine(0.0f, (float)getHeight() / 2.0f, (float)getWidth(), (float)getHeight() / 2.0f, 1.0f);

    if (state.numPoints == 0) return;

    juce::Path p;
    p.startNewSubPath(getXPos(state.points[0].x), getYPos(state.points[0].y));

    for (int i = 0; i < state.numPoints - 1; ++i)
    {
        const float x0 = getXPos(state.points[i].x),     y0 = getYPos(state.points[i].y);
        const float x1 = getXPos(state.points[i + 1].x), y1 = getYPos(state.points[i + 1].y);

        if (std::abs(state.points[i].curve) < 0.01f) p.lineTo(x1, y1);
        else
        {
            const float cx = (x0 + x1) * 0.5f;
            const float cy = (y0 + y1) * 0.5f - state.points[i].curve * std::abs(y1 - y0) * 0.5f;
            p.quadraticTo(cx, cy, x1, y1);
        }
    }

    g.setColour(WTColors::accentMod.withAlpha(0.18f));
    g.strokePath(p, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(WTColors::accentMod);
    g.strokePath(p, juce::PathStrokeType(2.0f));

    for (int i = 0; i < state.numPoints; ++i)
    {
        const float nx = getXPos(state.points[i].x), ny = getYPos(state.points[i].y);
        g.setColour((i == draggingNodeIndex) ? WTColors::pink : WTColors::text);
        g.fillEllipse(nx - 4.0f, ny - 4.0f, 8.0f, 8.0f);
    }

    // ★ Ver2.2b: 再生ヘッド（縦線 + 現在値のドット）
    {
        const float px = getXPos(playPhase);
        const float py = getYPos(valueAtPhase(playPhase));

        const auto headCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
        g.setColour(headCol.withAlpha(0.22f));
        g.drawVerticalLine((int)px, 0.0f, (float)getHeight());
        g.setColour(headCol.withAlpha(0.30f));
        g.fillEllipse(px - 5.5f, py - 5.5f, 11.0f, 11.0f);
        g.setColour(headCol);
        g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);
    }
}

// ★ Ver2.2b: 位相に対応する Y 値。
//   Mseg::evaluateMseg() と同じ規則（カーブのブレンド式も同一）で計算するため、
//   表示のドットは実際に出ている変調値と必ず一致する。
float MsegEditorComponent::valueAtPhase(float p) const
{
    if (state.numPoints == 0) return 0.0f;
    if (state.numPoints == 1) return state.points[0].y;
    if (p <= state.points[0].x) return state.points[0].y;
    if (p >= state.points[state.numPoints - 1].x) return state.points[state.numPoints - 1].y;

    for (int i = 0; i < state.numPoints - 1; ++i)
    {
        const auto& p0 = state.points[i];
        const auto& p1 = state.points[i + 1];
        if (p >= p0.x && p <= p1.x)
        {
            const float rangeX = p1.x - p0.x;
            if (rangeX <= 0.0f) return p1.y;
            float t = (p - p0.x) / rangeX;

            const float c = p0.curve;
            if (c > 0.001f || c < -0.001f)
            {
                const float a = std::min(std::abs(c), 1.0f) * 0.85f;
                float curved;
                if (c > 0.0f) { const float q = t * t; curved = q * q; }
                else          { const float u = 1.0f - t; const float q = u * u; curved = 1.0f - q * q; }
                t = t * (1.0f - a) + curved * a;
            }
            return p0.y + (p1.y - p0.y) * t;
        }
    }
    return 0.0f;
}

void MsegEditorComponent::setPlayPhase(float p)
{
    p -= std::floor(p);
    if (std::abs(p - playPhase) < 0.002f) return;
    playPhase = p;
    repaint();
}

void MsegEditorComponent::mouseDown(const juce::MouseEvent& e)
{
    draggingCurve = e.mods.isAltDown();
    draggingNodeIndex = hitTestNode(e.position);
}

void MsegEditorComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingNodeIndex >= 0 && draggingNodeIndex < state.numPoints)
    {
        if (draggingCurve && draggingNodeIndex < state.numPoints - 1)
        {
            const float deltaY = (e.position.y - (float)e.getMouseDownY()) / 50.0f;
            state.points[draggingNodeIndex].curve = juce::jlimit(-1.0f, 1.0f, state.points[draggingNodeIndex].curve + deltaY);
        }
        else
        {
            float newX = getXValue(e.position.x);
            const float newY = getYValue(e.position.y);

            const float minX = (draggingNodeIndex > 0) ? state.points[draggingNodeIndex - 1].x + 0.01f : 0.0f;
            const float maxX = (draggingNodeIndex < state.numPoints - 1) ? state.points[draggingNodeIndex + 1].x - 0.01f : 1.0f;
            if (draggingNodeIndex == 0) newX = 0.0f;
            if (draggingNodeIndex == state.numPoints - 1) newX = 1.0f;

            state.points[draggingNodeIndex].x = juce::jlimit(minX, maxX, newX);
            state.points[draggingNodeIndex].y = newY;
        }
        updateDSP();
    }
}

void MsegEditorComponent::mouseUp(const juce::MouseEvent&)
{
    draggingNodeIndex = -1;
    draggingCurve = false;
    updateDSP();
}

void MsegEditorComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int hit = hitTestNode(e.position);
    if (hit > 0 && hit < state.numPoints - 1 && state.numPoints > 2)
    {
        for (int i = hit; i < state.numPoints - 1; ++i) state.points[i] = state.points[i + 1];
        state.numPoints--;
    }
    else if (hit == -1 && state.numPoints < MAX_MSEG_POINTS)
    {
        const float newX = getXValue(e.position.x);
        const float newY = getYValue(e.position.y);
        int insertIdx = 1;
        while (insertIdx < state.numPoints && state.points[insertIdx].x < newX) insertIdx++;

        for (int i = state.numPoints; i > insertIdx; --i) state.points[i] = state.points[i - 1];
        state.points[insertIdx] = { newX, newY, 0.0f };
        state.numPoints++;
    }
    updateDSP();
}

// ==========================================================================
// MsegPanel
// ==========================================================================
MsegPanel::MsegPanel(WavetableAudioProcessor& p, juce::AudioProcessorValueTreeState& vts)
    : WTPanel(vts), processor(p)
{
    auto mod = [] { return WTColors::accentMod; };

    for (int i = 0; i < 2; ++i)
    {
        auto& u = msegs[(size_t)i];
        const juce::String pfx = "mseg" + juce::String(i + 1) + "_";

        // ★ Ver2.0: Uni/Bip は MATRIX のレーン毎設定へ移設
        u.onBtn   = std::make_unique<GlowToggle>("ON");
        u.syncBtn = std::make_unique<GlowToggle>("SYNC");
        addToggle(*u.onBtn,   pfx + "on",   mod);
        addToggle(*u.syncBtn, pfx + "sync", mod);

        // ★ Ver2.2b: LOOP。ON なら LFO と同じく無限に周回する
        //   （TRIG が OneShot でも止まらない）。OFF なら 1 周で終端値を保持。
        u.loopBtn = std::make_unique<GlowToggle>("LOOP");
        addToggle(*u.loopBtn, pfx + "loop", mod);

        addCombo(u.trig, u.trigL, "TRIG", kTrigs, pfx + "trig");
        addOrderedCombo(u.beat, u.beatL, "BEAT", kBeatNames, kBeatValues, pfx + "beat");

        addKnob(u.rate,  u.rateL,  "RATE (Hz)", pfx + "rate",  mod);
        addKnob(u.amt,   u.amtL,   "AMOUNT",    pfx + "amt",   mod);
        addKnob(u.delay, u.delayL, "DELAY",     pfx + "delay", mod); // ★ Ver2.4

        // ★ Ver2.4: 12種のマルチポイントカーブ・プリセット
        u.presetBtn.setButtonText("PRESET");
        addAndMakeVisible(u.presetBtn);
        u.presetBtn.onClick = [this, i]
        {
            MsegPresets::showMenu(&msegs[(size_t)i].presetBtn,
                                  [this, i](const MsegPresets::Preset& preset) { applyMsegPreset(i, preset); });
        };

        u.editor = std::make_unique<MsegEditorComponent>(processor.getMsegEngine(i), processor.msegStates[i]);
        u.editor->onStateChanged = [this, i](const MsegState& st) { processor.commitMsegState(i, st); };
        addAndMakeVisible(*u.editor);
    }
}

void MsegPanel::updateFromProcessor()
{
    for (int i = 0; i < 2; ++i)
        msegs[(size_t)i].editor->loadState(processor.msegStates[i]);
}

// ★ Ver2.4: プリセットを選ぶと MsegState を丸ごと差し替える。
//   Mseg.h の計算式（evaluateMseg）自体は変更しない。GUI 側のデータ生成のみ。
void MsegPanel::applyMsegPreset(int idx, const MsegPresets::Preset& preset)
{
    if (idx < 0 || idx >= 2) return;

    MsegState st;
    st.numPoints = juce::jmin((int)MAX_MSEG_POINTS, (int)preset.points.size());
    for (int n = 0; n < st.numPoints; ++n) st.points[(size_t)n] = preset.points[(size_t)n];

    processor.msegStates[(size_t)idx] = st;
    msegs[(size_t)idx].editor->loadState(st);
    processor.commitMsegState(idx, st);
}

// ★ Ver2.2b: 再生ヘッドの更新（20Hz。表示専用でオーディオには影響しない）
void MsegPanel::panelTimerTick()
{
    if (!isVisible()) return;
    for (int i = 0; i < 2; ++i)
        msegs[(size_t)i].editor->setPlayPhase(processor.getLiveMsegPhase(i));
}

// ★ Ver2.4: ビジュアルを右側へ、On/Loop/Sync と Trig/Beat/Preset を縦積みへ再配置
static constexpr int kMsegCardH = 190;
static constexpr int kMsegCardStep = 206;

void MsegPanel::paint(juce::Graphics& g)
{
    for (int i = 0; i < 2; ++i)
    {
        const int y = 10 + i * kMsegCardStep;
        drawCard(g, { 16, y, getWidth() - 32, kMsegCardH });
        g.setColour(WTColors::accentMod);
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.drawText("MSEG " + juce::String(i + 1), 34, y + 12, 80, 20, juce::Justification::centredLeft);

        g.setColour(WTColors::textDim.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.drawText("Double-click: add / remove point     Alt + drag: curve",
                   500, y + kMsegCardH - 18, 320, 16, juce::Justification::centredLeft);
    }
}

void MsegPanel::resized()
{
    for (int i = 0; i < 2; ++i)
    {
        auto& u = msegs[(size_t)i];
        const int y = 10 + i * kMsegCardStep;

        // 縦積み 1列目: On / Loop / Sync
        const int col1X = 34;
        u.onBtn->setBounds(col1X, y + 40, 74, 24);
        u.loopBtn->setBounds(col1X, y + 74, 74, 24);
        u.syncBtn->setBounds(col1X, y + 108, 74, 24);

        // 縦積み 2列目: Trig / Beat / Preset
        const int col2X = 126;
        placeCombo(u.trigL, u.trig, col2X, y + 24, 104);
        placeCombo(u.beatL, u.beat, col2X, y + 68, 104);
        u.presetBtn.setBounds(col2X, y + 112, 104, 24);

        // ノブ (RATE / AMOUNT / DELAY): カードの縦幅でセンタリング
        const int knobY = y + (kMsegCardH - kCellH) / 2;
        int kx = 260;
        placeKnob(u.rate,  u.rateL,  kx, knobY); kx += kKnobW;
        placeKnob(u.amt,   u.amtL,   kx, knobY); kx += kKnobW;
        placeKnob(u.delay, u.delayL, kx, knobY); kx += kKnobW;

        // ビジュアル（MSEG エディタ）は右側へ
        u.editor->setBounds(kx + 20, y + 18, getWidth() - kx - 56, kMsegCardH - 56);
    }
}

void MsegPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    for (int i = 0; i < 2; ++i)
        WTUI::applyModRing(msegs[(size_t)i].rate, mn[55 + i], mx[55 + i], lv[55 + i]);
}

// ==========================================================================
// EnvPanel
// ==========================================================================
EnvPanel::EnvPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    auto env = [] { return WTColors::accentEnv; };

    for (int i = 0; i < 3; ++i)
    {
        auto& u = envs[(size_t)i];
        const juce::String pfx = "mod" + juce::String(i + 1) + "_";

        // ★ Ver2.0: Uni/Bip は MATRIX のレーン毎設定へ移設
        u.onBtn = std::make_unique<GlowToggle>("ON");
        addToggle(*u.onBtn, pfx + "on", env);

        // ★ Ver2.4: 8種の基本ADSRプリセット
        u.presetBtn.setButtonText("PRESET");
        addAndMakeVisible(u.presetBtn);
        u.presetBtn.onClick = [this, i, pfx]
        {
            EnvPresets::showMenu(&envs[(size_t)i].presetBtn, apvts, pfx);
        };

        addKnob(u.a,   u.aL,   "A",      pfx + "atk", env);
        addKnob(u.d,   u.dL,   "D",      pfx + "dec", env);
        addKnob(u.s,   u.sL,   "S",      pfx + "sus", env);
        addKnob(u.r,   u.rL,   "R",      pfx + "rel", env);
        // ★ Ver2.2e: SPEED は A / D / R の時間をまとめて割る倍率
        addKnob(u.speed, u.speedL, "SPEED", pfx + "speed", env);
        addKnob(u.amt, u.amtL, "AMOUNT", pfx + "amt", env);

        addAndMakeVisible(u.curve); // ★ Ver2.2e
    }
}

// ★ Ver2.2e: カーブ表示の更新（エディタのタイマーから毎フレーム）
void EnvPanel::updateCurves(const float* values, const int* stages)
{
    if (!isVisible()) return;

    for (int i = 0; i < 3; ++i)
    {
        const juce::String pfx = "mod" + juce::String(i + 1) + "_";
        auto get = [&](const char* id) { return apvts.getRawParameterValue(pfx + id)->load(); };

        envs[(size_t)i].curve.setShape(get("atk"), get("dec"), get("sus"), get("rel"),
                                       get("speed"), get("amt"), get("on") > 0.5f);
        envs[(size_t)i].curve.setLive(values[i], stages[i]);
    }
}

// ==========================================================================
// EnvCurveDisplay
// ==========================================================================
void EnvCurveDisplay::setShape(float a, float d, float s, float r, float speed, float amount, bool isOn)
{
    if (std::abs(a - atk) < 1.0e-6f && std::abs(d - dec) < 1.0e-6f && std::abs(s - sus) < 1.0e-6f
        && std::abs(r - rel) < 1.0e-6f && std::abs(speed - spd) < 1.0e-6f
        && std::abs(amount - amt) < 1.0e-6f && isOn == on) return;

    atk = a; dec = d; sus = s; rel = r; spd = juce::jmax(0.01f, speed); amt = amount; on = isOn;
    repaint();
}

void EnvCurveDisplay::setLive(float value, int stage)
{
    if (std::abs(value - liveValue) < 0.002f && stage == liveStage) return;
    liveValue = value; liveStage = stage;
    repaint();
}

void EnvCurveDisplay::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    if (r.getWidth() < 24.0f || r.getHeight() < 16.0f) return;

    const auto accent = on ? WTColors::accentEnv : WTColors::grid;

    g.setColour(WTColors::text.withAlpha(0.035f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);

    auto plot = r.reduced(8.0f, 10.0f);
    const float yTop = plot.getY(), yBot = plot.getBottom();
    auto valToY = [&](float v) { return yBot - juce::jlimit(0.0f, 1.0f, v) * (yBot - yTop); };

    // SPEED を反映した実時間。横幅の配分は
    // A : D : Sustain の平坦部 : R = 実時間の比（Sustain は固定幅）を使う。
    const float invSpd = 1.0f / spd;
    const float ta = juce::jmax(1.0e-4f, atk * invSpd);
    const float td = juce::jmax(1.0e-4f, dec * invSpd);
    const float tr = juce::jmax(1.0e-4f, rel * invSpd);
    const float total = ta + td + tr;

    const float susW = plot.getWidth() * 0.22f;          // Sustain の平坦部は固定幅
    const float envW = plot.getWidth() - susW;
    const float xA = plot.getX() + envW * (ta / total);
    const float xD = xA + envW * (td / total);
    const float xS = xD + susW;
    const float xR = plot.getRight();

    const float yZero = valToY(0.0f), yPeak = valToY(1.0f), ySus = valToY(sus);

    juce::Path p;
    p.startNewSubPath(plot.getX(), yZero);
    p.lineTo(xA, yPeak);
    p.lineTo(xD, ySus);
    p.lineTo(xS, ySus);
    p.lineTo(xR, yZero);

    // AMOUNT で実際に届く範囲を薄く塗る
    const float d01 = juce::jlimit(0.0f, 1.0f, amt);
    if (d01 > 0.001f)
    {
        g.setColour(accent.withAlpha(0.07f));
        g.fillRect(plot.getX(), valToY(d01), plot.getWidth(), yBot - valToY(d01));
    }

    g.setColour(WTColors::text.withAlpha(0.12f));
    g.drawHorizontalLine((int)yZero, plot.getX(), plot.getRight());

    g.setColour(accent.withAlpha(0.22f));
    g.strokePath(p, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(accent.withAlpha(on ? 0.95f : 0.5f));
    g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 区間の境目
    g.setColour(WTColors::text.withAlpha(0.10f));
    g.drawVerticalLine((int)xA, yTop, yBot);
    g.drawVerticalLine((int)xD, yTop, yBot);
    g.drawVerticalLine((int)xS, yTop, yBot);

    // ---- 再生ヘッド ----
    //   エンベロープは位相を持たないので、区間と現在値から X を逆算する。
    if (liveStage >= 2)
    {
        const float v = juce::jlimit(0.0f, 1.0f, liveValue);
        float px = plot.getX();
        switch (liveStage)
        {
            case 2: px = plot.getX() + (xA - plot.getX()) * v; break;                    // Attack: 0 -> 1
            case 3: px = (sus < 0.999f) ? xA + (xD - xA) * juce::jlimit(0.0f, 1.0f, (1.0f - v) / juce::jmax(1.0e-4f, 1.0f - sus))
                                        : xA; break;                                     // Decay: 1 -> S
            case 4: px = xS; break;                                                      // Sustain
            // Release は Sustain の平坦部の「終わり」(xS) から始まる。
            // ここを xD 起点にすると Sustain -> Release でヘッドが左へ飛ぶ（検証で発覚）。
            case 5: px = (sus > 0.001f) ? xS + (xR - xS) * juce::jlimit(0.0f, 1.0f, (sus - v) / juce::jmax(1.0e-4f, sus))
                                        : xR; break;                                     // Release: S -> 0
            default: break;
        }
        const float py = valToY(v);

        const auto headCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
        g.setColour(headCol.withAlpha(0.22f));
        g.drawVerticalLine((int)px, yTop, yBot);
        g.setColour(headCol.withAlpha(0.30f));
        g.fillEllipse(px - 5.0f, py - 5.0f, 10.0f, 10.0f);
        g.setColour(headCol);
        g.fillEllipse(px - 2.6f, py - 2.6f, 5.2f, 5.2f);
    }

    // 現在値（AMOUNT 込みの実効値）
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(WTColors::text.withAlpha(0.85f));
    g.drawText(juce::String(liveValue * d01, 2), (int)r.getX() + 6, (int)r.getY() + 3, 46, 12,
               juce::Justification::centredLeft, false);
}

void EnvPanel::paint(juce::Graphics& g)
{
    for (int i = 0; i < 3; ++i)
    {
        const int y = 10 + i * 135;
        drawCard(g, { 16, y, getWidth() - 32, 120 });
        g.setColour(WTColors::accentEnv);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        // ★ Ver2.4: 名称/On/Preset を縦3段に配置するため、名称は上段に収める
        g.drawText("MOD ENV " + juce::String(i + 1), 34, y + 10, 92, 18, juce::Justification::centredLeft);
    }
}

void EnvPanel::resized()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& u = envs[(size_t)i];
        const int y = 10 + i * 135;

        // 縦3段: 名称(paint側) / On / Preset
        // On/Preset の幅は LFO の ON ボタン(90px)に揃える
        u.onBtn->setBounds(34, y + 32, 90, 24);
        u.presetBtn.setBounds(34, y + 64, 90, 24);

        // ノブ (A/D/S/R/SPEED/AMOUNT) はカーブ表示までの余白へ均等配置
        const int knobLeft  = 156;
        const int curveLeft = 800;
        const int numKnobs  = 6;
        const float slot = (float)(curveLeft - knobLeft) / (float)numKnobs;
        int slotIdx = 0;
        placeKnob(u.a,     u.aL,     knobLeft + (int)(slot * slotIdx++), y + 18);
        placeKnob(u.d,     u.dL,     knobLeft + (int)(slot * slotIdx++), y + 18);
        placeKnob(u.s,     u.sL,     knobLeft + (int)(slot * slotIdx++), y + 18);
        placeKnob(u.r,     u.rL,     knobLeft + (int)(slot * slotIdx++), y + 18);
        placeKnob(u.speed, u.speedL, knobLeft + (int)(slot * slotIdx++), y + 18); // ★ Ver2.2e
        placeKnob(u.amt,   u.amtL,   knobLeft + (int)(slot * slotIdx++), y + 18);

        // ★ Ver2.2e: 右側の余白へ ADSR カーブと再生位置を表示
        u.curve.setBounds(curveLeft, y + 12, getWidth() - curveLeft - 30, 96);
    }
}

// ==========================================================================
// MatrixPanel
// ==========================================================================
juce::StringArray MatrixPanel::sourceNames()
{
    return { "None", "MOD 1", "MOD 2", "MOD 3", "LFO 1", "LFO 2", "LFO 3", "MSEG 1", "MSEG 2",
             "Velocity", "Vel>n", "Trig.Ran" };
}

juce::StringArray MatrixPanel::destNames()
{
    return { "None", "WT: Position", "WT: FM Amt", "WT: MorphA Amt", "WT: MorphA Shf",
             "WT: MorphB Amt", "WT: MorphB Shf", "WT: MorphC Amt", "WT: MorphC Shf",
             "FLT A: Cutoff", "FLT A: Reso", "FLT B: Cutoff", "FLT B: Reso", "PRF: Gain",
             "WT: Pitch", "DIST: Drive", "DIST: Shaper Amt", "DIST: Rate", "DIST: Bits",
             "COLOR: Mix", "LFO 1: Rate", "LFO 2: Rate", "LFO 3: Rate",
             "PRF: M.Pitch", "WT: P.Decay", "WT: P.Time", "WT: FM Ratio",
             "FLT A: Vowel", "FLT B: Vowel",
             "FLT: Mix (B)",
             // ★ Ver2.8: 新規拡張変調宛先 (30..47)
             "ARP: Gate", "ARP: Swing", "ARP: Euclid Hits", "ARP: Rate Free",
             "CHO: Mix", "CHO: Depth", "DLY: Mix", "DLY: Feedback",
             "REV: Mix", "REV: Size", "REV: Decay",
             "AMP: Drive", "AMP: Mix",
             "OTT: Depth", "SOOTHE: Depth",
             "SUB: Vol", "OSC: Detune", "OSC: Width",
             // ★ V1.1.0B041: 拡張変調宛先 (48..65)
             "LFO 1: Amt", "LFO 2: Amt", "LFO 3: Amt",
             "WT: Level",
             "FLT A: Env Amt", "FLT B: Env Amt",
             "DLY: Time",
             "MSEG 1: Rate", "MSEG 2: Rate",
             "FLT A: Comb Mix", "FLT B: Comb Mix",
             "CHO: Speed", "REV: Damp",
             "AMP: Tone", "AMP: Presence",
             "SOOTHE: Focus",
             "COLOR: IR Vol", "COLOR: Arp Level" };
}

// ==========================================================================
// ★ Ver2.8: DESTINATION を系統別のツリー（サブメニュー）で選ぶ
//
//   PicoSampler の ModDestSelector と同じ方式で、クリックすると
//     OSC / MORPH / FILTER / DIST / COLOR / LFO / MASTER / ARP / FX / DYNAMICS
//   に分類されたツリーが開くようにする。
//
//   ★ itemID は「宛先番号 + 1」。0 は PopupMenu の
//     「何も選ばずに閉じた」を表す予約値なので使えないため。
//   ★ 既存パラメータ番号（0..47）は完全不変で、既存プリセットとの互換性は完全に保たれる。
// ==========================================================================
juce::PopupMenu MatrixPanel::buildDestMenu(int currentDest) const
{
    const auto names = destNames();
    juce::PopupMenu menu;

    auto add = [&](juce::PopupMenu& m, int dst)
    {
        if (dst >= 0 && dst < names.size())
            m.addItem(dst + 1, names[dst], true, dst == currentDest);
    };
    auto addRange = [&](juce::PopupMenu& m, int lo, int hi)
    {
        for (int d = lo; d <= hi; ++d) add(m, d);
    };

    add(menu, 0); // None
    menu.addSeparator();

    {   // ---- OSC（音程・FM・基本オシレータ系）----
        juce::PopupMenu sub;
        add(sub, 51);  // WT: Level
        add(sub, 1);   // WT: Position
        add(sub, 14);  // WT: Pitch
        add(sub, 24);  // WT: P.Decay
        add(sub, 25);  // WT: P.Time
        sub.addSeparator();
        add(sub, 2);   // WT: FM Amt
        add(sub, 26);  // WT: FM Ratio
        sub.addSeparator();
        add(sub, 46);  // OSC: Detune
        add(sub, 47);  // OSC: Width
        add(sub, 45);  // SUB: Vol
        menu.addSubMenu("OSC", sub);
    }
    {   // ---- MORPH（A/B/C を更に入れ子にする）----
        juce::PopupMenu sub;
        for (int slot = 0; slot < 3; ++slot)
        {
            juce::PopupMenu s2;
            add(s2, 3 + slot * 2); // Amount
            add(s2, 4 + slot * 2); // Shift
            sub.addSubMenu("Morph " + juce::String::charToString((juce::juce_wchar)('A' + slot)), s2);
        }
        menu.addSubMenu("MORPH", sub);
    }
    {   // ---- FILTER（A/B を更に入れ子にする）----
        juce::PopupMenu sub;
        {
            juce::PopupMenu s2;
            add(s2, 9);  // Cutoff
            add(s2, 10); // Reso
            add(s2, 52); // Env Amt
            add(s2, 27); // Vowel
            add(s2, 57); // Comb Mix
            sub.addSubMenu("Filter A", s2);
        }
        {
            juce::PopupMenu s2;
            add(s2, 11); // Cutoff
            add(s2, 12); // Reso
            add(s2, 53); // Env Amt
            add(s2, 28); // Vowel
            add(s2, 58); // Comb Mix
            sub.addSubMenu("Filter B", s2);
        }
        sub.addSeparator();
        add(sub, 29); // FLT: Mix (B)
        menu.addSubMenu("FILTER", sub);
    }
    {   // ---- DIST / SHAPER ----
        juce::PopupMenu sub;
        addRange(sub, 15, 18); // Drive / Shaper Amt / Rate / Bits
        menu.addSubMenu("DIST", sub);
    }
    {   // ---- COLOR ----
        juce::PopupMenu sub;
        add(sub, 19); // COLOR: Mix
        add(sub, 64); // COLOR: IR Vol
        add(sub, 65); // COLOR: Arp Level
        menu.addSubMenu("COLOR", sub);
    }
    {   // ---- LFO / MSEG ----
        juce::PopupMenu sub;
        addRange(sub, 20, 22); // LFO 1-3 Rate
        sub.addSeparator();
        addRange(sub, 48, 50); // LFO 1-3 Amt
        sub.addSeparator();
        addRange(sub, 55, 56); // MSEG 1-2 Rate
        menu.addSubMenu("LFO / MSEG", sub);
    }
    {   // ---- MASTER / PERFORMANCE ----
        juce::PopupMenu sub;
        add(sub, 23); // PRF: M.Pitch
        add(sub, 13); // PRF: Gain (復活)
        menu.addSubMenu("MASTER", sub);
    }
    {   // ---- ARP（新機能アルペジエイター）----
        juce::PopupMenu sub;
        add(sub, 30); // ARP: Gate
        add(sub, 31); // ARP: Swing
        add(sub, 32); // ARP: Euclid Hits
        add(sub, 33); // ARP: Rate Free
        menu.addSubMenu("ARP", sub);
    }
    {   // ---- FX（空間・エフェクト系）----
        juce::PopupMenu sub;
        {
            juce::PopupMenu s2;
            add(s2, 34); // CHO: Mix
            add(s2, 35); // CHO: Depth
            add(s2, 59); // CHO: Speed
            sub.addSubMenu("Chorus", s2);
        }
        {
            juce::PopupMenu s2;
            add(s2, 54); // DLY: Time
            add(s2, 36); // DLY: Mix
            add(s2, 37); // DLY: Feedback
            sub.addSubMenu("Delay", s2);
        }
        {
            juce::PopupMenu s2;
            add(s2, 38); // REV: Mix
            add(s2, 39); // REV: Size
            add(s2, 40); // REV: Decay
            add(s2, 60); // REV: Damp
            sub.addSubMenu("Reverb", s2);
        }
        {
            juce::PopupMenu s2;
            add(s2, 41); // AMP: Drive
            add(s2, 61); // AMP: Tone
            add(s2, 62); // AMP: Presence
            add(s2, 42); // AMP: Mix
            sub.addSubMenu("Amp", s2);
        }
        menu.addSubMenu("FX", sub);
    }
    {   // ---- DYNAMICS（OTT / Soothe）----
        juce::PopupMenu sub;
        add(sub, 43); // OTT: Depth
        add(sub, 44); // SOOTHE: Depth
        add(sub, 63); // SOOTHE: Focus
        menu.addSubMenu("DYNAMICS", sub);
    }

    return menu;
}

MatrixPanel::MatrixPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    const auto sources = sourceNames();
    const auto dests   = destNames();

    for (int i = 0; i < kNumLanes; ++i)
    {
        auto& s = slots[(size_t)i];
        const juce::String idx = juce::String(i);

        s.idxL.setText(juce::String(i + 1), juce::dontSendNotification);
        s.idxL.setJustificationType(juce::Justification::centredRight);
        s.idxL.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        s.idxL.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(s.idxL);

        s.src.addItemList(sources, 1);
        s.src.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(s.src);

        // ★ Ver2.6: DESTINATION は系統別ツリーで選ぶ（PicoSampler と同方式）
        s.dest.setNames(dests);
        s.dest.buildMenu = [this](int cur) { return buildDestMenu(cur); };
        s.dest.bindTo(apvts, "matrix_dest_" + idx);
        addAndMakeVisible(s.dest);

        s.amt.setSliderStyle(juce::Slider::LinearHorizontal);
        s.amt.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.amt.setPopupDisplayEnabled(true, false, this);
        s.amt.setColour(juce::Slider::trackColourId, WTColors::accentMod);
        addAndMakeVisible(s.amt);

        // ★ Ver2.0: 極性はレーン毎（LFO/MSEG/ENV タブから移設）
        s.bip = std::make_unique<GlowToggle>("BIP");
        addToggle(*s.bip, "matrix_bip_" + idx, [] { return WTColors::accentMod; });

        comboAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "matrix_src_" + idx, s.src));
        // dest は ModDestSelector が ParameterAttachment で自前購読する（上の bindTo）
        sliderAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "matrix_amt_" + idx, s.amt));
    }
}

void MatrixPanel::paint(juce::Graphics& g)
{
    // ★ Ver2.0: 下部の余白を使い切るよう行高を 30 -> 44px に拡大（18 レーンは維持）
    for (int col = 0; col < 2; ++col)
    {
        const int x = kColX[col];
        drawSection(g, "SOURCE",      x + 24,  6, 130, WTColors::accentMod);
        drawSection(g, "POL",         x + 160, 6, 56,  WTColors::accentMod);
        drawSection(g, "AMOUNT",      x + 222, 6, 155, WTColors::accentMod);
        drawSection(g, "DESTINATION", x + 385, 6, 170, WTColors::accentMod);
    }

    for (int i = 0; i < kNumLanes; ++i)
    {
        const int col = i / 9, row = i % 9;
        if (row % 2 == 0)
        {
            g.setColour(WTColors::text.withAlpha(0.035f));
            g.fillRoundedRectangle((float)(kColX[col] - 6), (float)(kRowTop + row * kRowH),
                                   (float)kRowW, (float)(kRowH - 6), 6.0f);
        }
    }
}

void MatrixPanel::refreshTheme()
{
    for (auto& s : slots)
    {
        s.amt.setColour(juce::Slider::trackColourId, WTColors::accentMod);
        s.idxL.setColour(juce::Label::textColourId, WTColors::textDim);
    }
    WTPanel::refreshTheme();
}

void MatrixPanel::resized()
{
    for (int i = 0; i < kNumLanes; ++i)
    {
        auto& s = slots[(size_t)i];
        const int col = i / 9, row = i % 9;
        const int x = kColX[col];
        const int y = kRowTop + row * kRowH + 4;

        s.idxL.setBounds(x - 4, y, 22, 28);
        s.src  .setBounds(x + 24, y, 130, 28);
        s.bip->setBounds(x + 160, y + 2, 56, 24);
        s.amt  .setBounds(x + 222, y + 4, 155, 20);
        s.dest .setBounds(x + 385, y, 170, 28);
    }
}

// ==========================================================================
// FxPanel
// ==========================================================================
FxPanel::FxPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    // ★ Ver2.3: 各カードに OSC / SUB のルーティングを置く（MAIN の表と同期）
    {
        static const char* kIds[kNumFx] = { "cho", "dly", "rev", "amp" };
        auto fxCol = [] { return WTColors::accentFx; };
        for (int i = 0; i < kNumFx; ++i) addRoutePair(fxRoutes[(size_t)i], kIds[i], fxCol);
    }

    auto fx = [] { return WTColors::accentFx; };

    choOn   = std::make_unique<GlowToggle>("ON");
    dlyOn   = std::make_unique<GlowToggle>("ON");
    dlyPing = std::make_unique<GlowToggle>("PING");
    revOn   = std::make_unique<GlowToggle>("ON");
    ampOn   = std::make_unique<GlowToggle>("ON");

    addToggle(*choOn,   "fx_cho_on",       fx);
    addToggle(*dlyOn,   "fx_dly_on",       fx);
    addToggle(*dlyPing, "fx_dly_pingpong", fx);
    addToggle(*revOn,   "fx_rev_on",       fx);
    addToggle(*ampOn,   "fx_amp_on",       fx);

    addKnob(choMixK,   choMixL,   "MIX",   "fx_cho_mix",   fx);
    addKnob(choDepthK, choDepthL, "DEPTH", "fx_cho_depth", fx);
    addKnob(choSpeedK, choSpeedL, "SPEED", "fx_cho_speed", fx);
    addKnob(choWidthK, choWidthL, "WIDTH", "fx_cho_width", fx);
    addKnob(choToneK,  choToneL,  "TONE",  "fx_cho_tone",  fx);

    addCombo(dlySyncC, dlySyncL, "SYNC", { "Off", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2" }, "fx_dly_sync");
    addKnob(dlyTimeK, dlyTimeL, "TIME",  "fx_dly_time", fx);
    addKnob(dlyFbK,   dlyFbL,   "FBACK", "fx_dly_fb",   fx);
    addKnob(dlyDampK, dlyDampL, "DAMP",  "fx_dly_damp", fx);
    addKnob(dlyDuckK, dlyDuckL, "DUCK",  "fx_dly_duck", fx);
    addKnob(dlyMixK,  dlyMixL,  "MIX",   "fx_dly_mix",  fx);

    addKnob(revMixK,   revMixL,   "MIX",     "fx_rev_mix",      fx);
    addKnob(revSizeK,  revSizeL,  "SIZE",    "fx_rev_size",     fx);
    addKnob(revDecayK, revDecayL, "DECAY",   "fx_rev_decay",    fx);
    addKnob(revDampK,  revDampL,  "DAMP",    "fx_rev_damp",     fx);
    addKnob(revPreK,   revPreL,   "PRE-DLY", "fx_rev_predelay", fx);
    addKnob(revWidthK, revWidthL, "WIDTH",   "fx_rev_width",    fx);

    // ★ Ver2.0 AMP
    addCombo(ampTypeC, ampTypeL, "CABINET", { "Stack", "Modern", "Vintage" }, "fx_amp_type");
    addKnob(ampDriveK, ampDriveL, "DRIVE",    "fx_amp_drive",    fx);
    addKnob(ampToneK,  ampToneL,  "TONE",     "fx_amp_tone",     fx);
    addKnob(ampPresK,  ampPresL,  "PRESENCE", "fx_amp_presence", fx);
    addKnob(ampMixK,   ampMixL,   "MIX",      "fx_amp_mix",      fx);

    cardOn[0] = choOn.get(); cardOn[1] = dlyOn.get(); cardOn[2] = revOn.get(); cardOn[3] = ampOn.get();

    for (int e = 0; e < kNumFx; ++e)
    {
        upBtn[e].setButtonText(juce::String::fromUTF8("\xe2\x96\xb2"));   // ▲
        downBtn[e].setButtonText(juce::String::fromUTF8("\xe2\x96\xbc")); // ▼
        addAndMakeVisible(upBtn[e]);
        addAndMakeVisible(downBtn[e]);
        upBtn[e].onClick   = [this, e] { moveEffect(e, -1); };
        downBtn[e].onClick = [this, e] { moveEffect(e, +1); };

        // ★ Ver2.0: プリセットボタン（LIFT-X の CURVES ボタンと同じ操作感）
        presetBtn[e].setButtonText("PRESET");
        addAndMakeVisible(presetBtn[e]);
        presetBtn[e].onClick = [this, e]
        {
            static const char* titles[kNumFx] = { "CHORUS", "DELAY", "REVERB", "AMP" };
            const std::vector<FxPresets::Preset>* list = nullptr;
            switch (e)
            {
                case 0: list = &FxPresets::chorus(); break;
                case 1: list = &FxPresets::delay();  break;
                case 2: list = &FxPresets::reverb(); break;
                default: list = &FxPresets::amp();   break;
            }
            FxPresets::showMenu(&presetBtn[e], apvts, *list, titles[e]);
        };
    }

    readOrder();
    // 順序の外部変更（プリセット読込等）は WTPanel のタイマーフックで拾う
}

void FxPanel::readOrder()
{
    for (int s = 0; s < kNumFx; ++s)
        curOrder[s] = juce::jlimit(0, kNumFx - 1, (int)apvts.getRawParameterValue("fx_ord_" + juce::String(s))->load());
}

int FxPanel::slotOfEffect(int effectId) const
{
    for (int s = 0; s < kNumFx; ++s) if (curOrder[s] == effectId) return s;
    return 0;
}

void FxPanel::moveEffect(int effectId, int dir)
{
    const int pos = slotOfEffect(effectId);
    const int np = pos + dir;
    if (np < 0 || np >= kNumFx) return;

    const int a = curOrder[pos], b = curOrder[np];
    auto setOrd = [this](int slot, int val)
    {
        if (auto* p = apvts.getParameter("fx_ord_" + juce::String(slot)))
            p->setValueNotifyingHost(p->convertTo0to1((float)val));
    };
    setOrd(pos, b);
    setOrd(np, a);
    readOrder();
    resized();
    repaint();
}

void FxPanel::panelTimerTick()
{
    // ★ Ver2.3: ビジュアル表示の更新（表示専用。20Hz）
    if (isVisible())
    {
        // Chorus のうねりを動かす。SPEED ノブに追従させる。
        visPhase += 0.18f * juce::jlimit(0.05f, 8.0f, apvts.getRawParameterValue("fx_cho_speed")->load());
        if (visPhase > juce::MathConstants<float>::twoPi)
            visPhase -= juce::MathConstants<float>::twoPi;
        repaint(kFxVisX, 0, getWidth() - kFxVisX, getHeight());
    }

    int prev[kNumFx];
    for (int s = 0; s < kNumFx; ++s) prev[s] = curOrder[s];

    readOrder();

    for (int s = 0; s < kNumFx; ++s)
    {
        if (prev[s] != curOrder[s])
        {
            resized();
            repaint();
            return;
        }
    }
}

void FxPanel::layoutCard(int effectId, int y)
{
    // ==================================================================
    // ★ Ver2.7: カードの横幅2/3化レイアウト（カード部: X=16..780, ビジュアル部: X=788..1164）
    //   左側 (X=26..166): タイトル、SLOT、▲▼、PRESET、ON、OSC、SUB（+ Delay PING）
    //   中央 (X=175..770): ノブ列およびコンボボックス
    // ==================================================================
    upBtn[effectId]    .setBounds(26, y + 49, 28, 19);
    downBtn[effectId]  .setBounds(58, y + 49, 28, 19);
    presetBtn[effectId].setBounds(26, y + 71, 60, 20);

    cardOn[effectId]->setBounds(98, y + 10, 58, 20);
    placeRoutePair(fxRoutes[(size_t)effectId], 98, y + 33, 58, 18, 2);

    const int ky = y + 10;

    if (effectId == 0) // Chorus (5 knobs)
    {
        const int pitch = 82;
        int x = 180;
        placeKnob(choMixK,   choMixL,   x, ky); x += pitch;
        placeKnob(choDepthK, choDepthL, x, ky); x += pitch;
        placeKnob(choSpeedK, choSpeedL, x, ky); x += pitch;
        placeKnob(choWidthK, choWidthL, x, ky); x += pitch;
        placeKnob(choToneK,  choToneL,  x, ky);
    }
    else if (effectId == 1) // Delay (Sync combo + 5 knobs + Ping button)
    {
        dlyPing->setBounds(98, y + 73, 58, 18); // ON の下列（SUB の下）
        int x = 175;
        placeCombo(dlySyncL, dlySyncC, x, y + 24, 76); x += 86;
        const int pitch = 76;
        placeKnob(dlyTimeK, dlyTimeL, x, ky); x += pitch;
        placeKnob(dlyFbK,   dlyFbL,   x, ky); x += pitch;
        placeKnob(dlyDampK, dlyDampL, x, ky); x += pitch;
        placeKnob(dlyDuckK, dlyDuckL, x, ky); x += pitch;
        placeKnob(dlyMixK,  dlyMixL,  x, ky);
    }
    else if (effectId == 2) // Reverb (6 knobs)
    {
        const int pitch = 78;
        int x = 180;
        placeKnob(revMixK,   revMixL,   x, ky); x += pitch;
        placeKnob(revSizeK,  revSizeL,  x, ky); x += pitch;
        placeKnob(revDecayK, revDecayL, x, ky); x += pitch;
        placeKnob(revDampK,  revDampL,  x, ky); x += pitch;
        placeKnob(revPreK,   revPreL,   x, ky); x += pitch;
        placeKnob(revWidthK, revWidthL, x, ky);
    }
    else // Amp (Cabinet combo + 4 knobs)
    {
        int x = 175;
        placeCombo(ampTypeL, ampTypeC, x, y + 24, 88); x += 100;
        const int pitch = 82;
        placeKnob(ampDriveK, ampDriveL, x, ky); x += pitch;
        placeKnob(ampToneK,  ampToneL,  x, ky); x += pitch;
        placeKnob(ampPresK,  ampPresL,  x, ky); x += pitch;
        placeKnob(ampMixK,   ampMixL,   x, ky);
    }
}

void FxPanel::resized()
{
    for (int slot = 0; slot < kNumFx; ++slot)
        layoutCard(curOrder[slot], 10 + slot * kCardH);
}

void FxPanel::paint(juce::Graphics& g)
{
    const char* names[kNumFx] = { "CHORUS", "DELAY", "REVERB", "AMP" };
    for (int slot = 0; slot < kNumFx; ++slot)
    {
        const int e = curOrder[slot];
        const int y = 10 + slot * kCardH;
        drawCard(g, { 16, y, kFxVisX - 24, kCardH - 10 });

        g.setColour(WTColors::accentFx);
        g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
        g.drawText(names[e], 26, y + 10, 70, 18, juce::Justification::centredLeft);

        g.setColour(WTColors::textDim.withAlpha(0.7f));
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.drawText("SLOT " + juce::String(slot + 1), 26, y + 29, 70, 14,
                   juce::Justification::centredLeft);

        // ★ Ver2.7: 右側横幅 1/3 へそのエフェクトの効きを図示
        drawFxVisual(g, e, { kFxVisX, y + 6, getWidth() - kFxVisX - 16, kCardH - 22 });
    }
}

// ==========================================================================
// ★ Ver2.3: FX ビジュアル（表示専用。ノブの値から形を描くだけ）
// ==========================================================================
void FxPanel::drawFxVisual(juce::Graphics& g, int effectId, juce::Rectangle<int> area) const
{
    const auto r = area.toFloat();
    if (r.getWidth() < 40.0f || r.getHeight() < 24.0f) return;

    static const char* kOnIds[4] = { "fx_cho_on", "fx_dly_on", "fx_rev_on", "fx_amp_on" };
    const bool on = apvts.getRawParameterValue(kOnIds[effectId])->load() > 0.5f;
    const auto accent = on ? WTColors::accentFx : WTColors::grid;
    auto get = [&](const char* id) { return apvts.getRawParameterValue(id)->load(); };

    g.setColour(WTColors::text.withAlpha(0.035f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.0f);

    auto plot = r.reduced(8.0f, 7.0f);
    const float cy = plot.getCentreY();

    if (effectId == 0) // ---------------- Chorus ----------------
    {
        // 2 系統の遅延がうねる様子。DEPTH = 振れ幅、SPEED = 波の細かさ。
        const float depth = get("fx_cho_depth");
        const float speed = get("fx_cho_speed");
        const float mix   = get("fx_cho_mix");
        const float amp   = plot.getHeight() * 0.34f * (0.25f + depth * 0.75f);
        const float cycles = 0.6f + speed * 0.5f;

        g.setColour(WTColors::text.withAlpha(0.12f));
        g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());

        for (int lane = 0; lane < 2; ++lane)
        {
            juce::Path p;
            const int n = juce::jlimit(32, 200, (int)plot.getWidth() / 2);
            for (int i = 0; i < n; ++i)
            {
                const float t = (float)i / (float)(n - 1);
                const float ph = t * cycles * juce::MathConstants<float>::twoPi
                               + visPhase + (lane == 0 ? 0.0f : 2.2f);
                const float yy = cy + std::sin(ph) * amp;
                const float xx = plot.getX() + t * plot.getWidth();
                if (i == 0) p.startNewSubPath(xx, yy); else p.lineTo(xx, yy);
            }
            g.setColour(accent.withAlpha(on ? (lane == 0 ? 0.9f : 0.55f) : 0.35f));
            g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));
        }
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(WTColors::textDim.withAlpha(0.8f));
        g.drawText("MIX " + juce::String(juce::roundToInt(mix * 100.0f)) + "%",
                   (int)plot.getX(), (int)plot.getY(), 70, 12, juce::Justification::centredLeft, false);
    }
    else if (effectId == 1) // ---------------- Delay ----------------
    {
        // タップの減衰列。TIME = 間隔、FBACK = 減り方、PING = 左右交互。
        const float timeS = get("fx_dly_time");
        const float fb    = get("fx_dly_fb");
        const bool  ping  = get("fx_dly_pingpong") > 0.5f;
        const float mix   = get("fx_dly_mix");

        g.setColour(WTColors::text.withAlpha(0.12f));
        g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());

        // 2 秒ぶんの窓に、TIME 間隔でタップを並べる
        const float win = 2.0f;
        float lvl = 1.0f;
        for (int k = 0; k < 24; ++k)
        {
            const float tSec = timeS * (float)(k + 1);
            if (tSec > win) break;
            const float xx = plot.getX() + (tSec / win) * plot.getWidth();
            const float h  = plot.getHeight() * 0.42f * lvl;
            const float yy = ping ? (k % 2 == 0 ? cy - h : cy + h) : cy - h;
            g.setColour(accent.withAlpha(on ? juce::jlimit(0.25f, 0.95f, lvl) : 0.3f));
            g.drawLine(xx, cy, xx, yy, 2.0f);
            g.fillEllipse(xx - 2.0f, yy - 2.0f, 4.0f, 4.0f);
            lvl *= juce::jlimit(0.0f, 0.95f, fb);
            if (lvl < 0.02f) break;
        }
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(WTColors::textDim.withAlpha(0.8f));
        g.drawText(juce::String(ping ? "PING-PONG   MIX " : "MIX ")
                   + juce::String(juce::roundToInt(mix * 100.0f)) + "%",
                   (int)plot.getX(), (int)plot.getY(), 150, 12, juce::Justification::centredLeft, false);
    }
    else if (effectId == 2) // ---------------- Reverb ----------------
    {
        // 残響の包絡。SIZE で長さ、DECAY で尾の伸び、WIDTH で上下の広がり。
        const float size  = get("fx_rev_size");
        const float decay = get("fx_rev_decay");
        const float width = get("fx_rev_width");
        const float mix   = get("fx_rev_mix");
        const float tau   = 0.12f + size * 0.25f + decay * 0.60f;

        juce::Path up, dn;
        const int n = juce::jlimit(32, 200, (int)plot.getWidth() / 2);
        for (int i = 0; i < n; ++i)
        {
            const float t = (float)i / (float)(n - 1);
            const float e = std::exp(-t / juce::jmax(0.05f, tau));
            const float h = plot.getHeight() * 0.42f * e;
            const float xx = plot.getX() + t * plot.getWidth();
            if (i == 0) { up.startNewSubPath(xx, cy - h); dn.startNewSubPath(xx, cy + h * (0.3f + width * 0.7f)); }
            else        { up.lineTo(xx, cy - h);          dn.lineTo(xx, cy + h * (0.3f + width * 0.7f)); }
        }
        g.setColour(accent.withAlpha(on ? 0.9f : 0.35f));
        g.strokePath(up, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));
        g.setColour(accent.withAlpha(on ? 0.55f : 0.25f));
        g.strokePath(dn, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));

        // 初期反射のイメージ（密度が上がっていく縦線）
        juce::Random rng(0x5EED);
        for (int k = 0; k < 26; ++k)
        {
            const float t = std::pow(rng.nextFloat(), 0.7f);
            const float e = std::exp(-t / juce::jmax(0.05f, tau));
            const float xx = plot.getX() + t * plot.getWidth();
            g.setColour(accent.withAlpha(on ? e * 0.35f : 0.08f));
            g.drawLine(xx, cy - plot.getHeight() * 0.4f * e, xx, cy + plot.getHeight() * 0.4f * e, 1.0f);
        }
        g.setColour(WTColors::text.withAlpha(0.12f));
        g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(WTColors::textDim.withAlpha(0.8f));
        g.drawText("MIX " + juce::String(juce::roundToInt(mix * 100.0f)) + "%",
                   (int)plot.getX(), (int)plot.getY(), 70, 12, juce::Justification::centredLeft, false);
    }
    else // ---------------- Amp ----------------
    {
        // キャビネットの周波数特性。AmpSim.h の 3 タイプの狙いをそのまま線にする。
        const int   type  = juce::jlimit(1, 3, (int)get("fx_amp_type"));
        const float drive = get("fx_amp_drive");
        const float mix   = get("fx_amp_mix");

        // {周波数, dB} の折れ線（AmpSim の設計値に対応）
        struct Pt { float hz; float db; };
        static const Pt kStack[]   = { {20,-24}, {120,-6}, {400,0}, {900,9}, {2500,4}, {4500,0}, {12000,-18} };
        static const Pt kModern[]  = { {20,-6},  {150,0},  {400,-5}, {1500,0}, {8000,4}, {12000,0}, {18000,-8} };
        static const Pt kVintage[] = { {20,-8},  {200,4},  {400,8},  {1200,0}, {2000,-4}, {3500,-2}, {9000,-20} };
        const Pt* tbl = (type == 1) ? kStack : (type == 2) ? kModern : kVintage;
        const int nPt = 7;

        auto xOf = [&](float hz) {
            return plot.getX() + (std::log10(juce::jlimit(20.0f, 20000.0f, hz) / 20.0f) / 3.0f) * plot.getWidth();
        };
        auto yOf = [&](float db) {
            return cy - juce::jlimit(-26.0f, 14.0f, db) * (plot.getHeight() / 44.0f);
        };

        g.setColour(WTColors::text.withAlpha(0.12f));
        g.drawHorizontalLine((int)cy, plot.getX(), plot.getRight());

        juce::Path p;
        for (int i = 0; i < nPt; ++i)
        {
            const float xx = xOf(tbl[i].hz);
            const float yy = yOf(tbl[i].db * (0.7f + drive * 0.6f));
            if (i == 0) p.startNewSubPath(xx, yy); else p.lineTo(xx, yy);
        }
        g.setColour(accent.withAlpha(on ? 0.25f : 0.1f));
        g.strokePath(p, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent.withAlpha(on ? 0.95f : 0.4f));
        g.strokePath(p, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(WTColors::textDim.withAlpha(0.8f));
        g.drawText(juce::String(type == 1 ? "STACK" : type == 2 ? "MODERN" : "VINTAGE")
                   + "   MIX " + juce::String(juce::roundToInt(mix * 100.0f)) + "%",
                   (int)plot.getX(), (int)plot.getY(), 160, 12, juce::Justification::centredLeft, false);
        g.setColour(WTColors::textDim.withAlpha(0.5f));
        g.drawText("100", (int)xOf(100.0f) - 14, (int)plot.getBottom() - 11, 28, 10, juce::Justification::centred, false);
        g.drawText("1k",  (int)xOf(1000.0f) - 14, (int)plot.getBottom() - 11, 28, 10, juce::Justification::centred, false);
        g.drawText("10k", (int)xOf(10000.0f) - 14, (int)plot.getBottom() - 11, 28, 10, juce::Justification::centred, false);
    }
}

void FxPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(choMixK,   mn[34], mx[34], lv[34]);
    WTUI::applyModRing(choDepthK, mn[35], mx[35], lv[35]);
    WTUI::applyModRing(choSpeedK, mn[59], mx[59], lv[59]);
    WTUI::applyModRing(dlyTimeK,  mn[54], mx[54], lv[54]);
    WTUI::applyModRing(dlyMixK,   mn[36], mx[36], lv[36]);
    WTUI::applyModRing(dlyFbK,    mn[37], mx[37], lv[37]);
    WTUI::applyModRing(revMixK,   mn[38], mx[38], lv[38]);
    WTUI::applyModRing(revSizeK,  mn[39], mx[39], lv[39]);
    WTUI::applyModRing(revDecayK, mn[40], mx[40], lv[40]);
    WTUI::applyModRing(revDampK,  mn[60], mx[60], lv[60]);
    WTUI::applyModRing(ampDriveK, mn[41], mx[41], lv[41]);
    WTUI::applyModRing(ampMixK,   mn[42], mx[42], lv[42]);
    WTUI::applyModRing(ampToneK,  mn[61], mx[61], lv[61]);
    WTUI::applyModRing(ampPresK,  mn[62], mx[62], lv[62]);
}

// ==========================================================================
// ColorPanel
// ==========================================================================
// ==========================================================================
// ColorPanel
// ==========================================================================
ColorPanel::ColorPanel(WavetableAudioProcessor& p)
    : WTPanel(p.getAPVTS()), processor(p)
{
    auto col    = [] { return WTColors::accentColor; };
    auto master = [] { return WTColors::accentMaster; };

    colorOn = std::make_unique<GlowToggle>("COLOR ON");
    addToggle(*colorOn, "color_on", col);

    addAndMakeVisible(learnButton);
    learnButton.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
    learnButton.onClick = [this]
    {
        const auto state = processor.getColorEngine().getLearnState();
        if (state == ColorIREngine::LearnState::Idle || state == ColorIREngine::LearnState::Active)
            processor.getColorEngine().setLearnState(ColorIREngine::LearnState::Learning);
        else if (state == ColorIREngine::LearnState::Learning)
            processor.getColorEngine().finishLearningAndGenerate(atkK.getValue(), decK.getValue(), typeC.getSelectedId() - 1, processor.isNonRealtime());
    };

    addAndMakeVisible(chordLabel);
    chordLabel.setJustificationType(juce::Justification::centred);
    chordLabel.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    chordLabel.setColour(juce::Label::textColourId, WTColors::accentColor);

    // ★ Ver2.0 & Ver2.7: Colors 物理音響モデル 21種
    addCombo(typeC, typeL, "IR TYPE",
             { "Crystal Saw", "Shimmer PWM", "Harmonic Bell", "Stacked Shimmer", "Crystal Pluck",
               "Metallic Bar", "Glass Shimmer", "Ring Sparkle",
               "Liquid Bubble", "Slime Squelch", "Crystal Prism", "Metallic Ring",
               "Vocal Mouth", "Hyper Disperser", "Space Reverb IR", "Sub Resonator",
               "Granular Cloud", "Comb Multi-tap", "Noise Shaper", "Ether Breeze", "Cyber Chime" },
             "color_type");

    addKnob(mixK,    mixL,    "MIX",      "color_mix",     col);
    addKnob(irVolK,  irVolL,  "IR VOL",   "color_ir_vol",  col);
    addKnob(preHpK,  preHpL,  "PRE HPF",  "color_pre_hp",  col);
    addKnob(postHpK, postHpL, "POST HPF", "color_post_hp", col);
    addKnob(atkK,    atkL,    "ATTACK",   "color_atk",     col);
    addKnob(decK,    decL,    "DECAY",    "color_dec",     col);

    // ★ Ver2.0: TILT = 明暗、SPREAD = ステレオ幅
    addKnob(tiltK,   tiltL,   "TILT",     "color_tilt",    col);
    addKnob(spreadK, spreadL, "SPREAD",   "color_spread",  col);

    // ★ Ver2.7: 物理音響パラメータ
    addKnob(waterK,   waterL,   "WATER",    "color_water",    col);
    addKnob(sizzleK,  sizzleL,  "SIZZLE",   "color_sizzle",   col);
    addKnob(metalK,   metalL,   "METAL",    "color_metal",    col);
    addKnob(cleanUpK, cleanUpL, "CLEAN UP", "color_clean_up", col);

    addCombo(arpWaveC,  arpWaveL,  "ARP WAVE", { "Sine", "Saw", "Square", "Pulse 25%", "Pulse 12.5%" }, "arp_wave");
    addCombo(arpModeC,  arpModeL,  "MODE",
             { "Up", "Down", "Up/Down", "Random", "Spiral", "Converge", "Diverge", "Random Walk", "Strum", "Flourish" },
             "arp_mode");
    addCombo(arpPitchC, arpPitchL, "OCTAVE",   { "-2 Oct", "-1 Oct", "0 Oct", "+1 Oct", "+2 Oct", "+3 Oct", "+4 Oct" }, "arp_pitch");
    addCombo(arpBeatC,  arpBeatL,  "BEAT",     { "1/32", "1/16T", "1/16", "1/16D", "1/8", "1/8D", "1/4", "1/2", "1/1" }, "arp_beat");

    arpSync = std::make_unique<GlowToggle>("BPM SYNC");
    addToggle(*arpSync, "arp_sync", master);

    addKnob(arpSpeedK,   arpSpeedL,   "SPEED (Hz)", "arp_speed",    master);
    addKnob(arpLevelK,   arpLevelL,   "LEVEL",      "arp_level",    master);
    addKnob(strumK,      strumL,      "STRUM",      "arp_strum",    master);
    addKnob(flourishK, flourishL, "FLOURISH", "arp_flourish", master);
    addKnob(crescK,    crescL,    "CRESC",    "arp_cresc",    master);
    addKnob(rangeK,    rangeL,    "RANGE",    "arp_range",    master);

    auto regenIR = [this]
    {
        auto& eng = processor.getColorEngine();
        eng.setToneShaping((float)tiltK.getValue(), (float)spreadK.getValue());
        eng.setPhysicalAcoustics((float)waterK.getValue(), (float)sizzleK.getValue(),
                                 (float)metalK.getValue(), (float)cleanUpK.getValue());
        if (eng.getLearnState() == ColorIREngine::LearnState::Active)
            eng.finishLearningAndGenerate((float)atkK.getValue(), (float)decK.getValue(),
                                          typeC.getSelectedId() - 1, processor.isNonRealtime());
    };
    atkK.onValueChange = regenIR;
    decK.onValueChange = regenIR;
    tiltK.onValueChange = regenIR;
    spreadK.onValueChange = regenIR;
    waterK.onValueChange = regenIR;
    sizzleK.onValueChange = regenIR;
    metalK.onValueChange = regenIR;
    cleanUpK.onValueChange = regenIR;
    typeC.onChange = regenIR;
}

void ColorPanel::paint(juce::Graphics& g)
{
    drawSection(g, "1.  COLOR IR GENERATOR",   20,   6, 1140, WTColors::accentColor);
    drawSection(g, "2.  SPARKLE ARP & MASTER", 20, 214, 1140, WTColors::accentMaster);

    g.setColour(WTColors::textDim.withAlpha(0.7f));
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText("TILT: + = brighter, - = darker. SPREAD: stereo width. WATER/SIZZLE/METAL: acoustic timbre. CLEAN UP: chord masking.",
               20, 180, 800, 14, juce::Justification::centredLeft);
    g.drawText("OTT / Soothe moved to the DYN tab.",
               850, 180, 290, 14, juce::Justification::centredRight);
}

void ColorPanel::resized()
{
    learnButton.setBounds(20, 28, 240, 28);
    chordLabel.setBounds(270, 28, 440, 28);
    colorOn->setBounds(720, 28, 110, 26);

    placeCombo(typeL, typeC, 20, 68, 140);

    int x = 175;
    const int ky = 90;
    const int kw = 78;
    placeKnob(mixK,     mixL,     x, ky); x += kw;
    placeKnob(irVolK,   irVolL,   x, ky); x += kw;
    placeKnob(preHpK,   preHpL,   x, ky); x += kw;
    placeKnob(postHpK,  postHpL,  x, ky); x += kw;
    placeKnob(atkK,     atkL,     x, ky); x += kw;
    placeKnob(decK,     decL,     x, ky); x += kw;
    placeKnob(tiltK,    tiltL,    x, ky); x += kw;
    placeKnob(spreadK,  spreadL,  x, ky); x += kw;
    placeKnob(waterK,   waterL,   x, ky); x += kw;
    placeKnob(sizzleK,  sizzleL,  x, ky); x += kw;
    placeKnob(metalK,   metalL,   x, ky); x += kw;
    placeKnob(cleanUpK, cleanUpL, x, ky);

    placeCombo(arpWaveL,  arpWaveC,  20,  236, 110);
    placeCombo(arpModeL,  arpModeC,  140, 236, 120);
    placeCombo(arpPitchL, arpPitchC, 270, 236, 90);
    placeCombo(arpBeatL,  arpBeatC,  370, 236, 80);
    arpSync->setBounds(465, 250, 95, 24);

    int ax = 20;
    const int ay = 296;
    placeKnob(arpSpeedK,   arpSpeedL,   ax, ay); ax += kw;
    placeKnob(arpLevelK,   arpLevelL,   ax, ay); ax += kw;
    placeKnob(strumK,      strumL,      ax, ay); ax += kw;
    placeKnob(flourishK,   flourishL,   ax, ay); ax += kw;
    placeKnob(crescK,      crescL,      ax, ay); ax += kw;
    placeKnob(rangeK,      rangeL,      ax, ay);
}

// ==========================================================================
// DynPanel  ★Ver2.0 / Ver2.7 (OTT Interactive Visualizer + Soothe Curve)
// ==========================================================================
// ==========================================================================
// DynPanel  ★Ver2.0 / Ver2.7 (OTT Knobs + Soothe Knobs)
// ==========================================================================
DynPanel::DynPanel(WavetableAudioProcessor& p, juce::AudioProcessorValueTreeState& vts)
    : WTPanel(vts), processor(p)
{
    auto fx  = [] { return WTColors::accentFx; };
    auto col = [] { return WTColors::accentColor; };

    // ★ Ver2.3: このエフェクトをどのバスへ掛けるか（MAIN の ROUTING 表と同じパラメータ）
    addRoutePair(ottRoute,    "ott", fx);
    addRoutePair(sootheRoute, "sth", col);

    addKnob(ottDepthK, ottDepthL, "DEPTH",    "ott_depth", fx);
    addKnob(ottTimeK,  ottTimeL,  "TIME",     "ott_time",  fx);
    addKnob(ottUpK,    ottUpL,    "UPWARD",   "ott_up",    fx);
    addKnob(ottDownK,  ottDownL,  "DOWNWARD", "ott_down",  fx);
    addKnob(ottGateK,  ottGateL,  "GATE",     "ott_gate",  fx);
    addKnob(ottGainK,  ottGainL,  "OUT GAIN", "ott_gain",  fx);

    addKnob(xLoK, xLoL, "LO / MID",  "ott_xlo", fx);
    addKnob(xHiK, xHiL, "MID / HI",  "ott_xhi", fx);

    const char* bandId[3] = { "lo", "mid", "hi" };
    for (int b = 0; b < 3; ++b)
    {
        const size_t s = (size_t)b;
        addKnob(bandUpK[s],   bandUpL[s],   "UP",   juce::String("ott_up_") + bandId[b], fx);
        addKnob(bandDnK[s],   bandDnL[s],   "DOWN", juce::String("ott_dn_") + bandId[b], fx);
        addKnob(bandGainK[s], bandGainL[s], "GAIN", juce::String("ott_g_") + bandId[b],  fx);
    }

    addKnob(sootheDepthK, sootheDepthL, "DEPTH",  "soothe_depth", col);
    addKnob(sootheSelK,   sootheSelL,   "SELECT", "soothe_sel",   col);
    addKnob(sootheShpK,   sootheShpL,   "SHARP",  "soothe_shp",   col);
    addKnob(sootheFocK,   sootheFocL,   "FOCUS",  "soothe_foc",   col);

    ottOn = std::make_unique<GlowToggle>("OTT ON");
    addToggle(*ottOn, "ott_on", fx);
    sootheOn = std::make_unique<GlowToggle>("SOOTHE ON");
    addToggle(*sootheOn, "soothe_on", col);

    addAndMakeVisible(ottPresetBtn);
    ottPresetBtn.onClick = [this]
    {
        FxPresets::showMenu(&ottPresetBtn, apvts, FxPresets::ott(), "OTT");
    };

    addAndMakeVisible(soothePresetBtn);
    soothePresetBtn.onClick = [this]
    {
        FxPresets::showMenu(&soothePresetBtn, apvts, FxPresets::soothe(), "SOOTHE");
    };
}

void DynPanel::panelTimerTick()
{
}

void DynPanel::paint(juce::Graphics& g)
{
    drawSection(g, "OTT  /  GLOBAL & CROSSOVER", 20, 6, 650, WTColors::accentFx);
    drawSection(g, "OTT  /  3-BAND INDIVIDUAL CONTROLS", 20, 126, 1000, WTColors::accentFx);
    drawSection(g, "SOOTHE  (16-BAND RESONANCE SUPPRESSION)", 20, 252, 650, WTColors::accentColor);

    // バンドグループラベル (LOW / MID / HIGH)
    const char* bandNames[3] = { "[ LOW BAND ]", "[ MID BAND ]", "[ HIGH BAND ]" };
    const int bandHeaderX[3] = { 20, 340, 660 };
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.setColour(WTColors::accentFx.withAlpha(0.9f));
    for (int b = 0; b < 3; ++b)
    {
        g.drawText(bandNames[b], bandHeaderX[b], 144, 180, 16, juce::Justification::centredLeft);
    }
}

void DynPanel::resized()
{
    // Row 1: OTT グローバル (ラベル下端 = 26 + 66 + 15 = 107)
    const int r1 = 26;
    int x = 20;
    placeKnob(ottDepthK, ottDepthL, x, r1); x += kKnobW;
    placeKnob(ottTimeK,  ottTimeL,  x, r1); x += kKnobW;
    placeKnob(ottUpK,    ottUpL,    x, r1); x += kKnobW;
    placeKnob(ottDownK,  ottDownL,  x, r1); x += kKnobW;
    placeKnob(ottGateK,  ottGateL,  x, r1); x += kKnobW;
    placeKnob(ottGainK,  ottGainL,  x, r1);

    placeKnob(xLoK, xLoL, 510, r1);
    placeKnob(xHiK, xHiL, 588, r1);

    ottOn->setBounds(690, r1 + 6, 110, 26);
    placeRoutePair(ottRoute, 816, r1 + 6, 62, 22, 4);
    ottPresetBtn.setBounds(690, r1 + 40, 110, 24);

    // Row 2: OTT 3-Band Knobs (LOW / MID / HIGH)
    const int r2 = 166;
    const int bandStartX[3] = { 20, 340, 660 };
    for (int b = 0; b < 3; ++b)
    {
        const size_t s = (size_t)b;
        int bx = bandStartX[b];
        placeKnob(bandUpK[s],   bandUpL[s],   bx, r2); bx += kKnobW;
        placeKnob(bandDnK[s],   bandDnL[s],   bx, r2); bx += kKnobW;
        placeKnob(bandGainK[s], bandGainL[s], bx, r2);
    }

    // Row 3: Soothe
    const int r3 = 274;
    x = 20;
    placeKnob(sootheDepthK, sootheDepthL, x, r3); x += kKnobW;
    placeKnob(sootheSelK,   sootheSelL,   x, r3); x += kKnobW;
    placeKnob(sootheShpK,   sootheShpL,   x, r3); x += kKnobW;
    placeKnob(sootheFocK,   sootheFocL,   x, r3);

    sootheOn->setBounds(350, r3 + 6, 120, 26);
    placeRoutePair(sootheRoute, 486, r3 + 6, 62, 22, 4);
    soothePresetBtn.setBounds(350, r3 + 40, 120, 24);
}

void DynPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(ottDepthK,    mn[43], mx[43], lv[43]);
    WTUI::applyModRing(sootheDepthK, mn[44], mx[44], lv[44]);
    WTUI::applyModRing(sootheFocK,   mn[63], mx[63], lv[63]);
}

void ColorPanel::updateState(ColorIREngine::LearnState state, const juce::String& chordText, bool blinkFlag)
{
    chordLabel.setText(chordText, juce::dontSendNotification);

    if (state == ColorIREngine::LearnState::Learning)
    {
        learnButton.setButtonText(blinkFlag ? "WAITING FOR INPUT..." : "");
        learnButton.setColour(juce::TextButton::buttonColourId,
                              blinkFlag ? WTColors::rose.withAlpha(0.45f) : WTColors::knobTrack);
    }
    else if (state == ColorIREngine::LearnState::Active)
    {
        learnButton.setButtonText("LEARNED");
        learnButton.setColour(juce::TextButton::buttonColourId, WTColors::accentColor.withAlpha(0.30f));
    }
    else
    {
        learnButton.setButtonText("LEARN CHORD");
        learnButton.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
    }
}

void ColorPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(mixK,      mn[19], mx[19], lv[19]);
    WTUI::applyModRing(irVolK,    mn[64], mx[64], lv[64]);
    WTUI::applyModRing(arpLevelK, mn[65], mx[65], lv[65]);
}

void ColorPanel::refreshTheme()
{
    WTPanel::refreshTheme(); // 先に全ラベルを textDim へ揃えてから個別色を上書き
    chordLabel.setColour(juce::Label::textColourId, WTColors::accentColor);
    learnButton.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
    learnButton.setColour(juce::TextButton::textColourOffId, WTColors::text);
    chordLabel.repaint();
    learnButton.repaint();
}

// ==========================================================================
// ConfigPanel
// ==========================================================================
ConfigPanel::ConfigPanel(juce::AudioProcessorValueTreeState& vts) : WTPanel(vts)
{
    auto mod = [] { return WTColors::accentMod; };
    auto osc = [] { return WTColors::accentOsc; };

    addKnob(velSmoothK,     velSmoothL,     "SMOOTH", "cfg_vel_smooth",      mod);
    addKnob(velGateNK,      velGateNL,      "THRESH", "cfg_velgate_n",       mod);
    addKnob(velGateSmoothK, velGateSmoothL, "SMOOTH", "cfg_velgate_smooth",  mod);
    addKnob(trigRanSmoothK, trigRanSmoothL, "SMOOTH", "cfg_trigran_smooth",  mod);

    // ★ PITCH BEND (UP / DOWN 独立設定)
    auto master = [] { return WTColors::accentMaster; };
    addKnob(pbUpK,   pbUpL,   "UP",   "m_pb_up",   master);
    addKnob(pbDownK, pbDownL, "DOWN", "m_pb_down", master);
    addCombo(oversamplingC, oversamplingL, "QUALITY", { "1x (Off)", "2x", "4x" }, "oversampling");

    // ★ Ver2.0: Uni/Bip は MATRIX のレーン毎設定へ移設したため CONFIG からは削除

    // ★ Ver2.0: Master Pitch のスケール量子化 (LIFT-X の ScaleQuantizer を完全移植)
    scaleOn = std::make_unique<GlowToggle>("SCALE QUANTIZE");
    addToggle(*scaleOn, "scale_on", master);

    addCombo(scaleKeyC, scaleKeyL, "KEY",
             { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, "scale_key");

    scaleTypeL.setText("SCALE", juce::dontSendNotification);
    scaleTypeL.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    scaleTypeL.setColour(juce::Label::textColourId, WTColors::textDim);
    scaleTypeL.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(scaleTypeL);

    scaleSelector.bindTo(apvts, "scale_type");
    addAndMakeVisible(scaleSelector);

    addCombo(themeC, themeL, "COLOR THEME", WTColors::getThemeNames(), "colorTheme");

    // ★ GUI スケーリングボタン
    scaleLabel.setText("GUI SCALE", juce::dontSendNotification);
    scaleLabel.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    scaleLabel.setColour(juce::Label::textColourId, WTColors::textDim);
    scaleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(scaleLabel);

    const float scaleValues[5] = { 0.75f, 1.00f, 1.25f, 1.50f, 2.00f };
    for (size_t i = 0; i < 5; ++i)
    {
        auto& btn = scaleButtons[i];
        btn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        btn.setColour(juce::TextButton::textColourOffId, WTColors::text);
        const float s = scaleValues[i];
        btn.onClick = [this, s] { if (onScaleRequested) onScaleRequested(s); };
        addAndMakeVisible(btn);
    }
}

// ★ Ver2.0: 選択中の Key + Scale の構成音を表示する
void ConfigPanel::panelTimerTick()
{
    // ★ Ver2.3: ルーティングか各エフェクトの ON/OFF が変わったらフロー図を描き直す
    int flowBits = 0, bit = 0;
    for (int i = 0; i < 8; ++i) {
        if (apvts.getRawParameterValue(juce::String("rt_") + kRouteIds[i] + "_osc")->load() > 0.5f) flowBits |= (1 << bit);
        ++bit;
        if (apvts.getRawParameterValue(juce::String("rt_") + kRouteIds[i] + "_sub")->load() > 0.5f) flowBits |= (1 << bit);
        ++bit;
    }
    static const char* kOnIds[6] = { "color_on", "ott_on", "soothe_on",
                                    "fx_cho_on", "fx_dly_on", "fx_rev_on" };
    for (int i = 0; i < 6; ++i, ++bit)
        if (apvts.getRawParameterValue(kOnIds[i])->load() > 0.5f) flowBits |= (1 << bit);
    if (apvts.getRawParameterValue("fx_amp_on")->load() > 0.5f) flowBits |= (1 << bit);

    if (flowBits != lastFlowBits)
    {
        lastFlowBits = flowBits;
        repaint(20, 286, getWidth() - 40, 150);
    }

    const int key  = juce::jlimit(0, 11, (int)apvts.getRawParameterValue("scale_key")->load());
    const int type = juce::jlimit(0, ScaleQuantizer::numScales() - 1,
                                  (int)apvts.getRawParameterValue("scale_type")->load());

    if (key == lastScaleKey && type == lastScaleType) return;

    lastScaleKey = key;
    lastScaleType = type;
    scaleNotesText = ScaleQuantizer::getNoteNames(key, type);
    repaint(20, 196, 650, 44);
}

void ConfigPanel::paint(juce::Graphics& g)
{
    drawSection(g, "VELOCITY",   20, 6, 110, WTColors::accentMod);
    drawSection(g, "VEL > N",   150, 6, 190, WTColors::accentMod);
    drawSection(g, "TRIG.RAN",  360, 6, 110, WTColors::accentMod);
    drawSection(g, "PITCH BEND", 490, 6, 190, WTColors::accentMaster);
    drawSection(g, "OVERSAMPLING", 700, 6, 180, WTColors::accentMaster);
    drawSection(g, "MASTER PITCH  /  SCALE QUANTIZE", 20, 126, 620, WTColors::accentMaster);
    drawSection(g, "APPEARANCE & SCALE", 700, 126, 460, WTColors::accentMaster);

    // ★ Ver2.0: 選択中スケールの構成音
    g.setColour(WTColors::textDim.withAlpha(0.8f));
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("NOTES", 20, 196, 60, 14, juce::Justification::centredLeft);

    g.setColour(WTColors::accentMaster);
    g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    g.drawText(scaleNotesText, 20, 210, 620, 20, juce::Justification::centredLeft);

    g.setColour(WTColors::textDim.withAlpha(0.75f));
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText("Snaps the played MIDI note + M.PITCH (-24..+24 st) to the nearest note above.",
               20, 238, 620, 16, juce::Justification::centredLeft);
    g.drawText("Modulation routed to PRF: M.Pitch is quantised as well, giving stepped pitch runs.",
               20, 254, 620, 16, juce::Justification::centredLeft);

    g.drawText("Theme changes are display-only and never affect audio processing.",
               700, 238, 460, 16, juce::Justification::centredLeft);
    g.drawText("All tabs, combos, and browsers update immediately upon theme switch.",
               700, 254, 460, 16, juce::Justification::centredLeft);

    drawSignalFlow(g, { 20, 286, getWidth() - 40, 150 });
}

// ★ V1.1.4: テーマ切替時に GUI SCALE ボタン（75%〜200%）とラベルも確実に更新する
void ConfigPanel::refreshTheme()
{
    WTPanel::refreshTheme();
    for (auto& btn : scaleButtons)
    {
        btn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        btn.setColour(juce::TextButton::textColourOffId, WTColors::text);
        btn.repaint();
    }
    scaleSelector.repaint();
}

// ==========================================================================
// ★ Ver2.2c: シグナルフローの図示
//
//   実際の処理順（BassSynthVoice::renderNextBlock と
//   WavetableAudioProcessor::processBlock）をそのまま図にしたもの。
//
//     [ボイス毎]  WT OSC -> MORPH -> DIST/SHAPER -> FILTER A/B
//                 SUB OSC ---------^        （NO FX が ON なら FILTER を迂回）
//     [マスター]  -> COLOR -> DYN(OTT/Soothe) -> FX -> GAIN -> LIMITER
//
//   タブの並びもこの順に合わせてある（MAIN / FILTER / … / COLOR / DYN / FX）。
// ==========================================================================
void ConfigPanel::drawSignalFlow(juce::Graphics& g, juce::Rectangle<int> area) const
{
    drawSection(g, "SIGNAL FLOW", area.getX(), area.getY(), area.getWidth(), WTColors::accentMaster);

    // ★ Ver2.3a: 文字が小さくて読みづらかったので、箱・フォントとも拡大した
    const auto r = area.withTrimmedTop(22).toFloat();
    const float boxH  = 28.0f;
    const float yOsc  = r.getY() + 26.0f;
    const float ySub  = r.getY() + 80.0f;

    const auto cOsc = WTColors::accentOsc;
    const auto cSub = WTColors::accentEnv;
    const auto cOff = WTColors::grid;

    auto box = [&](float x, float w, float y, const char* txt, juce::Colour col, bool live)
    {
        juce::Rectangle<float> b(x, y - boxH * 0.5f, w, boxH);
        g.setColour(live ? col.withAlpha(0.18f) : cOff.withAlpha(0.08f));
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(live ? col : cOff);
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.setColour(live ? WTColors::text : WTColors::textDim.withAlpha(0.5f));
        g.drawText(txt, b, juce::Justification::centred, false);
        return b;
    };

    auto wire = [&](float x1, float y, float x2, juce::Colour col)
    {
        g.setColour(col.withAlpha(0.8f));
        g.drawLine(x1, y, x2, y, 1.5f);
        juce::Path head;
        head.addTriangle(x2, y, x2 - 5.5f, y - 3.6f, x2 - 5.5f, y + 3.6f);
        g.fillPath(head);
    };

    auto on = [&](const char* id) { return apvts.getRawParameterValue(id)->load() > 0.5f; };

    // 段の定義。live = その段が実際に音へ効いているか。
    struct Stage { const char* name; const char* rtId; const char* onId; float w; };
    const Stage stages[] = {
        { "MORPH",  nullptr,       nullptr,     70.0f },
        { "DIST",   "dst",         nullptr,     58.0f },
        { "FILTER", "flt",         nullptr,     70.0f },
        { "COLOR",  nullptr,       "color_on",  66.0f },
        { "OTT",    "ott",         "ott_on",    52.0f },
        { "SOOTHE", "sth",         "soothe_on", 72.0f },
        { "CHORUS", "cho",         "fx_cho_on", 72.0f },
        { "DELAY",  "dly",         "fx_dly_on", 62.0f },
        { "REVERB", "rev",         "fx_rev_on", 72.0f },
        { "AMP",    "amp",         "fx_amp_on", 52.0f }
    };
    constexpr int kNumStages = 10;

    const float x0 = r.getX() + 4.0f;
    const float srcW = 78.0f, gap = 10.0f;

    auto oscSrc = box(x0, srcW, yOsc, "WT OSC",  cOsc, true);
    auto subSrc = box(x0, srcW, ySub, "SUB OSC", cSub, true);

    float x = oscSrc.getRight() + gap;
    float lastOsc = oscSrc.getRight(), lastSub = subSrc.getRight();

    for (int i = 0; i < kNumStages; ++i)
    {
        const auto& st = stages[i];
        const bool effectOn = (st.onId == nullptr) || on(st.onId);
        // COLOR / MORPH は本線専用（畳み込みの複製が重いため SUB へは出さない）
        const bool toOsc = effectOn && (st.rtId == nullptr ? true
                                        : on((juce::String("rt_") + st.rtId + "_osc").toRawUTF8()));
        const bool toSub = effectOn && (st.rtId == nullptr ? false
                                        : on((juce::String("rt_") + st.rtId + "_sub").toRawUTF8()));

        auto bo = box(x, st.w, yOsc, st.name, cOsc, toOsc);
        auto bs = box(x, st.w, ySub, st.name, cSub, toSub);
        wire(lastOsc + 1.0f, yOsc, bo.getX() - 1.0f, toOsc ? cOsc : cOff);
        wire(lastSub + 1.0f, ySub, bs.getX() - 1.0f, toSub ? cSub : cOff);
        lastOsc = bo.getRight(); lastSub = bs.getRight();
        x = bo.getRight() + gap;
    }

    // 合流 -> GAIN -> LIMITER
    auto gain = box(x, 58.0f, (yOsc + ySub) * 0.5f, "GAIN", WTColors::accentMaster, true);
    wire(lastOsc + 1.0f, yOsc, gain.getX() - 1.0f, cOsc);
    wire(lastSub + 1.0f, ySub, gain.getX() - 1.0f, cSub);
    g.setColour(WTColors::accentMaster.withAlpha(0.8f));
    g.drawLine(gain.getX() - 1.0f, yOsc, gain.getX() - 1.0f, ySub, 1.5f);

    auto lim = box(gain.getRight() + gap, 74.0f, gain.getCentreY(), "LIMITER", WTColors::accentMaster, true);
    wire(gain.getRight() + 1.0f, gain.getCentreY(), lim.getX() - 1.0f, WTColors::accentMaster);

    // 凡例
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.setColour(WTColors::textDim.withAlpha(0.85f));
    g.drawText("Lit = the effect is ON and routed to that bus.   Dim = not applied.   "
               "MORPH and COLOR are main-path only.",
               (int)r.getX(), (int)ySub + 26, 1000, 14, juce::Justification::centredLeft, false);
}

void ConfigPanel::resized()
{
    placeKnob(velSmoothK, velSmoothL, 36, 30);

    placeKnob(velGateNK,      velGateNL,      160, 30);
    placeKnob(velGateSmoothK, velGateSmoothL, 238, 30);

    placeKnob(trigRanSmoothK, trigRanSmoothL, 376, 30);

    placeKnob(pbUpK,   pbUpL,   500, 30);
    placeKnob(pbDownK, pbDownL, 578, 30);
    placeCombo(oversamplingL, oversamplingC, 700, 34, 180);


    // ★ Ver2.0: スケール量子化 (横一線に美しく整列)
    scaleOn->setBounds(20, 164, 145, 24);

    scaleKeyL.setBounds(175, 148, 65, 14);
    scaleKeyC.setBounds(175, 164, 65, 24);

    scaleTypeL.setBounds(250, 148, 320, 14);
    scaleSelector.setBounds(250, 164, 320, 24);

    themeL.setBounds(700, 148, 180, 14);
    themeC.setBounds(700, 164, 180, 24);

    scaleLabel.setBounds(900, 148, 230, 14);
    const int btnW = 42, btnH = 24, gap = 4;
    for (int i = 0; i < 5; ++i)
        scaleButtons[(size_t)i].setBounds(900 + i * (btnW + gap), 164, btnW, btnH);
}

void ConfigPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
}
