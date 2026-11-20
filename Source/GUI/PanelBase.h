// ==========================================
// File: PanelBase.h
// 各タブパネル共通のヘルパー（ノブ/コンボ/セクション見出しの生成と配置）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

#include "ColorPalette.h"
#include "ValueKnob.h"
#include "GlowToggle.h"
#include "KnobModMenu.h"

namespace WTUI
{
    // ノブ1つ分のグリッド寸法（Granular 準拠）
    constexpr int kKnobW  = 78;   // 列ピッチ
    constexpr int kKnobH  = 66;   // ノブ本体の高さ
    constexpr int kLabelH = 15;   // ラベル高さ
    constexpr int kCellH  = kKnobH + kLabelH; // 1セルの総高さ

    inline void placeKnob(juce::Slider& s, juce::Label& l, int x, int y)
    {
        s.setBounds(x, y, kKnobW - 8, kKnobH);
        l.setBounds(x, y + kKnobH, kKnobW - 8, kLabelH);
    }

    inline void placeCombo(juce::Label& l, juce::ComboBox& c, int x, int y, int w)
    {
        l.setBounds(x, y, w, 14);
        c.setBounds(x, y + 16, w, 24);
    }

    inline void drawSection(juce::Graphics& g, const juce::String& name,
                            int x, int y, int w, juce::Colour accent)
    {
        g.setColour(accent);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(name, x, y, w, 14, juce::Justification::centredLeft);
        g.setColour(accent.withAlpha(0.35f));
        g.fillRect(x, y + 16, w, 1);
    }

    // 薄いカード背景（FX / MSEG など、まとまりを見せたいところで使う）
    inline void drawCard(juce::Graphics& g, juce::Rectangle<int> r, float radius = 8.0f)
    {
        g.setColour(WTColors::text.withAlpha(0.035f));
        g.fillRoundedRectangle(r.toFloat(), radius);
        g.setColour(WTColors::panelLine);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), radius, 1.0f);
    }

    // ==========================================================================
    // ★ Ver2.2: ノブ中央の数値に単位を持たせる
    //
    //   従来はレンジの広さだけで小数桁を決めていたため、
    //     UNISON が "1.00" / Attack が "0.010"（秒）/ CUTOFF が "20000"
    //   のように読みづらい表示になっていた。
    //
    //   単位はパラメータ ID から引く（unitForParam）ので、
    //   90 箇所ある addKnob() の呼び出し側は一切変更しなくてよい。
    //   ノブ幅は 70px しかないため、単位は 1〜2 文字に抑えている。
    // ==========================================================================
    enum class Unit
    {
        Raw,        // 従来どおり（レンジ幅から桁数を決める）
        Percent,    // 0..1 / -1..1        -> "50%"  "-25%"
        Hz,         // Hz                  -> "440"  "1.20k"  "20.0k"
        Db,         // dB                  -> "-1.0dB"
        Ms,         // 値がミリ秒          -> "100ms" "1.50s"
        Sec,        // 値が秒              -> "10ms"  "1.50s"
        Semitone,   // 半音                -> "+12st" "-7.5st"
        Cents,      // 0..1 を 0..100 cent -> "20c"
        Bit,        // ビット深度          -> "24b"
        Ratio,      // 倍率                -> "2.5x"
        Int,        // 整数                -> "12"
        Num2        // 単位なし小数 2 桁   -> "1.50"
    };

    // パラメータ ID -> 単位。ここに無い ID は
    //   レンジが [-1, 1] に収まるなら Percent、それ以外は Raw になる。
    inline Unit unitForParam(const juce::String& id)
    {
        // --- Hz ---
        if (id == "flt_a_cutoff" || id == "flt_b_cutoff"
            || id == "color_pre_hp" || id == "color_post_hp"
            || id == "ott_xlo" || id == "ott_xhi"
            || id == "fx_cho_speed" || id == "arp_speed"
            || id == "lfo1_rate" || id == "lfo2_rate" || id == "lfo3_rate"
            || id == "mseg1_rate" || id == "mseg2_rate")
            return Unit::Hz;

        // --- dB ---
        if (id == "limit_ceil" || id == "color_ir_vol"
            || id == "ott_gain" || id == "ott_gate"
            || id == "ott_g_lo" || id == "ott_g_mid" || id == "ott_g_hi")
            return Unit::Db;

        // --- 値がミリ秒のもの ---
        if (id == "osc_pdecay_time" || id == "m_glide"
            || id == "color_atk" || id == "color_dec")
            return Unit::Ms;

        // --- 値が秒のもの（エンベロープ / ディレイ） ---
        if (id == "fx_dly_time"
            || id == "a_atk" || id == "a_dec" || id == "a_rel"
            || id == "f_a_atk" || id == "f_a_dec" || id == "f_a_rel"
            || id == "f_b_atk" || id == "f_b_dec" || id == "f_b_rel"
            || id == "mod1_atk" || id == "mod1_dec" || id == "mod1_rel"
            || id == "mod2_atk" || id == "mod2_dec" || id == "mod2_rel"
            || id == "mod3_atk" || id == "mod3_dec" || id == "mod3_rel"
            // ★ Ver2.4: LFO / MSEG の DELAY（秒）
            || id == "lfo1_delay" || id == "lfo2_delay" || id == "lfo3_delay"
            || id == "mseg1_delay" || id == "mseg2_delay")
            return Unit::Sec;

        // --- 半音 ---
        if (id == "osc_pitch" || id == "osc_pdecay_amt"
            || id == "sub_pitch" || id == "m_pitch" || id == "m_pb"
            || id == "m_pb_up" || id == "m_pb_down" || id == "m_vib")
            return Unit::Semitone;

        // --- セント（0..1 を 0..100 cent としてマッピングしている） ---
        if (id == "osc_detune") return Unit::Cents;

        // --- その他 ---
        if (id == "shp_bit") return Unit::Bit;
        if (id == "dist_drive" || id == "shp_rate" || id == "osc_fm_ratio"
            || id == "mod1_speed" || id == "mod2_speed" || id == "mod3_speed") return Unit::Ratio;
        if (id == "osc_uni" || id == "max_voices" || id == "cfg_velgate_n"
            || id.startsWith("main_arp_euclid_") || id == "main_arp_octaves"
            || id == "main_arp_repeat" || id == "main_arp_offset") return Unit::Int;
        if (id == "osc_fm" || id == "color_spread") return Unit::Num2;

        return Unit::Raw;
    }
}

