#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include <cmath>
#include "../GUI/ColorPalette.h"
#include "../Logic/FormulaParser.h"
#include "../Logic/FormulaGenerator.h"

// ★ 生成中の波形をミニスコープとして描画するコンポーネント
class MiniScope : public juce::Component
{
public:
    void setSamples(std::vector<float> newSamples)
    {
        samples = std::move(newSamples);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();

        // 1. ダークパネル背景 & 枠線
        g.setColour(WTColors::bg.darker(0.3f));
        g.fillRoundedRectangle(bounds, 6.0f);

        g.setColour(WTColors::panelLine.withAlpha(0.6f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

        // 2. 背景グリッドガイド
        auto b = bounds.reduced(6.0f);
        g.setColour(WTColors::panelLine.withAlpha(0.2f));
        g.drawHorizontalLine((int)b.getCentreY(), b.getX(), b.getRight());
        g.drawHorizontalLine((int)(b.getY() + b.getHeight() * 0.25f), b.getX(), b.getRight());
        g.drawHorizontalLine((int)(b.getY() + b.getHeight() * 0.75f), b.getX(), b.getRight());

        g.drawVerticalLine((int)b.getCentreX(), b.getY(), b.getBottom());
        g.drawVerticalLine((int)(b.getX() + b.getWidth() * 0.25f), b.getY(), b.getBottom());
        g.drawVerticalLine((int)(b.getX() + b.getWidth() * 0.75f), b.getY(), b.getBottom());

        if (samples.size() < 2) return;

        // 3. 波形パス構築
        juce::Path path;
        for (size_t i = 0; i < samples.size(); ++i)
        {
            float x = b.getX() + b.getWidth() * (float)i / (float)(samples.size() - 1);
            float y = b.getCentreY() - juce::jlimit(-1.1f, 1.1f, samples[i]) * b.getHeight() * 0.45f;
            if (i == 0) path.startNewSubPath(x, y);
            else        path.lineTo(x, y);
        }

        // 4. 太めのグロー線（外側二重ストローク）
        juce::ColourGradient glowGrad(WTColors::mint.withAlpha(0.22f), b.getX(), 0.0f,
                                      WTColors::lavender.withAlpha(0.22f), b.getRight(), 0.0f, false);
        g.setGradientFill(glowGrad);
        g.strokePath(path, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 5. メイン波形線 (鮮やか)
        juce::ColourGradient grad(WTColors::mint, b.getX(), 0.0f, WTColors::lavender, b.getRight(), 0.0f, false);
        g.setGradientFill(grad);
        g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    std::vector<float> samples;
};

// ★ STOCK ボタン用。左クリックは保存、右クリックはスロット消去
class StockButton : public juce::TextButton
{
public:
    std::function<void()> onRightClick;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClick) onRightClick();
            return;
        }
        juce::TextButton::mouseDown(e);
    }
};

class FormulaPanel : public juce::Component, private juce::Timer
{
public:
    std::function<void(const juce::File&)> onFileGenerated;
    std::function<void(bool active, const juce::File& tempFile)> onPreviewModeToggled;

private:
    FormulaParser stepParser;
    juce::AudioBuffer<float> generatedBuffer;
    bool isGenerating = false;
    int currentGenerationFrame = 0;
    float globalGenerationMax = 0.0f;
    std::vector<float> frameMaxes;
    bool shouldUpdateSynthOnComplete = false;
    bool pendingPreviewRegenerate = false;

public:
    FormulaPanel()
    {
        addAndMakeVisible(categoryBox);
        addAndMakeVisible(waveBox);
        addAndMakeVisible(waveDescLabel);
        waveDescLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        waveDescLabel.setFont(11.5f);
        waveDescLabel.setJustificationType(juce::Justification::topLeft);
        waveDescLabel.setMinimumHorizontalScale(1.0f);

        addAndMakeVisible(miniScope);

        for (auto& db : FormulaGen::waveDb())
            categoryBox.addItem(db.name, categoryBox.getNumItems() + 1);
        categoryBox.setSelectedItemIndex(0, juce::dontSendNotification);
        categoryBox.onChange = [this] { rebuildWaveList(); };

        waveBox.onChange = [this] { stockMorphActive = false; syncSerumModeFromSelectedWave(); updateWaveDesc(); regenerateFormula(); };

        for (int i = 0; i < FormulaGen::SLOT_COUNT; ++i)
        {
            auto& s = slots[(size_t)i];
            addAndMakeVisible(s.modBox);
            for (auto& m : FormulaGen::modDb())
                s.modBox.addItem(m.name, s.modBox.getNumItems() + 1);
            s.modBox.setSelectedItemIndex(0, juce::dontSendNotification);
            s.modBox.setTooltip(FormulaGen::modDb()[0].desc);
            s.modBox.onChange = [this, i] { onModSlotChanged(i); };

            addAndMakeVisible(s.linkBtn);
            s.linkMode = FormulaGen::LinkMode::LinkY_On;
            updateLinkButtonUI(s);
            s.linkBtn.onClick = [this, &s]
            {
                int current = static_cast<int>(s.linkMode);
                s.linkMode = static_cast<FormulaGen::LinkMode>((current + 1) % 4);
                updateLinkButtonUI(s);
                refreshModPreview();
            };

            addAndMakeVisible(s.amtSlider);
            s.amtSlider.setSliderStyle(juce::Slider::LinearHorizontal);
            s.amtSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            s.amtSlider.setRange(0.0, 100.0, 1.0);
            s.amtSlider.setValue(0.0, juce::dontSendNotification);
            s.amtSlider.setColour(juce::Slider::trackColourId, WTColors::mint);
            s.amtSlider.onValueChange = [this] { refreshModPreview(); };
        }

        addAndMakeVisible(formulaEditor);
        formulaEditor.setMultiLine(true);
        formulaEditor.setReturnKeyStartsNewLine(true);
        formulaEditor.setTabKeyUsedAsCharacter(false);
        formulaEditor.setColour(juce::TextEditor::backgroundColourId, WTColors::panel);
        formulaEditor.setColour(juce::TextEditor::textColourId, WTColors::text);
        formulaEditor.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        formulaEditor.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        formulaEditor.setTextToShowWhenEmpty("Enter Native or Serum formula (x, w, y, z, q, rint, sum, etc.)...", WTColors::textDim);

        addAndMakeVisible(recalcBtn);
        recalcBtn.setButtonText(juce::String::fromUTF8("\xE2\x9F\xB3 Recalc"));
        recalcBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        recalcBtn.setTooltip("Manually edited the formula text? Click to re-evaluate the preview.");
        recalcBtn.onClick = [this] { recalculateFromEditorText(); };

        // ★ Serum Formula 互換モードトグルボタン (自動検出とも連動)
        addAndMakeVisible(serumModeBtn);
        serumModeBtn.setButtonText("SERUM [x:-1..1]");
        serumModeBtn.setClickingTogglesState(true);
        serumModeBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        serumModeBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::babyBlue.withMultipliedBrightness(0.6f));
        serumModeBtn.setTooltip("Xfer Serum Formula Mode: x in [-1..1], w in [0..1], z in [0..1], y in [-1..1], q = FFT harmonics 1..512.");
        serumModeBtn.onClick = [this]
        {
            refreshMiniScopeFromPosition();
            if (previewSoundBtn.getToggleState())
            {
                if (!isGenerating) generateWavetable(false);
                else pendingPreviewRegenerate = true;
            }
        };

        addAndMakeVisible(formulaModeBadge);
        formulaModeBadge.setColour(juce::Label::textColourId, WTColors::textDim);
        formulaModeBadge.setFont(11.0f);
        formulaModeBadge.setJustificationType(juce::Justification::centredRight);

