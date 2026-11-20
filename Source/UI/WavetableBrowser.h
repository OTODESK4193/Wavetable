#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include "../GUI/ColorPalette.h"
#include "../Logic/FormulaParser.h"
#include "../Logic/FormulaGenerator.h"

// ★ 追加: 生成中の波形をミニスコープとして描画する小さなコンポーネント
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
            float y = b.getCentreY() - samples[i] * b.getHeight() * 0.45f;
            if (i == 0) path.startNewSubPath(x, y);
            else        path.lineTo(x, y);
        }

        // 4. 太めのグロー線（外側二重ストローク）
        juce::ColourGradient glowGrad(WTColors::mint.withAlpha(0.25f), b.getX(), 0.0f,
                                       WTColors::lavender.withAlpha(0.25f), b.getRight(), 0.0f, false);
        g.setGradientFill(glowGrad);
        // メイン波形線 (鮮やか)
        juce::ColourGradient grad(WTColors::mint, b.getX(), 0.0f, WTColors::lavender, b.getRight(), 0.0f, false);
        g.setGradientFill(grad);
        g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    std::vector<float> samples;
};

// ★ 追加: STOCK ボタン用。左クリックは通常の TextButton と同じ（保存）、
//   右クリックだけ別のコールバック（削除）に振り分ける。
class StockButton : public juce::TextButton
{
public:
    std::function<void()> onRightClick;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) // 右クリック（Mac の Ctrl+クリックも含む）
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

