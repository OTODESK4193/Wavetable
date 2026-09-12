// ==========================================
// File: FxPresets.h
// 各 FX / OTT の汎用プリセット。
//   LIFT-X の CurveEditor "CURVES" ボタンと同じ考え方で、
//   ボタンを押すとポップアップメニューが出て、選ぶと関連パラメータを一括適用する。
//
//   - APVTS のパラメータを setValueNotifyingHost() で書き換えるだけなので、
//     ホストのオートメーション / Undo とも整合する
//   - ここに無いパラメータは触らない（Mix だけ残したい、といった使い方ができる）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <vector>
#include <utility>

namespace FxPresets
{
    struct Entry
    {
        const char* id;
        float value;
    };

    struct Preset
    {
        const char* name;
        std::vector<Entry> values;
    };

    // ------------------------------------------
    // 適用
    // ------------------------------------------
    inline void apply(juce::AudioProcessorValueTreeState& apvts, const Preset& p)
    {
        for (const auto& e : p.values)
        {
            if (auto* prm = apvts.getParameter(e.id))
            {
                const auto& range = prm->getNormalisableRange();
                const float v = juce::jlimit((float)range.start, (float)range.end, e.value);
                prm->beginChangeGesture();
                prm->setValueNotifyingHost(range.convertTo0to1(v));
                prm->endChangeGesture();
            }
        }
    }

