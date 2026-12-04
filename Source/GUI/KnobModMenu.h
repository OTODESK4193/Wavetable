// ==============================================================================
// Source/GUI/KnobModMenu.h
//
// 各ノブ（ValueKnob）の右クリックから Modulation Matrix を即座にアサイン・
// インライン編集（Amount / Bipolar / 削除 / ソースタブ移動）するための仕組み。
//
// ・既存の Matrix パラメータ（matrix_src/dest/amt/bip_0..17）を APVTS 経由で
//   直接操作するため、DSP・プリセット・DAW オートメーションと 100% 互換。
// ・paramID -> destIdx (1..47) を 1 箇所で管理するため、各パネルの addKnob()
//   呼び出し側を変更せずに全 47 宛先ノブへ自動適用される。
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>
#include <cmath>

#include "ColorPalette.h"
#include "ValueKnob.h"

namespace WTUI
{
    // PluginEditor::Tab と同じ並び（PluginEditor.cpp 側で static_assert 検証）
    namespace TabId
    {
        constexpr int kMain   = 0;
        constexpr int kFilter = 1;
        constexpr int kLfo    = 2;
        constexpr int kMseg   = 3;
        constexpr int kEnv    = 4;
        constexpr int kMatrix = 5;
        constexpr int kColor  = 6;
        constexpr int kDyn    = 7;
        constexpr int kFx     = 8;
        constexpr int kArp    = 9;
        constexpr int kConfig = 10;
    }

    constexpr int kMatrixSlotsCount   = 18;
    constexpr int kMatrixSourcesCount = 12; // 0=None, 1..11
    constexpr int kMatrixDestsCount   = 66; // 0=None, 1..65

    // ==========================================================================
    // パラメータ ID -> Matrix Destination インデックス (1..65, 未対応は 0)
    // MatrixPanel::destNames() および各パネルの applyModRings() と 1 対 1 対応
    // ==========================================================================
    inline int modDestForParam(const juce::String& id)
    {
        // --- OSC / MORPH / SUB / MASTER (MainPanel) ---
        if (id == "osc_pos")           return 1;
        if (id == "osc_fm")            return 2;
        if (id == "osc_morph_a_amt")   return 3;
        if (id == "osc_morph_a_shift") return 4;
        if (id == "osc_morph_b_amt")   return 5;
        if (id == "osc_morph_b_shift") return 6;
        if (id == "osc_morph_c_amt")   return 7;
        if (id == "osc_morph_c_shift") return 8;
        if (id == "m_gain")            return 13;
        if (id == "osc_pitch")         return 14;
        if (id == "dist_drive")        return 15;
        if (id == "shp_amt")           return 16;
        if (id == "shp_rate")          return 17;
        if (id == "shp_bit")           return 18;
        if (id == "m_pitch")           return 23;
        if (id == "osc_pdecay_amt")    return 24;
        if (id == "osc_pdecay_time")   return 25;
        if (id == "osc_fm_ratio")      return 26;
        if (id == "sub_vol")           return 45;
        if (id == "osc_detune")        return 46;
        if (id == "osc_width")         return 47;
        if (id == "osc_level")         return 51;

        // --- FILTER (FilterPanel) ---
        if (id == "flt_a_cutoff")      return 9;
        if (id == "flt_a_res")         return 10;
        if (id == "flt_b_cutoff")      return 11;
        if (id == "flt_b_res")         return 12;
        if (id == "flt_a_formant")     return 27;
        if (id == "flt_b_formant")     return 28;
        if (id == "flt_mix")           return 29;
        if (id == "flt_a_env_amt")     return 52;
        if (id == "flt_b_env_amt")     return 53;
        if (id == "flt_a_combmix")     return 57;
        if (id == "flt_b_combmix")     return 58;

        // --- COLOR / LFO / MSEG (ColorPanel / LfoPanel / MsegPanel) ---
        if (id == "color_mix")         return 19;
        if (id == "color_ir_vol")      return 64;
        if (id == "arp_level")         return 65;
        if (id == "lfo1_rate")         return 20;
        if (id == "lfo2_rate")         return 21;
        if (id == "lfo3_rate")         return 22;
        if (id == "lfo1_amt")          return 48;
        if (id == "lfo2_amt")          return 49;
        if (id == "lfo3_amt")          return 50;
        if (id == "mseg1_rate")        return 55;
        if (id == "mseg2_rate")        return 56;

        // --- ARP (ArpPanel) ---
        if (id == "main_arp_gate")        return 30;
        if (id == "main_arp_swing")       return 31;
        if (id == "main_arp_euclid_hits") return 32;
        if (id == "main_arp_rate_free")   return 33;

        // --- FX (FxPanel) ---
        if (id == "fx_cho_mix")        return 34;
        if (id == "fx_cho_depth")      return 35;
        if (id == "fx_cho_speed")      return 59;
        if (id == "fx_dly_mix")        return 36;
        if (id == "fx_dly_fb")         return 37;
        if (id == "fx_dly_time")       return 54;
        if (id == "fx_rev_mix")        return 38;
        if (id == "fx_rev_size")       return 39;
        if (id == "fx_rev_decay")      return 40;
        if (id == "fx_rev_damp")       return 60;
        if (id == "fx_amp_drive")      return 41;
        if (id == "fx_amp_mix")        return 42;
        if (id == "fx_amp_tone")       return 61;
        if (id == "fx_amp_presence")   return 62;

        // --- DYNAMICS (DynPanel) ---
        if (id == "ott_depth")         return 43;
        if (id == "soothe_depth")      return 44;
        if (id == "soothe_foc")        return 63;

        return 0;
    }