public:

    FormulaPanel()
    {
        // ★ 数式ジェネレーターUI (index.html のロジック移植)。トグルは廃止し、常にジェネレーターとして動作する。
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

        waveBox.onChange = [this] { stockMorphActive = false; updateWaveDesc(); regenerateFormula(); };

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
        formulaEditor.setTextToShowWhenEmpty("Formula will appear here...", WTColors::textDim);

        // ★ 追加: 数式エリア左上の再計算ボタン。数式テキストを手動編集した後に押すと
        //   ミニスコープ（プレビュー波形）だけをその場で軽量に再計算する。
        //   実際にシンセへ反映するのは引き続き「Update Wavetable」ボタンの役目。
        addAndMakeVisible(recalcBtn);
        recalcBtn.setButtonText(juce::String::fromUTF8("\xE2\x9F\xB3 Recalc"));
        recalcBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        recalcBtn.setTooltip("Manually edited the formula text? Click to re-evaluate the preview.");
        recalcBtn.onClick = [this] { recalculateFromEditorText(); };

        addAndMakeVisible(generateBtn);
        generateBtn.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.45f));
        generateBtn.onClick = [this] { generateWavetable(); };

        addAndMakeVisible(saveBtn);
        saveBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        saveBtn.onClick = [this] { saveWavetable(); };
        saveBtn.setEnabled(false);

        addAndMakeVisible(previewSoundBtn);
        previewSoundBtn.setButtonText(juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (Off)"));
        previewSoundBtn.setClickingTogglesState(true); // ★ 点灯（トグル）式ボタンにする！
        previewSoundBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        previewSoundBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::mint.withMultipliedBrightness(0.65f)); // ★ ON時に明るいミント色で点灯！
        previewSoundBtn.setTooltip("Toggle Preview Mode: When ON, play keyboard notes to test formula sound without modifying synth oscillator waveform.");
        previewSoundBtn.onClick = [this]
        {
            bool isOn = previewSoundBtn.getToggleState();
            previewSoundBtn.setButtonText(isOn ? juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (ON)") 
                                              : juce::String::fromUTF8("\xE2\x8C\xA8 Preview Mode (Off)"));
            if (isOn)
            {
                // 勝手に音は鳴らさず、試聴波形を生成して鍵盤受け取り状態にする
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

        // ★ 追加: Positionスライダー（ミニスコープのY値を手動制御）
        addAndMakeVisible(positionSlider);
        positionSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        positionSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        positionSlider.setRange(0.0, 1.0, 0.01);
        positionSlider.setValue(0.0, juce::dontSendNotification);
        positionSlider.setColour(juce::Slider::trackColourId, WTColors::lavender);
        positionSlider.setTooltip("WT Position (Y) for preview");
        positionSlider.onValueChange = [this] { 
            refreshMiniScopeFromPosition(); 
            if (onPositionScrubbed) onPositionScrubbed(positionSlider.getValue());
        };

        addAndMakeVisible(positionLabel);
        positionLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        positionLabel.setFont(11.0f);
        positionLabel.setText("POS", juce::dontSendNotification);
        positionLabel.setJustificationType(juce::Justification::centredRight);

        // ★ 追加: LFOボタン（ONの間 Position を自動往復）
        addAndMakeVisible(lfoBtn);
        lfoBtn.setButtonText("LFO");
        lfoBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        lfoBtn.setColour(juce::TextButton::buttonOnColourId, WTColors::lavender.withMultipliedBrightness(0.6f));
        lfoBtn.setClickingTogglesState(true);
        lfoBtn.setTooltip("Auto-sweep Position (Y)");
        lfoBtn.onClick = [this]
        {
            if (lfoBtn.getToggleState())
            {
                lfoPhase = 0.0;
                startTimerHz(30);
            }
            else
            {
                stopTimer();
            }
        };

        // ★ 追加: Mod スロット下の余白に STOCK / MORPH セクションを配置。
        //   STOCK 1/2/3 ボタンで「現在の数式 × 現在の Pos」の1サイクル波形を保存し、
        //   Morph タイプを選んで Apply すると Stock1 -> 2 -> 3 と滑らかに変化する
        //   256フレームの新しいウェーブテーブルを生成してメイン波形に反映する。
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
        applyMorphBtn.setTooltip("Build a 256-frame wavetable that morphs Stock 1 -> 2 -> 3 and load it into the synth.");
        applyMorphBtn.onClick = [this] { generateStockMorphWavetable(); };

        rebuildWaveList();
    }

    ~FormulaPanel() override
    {
        stopTimer();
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
        stockMorphActive = false; // ★ カテゴリ/波形を選び直したら Stock Morph プレビューは解除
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

    // ★ 追加: 現在の3つの Mod スロットの状態をまとめて取り出す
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

    // ★ 追加: Mod スロットが変更されたときの分岐口。
    //   Stock Morph プレビュー中はミニスコープだけを Stock Morph 用の経路で更新し、
    //   通常時は今まで通り数式ベースの regenerateFormula() を呼ぶ。
    void refreshModPreview()
    {
        if (stockMorphActive)
            refreshMiniScopeFromPosition();
        else
            regenerateFormula();
    }

    // ★ 数式ジェネレーターの再計算 (index.html の generate() 相当)。
    //   数式テキストとミニスコープはその場で軽量に更新するだけで、
    //   実際にシンセ本体へロードするのは「Update Wavetable」ボタンを押したときのみ。
    void regenerateFormula()
    {
        int catIdx = juce::jmax(0, categoryBox.getSelectedItemIndex());
        int waveIdx = juce::jmax(0, waveBox.getSelectedItemIndex());
        auto& cats = FormulaGen::waveDb();
        if (catIdx >= (int)cats.size() || waveIdx >= (int)cats[(size_t)catIdx].waves.size()) return;
        juce::String baseFormula = cats[(size_t)catIdx].waves[(size_t)waveIdx].formula;

        std::array<int, FormulaGen::SLOT_COUNT> modType{};
        std::array<double, FormulaGen::SLOT_COUNT> amt01{};
        std::array<FormulaGen::LinkMode, FormulaGen::SLOT_COUNT> linkMode{};
        collectModSlotState(modType, amt01, linkMode);

        juce::String result = FormulaGen::generate(baseFormula, modType, amt01, linkMode);
        currentFormulaText = result;
        formulaEditor.setText(result, juce::dontSendNotification);
        refreshMiniScopeFromPosition();

        if (previewSoundBtn.getToggleState() && !isGenerating)
        {
            generateWavetable(false);
        }
    }

    // ★ 追加: 数式エリアの再計算ボタン用。エディタ内のテキストをマニュアルで
    //   数字などを書き換えた後に押すと、その内容をそのまま検証してミニスコープに反映する。
    void recalculateFromEditorText()
    {
        juce::String formulaText = formulaEditor.getText().trim();
        if (formulaText.isEmpty())
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Formula is empty!", juce::dontSendNotification);
            return;
        }

        FormulaParser testParser;
        if (!testParser.setFormula(formulaText.toStdString()))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Invalid formula string!", juce::dontSendNotification);
            return;
        }

        std::string err;
        if (!testParser.validate(err))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(err), juce::dontSendNotification);
            return;
        }

        currentFormulaText = formulaText;
        refreshMiniScopeFromPosition();

        statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
        statusLabel.setText("Recalculated preview from edited formula.", juce::dontSendNotification);

        if (previewSoundBtn.getToggleState() && !isGenerating)
            generateWavetable(false);
    }

    // ★ 追加: STOCK ボタン用。現在の数式テキスト × 現在の Pos で1サイクル波形(2048点)を
    //   評価して Stock スロットに保存する。
    void captureStock(int idx)
    {
        if (idx < 0 || idx >= kStockCount) return;

        if (stockMorphActive)
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Pick a wave from the category list first (the formula box currently shows a Stock Morph summary, not a real formula).", juce::dontSendNotification);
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
        if (!parser.setFormula(formulaText.toStdString()))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Invalid formula string!", juce::dontSendNotification);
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
        std::vector<float> wave((size_t)kFrameSize);
        float maxAbs = 0.0f;
        for (int i = 0; i < kFrameSize; ++i)
        {
            double xVal = (double)i / (double)kFrameSize;
            double v = parser.evaluate(xVal, yVal);
            if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
            wave[(size_t)i] = (float)v;
            maxAbs = juce::jmax(maxAbs, std::abs((float)v));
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

    // ★ 追加: STOCK ボタンの右クリック用。保存済みの波形を消して空スロットに戻す。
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

    // ★ 追加: 2つの1サイクル波形 A/B を選択した Morph タイプで t (0..1) 分だけ混ぜる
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

    // ★ 追加: FFT で倍音（振幅）を滑らかに補間する Spectral Morph。
    //   位相は A/B を線形合成した複素ベクトルの向きを使い、その大きさだけを
    //   補間後の振幅に合わせて正規化する（振幅カーブは正しく守りつつ位相破綻を避ける）。
    //   FFT の実数専用パッキング規約は WavetableOscillator.h の帯域制限処理と同じもの。
    void spectralMorphFrame(const float* A, const float* B, float t, float* out, int N)
    {
        jassert(N == kFrameSize);
        std::array<float, kFrameSize * 2> wsA{}, wsB{}, wsOut{};
        for (int i = 0; i < N; ++i) { wsA[(size_t)i] = A[i]; wsB[(size_t)i] = B[i]; }

        morphFFT.performRealOnlyForwardTransform(wsA.data(), true);
        morphFFT.performRealOnlyForwardTransform(wsB.data(), true);

        // ★ Phase 1: DC (k=0: [0,1]) と Nyquist (k=1024: [2048,2049]) を正しく除去
        wsOut[0] = 0.0f;
        wsOut[1] = 0.0f;
        constexpr int nBins = kFrameSize / 2; // 1024

        for (int k = 1; k < nBins; ++k)
        {
            float reA = wsA[(size_t)(2 * k)], imA = wsA[(size_t)(2 * k + 1)];
            float reB = wsB[(size_t)(2 * k)], imB = wsB[(size_t)(2 * k + 1)];
            float magA = std::sqrt(reA * reA + imA * imA);
            float magB = std::sqrt(reB * reB + imB * imB);
            float newMag = magA * (1.0f - t) + magB * t;

            float dirRe = reA * (1.0f - t) + reB * t;
            float dirIm = imA * (1.0f - t) + imB * t;
            float dirMag = std::sqrt(dirRe * dirRe + dirIm * dirIm);

            float outRe = 0.0f, outIm = 0.0f;
            if (dirMag > 1.0e-9f)
            {
                float scale = newMag / dirMag;
                outRe = dirRe * scale;
                outIm = dirIm * scale;
            }
            else if (newMag > 1.0e-9f)
            {
                // 厳密に逆相で打ち消し合った場合は A/B の優勢側位相を引き継いで倍音消失を防止
                const bool useA = (magA >= magB);
                const float refRe = useA ? reA : reB;
                const float refIm = useA ? imA : imB;
                const float refMag = useA ? magA : magB;
                if (refMag > 1.0e-9f)
                {
                    const float scale = newMag / refMag;
                    outRe = refRe * scale;
                    outIm = refIm * scale;
                }
            }
            wsOut[(size_t)(2 * k)] = outRe;
            wsOut[(size_t)(2 * k + 1)] = outIm;
        }
        wsOut[(size_t)(2 * nBins)]     = 0.0f; // Nyquist (JUCE Real-Only FFT 正位置 [2048, 2049])
        wsOut[(size_t)(2 * nBins + 1)] = 0.0f;

        morphFFT.performRealOnlyInverseTransform(wsOut.data());
        for (int i = 0; i < N; ++i) out[i] = wsOut[(size_t)i];
    }

    // ★ 修正: Apply Stock Morph ボタン用。Stock1/2/3 のうち埋まっているものを使って
    //   256フレームぶんの「Mod適用前」の純粋な Morph 結果を stockMorphBaseBuffer に作る。
    //   3つとも埋まっていれば 前半:1->2 / 後半:2->3、2つだけならその2つで全体を morph する。
    //   ★ シンセ本体へは反映しない。数式波形描画エリア（数式テキスト欄 + ミニスコープ）に
    //   結果を表示するだけにして、その後 Mod スライダーで自由に変形できるようにする。
    //   実際にシンセへ載せるのは、これまで通り「Update Wavetable」ボタンを押したとき。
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

            float fMax = 0.0f;
            for (int i = 0; i < frameSize; ++i)
            {
                float v = tmpFrame[(size_t)i];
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
                float localGain = 0.95f / fMax;
                float blendedGain = std::min(localGain, globalGain * 0.5f + localGain * 0.5f);
                for (int i = 0; i < frameSize; ++i) fPtr[i] *= blendedGain;
            }
        }

        // ★ シンセへは載せず、プレビュー（数式テキスト欄 + ミニスコープ）だけを更新する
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
    }

    // ★ 修正: Positionスライダーの現在値でミニスコープを更新する。
    //   Stock Morph プレビュー中は数式パーサーではなく Stock Morph 用の経路を使う。
    void refreshMiniScopeFromPosition()
    {
        double yVal = positionSlider.getValue();
        if (stockMorphActive)
            updateMiniScopeFromStockMorph(yVal);
        else
            updateMiniScope(currentFormulaText, yVal);
    }

    // ★ 追加: Stock Morph プレビュー用。stockMorphBaseBuffer から該当フレームを読み出し、
    //   現在の Mod スロット設定（buildModPipeline）を通してミニスコープに表示する。
    void updateMiniScopeFromStockMorph(double yVal)
    {
        if (stockMorphBaseBuffer.getNumSamples() < kFrameSize)
        {
            miniScope.setSamples({});
            return;
        }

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

        constexpr int N = 128;
        std::vector<float> preview((size_t)N);
        float maxAbs = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            double xVal = (double)i / (double)N;

            double xRead = xReadParser.evaluate(xVal, yVal);
            xRead -= std::floor(xRead); // 0..1 にラップ
            double posF = xRead * (double)kFrameSize;
            int p0 = juce::jlimit(0, kFrameSize - 1, (int)posF);
            double frac = posF - (double)p0;
            int p1 = (p0 + 1) % kFrameSize;
            double v = (double)framePtr[p0] * (1.0 - frac) + (double)framePtr[p1] * frac;

            for (auto& pp : postParsers)
                v = pp.evaluate(xVal, yVal, v);

            if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
            preview[(size_t)i] = (float)v;
            maxAbs = juce::jmax(maxAbs, std::abs((float)v));
        }

        if (maxAbs < 0.00001f)
            std::fill(preview.begin(), preview.end(), 0.0f);
        else
            for (auto& v : preview) v /= maxAbs;

        miniScope.setSamples(std::move(preview));
    }

    // ★ 追加: フル生成 (64x2048) はせず、1フレーム分だけ軽量に評価してミニスコープへ表示する
    void updateMiniScope(const juce::String& formulaText, double yVal)
    {
        FormulaParser parser;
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

        constexpr int N = 128;
        std::vector<float> preview((size_t)N);
        float maxAbs = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            double xVal = (double)i / (double)N;
            double v = parser.evaluate(xVal, yVal);
            if (std::isnan(v) || !std::isfinite(v)) v = 0.0;
            preview[(size_t)i] = (float)v;
            maxAbs = juce::jmax(maxAbs, std::abs((float)v));
        }

        if (maxAbs < 0.00001f)
        {
            std::fill(preview.begin(), preview.end(), 0.0f);
        }
        else
        {
            for (auto& v : preview) v /= maxAbs;
        }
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

        // --- 下部アクション領域 (右寄せ 1/2 幅ボタン群 + 左側ステータス) ---
        auto bottomArea = area.removeFromBottom(62);
        area.removeFromBottom(6);

        int halfWidth = (bottomArea.getWidth() - 8) / 2;
        auto statusArea = bottomArea.removeFromLeft(halfWidth);
        bottomArea.removeFromLeft(8);
        auto btnArea = bottomArea; // 右半分（横幅1/2）

        // 左側: ステータス＆プログレス
        statusLabel.setBounds(statusArea.removeFromTop(18));
        statusArea.removeFromTop(4);
        progressBar.setBounds(statusArea.removeFromTop(10));

        // 右側: 2行構成のボタン群 (1/2幅の領域内に配置)
        // 1行目: [Update Wavetable] [Save as WAV...] (50%:50%)
        // 2行目: [Preview Mode (Off)] (全幅, i.e., 1/2 width of GUI)
        auto btnRow1 = btnArea.removeFromTop(26);
        btnArea.removeFromTop(4);
        auto btnRow2 = btnArea.removeFromTop(26);

        int btnW = (btnRow1.getWidth() - 6) / 2;
        generateBtn.setBounds(btnRow1.removeFromLeft(btnW));
        btnRow1.removeFromLeft(6);
        saveBtn.setBounds(btnRow1);

        previewSoundBtn.setBounds(btnRow2);

        // --- 上部コントロール & 波形領域 と 数式エリア の分割 ---
        // 上部コントロール群に必要な高さ（コンボボックス1行化、MODスロット3基1行化、STOCK/MORPH）
        int topHeight = 205;
        auto topArea = area.removeFromTop(topHeight);
        area.removeFromTop(6);

        // 残りエリア全てを数式エリアに充てる（縦方向に大きく拡張！）
        auto formulaArea = area;
        auto formulaHeader = formulaArea.removeFromTop(20);
        recalcBtn.setBounds(formulaHeader.removeFromLeft(90).reduced(1));
        formulaArea.removeFromTop(2);
        formulaEditor.setBounds(formulaArea);

        // --- topArea 内の Split (LeftCol vs RightCol) ---
        int colW = (topArea.getWidth() - 10) / 2;
        auto leftCol = topArea.removeFromLeft(colW);
        topArea.removeFromLeft(10);
        auto rightCol = topArea;

        // --- LeftCol 内の配置 (各種コンボボックス横幅1/2化) ---
        // 1. CategoryBox & WaveBox (横幅1/2で1行に横並び)
        auto catWaveRow = leftCol.removeFromTop(22);
        int catW = (catWaveRow.getWidth() - 4) / 2;
        categoryBox.setBounds(catWaveRow.removeFromLeft(catW));
        catWaveRow.removeFromLeft(4);
        waveBox.setBounds(catWaveRow);
        leftCol.removeFromTop(3);

        // 2. Wave Description
        waveDescLabel.setBounds(leftCol.removeFromTop(16));
        leftCol.removeFromTop(4);

        // 3. MOD スロット 3基 (各スロット 1行構成: [modBox (1/2幅)] [Y (Link)] [amtSlider])
        for (auto& s : slots)
        {
            auto slotRow = leftCol.removeFromTop(22);
            int mBoxW = (slotRow.getWidth() - 4) / 2; // 横幅1/2
            s.modBox.setBounds(slotRow.removeFromLeft(mBoxW));
            slotRow.removeFromLeft(4);
            s.linkBtn.setBounds(slotRow.removeFromLeft(36)); // 4状態リンクボタン (x, X, y, Y)
            slotRow.removeFromLeft(4);
            s.amtSlider.setBounds(slotRow); // 残りスライダー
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

        // Morph Type Box & Apply Button (横幅 1/2 横並び)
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

        // 2. タイマー駆動のステップ波形生成（プログレスバー表示用）
        if (isGenerating)
        {
            const int numFrames = 256;
            const int frameSize = 2048;
            const int framesPerStep = 8; // 8フレームずつ処理（計32ステップ）に変更してプログレスバーを視認しやすくする

            int endFrame = std::min(numFrames, currentGenerationFrame + framesPerStep);
            auto* writePtr = generatedBuffer.getWritePointer(0);

            for (int f = currentGenerationFrame; f < endFrame; ++f)
            {
                double yVal = (numFrames == 1) ? 0.0 : (double)f / (double)(numFrames - 1);
                float fMax = 0.0f;

                // ★ Stock Morph モード中は数式パーサーではなく、stockMorphBaseBuffer から
                //   Mod パイプライン (xReadExpr + postOpExprs) を通してサンプルする
                const float* stockFramePtr = nullptr;
                if (stockMorphActive && stockMorphBaseBuffer.getNumSamples() >= (f + 1) * frameSize)
                    stockFramePtr = stockMorphBaseBuffer.getReadPointer(0) + (size_t)f * (size_t)frameSize;

                for (int i = 0; i < frameSize; ++i)
                {
                    double xVal = (double)i / (double)frameSize;
                    double val;

                    if (stockFramePtr != nullptr)
                    {
                        double xRead = morphXReadParser.evaluate(xVal, yVal);
                        xRead -= std::floor(xRead);
                        double posF = xRead * (double)frameSize;
                        int p0 = juce::jlimit(0, frameSize - 1, (int)posF);
                        double frac = posF - (double)p0;
                        int p1 = (p0 + 1) % frameSize;
                        double v = (double)stockFramePtr[p0] * (1.0 - frac) + (double)stockFramePtr[p1] * frac;
                        for (auto& pp : morphPostOpParsers)
                            v = pp.evaluate(xVal, yVal, v);
                        val = v;
                    }
                    else
                    {
                        val = stepParser.evaluate(xVal, yVal);
                    }

                    if (std::isnan(val) || !std::isfinite(val)) val = 0.0;
                    float fVal = (float)val;
                    writePtr[f * frameSize + i] = fVal;
                    fMax = std::max(fMax, std::abs(fVal));
                }
                frameMaxes[f] = fMax;
                globalGenerationMax = std::max(globalGenerationMax, fMax);
            }

            currentGenerationFrame = endFrame;
            generationProgress = (double)currentGenerationFrame / (double)numFrames;
            progressBar.repaint();

            if (currentGenerationFrame >= numFrames)
            {
                // 生成完了！
                isGenerating = false;
                if (!lfoBtn.getToggleState()) stopTimer();

                finishGenerationTask();
            }
        }
    }

    void generateWavetable(bool updateSynth = true)
    {
        // ★ Stock Morph プレビュー中は、formulaEditor の中身は説明用コメントであって
        //   数式ではないので、専用の経路（Mod パイプライン + stockMorphBaseBuffer）で生成する。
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

        if (!stepParser.setFormula(formulaText.toStdString()))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Invalid formula string!", juce::dontSendNotification);
            return;
        }

        std::string errMsg;
        if (!stepParser.validate(errMsg))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(errMsg), juce::dontSendNotification);
            return;
        }

        shouldUpdateSynthOnComplete = updateSynth;
        currentGenerationFrame = 0;
        globalGenerationMax = 0.0f;
        frameMaxes.assign(256, 0.0f);
        generatedBuffer.setSize(1, 2048 * 256);
        generatedBuffer.clear();

        generationProgress = 0.0;
        progressBar.setVisible(true);

        statusLabel.setColour(juce::Label::textColourId, WTColors::babyBlue);
        statusLabel.setText("Generating 2048x256 WT...", juce::dontSendNotification);
        generateBtn.setEnabled(false);
        saveBtn.setEnabled(false);
        statusLabel.repaint();

        isGenerating = true;
        startTimerHz(60); // 60Hz タイマーでステップ生成開始！
    }

    // ★ 追加: Stock Morph + Mod の「本生成」。Update Wavetable / Play Preview から呼ばれる。
    //   Mod パイプラインを一度だけ構築し、あとは既存の timerCallback の isGenerating 経路
    //   （プログレスバー・finishGenerationTask による正規化 + WAV書き出し + onFileGenerated）
    //   をそのまま再利用する。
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

        // ★ Phase 1: Formula生成WAVの各フレームからDCオフセットを除去してからピーク再計測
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
            frameMaxes[f] = fMax;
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
                float fMax = frameMaxes[f];
                auto* fPtr = writePtr + f * frameSize;

                if (fMax < 0.00001f)
                {
                    std::fill(fPtr, fPtr + frameSize, 0.0f);
                }
                else
                {
                    float localGain = 0.95f / fMax;
                    float blendedGain = std::min(localGain, globalGain * 0.5f + localGain * 0.5f);
                    for (int i = 0; i < frameSize; ++i)
                    {
                        fPtr[i] *= blendedGain;
                    }
                }
            }
        }

        juce::File tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        tempFile = tempDir.getChildFile("bs_formula_temp_" + juce::String(juce::Random::getSystemRandom().nextInt()) + ".wav");
        if (tempFile.existsAsFile())
            tempFile.deleteFile();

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
                }
                return;
            }
        }

        statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
        statusLabel.setText("Failed to write temporary WAV file.", juce::dontSendNotification);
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
    juce::String currentFormulaText; // ★ 現在の数式テキスト（ミニスコープ更新用キャッシュ）

    // ★ 追加: Position スライダー + LFO ボタン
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
                s.linkBtn.setTooltip("LINK x (Off / Dark): Linear modulation across phase (x). Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkX_On:
                s.linkBtn.setButtonText("X");
                s.linkBtn.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.65f));
                s.linkBtn.setTooltip("LINK X (ON / Lit): Windowed modulation in phase center (sin(x*pi)). Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkY_Off:
                s.linkBtn.setButtonText("y");
                s.linkBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
                s.linkBtn.setTooltip("LINK y (Off / Dark): Static modulation value. Click to cycle (x -> X -> y -> Y)");
                break;
            case FormulaGen::LinkMode::LinkY_On:
                s.linkBtn.setButtonText("Y");
                s.linkBtn.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.65f));
                s.linkBtn.setTooltip("LINK Y (ON / Lit): Modulation scales with wavetable frame position (y). Click to cycle (x -> X -> y -> Y)");
                break;
        }
    }

    // ★ 追加: STOCK / MORPH セクション
    static constexpr int kStockCount = 3;
    static constexpr int kFrameSize = 2048;
    std::array<std::vector<float>, kStockCount> stockWaves;
    std::array<bool, kStockCount> stockFilled{ false, false, false };
    std::array<juce::String, kStockCount> stockFormulaText;
    std::array<double, kStockCount> stockPosVal{ 0.0, 0.0, 0.0 };
    std::array<StockButton, kStockCount> stockBtns;
    juce::Label stockSectionLabel;
    juce::ComboBox morphTypeBox;
    juce::TextButton applyMorphBtn;
    juce::dsp::FFT morphFFT{ 11 }; // 2048点 (= kFrameSize) の real-only FFT

    // ★ 追加: Apply Stock Morph 後は、この「Mod (MOD) を適用できる状態」で
    //   ミニスコープ側だけを軽量に更新する。本体シンセへ反映するのは
    //   引き続き「Update Wavetable」ボタンを押したときだけ。
    bool stockMorphActive = false;
    juce::AudioBuffer<float> stockMorphBaseBuffer; // 256 x kFrameSize、Mod適用前の純粋なMorph結果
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
        categories.add("Formula"); // ★ 追加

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

        // ★ 追加: 検索ボックスの初期設定
        addAndMakeVisible(searchBox);
        searchBox.setColour(juce::TextEditor::backgroundColourId, WTColors::bg);
        searchBox.setColour(juce::TextEditor::textColourId, WTColors::text);
        searchBox.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        searchBox.setTextToShowWhenEmpty("Search...", WTColors::textDim);
        searchBox.onTextChange = [this] { updateFiles(); }; // 文字入力のたびにリストを更新

        // ★ 追加: FormulaPanelの初期化
        addChildComponent(formulaPanel);
        formulaPanel.onFileGenerated = [this](const juce::File& f) {
            setOscWaveToCustom();  // ★ 修正: Update Wavetableボタンが押された時のみ本体波形として反映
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
                // osc_pos param is normalized 0.0 to 1.0
                prm->setValueNotifyingHost((float)y);
            }
        };

        currentFactoryIndex = (int)apvts.getRawParameterValue("osc_wave")->load();
        updateSubCategories();
        updatePanelVisibility(); // ★ 追加: 初期表示状態の同期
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
        updateFiles();
    }

    void updateFiles()
    {
        currentList.clear();
        juce::String selCat = categories[selectedCategoryIdx];
        juce::String selSub = (selectedSubCategoryIdx >= 0 && selectedSubCategoryIdx < subCategories.size())
            ? subCategories[selectedSubCategoryIdx] : "";

        // ★ 追加: 検索テキストの取得（大文字・小文字を区別しないように小文字化）
        juce::String searchText = searchBox.getText().trim().toLowerCase();

        auto matchSearch = [&](const juce::String& name) {
            return searchText.isEmpty() || name.toLowerCase().contains(searchText);
            };

        auto addFactory = [&]() {
            if (selSub == "All" || selSub == "Basic") {
                const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build", "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade", "Metallic Sweep", "Noise Fade", "Drawbar Organ", "Brass Horns", "Metallic Mallet", "Electric Piano" };
                for (int i = 0; i < 14; ++i) {
                    if (matchSearch(names[i])) currentList.add({ true, i, juce::File(), names[i], false, "" });
                }

                const char* embedNames[] = {
                    "Circle_VPS.wav", "Deep_Saw.wav", "Digital_Bell_03.wav", "Dist_Tube.wav",
                    "Electric_Guitar.wav", "Growl_11.wav", "Growl_We_Wow.wav", "Saw_Collection.wav",
                    "Shaper_Wave6.wav", "Square_Saw_I.wav", "Vocal_AhWoYeYo.wav", "Vocal_Ahhh_01.wav",
                    "Vocal_Ayee_Ahh_02.wav"
                };
                const char* dispNames[] = {
                    "Circle VPS", "Deep Saw", "Digital Bell 03", "Dist Tube",
                    "Electric Guitar", "Growl 11", "Growl We Wow", "Saw Collection",
                    "Shaper Wave6", "Square Saw I", "Vocal AhWoYeYo", "Vocal Ahhh 01",
                    "Vocal Ayee Ahh 02"
                };
                for (int i = 0; i < 13; ++i) {
                    if (matchSearch(dispNames[i])) {
                        ListItem item;
                        item.isFactory = false;
                        item.factoryIndex = -1;
                        item.file = juce::File();
                        item.name = dispNames[i];
                        item.isEmbedded = true;
                        item.embeddedName = embedNames[i];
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
    }

    // ==========================================================================
    // ★ Ver2.6: カスタム / 埋め込み波形を選んだら osc_wave を -1 にする。
    //
    //   -1 は「カスタム波形を使用中」を表す印。これを立てておかないと、
    //   プリセット保存時に古いファクトリー番号が残り、次に読み込んだときに
    //   その番号でファクトリー波形を読み直してカスタム波形が消えてしまう。
    // ==========================================================================
    void setOscWaveToCustom()
    {
        if (auto* param = apvts.getParameter("osc_wave"))
            param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(-1.0f));
    }

    void applySelection(int row) {
        if (row < 0 || row >= currentList.size()) return;
        auto& item = currentList.getReference(row);

        if (item.isFactory) {
            currentFactoryIndex = item.factoryIndex;
            currentCustomFile = juce::File();
            if (auto* param = apvts.getParameter("osc_wave"))
                param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1((float)item.factoryIndex));

            if (onFactoryIndexSelected) onFactoryIndexSelected(item.factoryIndex);
        }
        else if (item.isEmbedded) {
            currentFactoryIndex = -1;
            setOscWaveToCustom();   // ★ Ver2.6
            currentCustomFile = juce::File::getCurrentWorkingDirectory()
                                    .getChildFile("embedded_wavetables")
                                    .getChildFile(item.embeddedName);
            if (onCustomFileSelected) onCustomFileSelected(currentCustomFile);
        }
        else {
            currentFactoryIndex = -1;
            setOscWaveToCustom();   // ★ Ver2.6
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
    juce::TextEditor searchBox; // ★ 追加: 検索入力コンポーネント
    FormulaPanel formulaPanel;  // ★ 追加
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
            if (!owner) return;
            bool isActive = (row == owner->selectedCategoryIdx);
            if (isActive) g.fillAll(WTColors::knobTrack.brighter(0.10f));
            g.setColour(isActive ? WTColors::text : WTColors::textDim);
            g.setFont(18.0f);
            g.drawText(owner->categories[row], 15, 0, w - 30, h, juce::Justification::centredLeft);
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override {
            if (!owner) return;
            owner->selectedCategoryIdx = row;
            owner->updateSubCategories();
            owner->updatePanelVisibility();
        }
    } catModel;

    struct SubCatModel : public juce::ListBoxModel {
        WavetableBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->subCategories.size() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
            if (!owner) return;
            bool isActive = (row == owner->selectedSubCategoryIdx);
            if (isActive) g.fillAll(WTColors::knobTrack.brighter(0.20f));
            g.setColour(isActive ? WTColors::text : WTColors::textDim);
            g.setFont(18.0f);
            g.drawText(owner->subCategories[row], 15, 0, w - 30, h, juce::Justification::centredLeft);
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override {
            if (!owner) return;
            owner->selectedSubCategoryIdx = row;
            owner->updateFiles();
        }
    } subCatModel;

    struct FileModel : public juce::ListBoxModel {
        WavetableBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->currentList.size() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override {
            if (!owner) return;
            auto& item = owner->currentList.getReference(row);

            bool isActive = false;
            if (item.isFactory && item.factoryIndex == owner->currentFactoryIndex) isActive = true;
            if (!item.isFactory && !item.isEmbedded && item.file == owner->currentCustomFile) isActive = true;
            if (item.isEmbedded && owner->currentCustomFile.getParentDirectory().getFileName() == "embedded_wavetables" && owner->currentCustomFile.getFileName() == item.embeddedName) isActive = true;

            if (isActive) g.fillAll(WTColors::knobTrack.brighter(0.30f));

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
            if (!owner) return;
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
            if (!owner) return;
            owner->applySelection(row);
            if (owner->onCloseRequested) owner->onCloseRequested();
        }
    } fileModel;
};