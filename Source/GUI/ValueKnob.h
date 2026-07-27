// ==========================================
// File: ValueKnob.h
// ロータリースライダー。
//  ★ Ver2.0:
//    - 値はノブ中央に常時表示する（描画は ArcDialLookAndFeel 側）
//    - 左ダブルクリック : 数値を直接入力
//    - 右ダブルクリック : デフォルト値へ復帰
//      （JUCE は右ボタンの mouseDoubleClick を必ずしも発行しないため、
//        mouseDown 側で自前に二度押しを判定する）
//    - ドラッグ中のポップアップ表示は廃止（中央表示と二重になるため）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include "ColorPalette.h"

class ValueKnob : public juce::Slider
{
public:
    ValueKnob() = default;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown())
        {
            const auto now = juce::Time::getMillisecondCounter();
            if (lastRightDownMs != 0 && (now - lastRightDownMs) < kDoubleClickMs)
            {
                lastRightDownMs = 0;
                resetToDefault();
            }
            else
            {
                lastRightDownMs = now;
            }
            return; // 右ボタンではドラッグによる値変更を行わない
        }

        juce::Slider::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown()) return;
        juce::Slider::mouseDrag(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown()) return;
        juce::Slider::mouseUp(e);
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown()) { resetToDefault(); return; }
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

private:
    static constexpr juce::uint32 kDoubleClickMs = 450;
    juce::uint32 lastRightDownMs = 0;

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

        edPtr->onReturnKey = [this, edPtr, &box]
        {
            const double v = edPtr->getText().getDoubleValue();
            setValue(v, juce::sendNotificationSync); // Slider が自動でレンジにクランプ
            box.dismiss();
        };
        edPtr->onEscapeKey = [&box] { box.dismiss(); };
        edPtr->onFocusLost = [&box] { box.dismiss(); };

        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<juce::TextEditor>(edPtr)]
        {
            if (safe != nullptr) safe->grabKeyboardFocus();
        });
    }
};
