// ==========================================
// File: ColorPalette.h
// パステル・カラーテーマ（ダーク背景 × パステルアクセント）
// Granular から移植。テーマはランタイム切替可能（ヘッダーのコンボ）。
// ※ 表示のみのグローバル設定。オーディオ処理には一切関与しないため
//   マルチインスタンスでも音の安定性/堅牢性には影響しない
//   （全描画はメッセージスレッド上で行われるためデータ競合も無し）。
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>

namespace WTColors
{
    // 背景・基本色（テーマで書き換わる）
    inline juce::Colour bg        { 0xff17141f };
    inline juce::Colour panel     { 0xff201c2b };
    inline juce::Colour panelLine { 0x22ffffff };
    inline juce::Colour grid      { 0x14ffffff };
    inline juce::Colour text      { 0xffe9e3f2 };
    inline juce::Colour textDim   { 0xff8d86a0 };
    inline juce::Colour knobTrack { 0xff2a2536 };

    // パステルパレット（テーマで書き換わる）
    inline juce::Colour mint      { 0xffb5ead7 };
    inline juce::Colour pink      { 0xffffb7c5 };
    inline juce::Colour lavender  { 0xffc7ceea };
    inline juce::Colour peach     { 0xffffdac1 };
    inline juce::Colour babyBlue  { 0xffaed9f7 };
    inline juce::Colour sage      { 0xffe2f0cb };
    inline juce::Colour rose      { 0xffffb7b2 };
    inline juce::Colour lilac     { 0xffe0c3fc };

    // セクションアクセント（テーマ適用時に再計算）
    inline juce::Colour accentOsc    { 0xffb5ead7 }; // WAVETABLE / OSC
    inline juce::Colour accentFilter { 0xffc7ceea }; // FILTER
    inline juce::Colour accentEnv    { 0xffffdac1 }; // ENVELOPE
    inline juce::Colour accentMaster { 0xffffb7c5 }; // MASTER / PERFORMANCE
    inline juce::Colour accentMod    { 0xffe0c3fc }; // LFO / MSEG / MATRIX
    inline juce::Colour accentFx     { 0xffaed9f7 }; // FX
    inline juce::Colour accentColor  { 0xffe2f0cb }; // COLOR IR

    // --- テーマ定義 ---
    struct Theme
    {
        juce::uint32 bg, panel, text, textDim, knobTrack;
        juce::uint32 mint, pink, lavender, peach, babyBlue, sage, rose, lilac;
    };

    inline const std::array<Theme, 10>& themes()
    {
        static const std::array<Theme, 10> t = { {
            // 0 Midnight (default)
            { 0xff17141f,0xff201c2b,0xffe9e3f2,0xff8d86a0,0xff2a2536,
              0xffb5ead7,0xffffb7c5,0xffc7ceea,0xffffdac1,0xffaed9f7,0xffe2f0cb,0xffffb7b2,0xffe0c3fc },
            // 1 Sakura (warm pink)
            { 0xff1e1418,0xff2b1c22,0xfff3e6ec,0xffa2888f,0xff36272e,
              0xfff7c9d8,0xffff9db4,0xffe6c8ee,0xffffcdb8,0xfff5b8cf,0xfff0dccb,0xffffb0ad,0xfff0c3e6 },
            // 2 Ocean (teal / blue)
            { 0xff0f1720,0xff17222f,0xffdce9f2,0xff7f93a2,0xff203039,
              0xff9fe8da,0xff88cfe0,0xffa8c7ea,0xffbfe0d2,0xff8fc9f7,0xffbfe8e0,0xff9fd2d8,0xffaed0f0 },
            // 3 Forest (green)
            { 0xff121a14,0xff1b2620,0xffe4f0e6,0xff85988c,0xff26332c,
              0xffb7ead0,0xffd6e8a8,0xffc2e0c7,0xffe0f0bd,0xffaee0c9,0xffd2f0b8,0xffb8e0a0,0xffcde0c3 },
            // 4 Sunset (orange / pink)
            { 0xff1f1512,0xff2b1e18,0xfff3e9e0,0xffa08f82,0xff362a24,
              0xffffd6a8,0xffff9db0,0xffeac7bd,0xffffc4a0,0xfff7c98f,0xfff0d9b8,0xffffb0a0,0xfff0c3c8 },
            // 5 Mono (grayscale)
            { 0xff161616,0xff202020,0xffe6e6e6,0xff8c8c8c,0xff2b2b2b,
              0xffcccccc,0xffdddddd,0xffbdbdbd,0xffd6d6d6,0xffc4c4c4,0xffe0e0e0,0xffb8b8b8,0xffcfcfcf },
            // 6 Neon (dark + vivid)
            { 0xff0d0d14,0xff16161f,0xffe9eeff,0xff7d84a0,0xff20202e,
              0xff4dffd0,0xffff4d9d,0xff8f8fff,0xffffb14d,0xff4dd0ff,0xffb0ff4d,0xffff6b6b,0xffc44dff },
            // 7 Vaporwave (purple / cyan / pink)
            { 0xff15111f,0xff1f1830,0xffefe6f6,0xff938aa8,0xff2b2240,
              0xff7df0e0,0xffff8fd0,0xffb79fff,0xffffb0e0,0xff8fd0ff,0xffd0b0ff,0xffff9fd8,0xffc79fff },
            // 8 Amber (warm dark)
            { 0xff1a1610,0xff261f16,0xfff2ebdd,0xff9c9078,0xff332a1e,
              0xffe8d6a0,0xffe0b088,0xffd6c8a8,0xffe8c890,0xffd0c090,0xffe0d8a0,0xffe0b090,0xffd8c0a0 },
            // 9 Arctic (cool light-pastel)
            { 0xff14181c,0xff1e242a,0xffe8f0f5,0xff8496a0,0xff28313a,
              0xffc0f0e8,0xffbcd8ea,0xffcdd8ea,0xffd8ece8,0xffb8dcf0,0xffd8ecdc,0xffc8dce0,0xffcdd8ec }
        } };
        return t;
    }

