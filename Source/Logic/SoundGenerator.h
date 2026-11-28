// ==============================================================================
// Source/Logic/SoundGenerator.h
// ==============================================================================
#pragma once
#include <JuceHeader.h>
#include <random>
#include "../PluginProcessor.h"

class SoundGenerator
{
public:
    enum class Category {
        Bass,
        Brass,
        Leads,
        Mallets,
        Organ,
        Pads,
        Plucks
    };

    static juce::String generate(WavetableAudioProcessor& processor, int categoryMask = 0x7F)
    {
        std::vector<Category> allowed;
        if ((categoryMask & (1 << 0)) != 0) allowed.push_back(Category::Bass);
        if ((categoryMask & (1 << 1)) != 0) allowed.push_back(Category::Brass);
        if ((categoryMask & (1 << 2)) != 0) allowed.push_back(Category::Leads);
        if ((categoryMask & (1 << 3)) != 0) allowed.push_back(Category::Mallets);
        if ((categoryMask & (1 << 4)) != 0) allowed.push_back(Category::Organ);
        if ((categoryMask & (1 << 5)) != 0) allowed.push_back(Category::Pads);
        if ((categoryMask & (1 << 6)) != 0) allowed.push_back(Category::Plucks);

        if (allowed.empty())
        {
            allowed = { Category::Bass, Category::Brass, Category::Leads, Category::Mallets, Category::Organ, Category::Pads, Category::Plucks };
        }

        std::random_device rd;
        std::mt19937 gen(rd());

        // 許可されたカテゴリからランダムに1つ選定
        std::uniform_int_distribution<size_t> catDist(0, allowed.size() - 1);
        Category category = allowed[catDist(gen)];

        auto setParam = [&](const juce::String& paramId, float value) {
            if (auto* param = processor.getAPVTS().getParameter(paramId)) {
                param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(value));
            }
        };

        auto rFloat = [&](float minVal, float maxVal) -> float {
            std::uniform_real_distribution<float> d(minVal, maxVal);
            return d(gen);
        };

        auto rChoice = [&](const std::vector<int>& items) -> int {
            std::uniform_int_distribution<size_t> d(0, items.size() - 1);
            return items[d(gen)];
        };

        auto rChoiceStr = [&](const std::vector<juce::String>& items) -> juce::String {
            std::uniform_int_distribution<size_t> d(0, items.size() - 1);
            return items[d(gen)];
        };

        // --- 全カテゴリ共通ルールの適用 ---
        // ARP & Color は使用しない
        setParam("main_arp_on", 0.0f);
        setParam("color_on", 0.0f);
        setParam("color_mix", 0.0f);

        // FX Delay & Reverb は 0〜5% 以内
        setParam("fx_dly_on", 1.0f);
        setParam("fx_dly_mix", rFloat(0.0f, 0.05f));
        setParam("fx_rev_on", 1.0f);
        setParam("fx_rev_mix", rFloat(0.0f, 0.05f));

        // OTT は最大 30%
        setParam("ott_on", 1.0f);
        setParam("ott_depth", rFloat(0.05f, 0.30f));
        setParam("soothe_on", 0.0f); // 基本オフでクリアに

        // マスターゲイン & リミッター
        setParam("m_gain", 0.75f);
        setParam("limit_on", 1.0f);
        setParam("limit_ceil", -0.3f);
        setParam("m_pitch", 0.0f);
        setParam("m_vib", 0.0f);

        // 基本シェイパー・ドライブ・FM のリセット（前プリセット残留防止）
        setParam("osc_fm", 0.0f);
        setParam("dist_drive", 1.0f);
        setParam("shp_amt", 0.0f);

        // モッドマトリクスの初期化 (クリーンアップ)
        for (int s = 0; s < WavetableAudioProcessor::kNumMatrixSlots; ++s) {
            setParam("matrix_src_" + juce::String(s), 0.0f);
            setParam("matrix_dest_" + juce::String(s), 0.0f);
            setParam("matrix_amt_" + juce::String(s), 0.0f);
            setParam("matrix_bip_" + juce::String(s), 0.0f);
        }

        // 基本オシレータ
        setParam("osc_on", 1.0f);
        setParam("osc_level", 0.85f);
        setParam("osc_pitch", 0.0f);