    inline juce::String matrixSourceName(int srcIdx)
    {
        static const char* kNames[kMatrixSourcesCount] = {
            "None", "MOD 1", "MOD 2", "MOD 3",
            "LFO 1", "LFO 2", "LFO 3",
            "MSEG 1", "MSEG 2",
            "Velocity", "Vel>n", "Trig.Ran"
        };
        if (srcIdx >= 0 && srcIdx < kMatrixSourcesCount) return kNames[srcIdx];
        return "None";
    }

    inline juce::String matrixSourceMenuLabel(int srcIdx)
    {
        switch (srcIdx)
        {
            case 1:  return "MOD ENV 1";
            case 2:  return "MOD ENV 2";
            case 3:  return "MOD ENV 3";
            default: return matrixSourceName(srcIdx);
        }
    }

    inline juce::String matrixDestName(int destIdx)
    {
        static const char* kNames[kMatrixDestsCount] = {
            "None", "WT: Position", "WT: FM Amt", "WT: MorphA Amt", "WT: MorphA Shf",
            "WT: MorphB Amt", "WT: MorphB Shf", "WT: MorphC Amt", "WT: MorphC Shf",
            "FLT A: Cutoff", "FLT A: Reso", "FLT B: Cutoff", "FLT B: Reso", "PRF: Gain",
            "WT: Pitch", "DIST: Drive", "DIST: Shaper Amt", "DIST: Rate", "DIST: Bits",
            "COLOR: Mix", "LFO 1: Rate", "LFO 2: Rate", "LFO 3: Rate",
            "PRF: M.Pitch", "WT: P.Decay", "WT: P.Time", "WT: FM Ratio",
            "FLT A: Vowel", "FLT B: Vowel", "FLT: Mix (B)",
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
            "COLOR: IR Vol", "COLOR: Arp Level"
        };
        if (destIdx >= 0 && destIdx < kMatrixDestsCount) return kNames[destIdx];
        return "None";
    }