    inline juce::StringArray getThemeNames()
    {
        return { "Midnight", "Sakura", "Ocean", "Forest", "Sunset",
                 "Mono", "Neon", "Vaporwave", "Amber", "Arctic" };
    }

    inline void setTheme(int idx) noexcept
    {
        const auto& t = themes()[(size_t)juce::jlimit(0, 9, idx)];
        bg        = juce::Colour(t.bg);
        panel     = juce::Colour(t.panel);
        text      = juce::Colour(t.text);
        textDim   = juce::Colour(t.textDim);
        knobTrack = juce::Colour(t.knobTrack);
        mint      = juce::Colour(t.mint);
        pink      = juce::Colour(t.pink);
        lavender  = juce::Colour(t.lavender);
        peach     = juce::Colour(t.peach);
        babyBlue  = juce::Colour(t.babyBlue);
        sage      = juce::Colour(t.sage);
        rose      = juce::Colour(t.rose);
        lilac     = juce::Colour(t.lilac);
        // panelLine/grid は text に連動（薄いオーバーレイ）
        panelLine = text.withAlpha(0.13f);
        grid      = text.withAlpha(0.08f);
        // アクセント再計算
        accentOsc    = mint;
        accentFilter = lavender;
        accentEnv    = peach;
        accentMaster = pink;
        accentMod    = lilac;
        accentFx     = babyBlue;
        accentColor  = sage;
    }

    // 波形ドットの横方向グラデーション（mint → babyBlue → lavender → pink）
    inline juce::Colour waveformGradient(float t01) noexcept
    {
        t01 = juce::jlimit(0.0f, 1.0f, t01);
        if (t01 < 0.3333f)  return mint.interpolatedWith(babyBlue, t01 / 0.3333f);
        if (t01 < 0.6667f)  return babyBlue.interpolatedWith(lavender, (t01 - 0.3333f) / 0.3334f);
        return lavender.interpolatedWith(pink, (t01 - 0.6667f) / 0.3333f);
    }

    // 振幅→色: 小=暖色(rose) → 中(peach→sage) → 大=寒色(babyBlue)。
    // テーマのパレット色で構成されるため、テーマ毎に色味が変わる。
    inline juce::Colour spectralColour(float bright01) noexcept
    {
        bright01 = juce::jlimit(0.0f, 1.0f, bright01);
        const std::array<juce::Colour, 4> ramp { rose, peach, sage, babyBlue };
        const float f = bright01 * (float)(ramp.size() - 1);
        const int idx = juce::jlimit(0, (int)ramp.size() - 2, (int)f);
        auto c = ramp[(size_t)idx].interpolatedWith(ramp[(size_t)idx + 1], f - (float)idx);

        c = c.withMultipliedSaturation(1.5f);
        c = c.withMultipliedBrightness(0.38f + 1.3f * bright01);
        if (c.getSaturation() < 0.12f)
            c = c.withMultipliedBrightness(0.75f + 0.5f * bright01);
        return c;
    }
}