// ------------------------------------------
// 全パネルの基底: APVTS へのアタッチをまとめて保持する
//
// ★ Ver2.0: 各ノブのラベルに「現在値」をリアルタイム表示する。
//   変調が掛かっているノブは変調後の実効値を出す（アーク上の白ドットと一致）。
//   マウスオーバー中はパラメータ名に戻すので、名前も確認できる。
// ------------------------------------------
class WTPanel : public juce::Component,
                private juce::Timer
{
public:
    explicit WTPanel(juce::AudioProcessorValueTreeState& vts) : apvts(vts)
    {
        startTimerHz(20);
    }

    ~WTPanel() override
    {
        stopTimer();
        clearAttachments();
    }

    void clearAttachments()
    {
        sliderAtts.clear();
        comboAtts.clear();
        btnAtts.clear();
        paramAtts.clear();
    }

    // ノブ右クリックメニューから MATRIX / LFO / MSEG / ENV / CONFIG タブへ遷移するコールバック
    std::function<void(int tabId)> onNavigateTab;

protected:
    juce::AudioProcessorValueTreeState& apvts;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>>   sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>>   btnAtts;
    std::vector<std::unique_ptr<juce::ParameterAttachment>>                              paramAtts; // ★ Ver2.2b

    void addKnob(juce::Slider& s, juce::Label& l, const juce::String& text,
                 const juce::String& paramID, std::function<juce::Colour()> accent)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setColour(juce::Slider::rotarySliderFillColourId, accent ? accent() : WTColors::mint);
        // ★Ver2.0: 値はノブ中央に常時表示するため、ドラッグ中のポップアップは使わない
        s.setPopupDisplayEnabled(false, false, this);
        addAndMakeVisible(s);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        l.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(l);

        // ★ Ver2.2: 単位はパラメータ ID から引く（呼び出し側の変更は不要）
        WTUI::Unit unit = WTUI::Unit::Raw;

        if (paramID.isNotEmpty())
        {
            sliderAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramID, s));

            // Ctrl+左クリック / 右クリックメニューで戻すためのデフォルト値を保持しておく
            if (auto* prm = apvts.getParameter(paramID))
                s.getProperties().set("default_value",
                                      (double)prm->getNormalisableRange().convertFrom0to1(prm->getDefaultValue()));

            unit = WTUI::unitForParam(paramID);

            // 表に載っていない ID は、レンジが [-1, 1] に収まるなら % 表示にする
            if (unit == WTUI::Unit::Raw)
            {
                const auto& r = s.getNormalisableRange();
                if (r.start >= -1.001 && r.end <= 1.001)
                    unit = WTUI::Unit::Percent;
            }
        }

        // 右クリックで Modulation Matrix クイック設定メニューを開く
        if (auto* vk = dynamic_cast<ValueKnob*>(&s))
        {
            juce::Component::SafePointer<WTPanel> safePanel(this);
            vk->onRightClick = [safePanel, paramID, text](ValueKnob& k)
            {
                if (safePanel == nullptr) return;
                auto nav = [safePanel](int tabId)
                {
                    if (safePanel != nullptr && safePanel->onNavigateTab)
                        safePanel->onNavigateTab(tabId);
                };
                WTUI::KnobModMenu::showForKnob(k, safePanel->apvts, paramID, text, nav);
            };
        }

        knobAccents.push_back({ &s, accent });
        valueLabels.push_back({ &s, &l, text, juce::String(), unit });
    }

    void addCombo(juce::ComboBox& c, juce::Label& l, const juce::String& text,
                  const juce::StringArray& items, const juce::String& paramID)
    {
        c.addItemList(items, 1);
        c.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(c);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centredLeft);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        l.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(l);

        if (paramID.isNotEmpty())
            comboAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, paramID, c));
    }

    // ==========================================================================
    // ★ Ver2.2b: 表示順とパラメータ値を切り離したコンボボックス
    //
    //   JUCE の ComboBoxAttachment は「表示位置(index)」をそのままパラメータ値に
    //   使うため、リストの並びを変えると既存プリセットが別の項目を指してしまう。
    //   ここでは item ID に「本来の値 + 1」を持たせ、juce::ParameterAttachment で
    //   自前に橋渡しすることで、値を変えずに好きな順序で並べられるようにする。
    //
    //   Sync の BEAT に 2/1・4/1・8/1・16/1（内部値 9..12）を足しつつ、
    //   表示は 16/1 → 1/32 の音楽的な順に並べるために使う。
    // ==========================================================================
    void addOrderedCombo(juce::ComboBox& c, juce::Label& l, const juce::String& text,
                         const juce::StringArray& itemNames, const juce::Array<int>& itemValues,
                         const juce::String& paramID)
    {
        jassert(itemNames.size() == itemValues.size());
        for (int i = 0; i < itemNames.size(); ++i)
            c.addItem(itemNames[i], itemValues[i] + 1); // itemID は 1 以上でなければならない

        c.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(c);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centredLeft);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        l.setColour(juce::Label::textColourId, WTColors::textDim);
        addAndMakeVisible(l);

        if (auto* prm = apvts.getParameter(paramID))
        {
            // ParameterAttachment は非同期更新を挟むので、コンボが先に破棄されても
            // 安全なように SafePointer 経由で触る（基底クラスの paramAtts は
            // 派生クラスのコンボより後に破棄されるため）
            juce::Component::SafePointer<juce::ComboBox> safeBox(&c);
            auto att = std::make_unique<juce::ParameterAttachment>(
                *prm,
                [safeBox](float newValue)
                {
                    if (safeBox != nullptr)
                        safeBox->setSelectedId(juce::roundToInt(newValue) + 1, juce::dontSendNotification);
                });

            auto* attPtr = att.get();
            c.onChange = [attPtr, &c]
            {
                const int id = c.getSelectedId();
                if (id > 0) attPtr->setValueAsCompleteGesture((float)(id - 1));
            };

            att->sendInitialUpdate();
            paramAtts.push_back(std::move(att));
        }
    }

    // ==========================================================================
    // ★ Ver2.3: 「OSC / SUB のどちらのバスへ掛けるか」の 2 連ボタン
    //
    //   同じパラメータを MAIN のルーティング表と、各エフェクトのカード
    //   （FX / DYN / FILTER タブ）の両方に置く。APVTS を経由するので
    //   どちらで操作しても自動的に同期する。
    //   点灯 = そのバスへ掛かる（パネル内の他のボタンと同じ向き）。
    //
    //   slotId は "cho" / "dly" / "rev" / "amp" / "ott" / "sth" / "flt" / "dst"。
    // ==========================================================================
    struct RoutePair
    {
        GlowToggle osc { "OSC" };
        GlowToggle sub { "SUB" };
    };

    void addRoutePair(RoutePair& rp, const juce::String& slotId, std::function<juce::Colour()> accent)
    {
        addToggle(rp.osc, "rt_" + slotId + "_osc", accent);
        addToggle(rp.sub, "rt_" + slotId + "_sub", accent);
    }

    // 2 段（縦）に並べる標準配置
    static void placeRoutePair(RoutePair& rp, int x, int y, int w = 62, int h = 22, int gap = 4)
    {
        rp.osc.setBounds(x, y, w, h);
        rp.sub.setBounds(x, y + h + gap, w, h);
    }

    void addToggle(GlowToggle& b, const juce::String& paramID, std::function<juce::Colour()> accent)
    {
        if (accent) b.setAccentProvider(accent);
        addAndMakeVisible(b);
        if (paramID.isNotEmpty())
            btnAtts.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, paramID, b));
    }