    // ソース番号に対応する編集タブ ID（クリックで該当モジュレータ設定へ移動）
    inline int tabForSource(int srcIdx)
    {
        if (srcIdx >= 1 && srcIdx <= 3)  return TabId::kEnv;
        if (srcIdx >= 4 && srcIdx <= 6)  return TabId::kLfo;
        if (srcIdx >= 7 && srcIdx <= 8)  return TabId::kMseg;
        if (srcIdx >= 9 && srcIdx <= 11) return TabId::kConfig;
        return TabId::kMatrix;
    }

    // ソース側の ON スイッチ ID（アサイン時に OFF なら自動で ON にするため）
    inline juce::String onParamForSource(int srcIdx)
    {
        switch (srcIdx)
        {
            case 1: return "mod1_on";
            case 2: return "mod2_on";
            case 3: return "mod3_on";
            case 4: return "lfo1_on";
            case 5: return "lfo2_on";
            case 6: return "lfo3_on";
            case 7: return "mseg1_on";
            case 8: return "mseg2_on";
            default: return {};
        }
    }

    // ==========================================================================
    // Matrix スロット操作ヘルパー（APVTS 経由・DAW オートメーション整合）
    // ==========================================================================
    namespace ModMatrixOps
    {
        struct AssignedSlot
        {
            int   slot    = -1;
            int   srcIdx  = 0;
            float amount  = 0.0f;
            bool  bipolar = false;
        };

        inline void setParamDenorm(juce::AudioProcessorValueTreeState& apvts,
                                   const juce::String& paramID, float denormValue)
        {
            if (auto* p = apvts.getParameter(paramID))
            {
                const float norm = p->convertTo0to1(denormValue);
                p->beginChangeGesture();
                p->setValueNotifyingHost(norm);
                p->endChangeGesture();
            }
        }

        inline int readIntParam(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
        {
            if (auto* raw = apvts.getRawParameterValue(id))
                return juce::roundToInt(raw->load(std::memory_order_relaxed));
            return 0;
        }

        inline float readFloatParam(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
        {
            if (auto* raw = apvts.getRawParameterValue(id))
                return raw->load(std::memory_order_relaxed);
            return 0.0f;
        }

        inline std::vector<AssignedSlot> findAssignedSlots(juce::AudioProcessorValueTreeState& apvts, int destIdx)
        {
            std::vector<AssignedSlot> result;
            if (destIdx <= 0 || destIdx >= kMatrixDestsCount) return result;

            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                const int src  = readIntParam(apvts, "matrix_src_"  + si);
                const int dest = readIntParam(apvts, "matrix_dest_" + si);
                if (src > 0 && dest == destIdx)
                {
                    AssignedSlot info;
                    info.slot    = s;
                    info.srcIdx  = src;
                    info.amount  = readFloatParam(apvts, "matrix_amt_" + si);
                    info.bipolar = readFloatParam(apvts, "matrix_bip_" + si) > 0.5f;
                    result.push_back(info);
                }
            }
            return result;
        }

        inline int countUsedSlots(juce::AudioProcessorValueTreeState& apvts)
        {
            int count = 0;
            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                if (readIntParam(apvts, "matrix_src_" + si) > 0
                    && readIntParam(apvts, "matrix_dest_" + si) > 0)
                    ++count;
            }
            return count;
        }