        juce::String catName = "";
        int wtIndex = 0;
        juce::String embeddedWtName = "";

        // 75%の確率で組み込みWavetable(BinaryData)を使用し、25%で基本ファクトリー波形を使用
        auto pickWavetable = [&](const std::vector<int>& factoryChoices, const std::vector<juce::String>& embeddedChoices)
        {
            if (!embeddedChoices.empty() && rFloat(0.0f, 1.0f) < 0.75f)
            {
                embeddedWtName = rChoiceStr(embeddedChoices);
                wtIndex = -1;
            }
            else
            {
                embeddedWtName = "";
                wtIndex = rChoice(factoryChoices);
            }
        };

        switch (category)
        {
        case Category::Bass:
        {
            catName = "Bass";
            setParam("max_voices", 1.0f);
            // 倍音豊かなファクトリーテーブル + 組み込みWavetable
            pickWavetable(
                { 0, 1, 4, 8 },
                { "Deep_Saw.wav", "ESW_Growl_Roar.wav", "Growl_11.wav", "Growl_We_Wow.wav",
                  "Dist_Tube.wav", "Square_Saw_I.wav", "Shaper_Wave6.wav",
                  "ESW_Digital_Simple_Formant.wav", "FM_13.wav", "ESW_FM_Advanced.wav", "Saw_Collection.wav" }
            );
            setParam("osc_pos", rFloat(0.0f, 1.0f));

            // オシレータ: モノラル〜引き締まったユニゾン
            int uni = rChoice({ 1, 1, 1, 2 });
            setParam("osc_uni", (float)uni);
            setParam("osc_detune", uni == 1 ? 0.0f : rFloat(0.05f, 0.12f));
            setParam("osc_width", 0.0f); // 低域モノラル保護
            setParam("osc_drift", rFloat(0.0f, 0.15f));
            setParam("osc_pitch", 0.0f); // SubPitch/OscPitch 共に 0st

            // Morph: Sync または PWM
            setParam("osc_morph_a_mode", (float)rChoice({ 2, 3 })); // 2: PWM, 3: Sync
            setParam("osc_morph_a_amt", rFloat(0.1f, 0.5f));
            setParam("osc_morph_b_mode", 0.0f);
            setParam("osc_morph_c_mode", 0.0f);

            // Sub: 100% 活用 (Sine or Triangle, 0st)
            setParam("sub_on", 1.0f);
            setParam("sub_wave", (float)rChoice({ 0, 1 })); // 0: Sine, 1: Triangle
            setParam("sub_vol", rFloat(0.65f, 0.90f));
            setParam("sub_pitch", 0.0f); // SubPitch/OscPitch 共に 0st

            // ドライブ、シェイパー、ゲイン指定値
            setParam("dist_drive", rFloat(4.0f, 8.5f)); // Drive: 4〜8.5x
            setParam("shp_amt", rFloat(0.25f, 0.75f));  // Shaper: 25〜75%
            setParam("m_gain", rFloat(0.75f, 0.95f));   // Gain: 75〜95%

            // 歯切れのよいアンプ ADSR
            setParam("a_atk", rFloat(0.0005f, 0.005f)); // 0.5〜5ms
            setParam("a_dec", rFloat(0.12f, 0.38f));    // 120〜380ms
            setParam("a_sus", rFloat(0.0f, 0.45f));
            setParam("a_rel", rFloat(0.02f, 0.12f));    // 20〜120ms

            // フィルター: LPF 24dB または Ladder
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", (float)rChoice({ 0, 5 })); // 0: LPF24, 5: Ladder
            setParam("flt_a_slope", 1.0f); // 24dB
            setParam("flt_a_cutoff", rFloat(90.0f, 650.0f));
            setParam("flt_a_res", rFloat(0.1f, 0.35f));
            setParam("flt_a_env_amt", rFloat(0.25f, 0.65f));

            setParam("f_a_atk", 0.001f);
            setParam("f_a_dec", rFloat(0.12f, 0.35f));
            setParam("f_a_sus", 0.0f);
            setParam("f_a_rel", 0.08f);

            // ピッチ
            setParam("osc_pdecay_amt", 0.0f);
            setParam("osc_pdecay_time", 10.0f);
            setParam("m_glide", rFloat(0.0f, 25.0f)); // タイトなグライド
            setParam("m_legato", 1.0f);

            // FX: Chorus と Amp 使用可
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.0f, 0.18f));
            setParam("fx_amp_on", 1.0f);
            setParam("fx_amp_drive", rFloat(0.1f, 0.35f));
            setParam("fx_amp_mix", rFloat(0.2f, 0.6f));

