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
    inline bool         isLight   { false };
    inline juce::Colour bg        { 0xff17141f };
    inline juce::Colour panel     { 0xff201c2b };
    inline juce::Colour panelLine { 0x33ffffff }; // ★ 輪郭をクッキリ (0.20相当)
    inline juce::Colour grid      { 0x20ffffff }; // ★ グリッドをハッキリ (0.12相当)
    inline juce::Colour text      { 0xfff0eaf7 };
    inline juce::Colour textDim   { 0xffaba5c0 }; // ★ パラメータ名・文字を鮮明化
    inline juce::Colour knobTrack { 0xff2a2536 };

    // パステルパレット（テーマで書き換わる - 鮮明・高コントラスト化）
    inline juce::Colour mint      { 0xff52ebb5 };
    inline juce::Colour pink      { 0xffff6699 };
    inline juce::Colour lavender  { 0xff9eb2ff };
    inline juce::Colour peach     { 0xffffaa5e };
    inline juce::Colour babyBlue  { 0xff57c1ff };
    inline juce::Colour sage      { 0xff9cf562 };
    inline juce::Colour rose      { 0xffff6675 };
    inline juce::Colour lilac     { 0xffcb75ff };

    // セクションアクセント（テーマ適用時に再計算）
    inline juce::Colour accentOsc    { 0xff52ebb5 }; // WAVETABLE / OSC
    inline juce::Colour accentFilter { 0xff9eb2ff }; // FILTER
    inline juce::Colour accentEnv    { 0xffffaa5e }; // ENVELOPE
    inline juce::Colour accentMaster { 0xffff6699 }; // MASTER / PERFORMANCE
    inline juce::Colour accentMod    { 0xffcb75ff }; // LFO / MSEG / MATRIX
    inline juce::Colour accentFx     { 0xff57c1ff }; // FX
    inline juce::Colour accentColor  { 0xff9cf562 }; // COLOR IR

    // --- テーマ定義 (高コントラスト・ハイビジビリティ仕様) ---
    struct Theme
    {
        juce::uint32 bg, panel, text, textDim, knobTrack;
        juce::uint32 mint, pink, lavender, peach, babyBlue, sage, rose, lilac;
    };

    inline const std::array<Theme, 11>& themes()
    {
        static const std::array<Theme, 11> t = { {
            // 0 Midnight (default: 鮮烈ネオン・ミッドナイト)
            { 0xff17141f, 0xff201c2b, 0xfff0eaf7, 0xffaba5c0, 0xff2c263a,
              0xff52ebb5, 0xffff6699, 0xff9eb2ff, 0xffffaa5e, 0xff57c1ff, 0xff9cf562, 0xffff6675, 0xffcb75ff },
            // 1 Sakura (艶やかな和風サクラ・ピンク)
            { 0xff1e1418, 0xff2b1c22, 0xfffaeef4, 0xffc4a2ab, 0xff382730,
              0xffff6ba0, 0xffff4780, 0xffe88ff5, 0xffff9e78, 0xffff6e9e, 0xfff58cb8, 0xffff4d70, 0xffe06ef0 },
            // 2 Ocean (鮮明なディープオーシャン・ティール/ブルー)
            { 0xff0f1720, 0xff17222f, 0xffe2f0fa, 0xff9ec0d4, 0xff203440,
              0xff38f5c8, 0xff3ecaf5, 0xff66a8ff, 0xff4fe0b5, 0xff42b8ff, 0xff52f5d0, 0xff38d9e6, 0xff6eb2ff },
            // 3 Forest (鮮やかなエメラルド・フォレストグリーン)
            { 0xff121a14, 0xff1b2620, 0xffe8f6ea, 0xffa4c4a8, 0xff26382e,
              0xff42f588, 0xffc4f53d, 0xff66e896, 0xffd2f54d, 0xff4ee69e, 0xff8ef53d, 0xffa8f54d, 0xff70e678 },
            // 4 Sunset (情熱的なトワイライト・サンセットオレンジ)
            { 0xff1f1512, 0xff2b1e18, 0xfffaf0e6, 0xffc8b4a2, 0xff382a22,
              0xffff9e3b, 0xffff4d6e, 0xffff7a54, 0xffff8f2e, 0xffffaa3d, 0xffffbe4d, 0xffff4259, 0xffff6b7d },
            // 5 Mono (ソリッド・ハイコントラストモノクローム)
            { 0xff161616, 0xff222222, 0xfff5f5f5, 0xffb0b0b0, 0xff303030,
              0xffe8e8e8, 0xffffffff, 0xffcccccc, 0xfff0f0f0, 0xffdedede, 0xfff5f5f5, 0xffc4c4c4, 0xffdcdcdc },
            // 6 Neon (漆黒 × 超発光エレクトリックサイバー)
            { 0xff0a0a12, 0xff14141e, 0xfff2f5ff, 0xff9eaac8, 0xff222234,
              0xff00ffc4, 0xffff268a, 0xff7575ff, 0xffff9e10, 0xff17d0ff, 0xff99ff00, 0xffff3355, 0xffb524ff },
            // 7 Vaporwave (鮮麗なヴェイパーウェイヴ・バイオレット)
            { 0xff15111f, 0xff1f1830, 0xfff4ecfb, 0xffbaaed2, 0xff2e2346,
              0xff38fae4, 0xffff59bc, 0xff9e6eff, 0xffff7de0, 0xff4db8ff, 0xffbe6eff, 0xffff5cb2, 0xffb566ff },
            // 8 Amber (リッチで温かいヴィンテージ・ゴールドアンバー)
            { 0xff1a1610, 0xff261f16, 0xfff7f0e2, 0xffc4b496, 0xff362b1e,
              0xffffd64d, 0xffff943d, 0xfff5c660, 0xffffa834, 0xfff5ca54, 0xfff0d058, 0xffff8034, 0xffe8b448 },
            // 9 Arctic (クリスタル・エレクトリックアークティック)
            { 0xff14181c, 0xff1e242a, 0xffedf5fa, 0xffa6c2cc, 0xff28343e,
              0xff47f7e2, 0xff66cbf7, 0xff7cb0f7, 0xff5feee0, 0xff4db8ff, 0xff63f2c5, 0xff57d6f5, 0xff72b8fa },
            // 10 Ableton Light (Ableton Live 風ライトグレー × 高視認オレンジ＆シアンブルー)
            //    bg=ライトグレー, panel=明るめグレー, text=チャコール黒, textDim=濃スレート, knobTrack=中グレー
            //    mint(OSC)=シアンブルー, pink(Master)=ディープオレンジ, lavender(Filter)=ビビッドオレンジ,
            //    peach(Env)=アンバーオレンジ, babyBlue(FX)=クリア水色, sage(Color)=ターコイズ水色,
            //    rose(Panic/Clip)=クリムゾン, lilac(Mod)=ディープブルー
            { 0xffb6b6b6, 0xffc8c8c8, 0xff161618, 0xff383a40, 0xff909094,
              0xff007ec7, 0xffd44510, 0xffe86000, 0xffd95200, 0xff008ed6, 0xff0092b3, 0xffc82032, 0xff0066a6 }
        } };
        return t;
    }

    inline juce::StringArray getThemeNames()
    {
        return { "Midnight", "Sakura", "Ocean", "Forest", "Sunset",
                 "Mono", "Neon", "Vaporwave", "Amber", "Arctic", "Ableton Light" };
    }

    inline void setTheme(int idx) noexcept
    {
        const int clamped = juce::jlimit(0, 10, idx);
        const auto& t = themes()[(size_t)clamped];
        isLight   = (clamped == 10);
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
        // panelLine/grid は text に連動（ライトテーマではさらに輪郭をクッキリ）
        panelLine = text.withAlpha(isLight ? 0.28f : 0.20f);
        grid      = text.withAlpha(isLight ? 0.16f : 0.12f);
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

        if (isLight)
        {
            c = c.withMultipliedSaturation(1.15f);
            c = c.withMultipliedBrightness(0.85f + 0.15f * bright01);
            return c;
        }

        c = c.withMultipliedSaturation(1.5f);
        c = c.withMultipliedBrightness(0.38f + 1.3f * bright01);
        if (c.getSaturation() < 0.12f)
            c = c.withMultipliedBrightness(0.75f + 0.5f * bright01);
        return c;
    }
}