        addAndMakeVisible(generateBtn);
        generateBtn.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.45f));
        generateBtn.onClick = [this] { generateWavetable(true); };

        addAndMakeVisible(saveBtn);
        saveBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        saveBtn.onClick = [this] { saveWavetable(); };
        saveBtn.setEnabled(false);

        addAndMakeVisible(previewSoundBtn);
        previewSoundBtn.setButtonText(juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (Off)"));
        previewSoundBtn.setClickingTogglesState(true);
        previewSoundBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        previewSoundBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::mint.withMultipliedBrightness(0.65f));
        previewSoundBtn.setTooltip("Toggle Preview Mode: When ON, play keyboard notes to test formula sound without modifying synth oscillator waveform.");
        previewSoundBtn.onClick = [this]
        {
            bool isOn = previewSoundBtn.getToggleState();
            previewSoundBtn.setButtonText(isOn ? juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (ON)")
                                              : juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (Off)"));
            if (isOn)
            {
                generateWavetable(false);
            }
            else
            {
                if (onPreviewModeToggled)
                    onPreviewModeToggled(false, tempFile);
                statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
                statusLabel.setText("Preview Mode OFF", juce::dontSendNotification);
            }
        };

        addAndMakeVisible(statusLabel);
        statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        statusLabel.setFont(13.0f);
        statusLabel.setText("Adjust the wave / FX controls, then click Update Wavetable", juce::dontSendNotification);

        addAndMakeVisible(progressBar);
        progressBar.setColour(juce::ProgressBar::foregroundColourId, WTColors::mint);
        progressBar.setColour(juce::ProgressBar::backgroundColourId, WTColors::bg.darker(0.2f));
        progressBar.setVisible(false);

        addAndMakeVisible(positionSlider);
        positionSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        positionSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        positionSlider.setRange(0.0, 1.0, 0.01);
        positionSlider.setValue(0.0, juce::dontSendNotification);
        positionSlider.setColour(juce::Slider::trackColourId, WTColors::lavender);
        positionSlider.setTooltip("WT Position (Y / Z) for preview");
        positionSlider.onValueChange = [this] {
            refreshMiniScopeFromPosition();
            if (onPositionScrubbed) onPositionScrubbed(positionSlider.getValue());
        };

        addAndMakeVisible(positionLabel);
        positionLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        positionLabel.setFont(11.0f);
        positionLabel.setText("POS", juce::dontSendNotification);
        positionLabel.setJustificationType(juce::Justification::centredRight);

        addAndMakeVisible(lfoBtn);
        lfoBtn.setButtonText("LFO");
        lfoBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        lfoBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::lavender.withMultipliedBrightness(0.6f));
        lfoBtn.setClickingTogglesState(true);
        lfoBtn.setTooltip("Auto-sweep Position (Y / Z)");
        lfoBtn.onClick = [this]
        {
            if (lfoBtn.getToggleState())
            {
                lfoPhase = 0.0;
                if (!isGenerating)
                    startTimerHz(30);
            }
            else
            {
                if (!isGenerating)
                    stopTimer();
            }
        };

        addAndMakeVisible(stockSectionLabel);
        stockSectionLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        stockSectionLabel.setFont(11.0f);
        stockSectionLabel.setText("STOCK / MORPH", juce::dontSendNotification);

        for (int i = 0; i < kStockCount; ++i)
        {
            auto& b = stockBtns[(size_t)i];
            addAndMakeVisible(b);
            b.setButtonText("STOCK " + juce::String(i + 1));
            b.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
            b.setTooltip("Left-click: store the current waveform (at the current Pos) into Stock " + juce::String(i + 1)
                         + ".  Right-click: clear this slot.");
            b.onClick = [this, i] { captureStock(i); };
            b.onRightClick = [this, i] { clearStock(i); };
        }

        addAndMakeVisible(morphTypeBox);
        morphTypeBox.addItem("Linear Crossfade", 1);
        morphTypeBox.addItem("Equal-Power Crossfade", 2);
        morphTypeBox.addItem("Spectral Morph (FFT)", 3);
        morphTypeBox.setSelectedId(1, juce::dontSendNotification);
        morphTypeBox.setTooltip("How Stock 1 -> 2 -> 3 blend into each other across the generated wavetable.");

        addAndMakeVisible(applyMorphBtn);
        applyMorphBtn.setButtonText("Apply Stock Morph");
        applyMorphBtn.setColour(juce::TextButton::buttonColourId, WTColors::lavender.withMultipliedBrightness(0.5f));
        applyMorphBtn.setTooltip("Build a 256-frame wavetable that morphs Stock 1 -> 2 -> 3 and preview it.");
        applyMorphBtn.onClick = [this] { generateStockMorphWavetable(); };

        rebuildWaveList();
    }

    ~FormulaPanel() override
    {
        stopTimer();
    }

    // ★ V1.1.4: テーマ切替時に FormulaPanel 内の全コントロール色を再適用
    void refreshTheme()
    {
        waveDescLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        formulaModeBadge.setColour(juce::Label::textColourId, WTColors::textDim);
        statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        positionLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        stockSectionLabel.setColour(juce::Label::textColourId, WTColors::textDim);

        for (auto& s : slots)
        {
            s.amtSlider.setColour(juce::Slider::trackColourId, WTColors::mint);
            updateLinkButtonUI(s);
        }

        formulaEditor.setColour(juce::TextEditor::backgroundColourId, WTColors::isLight ? WTColors::panel.brighter(0.08f) : WTColors::panel);
        formulaEditor.setColour(juce::TextEditor::textColourId, WTColors::text);
        formulaEditor.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        formulaEditor.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        formulaEditor.applyColourToAllText(WTColors::text, true);
        formulaEditor.setTextToShowWhenEmpty("Enter Native or Serum formula (x, w, y, z, q, rint, sum, etc.)...", WTColors::textDim);

        auto styleStdBtn = [](juce::TextButton& b) {
            b.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
            b.setColour(juce::TextButton::textColourOffId, WTColors::text);
            b.setColour(juce::TextButton::textColourOnId, WTColors::text);
        };
        styleStdBtn(recalcBtn);
        styleStdBtn(saveBtn);
        styleStdBtn(serumModeBtn);
        serumModeBtn.setColour(juce::TextButton::buttonOnColourId,
                               WTColors::isLight ? WTColors::babyBlue.withAlpha(0.32f) : WTColors::babyBlue.withMultipliedBrightness(0.6f));
        styleStdBtn(previewSoundBtn);
        previewSoundBtn.setColour(juce::TextButton::buttonOnColourId,
                                  WTColors::isLight ? WTColors::mint.withAlpha(0.32f) : WTColors::mint.withMultipliedBrightness(0.65f));
        styleStdBtn(lfoBtn);
        lfoBtn.setColour(juce::TextButton::buttonOnColourId,
                         WTColors::isLight ? WTColors::lavender.withAlpha(0.32f) : WTColors::lavender.withMultipliedBrightness(0.6f));

        generateBtn.setColour(juce::TextButton::buttonColourId,
                              WTColors::isLight ? WTColors::mint.withAlpha(0.28f) : WTColors::mint.withMultipliedBrightness(0.45f));
        generateBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);

        applyMorphBtn.setColour(juce::TextButton::buttonColourId,
                                WTColors::isLight ? WTColors::lavender.withAlpha(0.28f) : WTColors::lavender.withMultipliedBrightness(0.5f));
        applyMorphBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);

        for (int i = 0; i < kStockCount; ++i)
        {
            auto& b = stockBtns[(size_t)i];
            b.setColour(juce::TextButton::textColourOffId, WTColors::text);
            b.setColour(juce::TextButton::buttonColourId,
                        stockFilled[(size_t)i]
                            ? (WTColors::isLight ? WTColors::mint.withAlpha(0.30f) : WTColors::mint.withMultipliedBrightness(0.55f))
                            : WTColors::knobTrack);
        }

        progressBar.setColour(juce::ProgressBar::foregroundColourId, WTColors::mint);
        progressBar.setColour(juce::ProgressBar::backgroundColourId, WTColors::bg.darker(0.15f));
        positionSlider.setColour(juce::Slider::trackColourId, WTColors::lavender);
        repaint();
    }

    void deactivatePreviewMode()
    {
        if (previewSoundBtn.getToggleState())
        {
            previewSoundBtn.setToggleState(false, juce::dontSendNotification);
            previewSoundBtn.setButtonText(juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (Off)"));
            if (onPreviewModeToggled)
                onPreviewModeToggled(false, tempFile);
        }
    }

    bool isCurrentWaveSerumPreset() const
    {
        int catIdx = juce::jmax(0, categoryBox.getSelectedItemIndex());
        int waveIdx = juce::jmax(0, waveBox.getSelectedItemIndex());
        auto& cats = FormulaGen::waveDb();
        if (catIdx >= (int)cats.size() || waveIdx >= (int)cats[(size_t)catIdx].waves.size()) return false;
        return cats[(size_t)catIdx].isSerumCategory || cats[(size_t)catIdx].waves[(size_t)waveIdx].isSerum;
    }

    void syncSerumModeFromSelectedWave()
    {
        serumModeBtn.setToggleState(isCurrentWaveSerumPreset(), juce::dontSendNotification);
    }

    void rebuildWaveList()
    {
        waveBox.clear(juce::dontSendNotification);
        int catIdx = juce::jmax(0, categoryBox.getSelectedItemIndex());
        auto& cats = FormulaGen::waveDb();
        if (catIdx >= (int)cats.size()) return;
        for (auto& w : cats[(size_t)catIdx].waves)
            waveBox.addItem(w.name, waveBox.getNumItems() + 1);
        waveBox.setSelectedItemIndex(0, juce::dontSendNotification);
        stockMorphActive = false;
        syncSerumModeFromSelectedWave();
        updateWaveDesc();
        regenerateFormula();
    }

    void updateWaveDesc()
    {
        int catIdx = juce::jmax(0, categoryBox.getSelectedItemIndex());
        int waveIdx = juce::jmax(0, waveBox.getSelectedItemIndex());
        auto& cats = FormulaGen::waveDb();
        if (catIdx >= (int)cats.size() || waveIdx >= (int)cats[(size_t)catIdx].waves.size()) return;
        waveDescLabel.setText(cats[(size_t)catIdx].waves[(size_t)waveIdx].desc, juce::dontSendNotification);
    }

    void onModSlotChanged(int i)
    {
        auto& s = slots[(size_t)i];
        int modIdx = juce::jmax(0, s.modBox.getSelectedItemIndex());
        auto& mods = FormulaGen::modDb();
        bool isNone = (modIdx == 0);

        s.modBox.setTooltip(mods[(size_t)modIdx].desc);
        if (!isNone && s.amtSlider.getValue() == 0.0)
            s.amtSlider.setValue(40.0, juce::dontSendNotification);
        if (isNone)
            s.amtSlider.setValue(0.0, juce::dontSendNotification);

        refreshModPreview();
    }

    void collectModSlotState(std::array<int, FormulaGen::SLOT_COUNT>& modType,
                              std::array<double, FormulaGen::SLOT_COUNT>& amt01,
                              std::array<FormulaGen::LinkMode, FormulaGen::SLOT_COUNT>& linkMode)
    {
        for (int i = 0; i < FormulaGen::SLOT_COUNT; ++i)
        {
            auto& s = slots[(size_t)i];
            modType[(size_t)i] = juce::jmax(0, s.modBox.getSelectedItemIndex());
            amt01[(size_t)i] = s.amtSlider.getValue() / 100.0;
            linkMode[(size_t)i] = s.linkMode;
        }
    }

    void refreshModPreview()
    {
        if (stockMorphActive)
        {
            refreshMiniScopeFromPosition();
            if (previewSoundBtn.getToggleState())
            {
                if (!isGenerating) generateWavetable(false);
                else pendingPreviewRegenerate = true;
            }
        }
        else
        {
            regenerateFormula();
        }
    }

    void regenerateFormula()
    {
        int catIdx = juce::jmax(0, categoryBox.getSelectedItemIndex());
        int waveIdx = juce::jmax(0, waveBox.getSelectedItemIndex());
        auto& cats = FormulaGen::waveDb();
        if (catIdx >= (int)cats.size() || waveIdx >= (int)cats[(size_t)catIdx].waves.size()) return;
        juce::String baseFormula = cats[(size_t)catIdx].waves[(size_t)waveIdx].formula;
        const bool isSerum = isCurrentWaveSerumPreset();

        std::array<int, FormulaGen::SLOT_COUNT> modType{};
        std::array<double, FormulaGen::SLOT_COUNT> amt01{};
        std::array<FormulaGen::LinkMode, FormulaGen::SLOT_COUNT> linkMode{};
        collectModSlotState(modType, amt01, linkMode);

        juce::String result = FormulaGen::generate(baseFormula, modType, amt01, linkMode, isSerum);
        currentFormulaText = result;
        formulaEditor.setText(result, juce::dontSendNotification);
        refreshMiniScopeFromPosition();

        if (previewSoundBtn.getToggleState())
        {
            if (!isGenerating)
                generateWavetable(false);
            else
                pendingPreviewRegenerate = true;
        }
    }

    void recalculateFromEditorText()
    {
        juce::String formulaText = formulaEditor.getText().trim();
        if (formulaText.isEmpty())
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Formula is empty!", juce::dontSendNotification);
            return;
        }

        // Stock Morph コメント行のまま Recalc が押された場合は Stock Morph プレビューを更新
        if (stockMorphActive && formulaText.startsWith("// Stock Morph"))
        {
            refreshMiniScopeFromPosition();
            statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
            statusLabel.setText("Recalculated Stock Morph preview.", juce::dontSendNotification);
            if (previewSoundBtn.getToggleState())
            {
                if (!isGenerating) generateWavetable(false);
                else pendingPreviewRegenerate = true;
            }
            return;
        }

        stockMorphActive = false;

        FormulaParser testParser;
        testParser.setSerumMode(serumModeBtn.getToggleState());
        if (!testParser.setFormula(formulaText.toStdString()))
        {
            std::string err;
            testParser.validate(err);
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(err), juce::dontSendNotification);
            return;
        }

        std::string err;
        if (!testParser.validate(err))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(err), juce::dontSendNotification);
            return;
        }

        if (testParser.isAutoDetectedSerum() && !serumModeBtn.getToggleState())
            serumModeBtn.setToggleState(true, juce::dontSendNotification);

        currentFormulaText = formulaText;
        refreshMiniScopeFromPosition();

        statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
        statusLabel.setText(testParser.usesSpectralQ()
                                ? "Recalculated preview (Serum Spectral FFT Mode: q = 1..512)."
                                : (serumModeBtn.getToggleState()
                                    ? "Recalculated preview (Serum Time-Domain Mode: x in -1..1)."
                                    : "Recalculated preview from edited formula."),
                            juce::dontSendNotification);

        if (previewSoundBtn.getToggleState())
        {
            if (!isGenerating) generateWavetable(false);
            else pendingPreviewRegenerate = true;
        }
    }

    // ★ 高品質1フレーム波形評価 (Time-Domain 2xオーバーサンプリング帯域制限 & Spectral FFT q=1..512 対応)
    void evaluateFormulaFrame2048(const FormulaParser& parser, int frameIdx, int numFrames, float* out2048)
    {
        const double yVal = (numFrames <= 1) ? 0.0 : (double)frameIdx / (double)(numFrames - 1);

        if (parser.usesSpectralQ())
        {
            // ★ Serum Spectral FFT 加算合成モード (q = 1 .. 512)
            std::array<float, kFrameSize * 2> spec{};
            for (int q = 1; q <= 512; ++q)
            {
                double amp = parser.evaluateSpectral(q, yVal, frameIdx);
                if (!std::isfinite(amp)) amp = 0.0;
                amp = std::clamp(amp, -16.0, 16.0);
                // JUCE Real-Only IFFT: Im[k] = -amp -> +amp * sin(2*pi*k*i/N)
                spec[(size_t)(2 * q)]     = 0.0f;
                spec[(size_t)(2 * q + 1)] = -(float)amp;
            }
            morphFFT.performRealOnlyInverseTransform(spec.data());
            for (int i = 0; i < kFrameSize; ++i)
                out2048[i] = std::isfinite(spec[(size_t)i]) ? spec[(size_t)i] : 0.0f;
            return;
        }

        // ★ Time-Domain 2x オーバーサンプリング (4096点) + FFT アンチエイリアス・バンドリミット (2048点へ変換)
        std::array<float, kOversampledSize * 2> osBuf{};
        for (int i = 0; i < kOversampledSize; ++i)
        {
            const double xNorm = (double)i / (double)kOversampledSize;
            double v = parser.evaluate(xNorm, yVal, 0.0, frameIdx);
            if (!std::isfinite(v)) v = 0.0;
            if (std::abs(v) > 16.0) v = (v > 0.0 ? 16.0 : -16.0);
            osBuf[(size_t)i] = (float)v;
        }

        oversampleFFT.performRealOnlyForwardTransform(osBuf.data(), true);

        std::array<float, kFrameSize * 2> ws2048{};
        constexpr int kMaxHarm = kFrameSize / 2; // 1024 (k = 1..1023)
        constexpr int kTaperStart = 960;
        constexpr float kScale = (float)kFrameSize / (float)kOversampledSize; // 0.5f

        for (int k = 1; k < kMaxHarm; ++k)
        {
            float weight = kScale;
            if (k >= kTaperStart)
            {
                const float u = (float)(k - kTaperStart) / (float)(kMaxHarm - kTaperStart);
                weight *= 0.5f * (1.0f + std::cos(u * juce::MathConstants<float>::pi));
            }
            ws2048[(size_t)(2 * k)]     = osBuf[(size_t)(2 * k)]     * weight;
            ws2048[(size_t)(2 * k + 1)] = osBuf[(size_t)(2 * k + 1)] * weight;
        }

        morphFFT.performRealOnlyInverseTransform(ws2048.data());
        for (int i = 0; i < kFrameSize; ++i)
            out2048[i] = std::isfinite(ws2048[(size_t)i]) ? ws2048[(size_t)i] : 0.0f;
    }

    void captureStock(int idx)
    {
        if (idx < 0 || idx >= kStockCount) return;

        if (stockMorphActive)
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Pick a wave from the category list first (the formula box currently shows a Stock Morph summary).", juce::dontSendNotification);
            return;
        }

        juce::String formulaText = formulaEditor.getText().trim();
        if (formulaText.isEmpty()) formulaText = currentFormulaText;
        if (formulaText.isEmpty())
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Formula is empty - nothing to stock!", juce::dontSendNotification);
            return;
        }

        FormulaParser parser;
        parser.setSerumMode(serumModeBtn.getToggleState());
        if (!parser.setFormula(formulaText.toStdString()))
        {
            std::string err;
            parser.validate(err);
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(err), juce::dontSendNotification);
            return;
        }
        std::string err;
        if (!parser.validate(err))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(err), juce::dontSendNotification);
            return;
        }

        double yVal = positionSlider.getValue();
        int frameIdx = juce::jlimit(0, 255, (int)std::round(yVal * 255.0));
        std::vector<float> wave((size_t)kFrameSize, 0.0f);
        evaluateFormulaFrame2048(parser, frameIdx, 256, wave.data());

        // ★ DCオフセット除去 + ピーク正規化
        double dcSum = 0.0;
        for (int i = 0; i < kFrameSize; ++i) dcSum += (double)wave[(size_t)i];
        const float dc = (float)(dcSum / (double)kFrameSize);
        float maxAbs = 0.0f;
        for (int i = 0; i < kFrameSize; ++i)
        {
            wave[(size_t)i] -= dc;
            maxAbs = juce::jmax(maxAbs, std::abs(wave[(size_t)i]));
        }

        if (maxAbs > 0.00001f)
            for (auto& v : wave) v = juce::jlimit(-1.0f, 1.0f, (v / maxAbs) * 0.95f);
        else
            std::fill(wave.begin(), wave.end(), 0.0f);

        stockWaves[(size_t)idx] = std::move(wave);
        stockFilled[(size_t)idx] = true;
        stockFormulaText[(size_t)idx] = formulaText;
        stockPosVal[(size_t)idx] = yVal;

        auto& b = stockBtns[(size_t)idx];
        b.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.55f));
        b.setTooltip("Stored @ Pos=" + juce::String(yVal, 2) + "   " + formulaText.substring(0, 40)
                     + "   (right-click to clear)");

        statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
        statusLabel.setText("Stock " + juce::String(idx + 1) + " captured @ Pos=" + juce::String(yVal, 2), juce::dontSendNotification);
    }

    void clearStock(int idx)
    {
        if (idx < 0 || idx >= kStockCount) return;
        if (!stockFilled[(size_t)idx])
        {
            statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
            statusLabel.setText("Stock " + juce::String(idx + 1) + " is already empty.", juce::dontSendNotification);
            return;
        }

        stockWaves[(size_t)idx].clear();
        stockFilled[(size_t)idx] = false;
        stockFormulaText[(size_t)idx].clear();
        stockPosVal[(size_t)idx] = 0.0;

        auto& b = stockBtns[(size_t)idx];
        b.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        b.setTooltip("Left-click: store the current waveform (at the current Pos) into Stock " + juce::String(idx + 1)
                     + ".  Right-click: clear this slot.");

        statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        statusLabel.setText("Stock " + juce::String(idx + 1) + " cleared.", juce::dontSendNotification);
    }

    void morphFrame(const float* A, const float* B, float t, int morphType, float* out, int N)
    {
        t = juce::jlimit(0.0f, 1.0f, t);
        if (morphType == 2) // Equal-Power Crossfade
        {
            float gA = std::cos(t * juce::MathConstants<float>::halfPi);
            float gB = std::sin(t * juce::MathConstants<float>::halfPi);
            for (int i = 0; i < N; ++i) out[i] = A[i] * gA + B[i] * gB;
        }
        else if (morphType == 3) // Spectral Morph (FFT)
        {
            spectralMorphFrame(A, B, t, out, N);
        }
        else // Linear Crossfade
        {
            for (int i = 0; i < N; ++i) out[i] = A[i] * (1.0f - t) + B[i] * t;
        }
    }

    // ★ FFT で倍音（振幅＋極座標最短アーク位相回転）を滑らかに補間する Spectral Morph
    //   逆相倍音でも t=0.5 で180°不連続反転を起こさず、単位円上を滑らかに回転補間する。
    void spectralMorphFrame(const float* A, const float* B, float t, float* out, int N)
    {
        jassert(N == kFrameSize);
        std::array<float, kFrameSize * 2> wsA{}, wsB{}, wsOut{};
        for (int i = 0; i < N; ++i) { wsA[(size_t)i] = A[i]; wsB[(size_t)i] = B[i]; }

        morphFFT.performRealOnlyForwardTransform(wsA.data(), true);
        morphFFT.performRealOnlyForwardTransform(wsB.data(), true);

        wsOut[0] = 0.0f;
        wsOut[1] = 0.0f;
        constexpr int nBins = kFrameSize / 2; // 1024
        constexpr float kPiF = juce::MathConstants<float>::pi;
        constexpr float kTwoPiF = juce::MathConstants<float>::twoPi;

        for (int k = 1; k < nBins; ++k)
        {
            const float reA = wsA[(size_t)(2 * k)], imA = wsA[(size_t)(2 * k + 1)];
            const float reB = wsB[(size_t)(2 * k)], imB = wsB[(size_t)(2 * k + 1)];
            const float magA = std::sqrt(reA * reA + imA * imA);
            const float magB = std::sqrt(reB * reB + imB * imB);
            const float newMag = magA * (1.0f - t) + magB * t;

            float outRe = 0.0f, outIm = 0.0f;
            if (newMag > 1.0e-9f)
            {
                if (magA > 1.0e-7f && magB > 1.0e-7f)
                {
                    const float phA = std::atan2(imA, reA);
                    const float phB = std::atan2(imB, reB);
                    float dPh = phB - phA;
                    dPh -= kTwoPiF * std::floor((dPh + kPiF) / kTwoPiF);
                    const float ph = phA + t * dPh;
                    outRe = newMag * std::cos(ph);
                    outIm = newMag * std::sin(ph);
                }
                else if (magA > 1.0e-7f)
                {
                    const float scale = newMag / magA;
                    outRe = reA * scale;
                    outIm = imA * scale;
                }
                else if (magB > 1.0e-7f)
                {
                    const float scale = newMag / magB;
                    outRe = reB * scale;
                    outIm = imB * scale;
                }
            }
            wsOut[(size_t)(2 * k)]     = outRe;
            wsOut[(size_t)(2 * k + 1)] = outIm;
        }
        wsOut[(size_t)(2 * nBins)]     = 0.0f;
        wsOut[(size_t)(2 * nBins + 1)] = 0.0f;

        morphFFT.performRealOnlyInverseTransform(wsOut.data());
        for (int i = 0; i < N; ++i) out[i] = wsOut[(size_t)i];
    }

    void generateStockMorphWavetable()
    {
        if (isGenerating)
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Please wait - a wavetable is already being generated.", juce::dontSendNotification);
            return;
        }

        int filledCount = 0;
        int firstFilled = -1, lastFilled = -1;
        for (int i = 0; i < kStockCount; ++i)
        {
            if (stockFilled[(size_t)i])
            {
                ++filledCount;
                if (firstFilled < 0) firstFilled = i;
                lastFilled = i;
            }
        }
        if (filledCount < 2)
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Need at least 2 STOCK slots filled to morph!", juce::dontSendNotification);
            return;
        }

        const bool allThree = stockFilled[0] && stockFilled[1] && stockFilled[2];
        const int morphType = morphTypeBox.getSelectedId();

        const int numFrames = 256;
        const int frameSize = kFrameSize;
        stockMorphBaseBuffer.setSize(1, frameSize * numFrames);
        stockMorphBaseBuffer.clear();
        auto* writePtr = stockMorphBaseBuffer.getWritePointer(0);

        std::vector<float> frameMaxesLocal((size_t)numFrames, 0.0f);
        float globalMax = 0.0f;
        std::vector<float> tmpFrame((size_t)frameSize);

        for (int f = 0; f < numFrames; ++f)
        {
            const float* A;
            const float* B;
            float t;

            if (allThree)
            {
                int mid = numFrames / 2;
                if (f <= mid) { A = stockWaves[0].data(); B = stockWaves[1].data(); t = (mid > 0) ? (float)f / (float)mid : 0.0f; }
                else          { A = stockWaves[1].data(); B = stockWaves[2].data(); t = (float)(f - mid) / (float)(numFrames - 1 - mid); }
            }
            else
            {
                A = stockWaves[(size_t)firstFilled].data();
                B = stockWaves[(size_t)lastFilled].data();
                t = (numFrames > 1) ? (float)f / (float)(numFrames - 1) : 0.0f;
            }

            morphFrame(A, B, t, morphType, tmpFrame.data(), frameSize);

            double dcSum = 0.0;
            for (int i = 0; i < frameSize; ++i) dcSum += (double)tmpFrame[(size_t)i];
            const float dc = (float)(dcSum / (double)frameSize);

            float fMax = 0.0f;
            for (int i = 0; i < frameSize; ++i)
            {
                float v = tmpFrame[(size_t)i] - dc;
                writePtr[f * frameSize + i] = v;
                fMax = std::max(fMax, std::abs(v));
            }
            frameMaxesLocal[(size_t)f] = fMax;
            globalMax = std::max(globalMax, fMax);
        }

        if (globalMax < 0.00001f)
        {
            stockMorphBaseBuffer.clear();
        }
        else
        {
            float globalGain = 0.95f / globalMax;
            for (int f = 0; f < numFrames; ++f)
            {
                float fMax = frameMaxesLocal[(size_t)f];
                auto* fPtr = writePtr + f * frameSize;
                if (fMax < 0.00001f) { std::fill(fPtr, fPtr + frameSize, 0.0f); continue; }
                float localGain = std::min(0.95f / fMax, globalGain * 4.0f);
                float blendedGain = std::min(localGain, globalGain * 0.5f + localGain * 0.5f);
                for (int i = 0; i < frameSize; ++i) fPtr[i] *= blendedGain;
            }
        }

        stockMorphActive = true;

        juce::String desc = "// Stock Morph (" + morphTypeBox.getText() + ")\n";
        for (int i = 0; i < kStockCount; ++i)
        {
            if (stockFilled[(size_t)i])
                desc += "// Stock " + juce::String(i + 1) + ": " + stockFormulaText[(size_t)i]
                      + "  @Pos=" + juce::String(stockPosVal[(size_t)i], 2) + "\n";
        }
        desc += "// Adjust the MOD sliders below to shape it further, then click \"Update Wavetable\" to load it into the synth.";
        formulaEditor.setText(desc, juce::dontSendNotification);
        currentFormulaText = desc;

        refreshMiniScopeFromPosition();

        statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
        statusLabel.setText("Stock Morph ready in preview. Adjust MOD, then click \"Update Wavetable\" to apply it to the synth.", juce::dontSendNotification);

        if (previewSoundBtn.getToggleState())
        {
            if (!isGenerating) generateWavetable(false);
            else pendingPreviewRegenerate = true;
        }
    }

    static inline float samplePeriodicHermite(const float* framePtr, int frameSize, double normPos01) noexcept
    {
        normPos01 -= std::floor(normPos01);
        const double posF = normPos01 * (double)frameSize;
        const int p1 = ((int)posF) & (frameSize - 1);
        const float frac = (float)(posF - std::floor(posF));
        const int p0 = (p1 - 1 + frameSize) & (frameSize - 1);
        const int p2 = (p1 + 1) & (frameSize - 1);
        const int p3 = (p1 + 2) & (frameSize - 1);
        const float y0 = framePtr[p0], y1 = framePtr[p1], y2 = framePtr[p2], y3 = framePtr[p3];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    void refreshMiniScopeFromPosition()
    {
        double yVal = positionSlider.getValue();
        if (stockMorphActive)
            updateMiniScopeFromStockMorph(yVal);
        else
            updateMiniScope(currentFormulaText, yVal);
    }

    void updateMiniScopeFromStockMorph(double yVal)
    {
        if (stockMorphBaseBuffer.getNumSamples() < kFrameSize)
        {
            miniScope.setSamples({});
            return;
        }

        formulaModeBadge.setText("Mode: Stock Morph + MOD", juce::dontSendNotification);

        std::array<int, FormulaGen::SLOT_COUNT> modType{};
        std::array<double, FormulaGen::SLOT_COUNT> amt01{};
        std::array<FormulaGen::LinkMode, FormulaGen::SLOT_COUNT> linkMode{};
        collectModSlotState(modType, amt01, linkMode);
        auto pipe = FormulaGen::buildModPipeline(modType, amt01, linkMode);

        FormulaParser xReadParser;
        xReadParser.setFormula(pipe.xReadExpr.toStdString());
        std::vector<FormulaParser> postParsers(pipe.postOpExprs.size());
        for (size_t k = 0; k < pipe.postOpExprs.size(); ++k)
            postParsers[k].setFormula(pipe.postOpExprs[k].toStdString());

        const int numFrames = 256;
        int frameIdx = juce::jlimit(0, numFrames - 1, (int)std::round(yVal * (numFrames - 1)));
        const float* framePtr = stockMorphBaseBuffer.getReadPointer(0) + (size_t)frameIdx * (size_t)kFrameSize;

        constexpr int N = 256;
        std::vector<float> preview((size_t)N);
        double dcSum = 0.0;
        for (int i = 0; i < N; ++i)
        {
            double xVal = (double)i / (double)N;
            double xRead = xReadParser.evaluate(xVal, yVal);
            double v = (double)samplePeriodicHermite(framePtr, kFrameSize, xRead);

            for (auto& pp : postParsers)
                v = pp.evaluate(xVal, yVal, v, frameIdx);

            if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
            preview[(size_t)i] = (float)v;
            dcSum += v;
        }

        const float dc = (float)(dcSum / (double)N);
        float maxAbs = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            preview[(size_t)i] -= dc;
            maxAbs = juce::jmax(maxAbs, std::abs(preview[(size_t)i]));
        }

        if (maxAbs < 0.00001f)
            std::fill(preview.begin(), preview.end(), 0.0f);
        else
            for (auto& v : preview) v /= maxAbs;

        miniScope.setSamples(std::move(preview));
    }

    void updateMiniScope(const juce::String& formulaText, double yVal)
    {
        FormulaParser parser;
        parser.setSerumMode(serumModeBtn.getToggleState());
        if (!parser.setFormula(formulaText.toStdString()))
        {
            miniScope.setSamples({});
            return;
        }
        std::string err;
        if (!parser.validate(err))
        {
            miniScope.setSamples({});
            return;
        }

        if (parser.usesSpectralQ())
            formulaModeBadge.setText("Engine: Serum Spectral FFT (512 bins) | 2x Anti-Aliased", juce::dontSendNotification);
        else if (parser.isSerumMode() || parser.isAutoDetectedSerum())
            formulaModeBadge.setText("Engine: Serum Time-Domain (x:-1..1, z:0..1) | 2x AA", juce::dontSendNotification);
        else
            formulaModeBadge.setText("Engine: Native Time-Domain (x:0..1, y:0..1) | 2x AA", juce::dontSendNotification);

        constexpr int N = 256;
        std::vector<float> preview((size_t)N);
        const int frameIdx = juce::jlimit(0, 255, (int)std::round(yVal * 255.0));

        if (parser.usesSpectralQ())
        {
            std::array<float, kFrameSize> fullFrame{};
            evaluateFormulaFrame2048(parser, frameIdx, 256, fullFrame.data());
            constexpr int stride = kFrameSize / N;
            for (int i = 0; i < N; ++i)
                preview[(size_t)i] = fullFrame[(size_t)(i * stride)];
        }
        else
        {
            for (int i = 0; i < N; ++i)
            {
                double xVal = (double)i / (double)N;
                double v = parser.evaluate(xVal, yVal, 0.0, frameIdx);
                if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
                if (std::abs(v) > 16.0) v = (v > 0.0 ? 16.0 : -16.0);
                preview[(size_t)i] = (float)v;
            }
        }

        double dcSum = 0.0;
        for (int i = 0; i < N; ++i) dcSum += (double)preview[(size_t)i];
        const float dc = (float)(dcSum / (double)N);
        float maxAbs = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            preview[(size_t)i] -= dc;
            maxAbs = juce::jmax(maxAbs, std::abs(preview[(size_t)i]));
        }

        if (maxAbs < 0.00001f)
            std::fill(preview.begin(), preview.end(), 0.0f);
        else
            for (auto& v : preview) v /= maxAbs;

        miniScope.setSamples(std::move(preview));
    }

    void requestPreview()
    {
        pendingPreviewAfterGenerate = true;
        generateWavetable(false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(8);

        // --- 下部アクション領域 ---
        auto bottomArea = area.removeFromBottom(62);
        area.removeFromBottom(6);

        int halfWidth = (bottomArea.getWidth() - 8) / 2;
        auto statusArea = bottomArea.removeFromLeft(halfWidth);
        bottomArea.removeFromLeft(8);
        auto btnArea = bottomArea;

        statusLabel.setBounds(statusArea.removeFromTop(18));
        statusArea.removeFromTop(4);
        progressBar.setBounds(statusArea.removeFromTop(10));

        auto btnRow1 = btnArea.removeFromTop(26);
        btnArea.removeFromTop(4);
        auto btnRow2 = btnArea.removeFromTop(26);

        int btnW = (btnRow1.getWidth() - 6) / 2;
        generateBtn.setBounds(btnRow1.removeFromLeft(btnW));
        btnRow1.removeFromLeft(6);
        saveBtn.setBounds(btnRow1);

        previewSoundBtn.setBounds(btnRow2);

        // --- 上部コントロール & 波形領域 と 数式エリア の分割 ---
        int topHeight = 205;
        auto topArea = area.removeFromTop(topHeight);
        area.removeFromTop(6);

        auto formulaArea = area;
        auto formulaHeader = formulaArea.removeFromTop(20);
        recalcBtn.setBounds(formulaHeader.removeFromLeft(90).reduced(1));
        formulaHeader.removeFromLeft(6);
        serumModeBtn.setBounds(formulaHeader.removeFromLeft(118).reduced(1));
        formulaHeader.removeFromLeft(6);
        formulaModeBadge.setBounds(formulaHeader);
        formulaArea.removeFromTop(2);
        formulaEditor.setBounds(formulaArea);

        // --- topArea 内の Split (LeftCol vs RightCol) ---
        int colW = (topArea.getWidth() - 10) / 2;
        auto leftCol = topArea.removeFromLeft(colW);
        topArea.removeFromLeft(10);
        auto rightCol = topArea;

        // 1. CategoryBox & WaveBox
        auto catWaveRow = leftCol.removeFromTop(22);
        int catW = (catWaveRow.getWidth() - 4) / 2;
        categoryBox.setBounds(catWaveRow.removeFromLeft(catW));
        catWaveRow.removeFromLeft(4);
        waveBox.setBounds(catWaveRow);
        leftCol.removeFromTop(3);

        // 2. Wave Description
        waveDescLabel.setBounds(leftCol.removeFromTop(16));
        leftCol.removeFromTop(4);

        // 3. MOD スロット 3基
        for (auto& s : slots)
        {
            auto slotRow = leftCol.removeFromTop(22);
            int mBoxW = (slotRow.getWidth() - 4) / 2;
            s.modBox.setBounds(slotRow.removeFromLeft(mBoxW));
            slotRow.removeFromLeft(4);
            s.linkBtn.setBounds(slotRow.removeFromLeft(36));
            slotRow.removeFromLeft(4);
            s.amtSlider.setBounds(slotRow);
            leftCol.removeFromTop(3);
        }

        leftCol.removeFromTop(2);

        // 4. STOCK / MORPH セクション
        stockSectionLabel.setBounds(leftCol.removeFromTop(14));
        leftCol.removeFromTop(2);

        {
            auto stockRow = leftCol.removeFromTop(22);
            int stockBtnW = (stockRow.getWidth() - 6) / kStockCount;
            for (int i = 0; i < kStockCount; ++i)
            {
                stockBtns[(size_t)i].setBounds(stockRow.removeFromLeft(stockBtnW));
                if (i < kStockCount - 1) stockRow.removeFromLeft(3);
            }
        }
        leftCol.removeFromTop(3);

        auto morphRow = leftCol.removeFromTop(22);
        int mTypeW = (morphRow.getWidth() - 4) / 2;
        morphTypeBox.setBounds(morphRow.removeFromLeft(mTypeW));
        morphRow.removeFromLeft(4);
        applyMorphBtn.setBounds(morphRow);

        // --- RightCol 内の配置 (MiniScope + POS / LFO) ---
        auto posRow = rightCol.removeFromBottom(20);
        rightCol.removeFromBottom(4);
        miniScope.setBounds(rightCol);

        positionLabel.setBounds(posRow.removeFromLeft(30));
        posRow.removeFromLeft(4);
        lfoBtn.setBounds(posRow.removeFromRight(40));
        posRow.removeFromRight(4);
        positionSlider.setBounds(posRow);
    }

    void timerCallback() override
    {
        // 1. LFO アニメーション
        if (lfoBtn.getToggleState() && !isGenerating)
        {
            lfoPhase += 0.02;
            if (lfoPhase > 2.0) lfoPhase -= 2.0;
            double pos = (lfoPhase <= 1.0) ? lfoPhase : (2.0 - lfoPhase);
            positionSlider.setValue(pos, juce::sendNotificationSync);
        }

        // 2. タイマー駆動のステップ波形生成（2xオーバーサンプリング帯域制限 / Spectral FFT）
        if (isGenerating)
        {
            const int numFrames = 256;
            const int frameSize = 2048;
            const int framesPerStep = 16; // AST事前コンパイル化により高速化されたため16フレーム/tick (16ステップ) で快適生成

            int endFrame = std::min(numFrames, currentGenerationFrame + framesPerStep);
            auto* writePtr = generatedBuffer.getWritePointer(0);

            for (int f = currentGenerationFrame; f < endFrame; ++f)
            {
                double yVal = (numFrames == 1) ? 0.0 : (double)f / (double)(numFrames - 1);
                float* dstFrame = writePtr + f * frameSize;

                const float* stockFramePtr = nullptr;
                if (stockMorphActive && stockMorphBaseBuffer.getNumSamples() >= (f + 1) * frameSize)
                    stockFramePtr = stockMorphBaseBuffer.getReadPointer(0) + (size_t)f * (size_t)frameSize;

                if (stockFramePtr != nullptr)
                {
                    float fMax = 0.0f;
                    for (int i = 0; i < frameSize; ++i)
                    {
                        double xVal = (double)i / (double)frameSize;
                        double xRead = morphXReadParser.evaluate(xVal, yVal);
                        double v = (double)samplePeriodicHermite(stockFramePtr, frameSize, xRead);
                        for (auto& pp : morphPostOpParsers)
                            v = pp.evaluate(xVal, yVal, v, f);
                        if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
                        float fVal = (float)v;
                        dstFrame[i] = fVal;
                        fMax = std::max(fMax, std::abs(fVal));
                    }
                    frameMaxes[(size_t)f] = fMax;
                    globalGenerationMax = std::max(globalGenerationMax, fMax);
                }
                else
                {
                    evaluateFormulaFrame2048(stepParser, f, numFrames, dstFrame);
                    float fMax = 0.0f;
                    for (int i = 0; i < frameSize; ++i)
                        fMax = std::max(fMax, std::abs(dstFrame[i]));
                    frameMaxes[(size_t)f] = fMax;
                    globalGenerationMax = std::max(globalGenerationMax, fMax);
                }
            }

            currentGenerationFrame = endFrame;
            generationProgress = (double)currentGenerationFrame / (double)numFrames;
            progressBar.repaint();

            if (currentGenerationFrame >= numFrames)
            {
                isGenerating = false;
                if (lfoBtn.getToggleState())
                    startTimerHz(30); // LFO の本来の 30Hz 周期へ戻す
                else
                    stopTimer();

                finishGenerationTask();
            }
        }
    }

    void generateWavetable(bool updateSynth = true)
    {
        if (stockMorphActive)
        {
            generateStockMorphFinal(updateSynth);
            return;
        }

        juce::String formulaText = formulaEditor.getText().trim();
        if (formulaText.isEmpty())
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Formula is empty!", juce::dontSendNotification);
            return;
        }

        stepParser.setSerumMode(serumModeBtn.getToggleState());
        if (!stepParser.setFormula(formulaText.toStdString()))
        {
            std::string errMsg;
            stepParser.validate(errMsg);
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(errMsg), juce::dontSendNotification);
            return;
        }

        std::string errMsg;
        if (!stepParser.validate(errMsg))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(errMsg), juce::dontSendNotification);
            return;
        }

        if (stepParser.isAutoDetectedSerum() && !serumModeBtn.getToggleState())
            serumModeBtn.setToggleState(true, juce::dontSendNotification);

        shouldUpdateSynthOnComplete = updateSynth;
        pendingPreviewRegenerate = false;
        currentGenerationFrame = 0;
        globalGenerationMax = 0.0f;
        frameMaxes.assign(256, 0.0f);
        generatedBuffer.setSize(1, 2048 * 256);
        generatedBuffer.clear();

        generationProgress = 0.0;
        progressBar.setVisible(true);

        statusLabel.setColour(juce::Label::textColourId, WTColors::babyBlue);
        statusLabel.setText(stepParser.usesSpectralQ()
                                ? "Generating 2048x256 Spectral FFT WT..."
                                : "Generating 2048x256 Band-Limited WT...",
                            juce::dontSendNotification);
        generateBtn.setEnabled(false);
        saveBtn.setEnabled(false);
        statusLabel.repaint();

        isGenerating = true;
        startTimerHz(60);
    }

    void generateStockMorphFinal(bool updateSynth)
    {
        if (stockMorphBaseBuffer.getNumSamples() < kFrameSize)
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("No Stock Morph data - click \"Apply Stock Morph\" first!", juce::dontSendNotification);
            return;
        }

        std::array<int, FormulaGen::SLOT_COUNT> modType{};
        std::array<double, FormulaGen::SLOT_COUNT> amt01{};
        std::array<FormulaGen::LinkMode, FormulaGen::SLOT_COUNT> linkMode{};
        collectModSlotState(modType, amt01, linkMode);
        auto pipe = FormulaGen::buildModPipeline(modType, amt01, linkMode);

        morphXReadParser.setFormula(pipe.xReadExpr.toStdString());
        morphPostOpParsers.clear();
        morphPostOpParsers.reserve(pipe.postOpExprs.size());
        for (auto& expr : pipe.postOpExprs)
        {
            FormulaParser p;
            p.setFormula(expr.toStdString());
            morphPostOpParsers.push_back(std::move(p));
        }

        shouldUpdateSynthOnComplete = updateSynth;
        pendingPreviewRegenerate = false;
        currentGenerationFrame = 0;
        globalGenerationMax = 0.0f;
        frameMaxes.assign(256, 0.0f);
        generatedBuffer.setSize(1, 2048 * 256);
        generatedBuffer.clear();

        generationProgress = 0.0;
        progressBar.setVisible(true);

        statusLabel.setColour(juce::Label::textColourId, WTColors::babyBlue);
        statusLabel.setText("Applying MOD to Stock Morph (2048x256)...", juce::dontSendNotification);
        generateBtn.setEnabled(false);
        saveBtn.setEnabled(false);
        statusLabel.repaint();

        isGenerating = true;
        startTimerHz(60);
    }

    void finishGenerationTask()
    {
        generateBtn.setEnabled(true);
        progressBar.setVisible(false);

        const int numFrames = 256;
        const int frameSize = 2048;
        const int totalSamples = numFrames * frameSize;
        auto* writePtr = generatedBuffer.getWritePointer(0);

        // ★ 各フレームからDCオフセットを完全除去してからピーク再計測
        globalGenerationMax = 0.0f;
        for (int f = 0; f < numFrames; ++f)
        {
            auto* fPtr = writePtr + f * frameSize;
            double dcSum = 0.0;
            for (int i = 0; i < frameSize; ++i) dcSum += (double)fPtr[i];
            const float dc = (float)(dcSum / (double)frameSize);
            float fMax = 0.0f;
            for (int i = 0; i < frameSize; ++i)
            {
                fPtr[i] -= dc;
                fMax = std::max(fMax, std::abs(fPtr[i]));
            }
            frameMaxes[(size_t)f] = fMax;
            globalGenerationMax = std::max(globalGenerationMax, fMax);
        }

        if (globalGenerationMax < 0.00001f)
        {
            generatedBuffer.clear();
        }
        else
        {
            float globalGain = 0.95f / globalGenerationMax;
            for (int f = 0; f < numFrames; ++f)
            {
                float fMax = frameMaxes[(size_t)f];
                auto* fPtr = writePtr + f * frameSize;

                if (fMax < 0.00001f)
                {
                    std::fill(fPtr, fPtr + frameSize, 0.0f);
                }
                else
                {
                    // 微小振幅フレームの過剰増幅を 4x 以内に制限し、自然なZフェードと音量を両立
                    float localGain = std::min(0.95f / fMax, globalGain * 4.0f);
                    float blendedGain = std::min(localGain, globalGain * 0.5f + localGain * 0.5f);
                    for (int i = 0; i < frameSize; ++i)
                    {
                        fPtr[i] *= blendedGain;
                    }
                }
            }
        }

        // ★ 一時ファイルの肥大化・消失防止:
        //   本体適用時は AppData\OtodeskWavetable\bs_formula_temp_active.wav に永続保存し、
        //   プレビュー時は %TEMP%\bs_formula_temp_preview.wav を上書き再利用する。
        juce::File targetWavFile;
        if (shouldUpdateSynthOnComplete)
        {
            juce::File appDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                    .getChildFile("OtodeskWavetable");
            appDir.createDirectory();
            targetWavFile = appDir.getChildFile("bs_formula_temp_active.wav");
        }
        else
        {
            juce::File tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
            targetWavFile = tempDir.getChildFile("bs_formula_temp_preview.wav");
        }

        if (targetWavFile.existsAsFile())
            targetWavFile.deleteFile();
        tempFile = targetWavFile;

        std::unique_ptr<juce::FileOutputStream> outStream(tempFile.createOutputStream());
        if (outStream != nullptr)
        {
            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::AudioFormatWriter> writer(wavFormat.createWriterFor(outStream.get(), 44100.0, 1, 24, {}, 0));
            if (writer != nullptr)
            {
                outStream.release();
                writer->writeFromAudioSampleBuffer(generatedBuffer, 0, totalSamples);
                writer.reset();

                saveBtn.setEnabled(true);

                if (shouldUpdateSynthOnComplete)
                {
                    // 本体へ適用した際は Preview Mode を自動解除してメイン SOURCE スコープの FROZEN を解除
                    deactivatePreviewMode();
                    statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
                    statusLabel.setText("Wavetable Applied to Synth!", juce::dontSendNotification);
                    if (onFileGenerated)
                        onFileGenerated(tempFile);
                }
                else
                {
                    if (onPreviewModeToggled && previewSoundBtn.getToggleState())
                    {
                        onPreviewModeToggled(true, tempFile);
                        statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
                        statusLabel.setText("Preview Mode ON: Play keyboard to test sound!", juce::dontSendNotification);
                    }
                    if (pendingPreviewRegenerate && previewSoundBtn.getToggleState())
                    {
                        pendingPreviewRegenerate = false;
                        generateWavetable(false);
                    }
                }
                return;
            }
        }

        statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
        statusLabel.setText("Failed to write formula WAV file.", juce::dontSendNotification);
        saveBtn.setEnabled(false);
    }

    void saveWavetable()
    {
        if (!tempFile.existsAsFile()) return;

        chooser = std::make_unique<juce::FileChooser>(
            "Save Wavetable",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav"
        );

        auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
        chooser->launchAsync(flags, [this](const juce::FileChooser& fc) {
            juce::File targetFile = fc.getResult();
            if (targetFile.existsAsFile() || targetFile.getParentDirectory().exists())
            {
                if (targetFile.getFileExtension().toLowerCase() != ".wav")
                    targetFile = targetFile.withFileExtension(".wav");

                if (tempFile.copyFileTo(targetFile))
                {
                    statusLabel.setColour(juce::Label::textColourId, juce::Colours::green);
                    statusLabel.setText("Saved to: " + targetFile.getFileName(), juce::dontSendNotification);
                }
                else
                {
                    statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
                    statusLabel.setText("Save failed!", juce::dontSendNotification);
                }
            }
        });
    }

