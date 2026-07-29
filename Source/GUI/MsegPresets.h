// ==========================================
// File: MsegPresets.h
// MSEG用の汎用プリセット。FxPresets.h と同じ「ボタン→ポップアップメニュー」の
// 操作感だが、MSEG はフラットな float パラメータではなく MsegState(ノード配列)
// を持つため、パラメータ書き換えではなく MsegState そのものを差し替える。
//
//   - ここで作る形状は GUI 側のプリセットデータであり、Mseg.h / MsegEngine.h の
//     カーブ計算式（evaluateMseg）は一切変更しない
//   - 基本的な形（Ramp Up/Down, Triangle, Square など）から、
//     クリエイティブな形（Bounce, Zigzag, Double Hump など）まで全12種類
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <vector>
#include "../Logic/Mseg.h"

namespace MsegPresets
{
    struct Preset
    {
        const char* name;
        std::vector<MsegPoint> points; // x:0..1  y:-1..1  curve:-1..1
    };

    inline const std::vector<Preset>& all()
    {
        static const std::vector<Preset> p = {
            // ★ Ver2.4: Init は MsegState のデフォルト形状（Mseg.h の MsegState() コンストラクタ）と一致させる
            { "Init",           { {0.0f, 1.0f,0.0f}, {1.0f,-1.0f,0.0f} } },
            { "Ramp Up",        { {0.0f,-1.0f,0.0f}, {1.0f, 1.0f,0.0f} } },
            { "Ramp Down",      { {0.0f, 1.0f,0.0f}, {1.0f,-1.0f,0.0f} } },
            { "Triangle",       { {0.0f,-1.0f,0.0f}, {0.5f, 1.0f,0.0f}, {1.0f,-1.0f,0.0f} } },
            { "Sine-ish",       { {0.0f, 0.0f,0.6f}, {0.25f, 1.0f,0.6f}, {0.5f, 0.0f,0.6f},
                                  {0.75f,-1.0f,0.6f}, {1.0f, 0.0f,0.6f} } },
            { "Square",         { {0.0f, 1.0f,0.0f}, {0.499f, 1.0f,0.0f}, {0.5f,-1.0f,0.0f},
                                  {0.999f,-1.0f,0.0f}, {1.0f, 1.0f,0.0f} } },
            { "Stairs Up",      { {0.0f,-1.0f,0.0f}, {0.24f,-1.0f,0.0f}, {0.25f,-0.33f,0.0f},
                                  {0.49f,-0.33f,0.0f}, {0.5f, 0.33f,0.0f}, {0.74f, 0.33f,0.0f},
                                  {0.75f, 1.0f,0.0f}, {1.0f, 1.0f,0.0f} } },
            { "Perc Hit",       { {0.0f, 1.0f,-0.8f}, {0.12f, 1.0f,0.0f}, {1.0f,-1.0f,0.85f} } },
            { "Plateau",        { {0.0f,-1.0f,0.0f}, {0.2f, 1.0f,0.5f}, {0.8f, 1.0f,0.0f}, {1.0f,-1.0f,-0.5f} } },
            { "Zigzag",         { {0.0f, 0.0f,0.0f}, {0.15f, 0.8f,0.0f}, {0.3f,-0.6f,0.0f}, {0.45f, 0.9f,0.0f},
                                  {0.6f,-0.9f,0.0f}, {0.8f, 0.5f,0.0f}, {1.0f, 0.0f,0.0f} } },
            { "Bounce",         { {0.0f, 1.0f,0.3f}, {0.22f,-0.55f,0.3f}, {0.44f, 0.32f,0.3f},
                                  {0.64f,-0.2f,0.3f}, {0.82f, 0.1f,0.3f}, {1.0f, 0.0f,0.3f} } },
            { "S-Curve",        { {0.0f,-1.0f,0.75f}, {1.0f, 1.0f,-0.75f} } },
            { "Double Hump",    { {0.0f,-1.0f,0.0f}, {0.25f, 1.0f,0.55f}, {0.5f,-1.0f,0.0f},
                                  {0.75f, 1.0f,0.55f}, {1.0f,-1.0f,0.0f} } },
        };
        return p;
    }

    // ------------------------------------------
    // 共通: プリセットボタン（FxPresets::showMenu と同じ操作感）
    //   apply は呼び出し側（MsegPanel）が MsegState / エンジンへの反映を担う
    // ------------------------------------------
    inline void showMenu(juce::Component* anchor, std::function<void(const Preset&)> apply)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("MSEG");
        const auto& list = all();
        for (size_t i = 0; i < list.size(); ++i)
            menu.addItem((int)i + 1, list[i].name);

        juce::Component::SafePointer<juce::Component> safeAnchor(anchor);
        const auto* listPtr = &list;

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(anchor),
            [safeAnchor, listPtr, apply](int result)
            {
                if (safeAnchor == nullptr || listPtr == nullptr) return;
                if (result > 0 && result <= (int)listPtr->size())
                    apply((*listPtr)[(size_t)result - 1]);
            });
    }
}