        // 空きスロット検索: 完全空き (src==0 && dest==0) を最優先、次点で片側無効
        inline int findFreeSlot(juce::AudioProcessorValueTreeState& apvts)
        {
            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                if (readIntParam(apvts, "matrix_src_" + si) == 0
                    && readIntParam(apvts, "matrix_dest_" + si) == 0)
                    return s;
            }
            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                if (readIntParam(apvts, "matrix_src_" + si) == 0
                    || readIntParam(apvts, "matrix_dest_" + si) == 0)
                    return s;
            }
            return -1;
        }

        inline void clearSlot(juce::AudioProcessorValueTreeState& apvts, int slot)
        {
            if (slot < 0 || slot >= kMatrixSlotsCount) return;
            const juce::String si = juce::String(slot);
            // 先に src=0 でオーディオ側のレーンを即無効化してから他を初期化
            setParamDenorm(apvts, "matrix_src_"  + si, 0.0f);
            setParamDenorm(apvts, "matrix_dest_" + si, 0.0f);
            setParamDenorm(apvts, "matrix_amt_"  + si, 0.0f);
            setParamDenorm(apvts, "matrix_bip_"  + si, 0.0f);
        }

        inline void clearPair(juce::AudioProcessorValueTreeState& apvts, int srcIdx, int destIdx)
        {
            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                if (readIntParam(apvts, "matrix_src_" + si) == srcIdx
                    && readIntParam(apvts, "matrix_dest_" + si) == destIdx)
                    clearSlot(apvts, s);
            }
        }

        inline void clearAllForDest(juce::AudioProcessorValueTreeState& apvts, int destIdx)
        {
            for (int s = 0; s < kMatrixSlotsCount; ++s)
            {
                const juce::String si = juce::String(s);
                if (readIntParam(apvts, "matrix_dest_" + si) == destIdx)
                    clearSlot(apvts, s);
            }
        }

        // 新規アサイン: ノブ位置に応じたスマート初期方向 + ソース自動 ON
        inline int assignSource(juce::AudioProcessorValueTreeState& apvts,
                                int srcIdx, int destIdx, float knobNorm01)
        {
            if (srcIdx <= 0 || srcIdx >= kMatrixSourcesCount) return -1;
            if (destIdx <= 0 || destIdx >= kMatrixDestsCount) return -1;

            const int slot = findFreeSlot(apvts);
            if (slot < 0) return -1;

            // ソース側が OFF の場合は自動で有効化する
            const juce::String onId = onParamForSource(srcIdx);
            if (onId.isNotEmpty() && readFloatParam(apvts, onId) < 0.5f)
                setParamDenorm(apvts, onId, 1.0f);

            // ノブが上限付近（例: Cutoff 20kHz 全開）なら下向き -0.50、それ以外は +0.50
            const float initialAmt = (knobNorm01 > 0.75f) ? -0.50f : 0.50f;
            const juce::String si = juce::String(slot);

            // 先に amt / bip / dest を整えてから最後に src をセットし一時グリッチを防ぐ
            setParamDenorm(apvts, "matrix_amt_"  + si, initialAmt);
            setParamDenorm(apvts, "matrix_bip_"  + si, 0.0f);
            setParamDenorm(apvts, "matrix_dest_" + si, (float)destIdx);
            setParamDenorm(apvts, "matrix_src_"  + si, (float)srcIdx);
            return slot;
        }
    }

    // ==========================================================================
    // インライン編集行: 右クリックメニュー内で Amount / BIP / 削除 / タブ移動を完結
    //   CustomComponent(false) により、スライダードラッグや BIP 切替中も
    //   メニューが閉じず、音を聴きながらリアルタイムに調整できる。
    // ==========================================================================
    class ModSlotMenuRow final : public juce::PopupMenu::CustomComponent
    {
    public:
        ModSlotMenuRow(juce::AudioProcessorValueTreeState& vts,
                       int slotIndex,
                       int srcIndex,
                       std::function<void(int tabId)> onJumpToSource)
            : juce::PopupMenu::CustomComponent(false),
              apvts(vts),
              slot(slotIndex),
              srcIdx(srcIndex),
              jumpCallback(std::move(onJumpToSource))
        {
            const juce::String si = juce::String(slot);

            // 1. ソースバッジ（クリックで LFO / MSEG / ENV / CONFIG タブへ移動）
            srcBtn.setButtonText("#" + juce::String(slot + 1) + " " + matrixSourceName(srcIdx));
            srcBtn.setTooltip("Open " + matrixSourceName(srcIdx) + " tab");
            srcBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack.withAlpha(0.75f));
            srcBtn.setColour(juce::TextButton::textColourOffId,
                             WTColors::isLight ? WTColors::accentMod.darker(0.15f) : WTColors::accentMod.brighter(0.25f));
            srcBtn.onClick = [this]
            {
                if (cleared) return;
                auto cb = jumpCallback;
                const int targetTab = tabForSource(srcIdx);
                triggerMenuItem(); // 先にメニューを安全に閉じてからタブ切替
                if (cb)
                    juce::MessageManager::callAsync([cb, targetTab] { cb(targetTab); });
            };
            addAndMakeVisible(srcBtn);

            // 2. Bipolar トグル（MATRIX タブと APVTS 経由で完全同期）
            bipBtn.setButtonText("BIP");
            bipBtn.setClickingTogglesState(true);
            bipBtn.setTooltip("Toggle Unipolar / Bipolar");
            bipBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
            bipBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::accentMod.withAlpha(0.35f));
            bipBtn.setColour(juce::TextButton::textColourOffId, WTColors::textDim);
            bipBtn.setColour(juce::TextButton::textColourOnId, WTColors::text);
            addAndMakeVisible(bipBtn);

            // 3. Amount 双方向横スライダー（ArcDialLookAndFeel::drawLinearSlider が中央0描画）
            amtSlider.setSliderStyle(juce::Slider::LinearHorizontal);
            amtSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            amtSlider.setPopupDisplayEnabled(false, false, nullptr);
            amtSlider.setDoubleClickReturnValue(true, 0.0);
            amtSlider.setColour(juce::Slider::trackColourId, WTColors::accentMod);
            amtSlider.onValueChange = [this] { updateValueText(); };
            addAndMakeVisible(amtSlider);

            // 4. リアルタイム % 表示ラベル
            valLabel.setJustificationType(juce::Justification::centredRight);
            valLabel.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
            valLabel.setColour(juce::Label::textColourId, WTColors::text);
            addAndMakeVisible(valLabel);

            // 5. 削除ボタン（メニューを閉じずに即解除し、複数スロット連続削除に対応）
            removeBtn.setButtonText(juce::String::fromUTF8("\xc3\x97")); // ×
            removeBtn.setTooltip("Remove this modulation");
            removeBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
            removeBtn.setColour(juce::TextButton::textColourOffId, WTColors::rose);
            removeBtn.onClick = [this]
            {
                if (cleared) return;
                cleared = true;
                amtAtt.reset();
                bipAtt.reset();
                ModMatrixOps::clearSlot(apvts, slot);

                srcBtn.setEnabled(false);
                bipBtn.setEnabled(false);
                amtSlider.setEnabled(false);
                removeBtn.setEnabled(false);
                srcBtn.setButtonText("#" + juce::String(slot + 1) + " Cleared");
                valLabel.setText("--", juce::dontSendNotification);
                valLabel.setColour(juce::Label::textColourId, WTColors::textDim);
                repaint();
            };
            addAndMakeVisible(removeBtn);

            // APVTS アタッチメント（メンバ宣言順によりコンポーネントより先に破棄される）
            amtAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                apvts, "matrix_amt_" + si, amtSlider);
            bipAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                apvts, "matrix_bip_" + si, bipBtn);

            updateValueText();
        }

        ~ModSlotMenuRow() override
        {
            amtAtt.reset();
            bipAtt.reset();
        }

        void getIdealSize(int& idealWidth, int& idealHeight) override
        {
            idealWidth  = 356;
            idealHeight = 30;
        }

        void paint(juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced(2.0f, 1.0f);
            g.setColour(cleared ? WTColors::knobTrack.withAlpha(0.18f)
                                : WTColors::text.withAlpha(0.05f));
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(WTColors::panelLine.withAlpha(cleared ? 0.4f : 0.8f));
            g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced(6, 4);
            srcBtn.setBounds(r.removeFromLeft(90));
            r.removeFromLeft(5);
            bipBtn.setBounds(r.removeFromLeft(36));
            r.removeFromLeft(6);
            removeBtn.setBounds(r.removeFromRight(22));
            r.removeFromRight(4);
            valLabel.setBounds(r.removeFromRight(42));
            r.removeFromRight(4);
            amtSlider.setBounds(r);
        }

    private:
        void updateValueText()
        {
            if (cleared) return;
            const int pct = juce::roundToInt(amtSlider.getValue() * 100.0);
            const juce::String sign = (pct > 0) ? "+" : "";
            valLabel.setText(sign + juce::String(pct) + "%", juce::dontSendNotification);
        }

        juce::AudioProcessorValueTreeState& apvts;
        int  slot   = -1;
        int  srcIdx = 0;
        bool cleared = false;
        std::function<void(int)> jumpCallback;

        // 注意: Attachment は必ず対象コンポーネントより後に宣言し、先に破棄させる
        juce::TextButton srcBtn;
        juce::TextButton bipBtn;
        juce::Slider     amtSlider;
        juce::Label      valLabel;
        juce::TextButton removeBtn;

        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amtAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bipAtt;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModSlotMenuRow)
    };

    // ==========================================================================
    // 右クリックメニュー表示エントリポイント
    // ==========================================================================
    namespace KnobModMenu
    {
        enum ActionId
        {
            kAssignSrcBase = 100, // 100 + srcIdx (1..11)
            kClearAll      = 200,
            kOpenMatrix    = 201,
            kResetDefault  = 202,
            kEnterValue    = 203,
            kDisabledInfo  = 299,
            kSlotRowBase   = 300  // 300 + slot (0..17) : CustomComponent 用
        };

        inline void showForKnob(ValueKnob& knob,
                                juce::AudioProcessorValueTreeState& apvts,
                                const juce::String& paramID,
                                const juce::String& fallbackLabel,
                                std::function<void(int tabId)> onNavigateTab)
        {
            const int destIdx = modDestForParam(paramID);
            const juce::String title = (destIdx > 0)
                ? matrixDestName(destIdx)
                : (fallbackLabel.isNotEmpty() ? fallbackLabel : paramID);

            juce::PopupMenu menu;

            if (destIdx > 0)
            {
                const auto assigned  = ModMatrixOps::findAssignedSlots(apvts, destIdx);
                const int  usedSlots = ModMatrixOps::countUsedSlots(apvts);
                const bool matrixFull = (ModMatrixOps::findFreeSlot(apvts) < 0);

                // --- ヘッダー ---
                juce::String header = title;
                if (!assigned.empty())
                    header += "  (" + juce::String((int)assigned.size()) + " assigned)";
                menu.addSectionHeader(header);

                // --- 1. 割り当て済みスロットのインライン編集行 ---
                if (!assigned.empty())
                {
                    for (const auto& a : assigned)
                    {
                        auto row = std::make_unique<ModSlotMenuRow>(apvts, a.slot, a.srcIdx, onNavigateTab);
                        const juce::String itemTitle = "Slot " + juce::String(a.slot + 1) + ": " + matrixSourceName(a.srcIdx);
                        menu.addCustomItem(kSlotRowBase + a.slot, std::move(row), nullptr, itemTitle);
                    }
                    menu.addSeparator();
                }

                // ソース -> 割り当て済みスロット番号 の早見表
                int slotOfSrc[kMatrixSourcesCount];
                for (int i = 0; i < kMatrixSourcesCount; ++i) slotOfSrc[i] = -1;
                for (const auto& a : assigned)
                    if (a.srcIdx > 0 && a.srcIdx < kMatrixSourcesCount && slotOfSrc[a.srcIdx] < 0)
                        slotOfSrc[a.srcIdx] = a.slot;

                auto addSourceItem = [&](juce::PopupMenu& target, int srcIdx)
                {
                    const int existingSlot = slotOfSrc[srcIdx];
                    const bool isAssigned = (existingSlot >= 0);
                    juce::String label = matrixSourceMenuLabel(srcIdx);
                    if (isAssigned)
                        label += "   [#" + juce::String(existingSlot + 1) + "]";

                    // 未割り当て & マトリクス満杯なら無効化、割り当て済みなら解除可能なので有効
                    const bool enabled = isAssigned || !matrixFull;
                    target.addItem(kAssignSrcBase + srcIdx, label, enabled, isAssigned);
                };

                // --- 2. クイックアサイン（LFO 1-3 / MSEG 1-2 / MOD ENV 1-3 をトップに配置） ---
                menu.addSectionHeader(matrixFull
                    ? "Matrix Full (" + juce::String(usedSlots) + "/" + juce::String(kMatrixSlotsCount) + " slots)"
                    : "Modulate with");

                for (int s = 4; s <= 6; ++s) addSourceItem(menu, s); // LFO 1-3
                menu.addSeparator();
                for (int s = 7; s <= 8; ++s) addSourceItem(menu, s); // MSEG 1-2
                menu.addSeparator();
                for (int s = 1; s <= 3; ++s) addSourceItem(menu, s); // MOD ENV 1-3
                menu.addSeparator();

                {
                    juce::PopupMenu noteSub;
                    for (int s = 9; s <= 11; ++s) addSourceItem(noteSub, s); // Velocity / Vel>n / Trig.Ran
                    menu.addSubMenu("Note / Trigger", noteSub);
                }

                menu.addSeparator();
                if (!assigned.empty())
                    menu.addItem(kClearAll, "Clear All Modulations");
                menu.addItem(kOpenMatrix, "Open MATRIX Tab");
            }
            else
            {
                menu.addSectionHeader(title);
                menu.addItem(kDisabledInfo, "(Not a Matrix Destination)", false, false);
            }

            // --- 3. 全ノブ共通操作 ---
            menu.addSeparator();
            menu.addItem(kResetDefault, "Reset to Default   (Ctrl+Click)");
            menu.addItem(kEnterValue,   "Enter Value...     (Double-Click)");

            // コールバックは SafePointer でノブの生存を必ず検証
            juce::Component::SafePointer<ValueKnob> safeKnob(&knob);
            auto* apvtsPtr = &apvts;

            menu.showMenuAsync(
                juce::PopupMenu::Options()
                    .withTargetComponent(&knob)
                    .withMinimumWidth(220),
                [safeKnob, apvtsPtr, destIdx, onNavigateTab](int result)
                {
                    if (safeKnob == nullptr || result <= 0) return;

                    if (result > kAssignSrcBase && result < kAssignSrcBase + kMatrixSourcesCount)
                    {
                        const int srcIdx = result - kAssignSrcBase;
                        // 既に割り当て済みならトグル解除、未割り当てなら空きスロットへアサイン
                        bool alreadyAssigned = false;
                        for (const auto& a : ModMatrixOps::findAssignedSlots(*apvtsPtr, destIdx))
                        {
                            if (a.srcIdx == srcIdx) { alreadyAssigned = true; break; }
                        }

                        if (alreadyAssigned)
                        {
                            ModMatrixOps::clearPair(*apvtsPtr, srcIdx, destIdx);
                        }
                        else
                        {
                            const auto& range = safeKnob->getNormalisableRange();
                            const float norm01 = (float)range.convertTo0to1(safeKnob->getValue());
                            ModMatrixOps::assignSource(*apvtsPtr, srcIdx, destIdx, norm01);
                        }
                    }
                    else if (result == kClearAll)
                    {
                        ModMatrixOps::clearAllForDest(*apvtsPtr, destIdx);
                    }
                    else if (result == kOpenMatrix)
                    {
                        if (onNavigateTab) onNavigateTab(TabId::kMatrix);
                    }
                    else if (result == kResetDefault)
                    {
                        safeKnob->resetToDefault();
                    }
                    else if (result == kEnterValue)
                    {
                        safeKnob->showTextEntry();
                    }
                });
        }
    }
}