            // OTT: プリセット「ClassicOTT」ベース + 指定レンジ
            setParam("ott_on", 1.0f);
            setParam("ott_time", 0.45f);
            setParam("ott_up", 0.60f);
            setParam("ott_down", 0.70f);
            setParam("ott_gate", -45.0f);
            setParam("ott_xlo", 140.0f);
            setParam("ott_xhi", 3800.0f);
            setParam("ott_up_lo", 0.60f);
            setParam("ott_dn_lo", 0.75f);
            setParam("ott_up_mid", 0.40f);
            setParam("ott_dn_mid", 0.70f);
            setParam("ott_up_hi", 0.15f);
            setParam("ott_dn_hi", 0.60f);
            setParam("ott_depth", rFloat(0.50f, 1.0f));  // Depth: 50〜100%
            setParam("ott_gain", rFloat(5.0f, 10.0f));   // OutGain: 5〜10dB
            setParam("ott_g_lo", rFloat(3.0f, 9.0f));    // LoGain: 3〜9dB
            setParam("ott_g_mid", rFloat(6.0f, 8.0f));   // MidGain: 6〜8dB
            setParam("ott_g_hi", rFloat(4.0f, 10.0f));   // HighGain: 4〜10dB

            // 定番モジュレーション (LFO1 -> Cutoff)
            setParam("lfo1_on", 1.0f);
            setParam("lfo1_wave", 0.0f); // Sine
            setParam("lfo1_rate", 2.0f);
            setParam("matrix_src_0", 4.0f);  // LFO1
            setParam("matrix_dest_0", 9.0f); // Cutoff A
            setParam("matrix_amt_0", rFloat(0.05f, 0.18f));
            break;
        }

        case Category::Brass:
        {
            bool isPolyBrass = (rChoice({ 0, 1, 1 }) != 0); // 約67%でPoly Brass、約33%でMono Brass
            catName = isPolyBrass ? "Poly Brass" : "Brass";
            setParam("max_voices", isPolyBrass ? (float)rChoice({ 6, 8, 12 }) : 1.0f);

            // 金管系ファクトリーテーブル + 組み込みWavetable
            pickWavetable(
                { 1, 5, 6, 11 },
                { "Deep_Saw.wav", "Saw_Collection.wav", "ESW_D_Saw.wav",
                  "Square_Saw_I.wav", "Dist_Tube.wav", "Shaper_Wave6.wav" }
            );
            setParam("osc_pos", rFloat(0.1f, 0.9f));

            // オシレータ: 3〜5ボイスの広がり
            setParam("osc_uni", (float)rChoice({ 3, 4, 5 }));
            setParam("osc_detune", rFloat(0.15f, 0.25f));
            setParam("osc_width", rFloat(0.6f, 0.85f));
            setParam("osc_drift", rFloat(0.05f, 0.20f));

            // Morph: Bend
            setParam("osc_morph_a_mode", 1.0f); // Bend
            setParam("osc_morph_a_amt", rFloat(-0.25f, 0.25f));
            setParam("osc_morph_b_mode", 0.0f);
            setParam("osc_morph_c_mode", 0.0f);

            // Sub: 控えめ
            setParam("sub_on", 1.0f);
            setParam("sub_wave", 1.0f); // Triangle
            setParam("sub_vol", rFloat(0.15f, 0.30f));
            setParam("sub_pitch", -12.0f);

            // アンプ ADSR: アタック 10〜35ms
            setParam("a_atk", rFloat(0.010f, 0.035f));
            setParam("a_dec", rFloat(0.35f, 0.80f));
            setParam("a_sus", rFloat(0.65f, 0.90f));
            setParam("a_rel", rFloat(0.20f, 0.45f));

            // ★ フィルター: Attack 15〜50ms のプランジ効果を強調！
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f); // LPF
            setParam("flt_a_slope", (float)rChoice({ 0, 1 })); // 12dB or 24dB
            setParam("flt_a_cutoff", rFloat(350.0f, 1100.0f));
            setParam("flt_a_res", rFloat(0.15f, 0.40f));
            setParam("flt_a_env_amt", rFloat(0.40f, 0.75f)); // 力強い開き

            // フィルター ADSR (ここがブラス特有のプランジの要！)
            setParam("f_a_atk", rFloat(0.015f, 0.050f)); // ★ 15〜50ms
            setParam("f_a_dec", rFloat(0.15f, 0.40f));
            setParam("f_a_sus", rFloat(0.2f, 0.5f));
            setParam("f_a_rel", 0.30f);

            // ピッチ (Poly時はレガート・グライドオフで和音を綺麗に鳴らす)
            setParam("osc_pdecay_amt", 0.0f);
            setParam("osc_pdecay_time", 10.0f);
            setParam("m_glide", isPolyBrass ? 0.0f : rFloat(0.0f, 20.0f));
            setParam("m_legato", isPolyBrass ? 0.0f : 1.0f);

            // FX: 軽いコーラスとウォームなアンプ
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.10f, 0.25f));
            setParam("fx_amp_on", 1.0f);
            setParam("fx_amp_drive", rFloat(0.05f, 0.20f));
            setParam("fx_amp_mix", rFloat(0.15f, 0.35f));

            // Mod: LFO1 -> WT Pos
            setParam("lfo1_on", 1.0f);
            setParam("lfo1_wave", 0.0f);
            setParam("lfo1_rate", 0.5f);
            setParam("matrix_src_0", 4.0f);
            setParam("matrix_dest_0", 1.0f); // WT Pos
            setParam("matrix_amt_0", rFloat(0.08f, 0.16f));
            break;
        }

        case Category::Leads:
        {
            catName = "Lead";
            setParam("max_voices", (float)rChoice({ 1, 1, 8 }));
            // リード系ファクトリーテーブル + 組み込みWavetable
            pickWavetable(
                { 1, 2, 3, 7 },
                { "Saw_Collection.wav", "ESW_D_Saw.wav", "Square_Saw_I.wav", "Deep_Saw.wav",
                  "Electric_Guitar.wav", "Circle_VPS.wav", "Dist_Tube.wav",
                  "FM_13.wav", "ESW_FM_Advanced.wav", "Vocal_Ayee_Ahh_02.wav", "ESW_Digital_Simple_Formant.wav" }
            );
            setParam("osc_pos", rFloat(0.0f, 1.0f));

            // オシレータ: 3〜7ボイスの太いリード
            setParam("osc_uni", (float)rChoice({ 3, 5, 7 }));
            setParam("osc_detune", rFloat(0.12f, 0.28f));
            setParam("osc_width", rFloat(0.4f, 0.7f));
            setParam("osc_drift", rFloat(0.05f, 0.15f));

            // Morph: Sync
            setParam("osc_morph_a_mode", 3.0f); // Sync
            setParam("osc_morph_a_amt", rFloat(0.2f, 0.7f));
            setParam("osc_morph_b_mode", 0.0f);
            setParam("osc_morph_c_mode", 0.0f);

            // Sub
            setParam("sub_on", 1.0f);
            setParam("sub_wave", 2.0f); // Square
            setParam("sub_vol", rFloat(0.25f, 0.45f));
            setParam("sub_pitch", -12.0f);

            // アンプ ADSR
            setParam("a_atk", rFloat(0.001f, 0.015f));
            setParam("a_dec", rFloat(0.40f, 1.20f));
            setParam("a_sus", rFloat(0.60f, 0.95f));
            setParam("a_rel", rFloat(0.12f, 0.35f));

            // フィルター: 抜けの良い高めカットオフ
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f);
            setParam("flt_a_slope", 1.0f);
            setParam("flt_a_cutoff", rFloat(1200.0f, 5000.0f));
            setParam("flt_a_res", rFloat(0.15f, 0.35f));
            setParam("flt_a_env_amt", rFloat(0.15f, 0.45f));

            setParam("f_a_atk", 0.002f);
            setParam("f_a_dec", 0.25f);
            setParam("f_a_sus", 0.5f);
            setParam("f_a_rel", 0.20f);

            // ★ ピッチエンベロープ: P.Decay (-12st〜-6st), P.Time (100ms〜250ms)
            setParam("osc_pdecay_amt", (float)rChoice({ -12, -9, -7, -6 }));
            setParam("osc_pdecay_time", rFloat(100.0f, 250.0f));
            setParam("m_glide", rFloat(50.0f, 140.0f)); // スムーズなポルタメント
            setParam("m_legato", 1.0f);

            // FX: 軽いChorus
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.10f, 0.22f));
            setParam("fx_amp_on", 1.0f);
            setParam("fx_amp_drive", rFloat(0.05f, 0.25f));
            setParam("fx_amp_mix", rFloat(0.2f, 0.5f));

            // Mod: LFO1 -> ビブラート準備
            setParam("lfo1_on", 1.0f);
            setParam("lfo1_wave", 0.0f);
            setParam("lfo1_rate", 5.2f);
            break;
        }

        case Category::Mallets:
        {
            catName = "Mallet";
            setParam("max_voices", 12.0f);
            // ベル・打楽器・FMテーブル + 組み込みWavetable
            pickWavetable(
                { 0, 4, 12 },
                { "Digital_Bell_03.wav", "FM_13.wav", "ESW_FM_Advanced.wav",
                  "Mechanic_Pluck.wav", "Circle_VPS.wav", "Electric_Guitar.wav" }
            );
            setParam("osc_pos", rFloat(0.0f, 0.8f));

            setParam("osc_uni", 1.0f);
            setParam("osc_detune", 0.0f);
            setParam("osc_width", 0.5f);
            setParam("osc_drift", 0.02f);

            // Morph: FM
            setParam("osc_morph_a_mode", 0.0f);
            setParam("osc_fm", rFloat(0.2f, 0.6f));
            setParam("osc_fm_wave", 0.0f); // Sine FM

            // Sub: ボディ鳴り
            setParam("sub_on", 1.0f);
            setParam("sub_wave", 0.0f); // Sine
            setParam("sub_vol", rFloat(0.4f, 0.7f));
            setParam("sub_pitch", 0.0f);

            // ★ アンプ ADSR: 極小アタック、サスティンゼロ、Decay/Release 300〜800ms
            setParam("a_atk", rFloat(0.0001f, 0.002f)); // 0.1〜2ms
            float decTime = rFloat(0.30f, 0.75f);
            setParam("a_dec", decTime);
            setParam("a_sus", 0.0f);                    // サスティンゼロ
            setParam("a_rel", decTime);

            // フィルター
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f);
            setParam("flt_a_slope", 0.0f); // 12dB
            setParam("flt_a_cutoff", rFloat(900.0f, 2800.0f));
            setParam("flt_a_res", rFloat(0.2f, 0.5f));
            setParam("flt_a_env_amt", rFloat(0.4f, 0.75f));

            setParam("f_a_atk", 0.0001f);
            setParam("f_a_dec", rFloat(0.08f, 0.20f));
            setParam("f_a_sus", 0.0f);
            setParam("f_a_rel", 0.15f);

            // ★ ピッチ: コツッとしたマレット打撃アタック音
            setParam("osc_pdecay_amt", (float)rChoice({ 12, 19, 24 }));
            setParam("osc_pdecay_time", rFloat(12.0f, 28.0f)); // 12〜28ms
            setParam("m_glide", 0.0f);
            setParam("m_legato", 0.0f);

            // FX
            setParam("fx_cho_on", 0.0f);
            setParam("fx_amp_on", 0.0f);
            break;
        }

        case Category::Organ:
        {
            catName = "Organ";
            setParam("max_voices", 12.0f);
            // ドローバーオルガンテーブル + 組み込みWavetable
            pickWavetable(
                { 0, 10 },
                { "ESW_Real_Organ_01.wav", "Square_Saw_I.wav", "Circle_VPS.wav", "Vocal_Ahhh_01.wav" }
            );
            setParam("osc_pos", rFloat(0.2f, 1.0f));

            setParam("osc_uni", 1.0f);
            setParam("osc_detune", 0.0f);
            setParam("osc_width", 0.5f);
            setParam("osc_drift", 0.0f);

            // Sub: 888000000 の低域ドローバー
            setParam("sub_on", 1.0f);
            setParam("sub_wave", 0.0f); // Sine
            setParam("sub_vol", 0.65f);
            setParam("sub_pitch", -12.0f);

            // ★ アンプ ADSR: 高サスティン (1.0)、即座なアタック
            setParam("a_atk", rFloat(0.002f, 0.008f));
            setParam("a_dec", 0.05f);
            setParam("a_sus", 1.0f); // フルサスティン
            setParam("a_rel", rFloat(0.015f, 0.045f));

            // フィルター: フルオープン
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f);
            setParam("flt_a_slope", 0.0f);
            setParam("flt_a_cutoff", 18000.0f); // 全開
            setParam("flt_a_res", 0.0f);
            setParam("flt_a_env_amt", 0.0f);

            // ピッチ
            setParam("osc_pdecay_amt", 0.0f);
            setParam("osc_pdecay_time", 10.0f);
            setParam("m_glide", 0.0f);
            setParam("m_legato", 0.0f);

            // ★ FX: ロータリースピーカー再現コーラス
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.35f, 0.50f));
            setParam("fx_cho_speed", rFloat(3.5f, 6.0f));
            setParam("fx_cho_depth", 0.6f);
            setParam("fx_amp_on", 1.0f);
            setParam("fx_amp_drive", 0.15f);
            setParam("fx_amp_mix", 0.4f);
            break;
        }

        case Category::Pads:
        {
            catName = "Pad";
            setParam("max_voices", 12.0f);
            // 豊かに広がるパッドテーブル + 組み込みWavetable
            pickWavetable(
                { 0, 1, 3, 5, 6, 7, 10, 11, 13 },
                { "Vocal_Ahhh_01.wav", "Vocal_Ayee_Ahh_02.wav", "Vocal_AhWoYeYo.wav",
                  "ESW_D_Saw.wav", "Saw_Collection.wav", "Circle_VPS.wav",
                  "Digital_Bell_03.wav", "ESW_Real_Organ_01.wav", "Deep_Saw.wav" }
            );
            setParam("osc_pos", rFloat(0.0f, 1.0f));

            // ★ オシレータ: 5〜9ボイス、深いデチューン、最大幅
            setParam("osc_uni", (float)rChoice({ 5, 7, 9 }));
            setParam("osc_detune", rFloat(0.25f, 0.45f));
            setParam("osc_width", rFloat(0.75f, 1.0f)); // 極限のステレオ感
            setParam("osc_drift", rFloat(0.10f, 0.25f));

            // Morph: PWM または Fold
            setParam("osc_morph_a_mode", (float)rChoice({ 2, 5 }));
            setParam("osc_morph_a_amt", rFloat(0.2f, 0.65f));

            // Sub
            setParam("sub_on", 1.0f);
            setParam("sub_wave", 0.0f);
            setParam("sub_vol", rFloat(0.30f, 0.50f));
            setParam("sub_pitch", -12.0f);

            // ★ アンプ ADSR: スムーズな立ち上がり (300ms〜2.00s)、ロングリリース (800ms〜2.5s)
            setParam("a_atk", rFloat(0.35f, 1.80f));
            setParam("a_dec", rFloat(1.20f, 2.80f));
            setParam("a_sus", rFloat(0.55f, 0.80f));
            setParam("a_rel", rFloat(0.85f, 2.40f));

            // フィルター: 暖かく閉じてLFOでゆっくり呼吸
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f);
            setParam("flt_a_slope", 1.0f); // 24dB
            setParam("flt_a_cutoff", rFloat(250.0f, 750.0f));
            setParam("flt_a_res", rFloat(0.05f, 0.22f));
            setParam("flt_a_env_amt", rFloat(0.15f, 0.40f));

            setParam("f_a_atk", rFloat(0.50f, 1.80f));
            setParam("f_a_dec", 1.50f);
            setParam("f_a_sus", 0.50f);
            setParam("f_a_rel", 1.50f);

            // ピッチ
            setParam("osc_pdecay_amt", 0.0f);
            setParam("osc_pdecay_time", 10.0f);
            setParam("m_glide", 0.0f);
            setParam("m_legato", 0.0f);

            // FX: 豊かなコーラス
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.20f, 0.40f));
            setParam("fx_amp_on", 0.0f);

            // ★ モジュレーション: 極遅 LFO1 -> Cutoff
            setParam("lfo1_on", 1.0f);
            setParam("lfo1_wave", 0.0f);
            setParam("lfo1_rate", rFloat(0.08f, 0.25f)); // 超スロー
            setParam("matrix_src_0", 4.0f);              // LFO1
            setParam("matrix_dest_0", 9.0f);             // Cutoff A
            setParam("matrix_amt_0", rFloat(0.20f, 0.45f));
            setParam("matrix_bip_0", 1.0f);
            break;
        }

        case Category::Plucks:
        {
            catName = "Pluck";
            setParam("max_voices", 12.0f);
            // プラック系ファクトリーテーブル + 組み込みWavetable
            pickWavetable(
                { 1, 2, 4, 7 },
                { "ESW_FM_Advanced.wav", "Mechanic_Pluck.wav", "Digital_Bell_03.wav",
                  "FM_13.wav", "Electric_Guitar.wav", "Circle_VPS.wav",
                  "Square_Saw_I.wav", "ESW_Digital_Simple_Formant.wav", "Saw_Collection.wav" }
            );
            setParam("osc_pos", rFloat(0.0f, 0.9f));

            setParam("osc_uni", (float)rChoice({ 1, 2, 3 }));
            setParam("osc_detune", rFloat(0.08f, 0.18f));
            setParam("osc_width", rFloat(0.3f, 0.6f));
            setParam("osc_drift", 0.05f);

            // Morph
            setParam("osc_morph_a_mode", 0.0f);

            // Sub: 控えめ
            setParam("sub_on", 0.0f);

            // ★ アンプ ADSR: 鋭いアタック、サスティンゼロ、Decay 200〜600ms
            setParam("a_atk", rFloat(0.0005f, 0.003f)); // 0.5〜3ms
            float decTime = rFloat(0.22f, 0.55f);
            setParam("a_dec", decTime);
            setParam("a_sus", 0.0f);                    // サスティンゼロ
            setParam("a_rel", decTime);

            // ★ フィルター: 閉じ気味のCutoffからエンベロープで一気に開く！
            setParam("flt_a_on", 1.0f);
            setParam("flt_b_on", 0.0f);
            setParam("flt_a_type", 0.0f);
            setParam("flt_a_slope", 1.0f); // 24dB
            setParam("flt_a_cutoff", rFloat(120.0f, 400.0f));
            setParam("flt_a_res", rFloat(0.10f, 0.35f));
            setParam("flt_a_env_amt", rFloat(0.55f, 0.88f)); // 強力なプラック感

            setParam("f_a_atk", 0.0005f);
            setParam("f_a_dec", rFloat(0.12f, 0.32f));
            setParam("f_a_sus", 0.0f);
            setParam("f_a_rel", 0.20f);

            // ピッチ
            setParam("osc_pdecay_amt", 0.0f);
            setParam("osc_pdecay_time", 10.0f);
            setParam("m_glide", 0.0f);
            setParam("m_legato", 0.0f);

            // FX: 軽いコーラス
            setParam("fx_cho_on", 1.0f);
            setParam("fx_cho_mix", rFloat(0.10f, 0.25f));
            setParam("fx_amp_on", 0.0f);
            break;
        }
        }

        // ウェーブテーブルのロード
        if (embeddedWtName.isNotEmpty())
        {
            processor.loadEmbeddedWavetable(embeddedWtName);
            setParam("osc_wave", -1.0f);
        }
        else
        {
            setParam("osc_wave", (float)wtIndex);
            processor.loadFactoryWavetable(wtIndex);
        }

        // 生成プリセット名の決定
        std::uniform_int_distribution<int> numDist(1, 99);
        juce::String presetName = "[Gen] " + catName + " " + juce::String::formatted("%02d", numDist(gen));
        processor.lastSelectedPresetName = presetName;

        // UIリフレッシュフラグ
        processor.presetLoadedFlag.store(true);

        return presetName;
    }
};