    // ------------------------------------------
    // CHORUS (10 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& chorus()
    {
        static const std::vector<Preset> p = {
            { "Subtle Dimension",   { {"fx_cho_on",1}, {"fx_cho_mix",0.35f}, {"fx_cho_depth",0.25f}, {"fx_cho_speed",0.40f}, {"fx_cho_width",1.00f}, {"fx_cho_tone",0.50f} } },
            { "Classic Ensemble",   { {"fx_cho_on",1}, {"fx_cho_mix",0.50f}, {"fx_cho_depth",0.50f}, {"fx_cho_speed",0.60f}, {"fx_cho_width",0.85f}, {"fx_cho_tone",0.50f} } },
            { "Wide Stereo Spread", { {"fx_cho_on",1}, {"fx_cho_mix",0.60f}, {"fx_cho_depth",0.65f}, {"fx_cho_speed",0.35f}, {"fx_cho_width",1.00f}, {"fx_cho_tone",0.65f} } },
            { "80s Synthwave",      { {"fx_cho_on",1}, {"fx_cho_mix",0.45f}, {"fx_cho_depth",0.70f}, {"fx_cho_speed",0.85f}, {"fx_cho_width",0.90f}, {"fx_cho_tone",0.80f} } },
            { "Deep Rotary Swirl",  { {"fx_cho_on",1}, {"fx_cho_mix",0.70f}, {"fx_cho_depth",0.80f}, {"fx_cho_speed",1.20f}, {"fx_cho_width",0.95f}, {"fx_cho_tone",0.45f} } },
            { "Slow Warm Drift",    { {"fx_cho_on",1}, {"fx_cho_mix",0.50f}, {"fx_cho_depth",0.85f}, {"fx_cho_speed",0.15f}, {"fx_cho_width",0.75f}, {"fx_cho_tone",0.35f} } },
            { "Bass Stereoizer",    { {"fx_cho_on",1}, {"fx_cho_mix",0.40f}, {"fx_cho_depth",0.30f}, {"fx_cho_speed",0.50f}, {"fx_cho_width",0.60f}, {"fx_cho_tone",0.40f} } },
            { "Fast Flutter",       { {"fx_cho_on",1}, {"fx_cho_mix",0.55f}, {"fx_cho_depth",0.40f}, {"fx_cho_speed",4.50f}, {"fx_cho_width",0.80f}, {"fx_cho_tone",0.60f} } },
            { "Dark Lo-Fi Chorus",  { {"fx_cho_on",1}, {"fx_cho_mix",0.65f}, {"fx_cho_depth",0.75f}, {"fx_cho_speed",0.25f}, {"fx_cho_width",0.70f}, {"fx_cho_tone",0.20f} } },
            { "Off",                { {"fx_cho_on",0}, {"fx_cho_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // DELAY (10 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& delay()
    {
        static const std::vector<Preset> p = {
            { "Modern Ping-Pong (1/8D)", { {"fx_dly_on",1}, {"fx_dly_sync",6}, {"fx_dly_time",0.375f}, {"fx_dly_fb",0.55f}, {"fx_dly_mix",0.40f}, {"fx_dly_damp",0.35f}, {"fx_dly_duck",0.30f}, {"fx_dly_pingpong",1} } },
            { "Tight Slapback",          { {"fx_dly_on",1}, {"fx_dly_sync",0}, {"fx_dly_time",0.085f}, {"fx_dly_fb",0.15f}, {"fx_dly_mix",0.30f}, {"fx_dly_damp",0.25f}, {"fx_dly_duck",0.00f}, {"fx_dly_pingpong",0} } },
            { "Ducked Lead Echo (1/4)",   { {"fx_dly_on",1}, {"fx_dly_sync",7}, {"fx_dly_time",0.500f}, {"fx_dly_fb",0.60f}, {"fx_dly_mix",0.45f}, {"fx_dly_damp",0.40f}, {"fx_dly_duck",0.65f}, {"fx_dly_pingpong",1} } },
            { "Ambient Stereo Wash",     { {"fx_dly_on",1}, {"fx_dly_sync",9}, {"fx_dly_time",0.750f}, {"fx_dly_fb",0.82f}, {"fx_dly_mix",0.50f}, {"fx_dly_damp",0.55f}, {"fx_dly_duck",0.20f}, {"fx_dly_pingpong",1} } },
            { "80s Tape Delay",          { {"fx_dly_on",1}, {"fx_dly_sync",4}, {"fx_dly_time",0.250f}, {"fx_dly_fb",0.48f}, {"fx_dly_mix",0.35f}, {"fx_dly_damp",0.65f}, {"fx_dly_duck",0.10f}, {"fx_dly_pingpong",0} } },
            { "Dot Eighth Sync (1/8D)",  { {"fx_dly_on",1}, {"fx_dly_sync",6}, {"fx_dly_time",0.375f}, {"fx_dly_fb",0.45f}, {"fx_dly_mix",0.38f}, {"fx_dly_damp",0.30f}, {"fx_dly_duck",0.00f}, {"fx_dly_pingpong",0} } },
            { "Triplet Bounce (1/4T)",   { {"fx_dly_on",1}, {"fx_dly_sync",5}, {"fx_dly_time",0.333f}, {"fx_dly_fb",0.50f}, {"fx_dly_mix",0.40f}, {"fx_dly_damp",0.35f}, {"fx_dly_duck",0.15f}, {"fx_dly_pingpong",1} } },
            { "Wide Haas Slap",          { {"fx_dly_on",1}, {"fx_dly_sync",0}, {"fx_dly_time",0.035f}, {"fx_dly_fb",0.10f}, {"fx_dly_mix",0.35f}, {"fx_dly_damp",0.20f}, {"fx_dly_duck",0.00f}, {"fx_dly_pingpong",1} } },
            { "Dub Spring Echo",         { {"fx_dly_on",1}, {"fx_dly_sync",7}, {"fx_dly_time",0.500f}, {"fx_dly_fb",0.75f}, {"fx_dly_mix",0.50f}, {"fx_dly_damp",0.75f}, {"fx_dly_duck",0.40f}, {"fx_dly_pingpong",1} } },
            { "Off",                     { {"fx_dly_on",0}, {"fx_dly_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // REVERB (8 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& reverb()
    {
        static const std::vector<Preset> p = {
            { "Silk Plate",         { {"fx_rev_on",1}, {"fx_rev_mix",0.35f}, {"fx_rev_size",0.50f}, {"fx_rev_decay",0.45f}, {"fx_rev_damp",0.25f}, {"fx_rev_predelay",0.015f}, {"fx_rev_width",0.80f} } },
            { "Tight Modern Room",  { {"fx_rev_on",1}, {"fx_rev_mix",0.25f}, {"fx_rev_size",0.25f}, {"fx_rev_decay",0.20f}, {"fx_rev_damp",0.40f}, {"fx_rev_predelay",0.005f}, {"fx_rev_width",0.50f} } },
            { "Lush Hall",          { {"fx_rev_on",1}, {"fx_rev_mix",0.40f}, {"fx_rev_size",0.75f}, {"fx_rev_decay",0.65f}, {"fx_rev_damp",0.20f}, {"fx_rev_predelay",0.030f}, {"fx_rev_width",0.90f} } },
            { "Huge Cathedral",     { {"fx_rev_on",1}, {"fx_rev_mix",0.50f}, {"fx_rev_size",0.95f}, {"fx_rev_decay",0.85f}, {"fx_rev_damp",0.30f}, {"fx_rev_predelay",0.050f}, {"fx_rev_width",1.00f} } },
            { "Shimmer Space",      { {"fx_rev_on",1}, {"fx_rev_mix",0.60f}, {"fx_rev_size",1.00f}, {"fx_rev_decay",0.95f}, {"fx_rev_damp",0.10f}, {"fx_rev_predelay",0.040f}, {"fx_rev_width",1.00f} } },
            { "Drum Ambience",      { {"fx_rev_on",1}, {"fx_rev_mix",0.22f}, {"fx_rev_size",0.35f}, {"fx_rev_decay",0.18f}, {"fx_rev_damp",0.55f}, {"fx_rev_predelay",0.000f}, {"fx_rev_width",0.65f} } },
            { "Vocal Air Chamber",  { {"fx_rev_on",1}, {"fx_rev_mix",0.30f}, {"fx_rev_size",0.60f}, {"fx_rev_decay",0.40f}, {"fx_rev_damp",0.15f}, {"fx_rev_predelay",0.025f}, {"fx_rev_width",0.85f} } },
            { "Off",                { {"fx_rev_on",0}, {"fx_rev_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // AMP (8 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& amp()
    {
        static const std::vector<Preset> p = {
            { "Warm Tube Saturation", { {"fx_amp_on",1}, {"fx_amp_type",3}, {"fx_amp_drive",0.25f}, {"fx_amp_tone",0.55f}, {"fx_amp_presence",0.50f}, {"fx_amp_mix",1.0f} } },
            { "Stack Crunch",         { {"fx_amp_on",1}, {"fx_amp_type",1}, {"fx_amp_drive",0.55f}, {"fx_amp_tone",0.50f}, {"fx_amp_presence",0.65f}, {"fx_amp_mix",1.0f} } },
            { "Modern High-Gain Lead",{ {"fx_amp_on",1}, {"fx_amp_type",2}, {"fx_amp_drive",0.80f}, {"fx_amp_tone",0.45f}, {"fx_amp_presence",0.70f}, {"fx_amp_mix",1.0f} } },
            { "Vintage Tweed Drive",  { {"fx_amp_on",1}, {"fx_amp_type",3}, {"fx_amp_drive",0.45f}, {"fx_amp_tone",0.60f}, {"fx_amp_presence",0.40f}, {"fx_amp_mix",1.0f} } },
            { "Parallel Bass Grit",   { {"fx_amp_on",1}, {"fx_amp_type",2}, {"fx_amp_drive",0.70f}, {"fx_amp_tone",0.70f}, {"fx_amp_presence",0.35f}, {"fx_amp_mix",0.45f} } },
            { "Mid-Focused Presence", { {"fx_amp_on",1}, {"fx_amp_type",1}, {"fx_amp_drive",0.35f}, {"fx_amp_tone",0.40f}, {"fx_amp_presence",0.80f}, {"fx_amp_mix",1.0f} } },
            { "Lo-Fi Telephone Box",  { {"fx_amp_on",1}, {"fx_amp_type",1}, {"fx_amp_drive",0.60f}, {"fx_amp_tone",0.15f}, {"fx_amp_presence",0.90f}, {"fx_amp_mix",0.85f} } },
            { "Off",                  { {"fx_amp_on",0} } },
        };
        return p;
    }

    // ------------------------------------------
    // OTT (12 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& ott()
    {
        static const std::vector<Preset> p = {
            { "Gentle Glue",              { {"ott_depth",0.25f}, {"ott_time",0.60f}, {"ott_up",0.30f}, {"ott_down",0.40f}, {"ott_gate",-45.0f},
                                            {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                            {"ott_up_lo",0.60f}, {"ott_dn_lo",0.70f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.40f}, {"ott_dn_mid",0.65f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.20f}, {"ott_dn_hi",0.55f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Classic OTT",              { {"ott_depth",0.50f}, {"ott_time",0.45f}, {"ott_up",0.60f}, {"ott_down",0.70f}, {"ott_gate",-45.0f},
                                            {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                            {"ott_up_lo",0.60f}, {"ott_dn_lo",0.75f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.40f}, {"ott_dn_mid",0.70f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.15f}, {"ott_dn_hi",0.60f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Aggressive (Future Bass)", { {"ott_depth",0.85f}, {"ott_time",0.28f}, {"ott_up",0.85f}, {"ott_down",0.90f}, {"ott_gate",-40.0f},
                                            {"ott_xlo",160.0f}, {"ott_xhi",4200.0f},
                                            {"ott_up_lo",0.75f}, {"ott_dn_lo",0.85f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.60f}, {"ott_dn_mid",0.80f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.35f}, {"ott_dn_hi",0.75f}, {"ott_g_hi",0.0f}, {"ott_gain",-1.5f} } },

            { "Bass Focus (Sub Tight)",   { {"ott_depth",0.55f}, {"ott_time",0.70f}, {"ott_up",0.55f}, {"ott_down",0.75f}, {"ott_gate",-48.0f},
                                            {"ott_xlo",110.0f}, {"ott_xhi",2600.0f},
                                            {"ott_up_lo",0.85f}, {"ott_dn_lo",0.85f}, {"ott_g_lo",2.0f},
                                            {"ott_up_mid",0.30f}, {"ott_dn_mid",0.55f}, {"ott_g_mid",-1.0f},
                                            {"ott_up_hi",0.10f}, {"ott_dn_hi",0.40f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Air Lift (Crisp Highs)",   { {"ott_depth",0.45f}, {"ott_time",0.50f}, {"ott_up",0.70f}, {"ott_down",0.45f}, {"ott_gate",-42.0f},
                                            {"ott_xlo",180.0f}, {"ott_xhi",5200.0f},
                                            {"ott_up_lo",0.25f}, {"ott_dn_lo",0.55f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.40f}, {"ott_dn_mid",0.55f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.90f}, {"ott_dn_hi",0.50f}, {"ott_g_hi",1.5f}, {"ott_gain",0.0f} } },

            { "Clean Up Only (Downward)", { {"ott_depth",0.40f}, {"ott_time",0.55f}, {"ott_up",0.00f}, {"ott_down",0.80f}, {"ott_gate",-45.0f},
                                            {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                            {"ott_up_lo",0.0f}, {"ott_dn_lo",0.80f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.0f}, {"ott_dn_mid",0.75f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.0f}, {"ott_dn_hi",0.70f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Modern Vocal/Lead Polish", { {"ott_depth",0.40f}, {"ott_time",0.40f}, {"ott_up",0.50f}, {"ott_down",0.65f}, {"ott_gate",-46.0f},
                                            {"ott_xlo",200.0f}, {"ott_xhi",3500.0f},
                                            {"ott_up_lo",0.40f}, {"ott_dn_lo",0.65f}, {"ott_g_lo",-1.0f},
                                            {"ott_up_mid",0.60f}, {"ott_dn_mid",0.75f}, {"ott_g_mid",0.5f},
                                            {"ott_up_hi",0.50f}, {"ott_dn_hi",0.60f}, {"ott_g_hi",1.0f}, {"ott_gain",0.0f} } },

            { "Snappy Transient Snap",    { {"ott_depth",0.60f}, {"ott_time",0.85f}, {"ott_up",0.45f}, {"ott_down",0.85f}, {"ott_gate",-44.0f},
                                            {"ott_xlo",130.0f}, {"ott_xhi",4000.0f},
                                            {"ott_up_lo",0.70f}, {"ott_dn_lo",0.90f}, {"ott_g_lo",0.5f},
                                            {"ott_up_mid",0.50f}, {"ott_dn_mid",0.80f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.30f}, {"ott_dn_hi",0.70f}, {"ott_g_hi",0.5f}, {"ott_gain",-0.5f} } },

            { "Warm Analog Tape Crush",   { {"ott_depth",0.70f}, {"ott_time",0.35f}, {"ott_up",0.75f}, {"ott_down",0.60f}, {"ott_gate",-48.0f},
                                            {"ott_xlo",160.0f}, {"ott_xhi",3200.0f},
                                            {"ott_up_lo",0.80f}, {"ott_dn_lo",0.70f}, {"ott_g_lo",1.5f},
                                            {"ott_up_mid",0.55f}, {"ott_dn_mid",0.65f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.20f}, {"ott_dn_hi",0.50f}, {"ott_g_hi",-1.0f}, {"ott_gain",0.5f} } },

            { "Dynamic De-Mud",           { {"ott_depth",0.45f}, {"ott_time",0.50f}, {"ott_up",0.35f}, {"ott_down",0.75f}, {"ott_gate",-45.0f},
                                            {"ott_xlo",250.0f}, {"ott_xhi",3000.0f},
                                            {"ott_up_lo",0.50f}, {"ott_dn_lo",0.60f}, {"ott_g_lo",0.0f},
                                            {"ott_up_mid",0.20f}, {"ott_dn_mid",0.85f}, {"ott_g_mid",-2.0f},
                                            {"ott_up_hi",0.40f}, {"ott_dn_hi",0.60f}, {"ott_g_hi",0.5f}, {"ott_gain",0.0f} } },

            { "Heavy Pump (EDM Drop)",    { {"ott_depth",0.90f}, {"ott_time",0.20f}, {"ott_up",0.90f}, {"ott_down",0.95f}, {"ott_gate",-38.0f},
                                            {"ott_xlo",150.0f}, {"ott_xhi",4500.0f},
                                            {"ott_up_lo",0.85f}, {"ott_dn_lo",0.95f}, {"ott_g_lo",1.0f},
                                            {"ott_up_mid",0.75f}, {"ott_dn_mid",0.90f}, {"ott_g_mid",0.0f},
                                            {"ott_up_hi",0.60f}, {"ott_dn_hi",0.85f}, {"ott_g_hi",1.0f}, {"ott_gain",-2.0f} } },

            { "Bypass",                   { {"ott_depth",0.0f}, {"ott_gain",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // SOOTHE (10 presets)
    // ------------------------------------------
    inline const std::vector<Preset>& soothe()
    {
        static const std::vector<Preset> p = {
            { "Light Polish (Mastering)",    { {"soothe_depth",0.25f}, {"soothe_sel",0.40f}, {"soothe_shp",0.40f}, {"soothe_foc",0.20f} } },
            { "De-Harsh (2kHz-6kHz)",        { {"soothe_depth",0.55f}, {"soothe_sel",0.60f}, {"soothe_shp",0.65f}, {"soothe_foc",0.55f} } },
            { "Tame Low Mids (Mud 300Hz)",   { {"soothe_depth",0.50f}, {"soothe_sel",0.55f}, {"soothe_shp",0.50f}, {"soothe_foc",-0.55f} } },
            { "Surgical (Sharp Notch)",      { {"soothe_depth",0.70f}, {"soothe_sel",0.80f}, {"soothe_shp",0.90f}, {"soothe_foc",0.10f} } },
            { "Heavy Smooth (Harsh Lead)",   { {"soothe_depth",0.85f}, {"soothe_sel",0.70f}, {"soothe_shp",0.35f}, {"soothe_foc",0.30f} } },
            { "Brightness Restorer",         { {"soothe_depth",0.35f}, {"soothe_sel",0.50f}, {"soothe_shp",0.70f}, {"soothe_foc",0.75f} } },
            { "Bass Boxiness Killer",        { {"soothe_depth",0.60f}, {"soothe_sel",0.65f}, {"soothe_shp",0.60f}, {"soothe_foc",-0.75f} } },
            { "Acoustic / Air Smooth",       { {"soothe_depth",0.40f}, {"soothe_sel",0.45f}, {"soothe_shp",0.50f}, {"soothe_foc",0.40f} } },
            { "Dynamic SVF Reso Tamer",      { {"soothe_depth",0.75f}, {"soothe_sel",0.75f}, {"soothe_shp",0.80f}, {"soothe_foc",0.00f} } },
            { "Bypass",                      { {"soothe_depth",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // 共通: プリセットボタン（LIFT-X の CURVES ボタンと同じ操作感）
    // ------------------------------------------
    inline void showMenu(juce::Component* anchor,
                         juce::AudioProcessorValueTreeState& apvts,
                         const std::vector<Preset>& list,
                         const juce::String& title)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader(title);
        for (size_t i = 0; i < list.size(); ++i)
            menu.addItem((int)i + 1, list[i].name);

        // メニュー表示中にエディタが閉じられても安全なように、
        // アンカーを SafePointer で監視し、破棄済みなら何もしない。
        juce::Component::SafePointer<juce::Component> safeAnchor(anchor);
        auto* apvtsPtr = &apvts;
        const auto* listPtr = &list; // 実体は関数ローカル static なので寿命は十分

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(anchor),
            [safeAnchor, apvtsPtr, listPtr](int result)
            {
                if (safeAnchor == nullptr || apvtsPtr == nullptr || listPtr == nullptr) return;
                if (result > 0 && result <= (int)listPtr->size())
                    apply(*apvtsPtr, (*listPtr)[(size_t)result - 1]);
            });
    }
}