protected:
    // 派生クラス用の定期処理フック（20Hz）。
    // WTPanel が juce::Timer を継承済みなので、派生側で改めて Timer を継承すると
    // 基底クラスが曖昧になる。周期処理が必要な場合はこれを override すること。
    virtual void panelTimerTick() {}

public:
    // テーマ切替後、ノブのアクセント色を再取得して塗り直す
    virtual void refreshTheme()
    {
        for (auto& ka : knobAccents)
            if (ka.slider != nullptr && ka.getter)
                ka.slider->setColour(juce::Slider::rotarySliderFillColourId, ka.getter());

        for (auto* child : getChildren())
            if (auto* lbl = dynamic_cast<juce::Label*>(child))
                lbl->setColour(juce::Label::textColourId, WTColors::textDim);

        repaint();
        for (auto* child : getChildren()) child->repaint();
    }

private:
    struct KnobAccent { juce::Slider* slider; std::function<juce::Colour()> getter; };
    std::vector<KnobAccent> knobAccents;

    // ★ Ver2.0: ラベルは常にパラメータ名。数値はノブ中央へ描画する（disp_text プロパティ経由）
    struct ValueLabel
    {
        juce::Slider* slider;
        juce::Label*  label;
        juce::String  name;
        juce::String  lastText;
        WTUI::Unit    unit = WTUI::Unit::Raw; // ★ Ver2.2
    };
    std::vector<ValueLabel> valueLabels;

    // レンジの広さに応じて桁数を決める（-24..24 なら小数1桁、20..20000 なら整数など）
    static juce::String formatRaw(const juce::Slider& s, double v)
    {
        const auto& r = s.getNormalisableRange();
        const double span = r.end - r.start;

        if (span >= 2000.0) return juce::String(juce::roundToInt(v));
        if (span >= 100.0)  return juce::String(v, 1);
        if (span >= 10.0)   return juce::String(v, 2);
        return juce::String(v, 3);
    }

    // ★ Ver2.2: 単位付きの整形。ノブ幅 70px に収まるよう単位は 1〜2 文字。
    static juce::String formatValue(const juce::Slider& s, double v, WTUI::Unit unit)
    {
        switch (unit)
        {
            case WTUI::Unit::Percent:
                return juce::String(juce::roundToInt(v * 100.0)) + "%";

            case WTUI::Unit::Hz:
                if (v >= 10000.0) return juce::String(v * 0.001, 1) + "k";
                if (v >= 1000.0)  return juce::String(v * 0.001, 2) + "k";
                if (v >= 100.0)   return juce::String(juce::roundToInt(v));
                if (v >= 10.0)    return juce::String(v, 1);
                if (v >= 1.0)     return juce::String(v, 2);
                // ★ Ver2.2: LFO Rate が対数レンジになり 0.01Hz まで連続で動くので、
                //   1Hz 未満は 3 桁出さないと数字が変わらなくなる
                return juce::String(v, 3);

            case WTUI::Unit::Db:
                return juce::String(v, 1) + "dB";

            case WTUI::Unit::Ms: // 値がミリ秒
                if (v >= 1000.0) return juce::String(v * 0.001, 2) + "s";
                return juce::String(juce::roundToInt(v)) + "ms";

            case WTUI::Unit::Sec: // 値が秒
                if (v < 1.0) return juce::String(juce::roundToInt(v * 1000.0)) + "ms";
                return juce::String(v, 2) + "s";

            case WTUI::Unit::Semitone:
            {
                const bool whole = std::abs(v - (double)juce::roundToInt(v)) < 0.005;
                const juce::String num = whole ? juce::String(juce::roundToInt(v))
                                               : juce::String(v, 1);
                return (v > 0.0 ? "+" : "") + num + "st";
            }

            case WTUI::Unit::Cents:
                return juce::String(juce::roundToInt(v * 100.0)) + "c";

            case WTUI::Unit::Bit:
                return juce::String(juce::roundToInt(v)) + "b";

            case WTUI::Unit::Ratio:
                return juce::String(v, (std::abs(v) < 10.0 ? 2 : 1)) + "x";

            case WTUI::Unit::Int:
                return juce::String(juce::roundToInt(v));

            case WTUI::Unit::Num2:
                return juce::String(v, 2);

            case WTUI::Unit::Raw:
            default:
                return formatRaw(s, v);
        }
    }

    void timerCallback() override
    {
        panelTimerTick();

        if (!isVisible()) return;

        for (auto& vl : valueLabels)
        {
            if (vl.slider == nullptr) continue;

            auto& props = vl.slider->getProperties();
            double shown = vl.slider->getValue();

            // 変調が掛かっているノブは、変調後の実効値を表示する
            if ((bool)props.getWithDefault("mod_active", false) && props.contains("mod_live"))
            {
                const float live = juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("mod_live", 0.0f));
                shown = vl.slider->getNormalisableRange().convertFrom0to1(live);
            }

            const juce::String text = formatValue(*vl.slider, shown, vl.unit);
            if (text != vl.lastText)
            {
                vl.lastText = text;
                props.set("disp_text", text);  // ノブ中央へ描画される
                vl.slider->repaint();
            }
        }
    }
};

