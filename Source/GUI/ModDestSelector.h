// ==============================================================================
// Source/GUI/ModDestSelector.h
//
// MATRIX の DESTINATION 選択用コントロール（PicoSampler の ModDestSelector を移植）。
//
// 通常の ComboBox は 30 項目が縦一列に並ぶため、目的の宛先を探しにくかった。
// これをクリックすると系統別（OSC / MORPH / FILTER / DIST / COLOR / LFO / MASTER）に
// サブメニュー分類されたツリー状の PopupMenu を表示するようにする。
//
// ★ 実装上の注意（PicoSampler v1.1.0 での修正をそのまま引き継ぐ）
//   APVTS の getParameterAsValue() が返す juce::Value に直接ぶら下がってはいけない。
//   この Value は APVTS 内部の ValueTree の子ノードを直接参照しているため、
//     apvts.replaceState()  （プリセット読込 / DAW セッション復元）
//   でツリーが丸ごと差し替わると、参照先が孤立した古いノードのまま取り残される。
//   結果として
//     ・プリセットを読み込んでも表示が更新されない（None のまま）
//     ・以後この UI から値を変えてもパラメータに届かない
//   という不具合になる。
//   juce::ParameterAttachment は「パラメータ本体」を購読するので影響を受けない。
// ==============================================================================
#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include "ColorPalette.h"

class ModDestSelector : public juce::Component
{
public:
    ModDestSelector() = default;
    ~ModDestSelector() override = default;

    // カテゴリ分類済みの PopupMenu を返す関数を外から注入する。
    // 引数には現在の選択値が渡るので、該当項目にチェックを付けられる。
    std::function<juce::PopupMenu(int currentDest)> buildMenu;

    // 表示名の一覧（MatrixPanel::destNames() をそのまま渡す）
    void setNames(const juce::StringArray& n) { names = n; refreshText(); }

    void bindTo(juce::AudioProcessorValueTreeState& state, const juce::String& paramID)
    {
        attachment.reset();
        param = state.getParameter(paramID);
        if (param == nullptr) { jassertfalse; return; } // パラメータIDの綴り間違い

        attachment = std::make_unique<juce::ParameterAttachment>(
            *param,
            [this](float newDenormalisedValue) { updateFromValue(newDenormalisedValue); },
            nullptr);

        attachment->sendInitialUpdate();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();

        g.setColour(WTColors::knobTrack);
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(isMouseOver() ? WTColors::accentMod : WTColors::panelLine);
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

        auto textArea = b.reduced(8.0f, 0.0f);
        textArea.removeFromRight(14.0f);

        g.setColour(currentDest > 0 ? WTColors::text : WTColors::textDim);
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawText(currentText, textArea, juce::Justification::centred, true);

        // 通常の ComboBox と同じ見た目にして操作感を揃える
        g.setColour(WTColors::accentMod);
        const float ax = b.getRight() - 12.0f;
        const float ay = b.getCentreY();
        juce::Path arrow;
        arrow.addTriangle(ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.fillPath(arrow);
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (buildMenu == nullptr || attachment == nullptr) return;

        juce::PopupMenu menu = buildMenu(currentDest);
        juce::Component::SafePointer<ModDestSelector> safeThis(this);

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
            [safeThis](int result)
            {
                if (safeThis == nullptr || result <= 0) return;
                if (safeThis->attachment == nullptr) return;
                // itemID = dest + 1（0 は PopupMenu の「選択せずに閉じた」予約値のため）
                safeThis->attachment->setValueAsCompleteGesture((float)(result - 1));
            });
    }

private:
    void updateFromValue(float denormalisedValue)
    {
        // 非正規化値は float の丸め誤差で整数ちょうどにならないことがある。
        // 切り捨てると宛先が 1 つ手前にずれるため必ず四捨五入する。
        currentDest = juce::roundToInt(denormalisedValue);
        refreshText();
    }

    void refreshText()
    {
        if (currentDest < 0 || currentDest >= names.size()) currentDest = 0;
        currentText = names.isEmpty() ? juce::String("None") : names[currentDest];
        repaint();
    }

    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;

    juce::StringArray names;
    int currentDest = 0;
    juce::String currentText { "None" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModDestSelector)
};
