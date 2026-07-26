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
    // CHORUS
    // ------------------------------------------
    inline const std::vector<Preset>& chorus()
    {
        static const std::vector<Preset> p = {
            { "Subtle Width",  { {"fx_cho_on",1}, {"fx_cho_mix",0.22f}, {"fx_cho_depth",0.18f}, {"fx_cho_speed",0.35f} } },
            { "Classic",       { {"fx_cho_on",1}, {"fx_cho_mix",0.45f}, {"fx_cho_depth",0.40f}, {"fx_cho_speed",0.60f} } },
            { "Lush Ensemble", { {"fx_cho_on",1}, {"fx_cho_mix",0.65f}, {"fx_cho_depth",0.62f}, {"fx_cho_speed",0.30f} } },
            { "Slow Drift",    { {"fx_cho_on",1}, {"fx_cho_mix",0.50f}, {"fx_cho_depth",0.80f}, {"fx_cho_speed",0.10f} } },
            { "Vibrato",       { {"fx_cho_on",1}, {"fx_cho_mix",1.00f}, {"fx_cho_depth",0.35f}, {"fx_cho_speed",4.50f} } },
            { "Off",           { {"fx_cho_on",0}, {"fx_cho_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // DELAY
    // ------------------------------------------
    inline const std::vector<Preset>& delay()
    {
        static const std::vector<Preset> p = {
            { "Slapback",      { {"fx_dly_on",1}, {"fx_dly_time",0.09f}, {"fx_dly_fb",0.12f}, {"fx_dly_mix",0.28f}, {"fx_dly_damp",0.30f}, {"fx_dly_pingpong",0} } },
            { "Short Tight",   { {"fx_dly_on",1}, {"fx_dly_time",0.18f}, {"fx_dly_fb",0.30f}, {"fx_dly_mix",0.30f}, {"fx_dly_damp",0.45f}, {"fx_dly_pingpong",0} } },
            { "Eighth Note",   { {"fx_dly_on",1}, {"fx_dly_time",0.25f}, {"fx_dly_fb",0.42f}, {"fx_dly_mix",0.35f}, {"fx_dly_damp",0.35f}, {"fx_dly_pingpong",0} } },
            { "Ping-Pong",     { {"fx_dly_on",1}, {"fx_dly_time",0.38f}, {"fx_dly_fb",0.55f}, {"fx_dly_mix",0.40f}, {"fx_dly_damp",0.40f}, {"fx_dly_pingpong",1} } },
            { "Dub Echo",      { {"fx_dly_on",1}, {"fx_dly_time",0.55f}, {"fx_dly_fb",0.72f}, {"fx_dly_mix",0.45f}, {"fx_dly_damp",0.70f}, {"fx_dly_pingpong",1} } },
            { "Ambient Wash",  { {"fx_dly_on",1}, {"fx_dly_time",0.95f}, {"fx_dly_fb",0.85f}, {"fx_dly_mix",0.50f}, {"fx_dly_damp",0.60f}, {"fx_dly_pingpong",1} } },
            { "Off",           { {"fx_dly_on",0}, {"fx_dly_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // REVERB
    // ------------------------------------------
    inline const std::vector<Preset>& reverb()
    {
        static const std::vector<Preset> p = {
            { "Tight Room",    { {"fx_rev_on",1}, {"fx_rev_mix",0.22f}, {"fx_rev_size",0.20f}, {"fx_rev_decay",0.15f}, {"fx_rev_width",0.40f} } },
            { "Plate",         { {"fx_rev_on",1}, {"fx_rev_mix",0.32f}, {"fx_rev_size",0.45f}, {"fx_rev_decay",0.40f}, {"fx_rev_width",0.65f} } },
            { "Hall",          { {"fx_rev_on",1}, {"fx_rev_mix",0.40f}, {"fx_rev_size",0.70f}, {"fx_rev_decay",0.65f}, {"fx_rev_width",0.80f} } },
            { "Cathedral",     { {"fx_rev_on",1}, {"fx_rev_mix",0.48f}, {"fx_rev_size",0.90f}, {"fx_rev_decay",0.85f}, {"fx_rev_width",0.90f} } },
            { "Infinite Wash", { {"fx_rev_on",1}, {"fx_rev_mix",0.55f}, {"fx_rev_size",1.00f}, {"fx_rev_decay",1.00f}, {"fx_rev_width",1.00f} } },
            { "Off",           { {"fx_rev_on",0}, {"fx_rev_mix",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // AMP (キャビネット)
    // ------------------------------------------
    inline const std::vector<Preset>& amp()
    {
        static const std::vector<Preset> p = {
            { "Stack Clean",   { {"fx_amp_on",1}, {"fx_amp_type",1}, {"fx_amp_drive",0.00f}, {"fx_amp_mix",1.0f} } },
            { "Stack Crunch",  { {"fx_amp_on",1}, {"fx_amp_type",1}, {"fx_amp_drive",0.45f}, {"fx_amp_mix",1.0f} } },
            { "Modern Tight",  { {"fx_amp_on",1}, {"fx_amp_type",2}, {"fx_amp_drive",0.25f}, {"fx_amp_mix",1.0f} } },
            { "Modern Heavy",  { {"fx_amp_on",1}, {"fx_amp_type",2}, {"fx_amp_drive",0.75f}, {"fx_amp_mix",1.0f} } },
            { "Vintage Warm",  { {"fx_amp_on",1}, {"fx_amp_type",3}, {"fx_amp_drive",0.35f}, {"fx_amp_mix",1.0f} } },
            { "Parallel Grit", { {"fx_amp_on",1}, {"fx_amp_type",3}, {"fx_amp_drive",0.85f}, {"fx_amp_mix",0.45f} } },
            { "Off",           { {"fx_amp_on",0} } },
        };
        return p;
    }

    // ------------------------------------------
    // OTT (3 バンド)
    // ------------------------------------------
    inline const std::vector<Preset>& ott()
    {
        static const std::vector<Preset> p = {
            { "Gentle Glue",   { {"ott_depth",0.25f}, {"ott_time",0.60f}, {"ott_up",0.30f}, {"ott_down",0.40f}, {"ott_gate",-45.0f},
                                 {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                 {"ott_up_lo",0.60f}, {"ott_dn_lo",0.70f}, {"ott_g_lo",0.0f},
                                 {"ott_up_mid",0.40f}, {"ott_dn_mid",0.65f}, {"ott_g_mid",0.0f},
                                 {"ott_up_hi",0.20f}, {"ott_dn_hi",0.55f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Classic OTT",   { {"ott_depth",0.50f}, {"ott_time",0.45f}, {"ott_up",0.60f}, {"ott_down",0.70f}, {"ott_gate",-45.0f},
                                 {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                 {"ott_up_lo",0.60f}, {"ott_dn_lo",0.75f}, {"ott_g_lo",0.0f},
                                 {"ott_up_mid",0.40f}, {"ott_dn_mid",0.70f}, {"ott_g_mid",0.0f},
                                 {"ott_up_hi",0.15f}, {"ott_dn_hi",0.60f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Aggressive",    { {"ott_depth",0.85f}, {"ott_time",0.28f}, {"ott_up",0.85f}, {"ott_down",0.90f}, {"ott_gate",-40.0f},
                                 {"ott_xlo",160.0f}, {"ott_xhi",4200.0f},
                                 {"ott_up_lo",0.75f}, {"ott_dn_lo",0.85f}, {"ott_g_lo",0.0f},
                                 {"ott_up_mid",0.60f}, {"ott_dn_mid",0.80f}, {"ott_g_mid",0.0f},
                                 {"ott_up_hi",0.35f}, {"ott_dn_hi",0.75f}, {"ott_g_hi",0.0f}, {"ott_gain",-1.5f} } },

            { "Bass Focus",    { {"ott_depth",0.55f}, {"ott_time",0.70f}, {"ott_up",0.55f}, {"ott_down",0.75f}, {"ott_gate",-48.0f},
                                 {"ott_xlo",110.0f}, {"ott_xhi",2600.0f},
                                 {"ott_up_lo",0.85f}, {"ott_dn_lo",0.85f}, {"ott_g_lo",2.0f},
                                 {"ott_up_mid",0.30f}, {"ott_dn_mid",0.55f}, {"ott_g_mid",-1.0f},
                                 {"ott_up_hi",0.10f}, {"ott_dn_hi",0.40f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Air Lift",      { {"ott_depth",0.45f}, {"ott_time",0.50f}, {"ott_up",0.70f}, {"ott_down",0.45f}, {"ott_gate",-42.0f},
                                 {"ott_xlo",180.0f}, {"ott_xhi",5200.0f},
                                 {"ott_up_lo",0.25f}, {"ott_dn_lo",0.55f}, {"ott_g_lo",0.0f},
                                 {"ott_up_mid",0.40f}, {"ott_dn_mid",0.55f}, {"ott_g_mid",0.0f},
                                 {"ott_up_hi",0.90f}, {"ott_dn_hi",0.50f}, {"ott_g_hi",1.5f}, {"ott_gain",0.0f} } },

            { "Clean Up Only", { {"ott_depth",0.40f}, {"ott_time",0.55f}, {"ott_up",0.00f}, {"ott_down",0.80f}, {"ott_gate",-45.0f},
                                 {"ott_xlo",140.0f}, {"ott_xhi",3800.0f},
                                 {"ott_up_lo",0.0f}, {"ott_dn_lo",0.80f}, {"ott_g_lo",0.0f},
                                 {"ott_up_mid",0.0f}, {"ott_dn_mid",0.75f}, {"ott_g_mid",0.0f},
                                 {"ott_up_hi",0.0f}, {"ott_dn_hi",0.70f}, {"ott_g_hi",0.0f}, {"ott_gain",0.0f} } },

            { "Bypass",        { {"ott_depth",0.0f}, {"ott_gain",0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // SOOTHE
    // ------------------------------------------
    inline const std::vector<Preset>& soothe()
    {
        static const std::vector<Preset> p = {
            { "Light Polish",  { {"soothe_depth",0.25f}, {"soothe_sel",0.40f}, {"soothe_shp",0.40f}, {"soothe_foc",0.20f} } },
            { "De-Harsh",      { {"soothe_depth",0.55f}, {"soothe_sel",0.60f}, {"soothe_shp",0.65f}, {"soothe_foc",0.55f} } },
            { "Tame Low Mids", { {"soothe_depth",0.50f}, {"soothe_sel",0.55f}, {"soothe_shp",0.50f}, {"soothe_foc",-0.55f} } },
            { "Surgical",      { {"soothe_depth",0.70f}, {"soothe_sel",0.80f}, {"soothe_shp",0.90f}, {"soothe_foc",0.10f} } },
            { "Heavy Smooth",  { {"soothe_depth",0.90f}, {"soothe_sel",0.70f}, {"soothe_shp",0.35f}, {"soothe_foc",0.30f} } },
            { "Bypass",        { {"soothe_depth",0.0f} } },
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
