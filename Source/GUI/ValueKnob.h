// ==========================================
// File: ValueKnob.h
// ロータリースライダー。
//  ★ Ver2.0:
//    - 値はノブ中央に常時表示する（描画は ArcDialLookAndFeel 側）
//    - 数値の直接入力は「ダブルクリック」に変更（従来の右クリックは廃止）
//    - ドラッグ中のポップアップ表示も廃止（中央表示と二重になるため）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include "ColorPalette.h"

class ValueKnob : public juce::Slider
{
public:
    ValueKnob() = default;

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        showTextEntry();
    }

private:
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
