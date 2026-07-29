// ==========================================
// File: EnvPresets.h
// MOD ENV (Attack/Decay/Sustain/Release) 用の基本プリセット。
// FxPresets.h と同じ「ボタン→ポップアップメニュー→一括適用」の操作感だが、
// ENV は 3 基あってパラメータ ID の接頭辞 (mod1_ / mod2_ / mod3_) が
// インスタンスごとに違うため、適用先の接頭辞を引数で受け取る。
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <vector>

namespace EnvPresets
{
    struct Preset
    {
        const char* name;
        float a, d, s, r; // 秒 (A/D/R) と 0..1 (S)
    };

    inline const std::vector<Preset>& all()
    {
        static const std::vector<Preset> p = {
            // ★ Ver2.4: Init はパラメータのデフォルト値（createParameterLayout の mod{n}_atk/dec/sus/rel）と一致させる
            { "Init",         0.01f,  0.2f,  0.5f,  0.3f  },
            { "Fast Pluck",   0.001f, 0.08f, 0.0f,  0.05f },
            { "Perc Snap",    0.001f, 0.15f, 0.0f,  0.15f },
            { "Piano-ish",    0.002f, 0.60f, 0.35f, 0.30f },
            { "Pad Swell",    0.80f,  0.60f, 0.80f, 1.20f },
            { "Slow Swell",   2.00f,  1.00f, 0.70f, 2.00f },
            { "Organ Hold",   0.005f, 0.01f, 1.00f, 0.05f },
            { "Bowed",        0.35f,  0.30f, 0.60f, 0.50f },
            { "Full Sustain", 0.01f,  0.20f, 1.00f, 0.30f },
        };
        return p;
    }

    // 指定した接頭辞（"mod1_" など）の atk/dec/sus/rel パラメータへ一括適用する
    inline void apply(juce::AudioProcessorValueTreeState& apvts, const juce::String& prefix, const Preset& preset)
    {
        auto setP = [&](const juce::String& id, float v)
        {
            if (auto* prm = apvts.getParameter(prefix + id))
            {
                const auto& range = prm->getNormalisableRange();
                const float clamped = juce::jlimit((float)range.start, (float)range.end, v);
                prm->beginChangeGesture();
                prm->setValueNotifyingHost(range.convertTo0to1(clamped));
                prm->endChangeGesture();
            }
        };
        setP("atk", preset.a);
        setP("dec", preset.d);
        setP("sus", preset.s);
        setP("rel", preset.r);
    }

    inline void showMenu(juce::Component* anchor, juce::AudioProcessorValueTreeState& apvts, const juce::String& prefix)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("ENV");
        const auto& list = all();
        for (size_t i = 0; i < list.size(); ++i)
            menu.addItem((int)i + 1, list[i].name);

        juce::Component::SafePointer<juce::Component> safeAnchor(anchor);
        auto* apvtsPtr = &apvts;
        const auto* listPtr = &list;
        const juce::String pfx = prefix;

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(anchor),
            [safeAnchor, apvtsPtr, listPtr, pfx](int result)
            {
                if (safeAnchor == nullptr || apvtsPtr == nullptr || listPtr == nullptr) return;
                if (result > 0 && result <= (int)listPtr->size())
                    apply(*apvtsPtr, pfx, (*listPtr)[(size_t)result - 1]);
            });
    }
}
