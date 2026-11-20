// ==========================================
// File: ValueKnob.h
// ロータリースライダー。
//  ★ Ver2.0+:
//    - 値はノブ中央に常時表示する（描画は ArcDialLookAndFeel 側）
//    - 左ダブルクリック  : 数値を直接入力
//    - Ctrl + 左クリック : デフォルト値へ復帰
//    - 右クリック        : Modulation Matrix クイック設定メニュー (onRightClick)
//    - ドラッグ中のポップアップ表示は廃止（中央表示と二重になるため）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <functional>
#include "ColorPalette.h"

class ValueKnob : public juce::Slider
{
public:
    ValueKnob() = default;

    // 右クリック時のメニュー表示コールバック（WTPanel::addKnob が自動接続）
    std::function<void(ValueKnob&)> onRightClick;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown())
        {
            if (onRightClick) onRightClick(*this);
            return; // 右ボタンではドラッグによる値変更を行わない
        }

        if (e.mods.isLeftButtonDown() && (e.mods.isCommandDown() || e.mods.isCtrlDown()))
        {
            ctrlResetPending = true;
            resetToDefault();
            return; // リセット直後のドラッグ誤動作を防止
        }

        ctrlResetPending = false;
        juce::Slider::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown() || ctrlResetPending) return;
        juce::Slider::mouseDrag(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown()) return;
        if (ctrlResetPending)
        {
            ctrlResetPending = false;
            return;
        }
        juce::Slider::mouseUp(e);
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown() || e.mods.isCommandDown() || e.mods.isCtrlDown())
            return;
        showTextEntry();
    }

    // デフォルト値は WTPanel::addKnob が "default_value" プロパティへ書き込む
    void resetToDefault()
    {
        const auto& props = getProperties();
        if (!props.contains("default_value")) return;

        const double d = (double)props["default_value"];
        setValue(d, juce::sendNotificationSync);
    }

    void showTextEntry()
    {
        auto editor = std::make_unique<juce::TextEditor>();
        editor->setSize(96, 26);
        editor->setJustification(juce::Justification::centred);
        editor->setColour(juce::TextEditor::backgroundColourId, WTColors::panel);
        editor->setColour(juce::TextEditor::textColourId, WTColors::text);
        editor->setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        editor->setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint.withAlpha(0.7f));
        editor->setInputRestrictions(12, "0123456789.-");
        editor->setText(juce::String(getValue(), 3), juce::dontSendNotification);
        editor->setSelectAllWhenFocused(true);
        editor->setWantsKeyboardFocus(true);

        auto* edPtr = editor.get();
        auto& box = juce::CallOutBox::launchAsynchronously(std::move(editor),
                                                           getScreenBounds(), nullptr);

        juce::Component::SafePointer<ValueKnob> safeThis(this);
        edPtr->onReturnKey = [safeThis, edPtr, &box]
        {
            if (safeThis != nullptr)
            {
                const double v = edPtr->getText().getDoubleValue();
                safeThis->setValue(v, juce::sendNotificationSync); // Slider が自動でレンジにクランプ
            }
            box.dismiss();
        };
        edPtr->onEscapeKey = [&box] { box.dismiss(); };
        edPtr->onFocusLost = [&box] { box.dismiss(); };

        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<juce::TextEditor>(edPtr)]
        {
            if (safe != nullptr) safe->grabKeyboardFocus();
        });
    }

private:
    bool ctrlResetPending = false;
};