private:
    juce::TextEditor formulaEditor;
    juce::TextButton recalcBtn;
    juce::TextButton serumModeBtn;
    juce::Label      formulaModeBadge;
    juce::TextButton generateBtn{ "Update Wavetable" };
    juce::TextButton saveBtn{ "Save as WAV..." };
    juce::TextButton previewSoundBtn{ juce::String::fromUTF8("\xE2\x96\xB6 Play Preview") };
    juce::Label statusLabel;
    double generationProgress = 0.0;
    juce::ProgressBar progressBar{ generationProgress };
    juce::File tempFile;
    std::unique_ptr<juce::FileChooser> chooser;
    bool pendingPreviewAfterGenerate = false;

    juce::ComboBox categoryBox, waveBox;
    juce::Label waveDescLabel;
    MiniScope miniScope;
    juce::String currentFormulaText;

    juce::Slider positionSlider;
    juce::Label positionLabel;
    juce::TextButton lfoBtn;
    double lfoPhase = 0.0;

    struct ModSlot
    {
        juce::ComboBox modBox;
        juce::TextButton linkBtn;
        FormulaGen::LinkMode linkMode = FormulaGen::LinkMode::LinkY_On;
        juce::Slider amtSlider;
    };
    std::array<ModSlot, FormulaGen::SLOT_COUNT> slots;

    void updateLinkButtonUI(ModSlot& s)
    {
        switch (s.linkMode)
        {
            case FormulaGen::LinkMode::LinkX_Off:
                s.linkBtn.setButtonText("x");
                s.linkBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
                s.linkBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
                s.linkBtn.setTooltip("LINK x (Off / Dark): Linear modulation across cycle phase (x / w). Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkX_On:
                s.linkBtn.setButtonText("X");
                s.linkBtn.setColour(juce::TextButton::buttonColourId,
                                    WTColors::isLight ? WTColors::mint.withAlpha(0.32f) : WTColors::mint.withMultipliedBrightness(0.65f));
                s.linkBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
                s.linkBtn.setTooltip("LINK X (ON / Lit): Windowed modulation in phase center (sin(x*pi)). Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkY_Off:
                s.linkBtn.setButtonText("y");
                s.linkBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
                s.linkBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
                s.linkBtn.setTooltip("LINK y (Off / Dark): Static modulation value. Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkY_On:
                s.linkBtn.setButtonText("Y");
                s.linkBtn.setColour(juce::TextButton::buttonColourId,
                                    WTColors::isLight ? WTColors::mint.withAlpha(0.32f) : WTColors::mint.withMultipliedBrightness(0.65f));
                s.linkBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
                s.linkBtn.setTooltip("LINK Y (ON / Lit): Modulation scales with wavetable frame position (y / z). Click to cycle (x -> X -> y -> Y)");
                break;
        }
    }

    static constexpr int kStockCount = 3;
    static constexpr int kFrameSize = 2048;
    static constexpr int kOversampledSize = 4096;
    std::array<std::vector<float>, kStockCount> stockWaves;
    std::array<bool, kStockCount> stockFilled{ false, false, false };
    std::array<juce::String, kStockCount> stockFormulaText;
    std::array<double, kStockCount> stockPosVal{ 0.0, 0.0, 0.0 };
    std::array<StockButton, kStockCount> stockBtns;
    juce::Label stockSectionLabel;
    juce::ComboBox morphTypeBox;
    juce::TextButton applyMorphBtn;
    juce::dsp::FFT morphFFT{ 11 };      // 2048点 (= kFrameSize) の real-only FFT
    juce::dsp::FFT oversampleFFT{ 12 }; // 4096点 (= kOversampledSize) 2x オーバーサンプリング帯域制限用 FFT

    bool stockMorphActive = false;
    juce::AudioBuffer<float> stockMorphBaseBuffer;
    FormulaParser morphXReadParser;
    std::vector<FormulaParser> morphPostOpParsers;

public:
    std::function<void(double)> onPositionScrubbed;
};

class WavetableBrowser : public juce::Component
{
public:
    std::function<void(const juce::File&)> onCustomFileSelected;
    std::function<void(int)> onFactoryIndexSelected;
    std::function<void(const juce::StringArray&)> onUserFoldersChanged;
    std::function<void(const juce::StringArray&)> onFavoritesChanged;
    std::function<void()> onCloseRequested;
    std::function<void(bool active, const juce::File& tempFile)> onPreviewModeToggled;

    WavetableBrowser(juce::AudioProcessorValueTreeState& vts) : apvts(vts)
    {
        catModel.owner = this;
        subCatModel.owner = this;
        fileModel.owner = this;

        categories.add("All");
        categories.add("Factory");
        categories.add("Favorite");
        categories.add("User");
        categories.add("Formula");

        catList.setModel(&catModel);
        subCatList.setModel(&subCatModel);
        fileList.setModel(&fileModel);

        catList.setRowHeight(40);
        subCatList.setRowHeight(40);
        fileList.setRowHeight(40);

        catList.setColour(juce::ListBox::backgroundColourId, WTColors::bg.withAlpha(0.98f));
        subCatList.setColour(juce::ListBox::backgroundColourId, WTColors::panel.darker(0.25f).withAlpha(0.98f));
        fileList.setColour(juce::ListBox::backgroundColourId, WTColors::panel.withAlpha(0.98f));

        addAndMakeVisible(catList);
        addAndMakeVisible(subCatList);
        addAndMakeVisible(fileList);

        addAndMakeVisible(addFolderBtn);
        addFolderBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        addFolderBtn.onClick = [this] { openFolderChooser(); };

        addAndMakeVisible(searchBox);
        searchBox.setColour(juce::TextEditor::backgroundColourId, WTColors::bg);
        searchBox.setColour(juce::TextEditor::textColourId, WTColors::text);
        searchBox.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        searchBox.setTextToShowWhenEmpty("Search...", WTColors::textDim);
        searchBox.onTextChange = [this] { updateFiles(); };

        addChildComponent(formulaPanel);
        formulaPanel.onFileGenerated = [this](const juce::File& f) {
            setOscWaveToCustom();
            currentFactoryIndex = -1;
            currentCustomFile = f;
            if (onCustomFileSelected)
                onCustomFileSelected(f);
        };
        formulaPanel.onPreviewModeToggled = [this](bool active, const juce::File& f) {
            if (onPreviewModeToggled)
                onPreviewModeToggled(active, f);
        };
        formulaPanel.onPositionScrubbed = [this](double y) {
            if (auto* prm = apvts.getParameter("osc_pos"))
            {
                prm->setValueNotifyingHost((float)y);
            }
        };

        currentFactoryIndex = (int)apvts.getRawParameterValue("osc_wave")->load();
        catList.selectRow(selectedCategoryIdx, false, true);
        subCatList.selectRow(selectedSubCategoryIdx, false, true);
        refreshTheme();
        updateSubCategories();
        updatePanelVisibility();
    }

    // ★ V1.1.4: テーマ切替時に WavetableBrowser ＆ FormulaPanel の全コントロール色を再適用
    void refreshTheme()
    {
        const auto subBg = WTColors::isLight ? WTColors::panel.darker(0.06f) : WTColors::panel.darker(0.25f);
        catList.setColour(juce::ListBox::backgroundColourId, WTColors::bg.withAlpha(0.98f));
        subCatList.setColour(juce::ListBox::backgroundColourId, subBg.withAlpha(0.98f));
        fileList.setColour(juce::ListBox::backgroundColourId, WTColors::panel.withAlpha(0.98f));

        addFolderBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        addFolderBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);

        searchBox.setColour(juce::TextEditor::backgroundColourId, WTColors::isLight ? WTColors::panel.brighter(0.08f) : WTColors::bg);
        searchBox.setColour(juce::TextEditor::textColourId, WTColors::text);
        searchBox.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        searchBox.applyColourToAllText(WTColors::text, true);
        searchBox.setTextToShowWhenEmpty("Search...", WTColors::textDim);

        formulaPanel.refreshTheme();
        catList.repaint();
        subCatList.repaint();
        fileList.repaint();
        repaint();
    }

    void visibilityChanged() override
    {
        if (isVisible())
        {
            catList.selectRow(selectedCategoryIdx, false, true);
            subCatList.selectRow(selectedSubCategoryIdx, false, true);
            catList.repaint();
            subCatList.repaint();
            fileList.repaint();
        }
    }

    void deactivateFormulaPreview()
    {
        formulaPanel.deactivatePreviewMode();
    }

    void setFavorites(const juce::StringArray& favs) {
        favoritePaths = favs;
        if (categories[selectedCategoryIdx] == "Favorite") updateFiles();
    }

    void loadUserFolders(const juce::StringArray& folderPaths) {
        userFolders.clear();
        for (auto& path : folderPaths) {
            juce::File dir(path);
            if (dir.isDirectory()) addUserFolderInternal(dir, false);
        }
        if (categories[selectedCategoryIdx] == "User" || categories[selectedCategoryIdx] == "All") updateSubCategories();
    }

    void updateSubCategories()
    {
        subCategories.clear();
        juce::String selCat = categories[selectedCategoryIdx];

        if (selCat == "Factory") {
            subCategories.add("Basic");
        }
        else if (selCat == "Favorite") {
            subCategories.add("All");
        }
        else if (selCat == "User") {
            subCategories.add("Uncategorized");
            for (auto& uf : userFolders) {
                for (auto& w : uf.wavs) {
                    if (w.subCategory != "Uncategorized" && !subCategories.contains(w.subCategory)) {
                        subCategories.add(w.subCategory);
                    }
                }
            }
        }
        else if (selCat == "All") {
            subCategories.add("All");
            subCategories.add("Basic");
            for (auto& uf : userFolders) {
                for (auto& w : uf.wavs) {
                    if (!subCategories.contains(w.subCategory)) subCategories.add(w.subCategory);
                }
            }
        }
        selectedSubCategoryIdx = 0;
        subCatList.updateContent();
        subCatList.selectRow(0, false, true);
        subCatList.repaint();
        catList.repaint();
        updateFiles();
    }

    void updateFiles()
    {
        currentList.clear();
        juce::String selCat = categories[selectedCategoryIdx];
        juce::String selSub = (selectedSubCategoryIdx >= 0 && selectedSubCategoryIdx < subCategories.size())
            ? subCategories[selectedSubCategoryIdx] : "";

        juce::String searchText = searchBox.getText().trim().toLowerCase();

        auto matchSearch = [&](const juce::String& name) {
            return searchText.isEmpty() || name.toLowerCase().contains(searchText);
        };

        static const char* kEmbedNames[] = {
            "Circle_VPS.wav", "Deep_Saw.wav", "Digital_Bell_03.wav", "Dist_Tube.wav",
            "Electric_Guitar.wav", "Growl_11.wav", "Growl_We_Wow.wav", "Saw_Collection.wav",
            "Shaper_Wave6.wav", "Square_Saw_I.wav", "Vocal_AhWoYeYo.wav", "Vocal_Ahhh_01.wav",
            "Vocal_Ayee_Ahh_02.wav"
        };
        static const char* kEmbedDispNames[] = {
            "Circle VPS", "Deep Saw", "Digital Bell 03", "Dist Tube",
            "Electric Guitar", "Growl 11", "Growl We Wow", "Saw Collection",
            "Shaper Wave6", "Square Saw I", "Vocal AhWoYeYo", "Vocal Ahhh 01",
            "Vocal Ayee Ahh 02"
        };

        auto addFactory = [&]() {
            if (selSub == "All" || selSub == "Basic") {
                const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build", "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade", "Metallic Sweep", "Noise Fade", "Drawbar Organ", "Brass Horns", "Metallic Mallet", "Electric Piano" };
                for (int i = 0; i < 14; ++i) {
                    if (matchSearch(names[i])) currentList.add({ true, i, juce::File(), names[i], false, "" });
                }

                for (int i = 0; i < 13; ++i) {
                    if (matchSearch(kEmbedDispNames[i])) {
                        ListItem item;
                        item.isFactory = false;
                        item.factoryIndex = -1;
                        item.file = juce::File();
                        item.name = kEmbedDispNames[i];
                        item.isEmbedded = true;
                        item.embeddedName = kEmbedNames[i];
                        currentList.add(item);
                    }
                }
            }
        };

        auto addUser = [&]() {
            for (auto& uf : userFolders) {
                for (auto& w : uf.wavs) {
                    if (selSub == "All" || w.subCategory == selSub) {
                        juce::String fileName = w.file.getFileNameWithoutExtension();
                        if (matchSearch(fileName)) currentList.add({ false, -1, w.file, fileName });
                    }
                }
            }
        };

        auto addFavorites = [&]() {
            for (auto& fav : favoritePaths) {
                if (fav.startsWith("Factory::")) {
                    int idx = fav.substring(9).getIntValue();
                    const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build", "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade", "Metallic Sweep", "Noise Fade", "Drawbar Organ", "Brass Horns", "Metallic Mallet", "Electric Piano" };
                    if (idx >= 0 && idx < 14) {
                        if (matchSearch(names[idx])) currentList.add({ true, idx, juce::File(), names[idx] });
                    }
                }
                else if (fav.startsWith("embedded://")) {
                    juce::String embName = fav.substring(11);
                    for (int i = 0; i < 13; ++i) {
                        if (embName == kEmbedNames[i]) {
                            if (matchSearch(kEmbedDispNames[i])) {
                                ListItem item;
                                item.isFactory = false;
                                item.factoryIndex = -1;
                                item.file = juce::File();
                                item.name = kEmbedDispNames[i];
                                item.isEmbedded = true;
                                item.embeddedName = kEmbedNames[i];
                                currentList.add(item);
                            }
                            break;
                        }
                    }
                }
                else {
                    juce::File f(fav);
                    if (f.existsAsFile()) {
                        juce::String fileName = f.getFileNameWithoutExtension();
                        if (matchSearch(fileName)) currentList.add({ false, -1, f, fileName });
                    }
                }
            }
        };

        if (selCat == "Factory") addFactory();
        else if (selCat == "User") addUser();
        else if (selCat == "Favorite") addFavorites();
        else if (selCat == "All") { addFactory(); addUser(); }

        fileList.updateContent();
        fileList.repaint();
    }

    void setOscWaveToCustom()
    {
        if (auto* param = apvts.getParameter("osc_wave"))
            param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(-1.0f));
    }

    void applySelection(int row) {
        if (row < 0 || row >= currentList.size()) return;
        auto& item = currentList.getReference(row);

        formulaPanel.deactivatePreviewMode();

        if (item.isFactory) {
            currentFactoryIndex = item.factoryIndex;
            currentCustomFile = juce::File();
            if (auto* param = apvts.getParameter("osc_wave"))
                param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1((float)item.factoryIndex));

            if (onFactoryIndexSelected) onFactoryIndexSelected(item.factoryIndex);
        }
        else if (item.isEmbedded) {
            currentFactoryIndex = -1;
            setOscWaveToCustom();
            currentCustomFile = juce::File::getCurrentWorkingDirectory()
                                    .getChildFile("embedded_wavetables")
                                    .getChildFile(item.embeddedName);
            if (onCustomFileSelected) onCustomFileSelected(currentCustomFile);
        }
        else {
            currentFactoryIndex = -1;
            setOscWaveToCustom();
            currentCustomFile = item.file;
            if (onCustomFileSelected) onCustomFileSelected(item.file);
        }
        fileList.repaint();
    }

    void selectNext() { moveSelection(1); }
    void selectPrev() { moveSelection(-1); }
    void selectRandom() {
        if (currentList.isEmpty()) return;
        int rndIdx = juce::Random::getSystemRandom().nextInt(currentList.size());
        applySelection(rndIdx);
        fileList.selectRow(rndIdx);
        fileList.scrollToEnsureRowIsOnscreen(rndIdx);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(WTColors::bg.withAlpha(0.98f));
        g.setColour(WTColors::panelLine);
        g.drawRect(getLocalBounds(), 2);
    }

    void updatePanelVisibility()
    {
        bool isFormula = (categories[selectedCategoryIdx] == "Formula");
        if (!isFormula)
            formulaPanel.deactivatePreviewMode();

        subCatList.setVisible(!isFormula);
        fileList.setVisible(!isFormula);
        searchBox.setVisible(!isFormula);
        addFolderBtn.setVisible(!isFormula && (categories[selectedCategoryIdx] == "User" || categories[selectedCategoryIdx] == "All"));
        formulaPanel.setVisible(isFormula);

        resized();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(2);
        int w = area.getWidth() / 3;

        auto catArea = area.removeFromLeft(w);
        catList.setBounds(catArea);

        if (categories[selectedCategoryIdx] == "Formula")
        {
            formulaPanel.setBounds(area);
        }
        else
        {
            auto subArea = area.removeFromLeft(w);
            addFolderBtn.setBounds(subArea.removeFromBottom(30).reduced(2));
            subCatList.setBounds(subArea);

            searchBox.setBounds(area.removeFromTop(36).reduced(4, 4));
            fileList.setBounds(area);
        }
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::ListBox catList{ "Cat", nullptr }, subCatList{ "Sub", nullptr }, fileList{ "File", nullptr };
    juce::TextButton addFolderBtn{ "+ Add User Folder" };
    juce::TextEditor searchBox;
    FormulaPanel formulaPanel;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::StringArray categories, subCategories;
    juce::StringArray favoritePaths;
    int selectedCategoryIdx = 0;
    int selectedSubCategoryIdx = 0;
    int currentFactoryIndex = 0;
    juce::File currentCustomFile;

    struct ListItem {
        bool isFactory;
        int factoryIndex;
        juce::File file;
        juce::String name;
        bool isEmbedded = false;
        juce::String embeddedName;
    };
    juce::Array<ListItem> currentList;

    struct UserWav {
        juce::File file;
        juce::String subCategory;
    };
    struct CustomFolder {
        juce::String name;
        juce::File folder;
        juce::Array<UserWav> wavs;
    };
    juce::Array<CustomFolder> userFolders;

    void openFolderChooser() {
        chooser = std::make_unique<juce::FileChooser>("Select Wavetable Folder", juce::File::getSpecialLocation(juce::File::userMusicDirectory), "");
        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
        chooser->launchAsync(flags, [this](const juce::FileChooser& fc) {
            if (fc.getResult().isDirectory()) addUserFolderInternal(fc.getResult(), true);
        });
    }

    void addUserFolderInternal(const juce::File& rootFolder, bool triggerCallback) {
        for (auto& uf : userFolders) {
            if (uf.folder == rootFolder) return;
        }

        CustomFolder cf;
        cf.folder = rootFolder;
        cf.name = rootFolder.getFileName();

        auto wavFiles = rootFolder.findChildFiles(juce::File::findFiles, true, "*.wav");
        for (auto& f : wavFiles) {
            juce::File parent = f.getParentDirectory();
            juce::String subCat = "Uncategorized";
            if (parent != rootFolder) subCat = parent.getFileName();
            cf.wavs.add({ f, subCat });
        }
        userFolders.add(cf);

        if (triggerCallback && onUserFoldersChanged) {
            juce::StringArray paths;
            for (auto& uf : userFolders) paths.add(uf.folder.getFullPathName());
            onUserFoldersChanged(paths);
        }

        if (categories[selectedCategoryIdx] == "User" || categories[selectedCategoryIdx] == "All") updateSubCategories();
    }

    void moveSelection(int delta) {
        if (currentList.isEmpty()) return;
        int currentListIdx = 0;
        for (int i = 0; i < currentList.size(); ++i) {
            if (currentList[i].isFactory && currentList[i].factoryIndex == currentFactoryIndex) { currentListIdx = i; break; }
            if (currentList[i].isEmbedded && currentCustomFile.getParentDirectory().getFileName() == "embedded_wavetables" && currentCustomFile.getFileName() == currentList[i].embeddedName) { currentListIdx = i; break; }
            if (!currentList[i].isFactory && !currentList[i].isEmbedded && currentList[i].file == currentCustomFile) { currentListIdx = i; break; }
        }
        int nextIdx = (currentListIdx + delta + currentList.size()) % currentList.size();
        applySelection(nextIdx);
        fileList.selectRow(nextIdx);
        fileList.scrollToEnsureRowIsOnscreen(nextIdx);
    }

    struct CatModel : public juce::ListBoxModel {
        WavetableBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->categories.size() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
            juce::ignoreUnused(selected);
            if (!owner || row < 0 || row >= owner->categories.size()) return;
            bool isActive = (row == owner->selectedCategoryIdx);
            const auto activeBg = WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::knobTrack.brighter(0.10f);
            if (isActive) g.fillAll(activeBg);
            else          g.fillAll(WTColors::bg.withAlpha(0.98f));
            g.setColour(isActive ? WTColors::text : WTColors::textDim);
            g.setFont(18.0f);
            g.drawText(owner->categories[row], 15, 0, w - 30, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged(int lastRowSelected) override {
            if (owner && lastRowSelected >= 0 && lastRowSelected < owner->categories.size()) {
                if (owner->selectedCategoryIdx != lastRowSelected) {
                    owner->selectedCategoryIdx = lastRowSelected;
                    owner->catList.repaint();
                    owner->updateSubCategories();
                    owner->updatePanelVisibility();
                }
            }
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override {
            if (!owner || row < 0 || row >= owner->categories.size()) return;
            if (owner->selectedCategoryIdx != row) {
                owner->selectedCategoryIdx = row;
                owner->catList.selectRow(row, false, true);
                owner->catList.repaint();
                owner->updateSubCategories();
                owner->updatePanelVisibility();
            }
        }
    } catModel;

    struct SubCatModel : public juce::ListBoxModel {
        WavetableBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->subCategories.size() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
            juce::ignoreUnused(selected);
            if (!owner || row < 0 || row >= owner->subCategories.size()) return;
            bool isActive = (row == owner->selectedSubCategoryIdx);
            const auto activeBg   = WTColors::isLight ? WTColors::mint.withAlpha(0.22f) : WTColors::knobTrack.brighter(0.20f);
            const auto inactiveBg = WTColors::isLight ? WTColors::panel.darker(0.06f).withAlpha(0.98f) : WTColors::panel.darker(0.25f).withAlpha(0.98f);
            if (isActive) g.fillAll(activeBg);
            else          g.fillAll(inactiveBg);
            g.setColour(isActive ? WTColors::text : WTColors::textDim);
            g.setFont(18.0f);
            g.drawText(owner->subCategories[row], 15, 0, w - 30, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged(int lastRowSelected) override {
            if (owner && lastRowSelected >= 0 && lastRowSelected < owner->subCategories.size()) {
                if (owner->selectedSubCategoryIdx != lastRowSelected) {
                    owner->selectedSubCategoryIdx = lastRowSelected;
                    owner->subCatList.repaint();
                    owner->updateFiles();
                }
            }
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override {
            if (!owner || row < 0 || row >= owner->subCategories.size()) return;
            if (owner->selectedSubCategoryIdx != row) {
                owner->selectedSubCategoryIdx = row;
                owner->subCatList.selectRow(row, false, true);
                owner->subCatList.repaint();
                owner->updateFiles();
            }
        }
    } subCatModel;

    struct FileModel : public juce::ListBoxModel {
        WavetableBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->currentList.size() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
            juce::ignoreUnused(selected);
            if (!owner || row < 0 || row >= owner->currentList.size()) return;
            auto& item = owner->currentList.getReference(row);

            bool isActive = false;
            if (item.isFactory && item.factoryIndex == owner->currentFactoryIndex) isActive = true;
            if (!item.isFactory && !item.isEmbedded && item.file == owner->currentCustomFile) isActive = true;
            if (item.isEmbedded && owner->currentCustomFile.getParentDirectory().getFileName() == "embedded_wavetables" && owner->currentCustomFile.getFileName() == item.embeddedName) isActive = true;

            if (isActive) g.fillAll(WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::knobTrack.brighter(0.30f));

            juce::String favId = item.isFactory ? "Factory::" + juce::String(item.factoryIndex) :
                                (item.isEmbedded ? "embedded://" + item.embeddedName : item.file.getFullPathName());
            bool isFav = owner->favoritePaths.contains(favId);

            g.setColour(isFav ? WTColors::peach : WTColors::textDim.withAlpha(0.45f));
            g.setFont(22.0f);
            g.drawText(isFav ? juce::String::fromUTF8("\xE2\x98\x85") : juce::String::fromUTF8("\xE2\x98\x86"), 8, 0, 25, h, juce::Justification::centred);

            g.setColour(isActive ? WTColors::text : WTColors::textDim);
            g.setFont(16.0f);
            g.drawText(item.name, 38, 0, w - 40, h, juce::Justification::centredLeft);
        }
        void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
            if (!owner || row < 0 || row >= owner->currentList.size()) return;
            if (e.x < 35) {
                auto& item = owner->currentList.getReference(row);
                juce::String favId = item.isFactory ? "Factory::" + juce::String(item.factoryIndex) :
                                    (item.isEmbedded ? "embedded://" + item.embeddedName : item.file.getFullPathName());
                if (owner->favoritePaths.contains(favId)) owner->favoritePaths.removeString(favId);
                else owner->favoritePaths.add(favId);

                if (owner->onFavoritesChanged) owner->onFavoritesChanged(owner->favoritePaths);
                if (owner->categories[owner->selectedCategoryIdx] == "Favorite") owner->updateFiles();
                else owner->fileList.repaintRow(row);
            }
            else {
                owner->applySelection(row);
            }
        }
        void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
            if (!owner || row < 0 || row >= owner->currentList.size()) return;
            owner->applySelection(row);
            if (owner->onCloseRequested) owner->onCloseRequested();
        }
    } fileModel;
};