// ------------------------------------------
// MOD Arc ヘルパー: 変調レンジ帯をノブへ書き込む
// （BassSynth のマトリクス深度計算に合わせた 0..1 正規化差分を渡す）
// ------------------------------------------
namespace WTUI
{
    // liveDepth: いま実際に掛かっている変調量（0..1 正規化空間での差分）。
    //            アーク上の白ドット位置になる。
    inline void applyModRing(juce::Slider& s, float minDepth, float maxDepth, float liveDepth = 0.0f)
    {
        auto& props = s.getProperties();
        const bool shouldBeActive = (maxDepth - minDepth > 0.001f);
        const bool currentlyActive = props.getWithDefault("mod_active", false);
        bool changed = (currentlyActive != shouldBeActive);

        if (shouldBeActive)
        {
            const auto range = s.getNormalisableRange();
            const float pNorm = range.convertTo0to1((float)s.getValue());
            const float newMin = juce::jlimit(0.0f, 1.0f, pNorm + minDepth);
            const float newMax = juce::jlimit(0.0f, 1.0f, pNorm + maxDepth);
            const float newLive = juce::jlimit(0.0f, 1.0f, pNorm + liveDepth);

            const float oldMin = props.getWithDefault("mod_min", 0.0f);
            const float oldMax = props.getWithDefault("mod_max", 1.0f);
            const float oldLive = props.getWithDefault("mod_live", -1.0f);

            if (std::abs(newMin - oldMin) > 0.001f || std::abs(newMax - oldMax) > 0.001f)
            {
                props.set("mod_min", newMin);
                props.set("mod_max", newMax);
                changed = true;
            }
            if (std::abs(newLive - oldLive) > 0.002f)
            {
                props.set("mod_live", newLive);
                changed = true;
            }
            props.set("mod_active", true);
        }
        else
        {
            props.set("mod_active", false);
        }

        if (changed) s.repaint();
    }
}
