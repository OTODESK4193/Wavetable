// ==============================================================================
// Source/GUI/ArpPanel.cpp
//
// ARP パネル実装 (3セクション: Basic + Euclidean/Scale + 16StepSeq)
// ==============================================================================
#include "ArpPanel.h"
#include <cmath>

using namespace WTUI;

ArpPanel::ArpPanel(juce::AudioProcessorValueTreeState& vts)
    : WTPanel(vts), vtsRef(vts)
{
    auto osc    = [] { return WTColors::accentOsc; };
    auto mod    = [] { return WTColors::accentMod; };
    auto flt    = [] { return WTColors::accentFilter; };
    auto env    = [] { return WTColors::accentEnv; };
    auto col    = [] { return WTColors::accentColor; };
    auto fx     = [] { return WTColors::accentFx; };
    auto master = [] { return WTColors::accentMaster; };

    // ==========================================================================
    // 1. 左セクション: BASIC CONTROLS & PATTERN (main_arp_ ユニークID)
    // ==========================================================================
    addToggle(arpOn,    "main_arp_on",    osc);
    addToggle(arpLatch, "main_arp_latch", mod);
    addToggle(arpSync,  "main_arp_sync",  flt);

    addCombo(patternC, patternL, "MODE", Arpeggiator::getPatternNames(), "main_arp_pattern");
    addCombo(beatC,    beatL,    "BEAT", Arpeggiator::getSyncRateNames(), "main_arp_beat");

    addKnob(rateHzK,  rateHzL,  "RATE",   "main_arp_rate_free", osc);
    addKnob(gateK,    gateL,    "GATE",   "main_arp_gate",      osc);
    addKnob(swingK,   swingL,   "SWING",  "main_arp_swing",     mod);
    addKnob(octavesK, octavesL, "OCTAVE", "main_arp_octaves",   osc);
    addKnob(offsetK,  offsetL,  "OFFSET", "main_arp_offset",    mod);
    addKnob(repeatK,  repeatL,  "REPEAT", "main_arp_repeat",    flt);
    addKnob(accentK,  accentL,  "ACCENT", "main_arp_accent",    env);

    // ==========================================================================
    // 2. 中央セクション: EUCLIDEAN RHYTHM & HUMANIZE
    // ==========================================================================
    addToggle(euclidOn, "main_arp_euclid_on", col);

    addToggle(euclidSyncRnd, "main_arp_euclid_sync_rnd", col);
    euclidSyncRateC.addItemList({ "1/4", "1/2", "1/1", "2/1", "4/1", "8/1" }, 1);
    euclidSyncRateC.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(euclidSyncRateC);
    euclidSyncRateAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        vts, "main_arp_euclid_sync_rate", euclidSyncRateC);

    addKnob(euclidStepsK,  euclidStepsL,  "STEPS",  "main_arp_euclid_steps",  col);
    addKnob(euclidHitsK,   euclidHitsL,   "HITS",   "main_arp_euclid_hits",   col);
    addKnob(euclidOffsetK, euclidOffsetL, "OFFSET", "main_arp_euclid_offset", col);

    euclidStepsK.onValueChange  = [this] { repaint(); };
    euclidHitsK.onValueChange   = [this] { repaint(); };
    euclidOffsetK.onValueChange = [this] { repaint(); };
    euclidOn.onClick            = [this] { repaint(); };
    euclidSyncRnd.onClick       = [this] { repaint(); };

    addKnob(humanVelK,  humanVelL,  "RND VEL",  "main_arp_human_vel",  fx);
    addKnob(humanTimeK, humanTimeL, "RND TIME", "main_arp_human_time", fx);

    // ==========================================================================
    // 3. 右セクション: 16-STEP SEQUENCER (5段構成: Loop, Vel, Dur, Oct, Step)
    // ==========================================================================
    addToggle(stepSeqOn, "main_arp_step_on", fx);

    addToggle(stepSyncRnd, "main_arp_step_sync_rnd", fx);
    stepSyncRateC.addItemList({ "1/4", "1/2", "1/1", "2/1", "4/1", "8/1" }, 1);
    stepSyncRateC.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(stepSyncRateC);
    stepSyncRateAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        vts, "main_arp_step_sync_rate", stepSyncRateC);
    stepSyncRnd.onClick = [this] { repaint(); };

    addChildComponent(dummyLoopStartSlider);
    addChildComponent(dummyLoopEndSlider);
    dummyLoopStartSlider.setRange(1, 16, 1);
    dummyLoopEndSlider.setRange(1, 16, 1);
    loopStartAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        vts, "main_arp_loop_start", dummyLoopStartSlider);
    loopEndAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        vts, "main_arp_loop_end", dummyLoopEndSlider);

    dummyLoopStartSlider.onValueChange = [this] { repaint(); };
    dummyLoopEndSlider.onValueChange   = [this] { repaint(); };

    for (int i = 0; i < 16; ++i)
    {
        juce::String idxStr = juce::String(i);
        addChildComponent(dummyVelSliders[(size_t)i]);
        addChildComponent(dummyGateSliders[(size_t)i]);
        addChildComponent(dummyOctSliders[(size_t)i]);
        addChildComponent(dummyActiveBtns[(size_t)i]);
        addChildComponent(dummyTieBtns[(size_t)i]);

        dummyVelSliders[(size_t)i].setRange(0.0, 1.0, 0.01);
        dummyGateSliders[(size_t)i].setRange(0.0, 1.0, 0.01);
        dummyOctSliders[(size_t)i].setRange(-2, 2, 1);

        stepVelAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            vts, "main_arp_step_vel_" + idxStr, dummyVelSliders[(size_t)i]);
        stepGateAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            vts, "main_arp_step_gate_" + idxStr, dummyGateSliders[(size_t)i]);
        stepOctAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            vts, "main_arp_step_oct_" + idxStr, dummyOctSliders[(size_t)i]);
        stepActiveAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            vts, "main_arp_step_act_" + idxStr, dummyActiveBtns[(size_t)i]);
        stepTieAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            vts, "main_arp_step_tie_" + idxStr, dummyTieBtns[(size_t)i]);

        dummyVelSliders[(size_t)i].onValueChange  = [this] { repaint(); };
        dummyGateSliders[(size_t)i].onValueChange = [this] { repaint(); };
        dummyOctSliders[(size_t)i].onValueChange  = [this] { repaint(); };
        dummyActiveBtns[(size_t)i].onClick        = [this] { repaint(); };
    }

    // ==========================================================================
    // 4. 下部セクション: SCALE QUANTIZE (Configと完全同期)
    // ==========================================================================
    addToggle(scaleOn, "scale_on", master);

    static const juce::StringArray kKeyNames {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    addCombo(scaleKeyC, scaleKeyL, "KEY", kKeyNames, "scale_key");

    scaleTypeL.setText("SCALE", juce::dontSendNotification);
    scaleTypeL.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    scaleTypeL.setColour(juce::Label::textColourId, WTColors::textDim);
    scaleTypeL.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(scaleTypeL);

    scaleSelector.bindTo(vts, "scale_type");
    addAndMakeVisible(scaleSelector);
}

void ArpPanel::resized()
{
    // =========================================================================
    // 1. 左セクション: BASIC CONTROLS & PATTERN (X = 16..380, Y = 6..280)
    // =========================================================================
    // ヘッダー部: タイトルとボタンが重ならない横並び配置
    arpOn.setBounds(184, 10, 68, 20);
    arpLatch.setBounds(256, 10, 58, 20);
    arpSync.setBounds(318, 10, 52, 20);

    placeCombo(patternL, patternC, 24, 38, 160);
    placeCombo(beatL,    beatC,    196, 38, 174);

    placeKnob(rateHzK,  rateHzL,  24, 94);
    placeKnob(gateK,    gateL,    108, 94);
    placeKnob(swingK,   swingL,   192, 94);
    placeKnob(octavesK, octavesL, 276, 94);

    placeKnob(offsetK,  offsetL,  24, 184);
    placeKnob(repeatK,  repeatL,  108, 184);
    placeKnob(accentK,  accentL,  192, 184);

    // =========================================================================
    // 2. 中央セクション: EUCLIDEAN RHYTHM & HUMANIZE (X = 396..760, Y = 6..280)
    // =========================================================================
    euclidOn.setBounds(670, 10, 80, 20);

    euclidSyncRnd.setBounds(572, 44, 84, 24);
    euclidSyncRateC.setBounds(662, 44, 86, 24);

    placeKnob(euclidStepsK,  euclidStepsL,  404, 44);
    placeKnob(euclidHitsK,   euclidHitsL,   486, 44);
    placeKnob(euclidOffsetK, euclidOffsetL, 404, 124);
    placeKnob(humanVelK,     humanVelL,     486, 124);
    placeKnob(humanTimeK,    humanTimeL,    445, 200);

    // =========================================================================
    // 3. 右セクション: 16-STEP SEQUENCER (X = 776..1164, Y = 6..280)
    // =========================================================================
    stepSeqOn.setBounds(1074, 10, 80, 20);
    stepSyncRnd.setBounds(974, 44, 84, 24);
    stepSyncRateC.setBounds(1064, 44, 86, 24);
    stepSeqBounds = juce::Rectangle<int>(788, 74, 364, 198);

    // =========================================================================
    // 4. 下部セクション: SCALE QUANTIZE (X = 16..1164, Y = 288..442)
    // =========================================================================
    scaleOn.setBounds(24, 336, 140, 24);

    scaleKeyL.setBounds(180, 320, 65, 14);
    scaleKeyC.setBounds(180, 336, 65, 24);

    scaleTypeL.setBounds(260, 320, 320, 14);
    scaleSelector.setBounds(260, 336, 320, 24);
}

void ArpPanel::panelTimerTick()
{
    // スケール構成音の更新
    int key = (int)vtsRef.getRawParameterValue("scale_key")->load();
    int type = (int)vtsRef.getRawParameterValue("scale_type")->load();
    juce::String text = ScaleQuantizer::getNoteNames(key, type);
    if (text != scaleNotesText)
    {
        scaleNotesText = text;
        repaint();
    }

    // Sync の有効/無効でノブの有効状態を切り替え
    bool isSync = arpSync.getToggleState();
    rateHzK.setEnabled(!isSync);
    rateHzL.setEnabled(!isSync);
    beatC.setEnabled(isSync);
    beatL.setEnabled(isSync);

    repaint();
}

void ArpPanel::refreshTheme()
{
    WTPanel::refreshTheme();
    scaleSelector.repaint();
    patternC.repaint();
    beatC.repaint();
    scaleKeyC.repaint();
    euclidSyncRateC.repaint();
    stepSyncRateC.repaint();
    repaint();
}

void ArpPanel::paint(juce::Graphics& g)
{
    WTPanel::paint(g);

    // 上部3枚のカード背景
    drawCard(g, juce::Rectangle<int>(16, 6, 364, 274));
    drawCard(g, juce::Rectangle<int>(396, 6, 364, 274));
    drawCard(g, juce::Rectangle<int>(776, 6, 388, 274));

    // セクション見出し（ボタンと被らない安全な幅で描画）
    drawSection(g, "BASIC CONTROLS", 24, 12, 150, WTColors::accentOsc);
    drawSection(g, "EUCLIDEAN RHYTHM", 404, 12, 250, WTColors::accentColor);
    drawSection(g, "16-STEP SEQUENCER", 784, 12, 280, WTColors::accentFx);

    // 中央ユークリッド円形ビジュアライザー（右下に寄せ、美しく描画）
    drawEuclideanCircle(g, juce::Rectangle<float>(572.0f, 80.0f, 176.0f, 188.0f));

    // 16ステップシーケンサーの描画
    drawStepSequencer(g, stepSeqBounds.toFloat());

    // =========================================================================
    // 下部カード: SCALE QUANTIZE (Configと完全連動)
    // =========================================================================
    drawCard(g, juce::Rectangle<int>(16, 288, 1148, 154));
    drawSection(g, "SCALE QUANTIZE", 24, 296, 400, WTColors::accentMaster);

    // 選択中スケールの構成音ハイライト表示 (コントロール行 y=336 と完全に揃える)
    g.setColour(WTColors::textDim);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("NOTES", 620, 320, 60, 14, juce::Justification::centredLeft);

    g.setColour(WTColors::accentMaster);
    g.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold)));
    g.drawText(scaleNotesText, 620, 336, 530, 24, juce::Justification::centredLeft);

    g.setColour(WTColors::textDim);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("When enabled, incoming MIDI notes and arpeggiator notes snap to the selected scale.",
               620, 368, 530, 16, juce::Justification::centredLeft);
    g.drawText("Choose from 82 scales categorized into Basic, Church Modes, Jazz, Ethnic, Synthetic, and Chords.",
               620, 386, 530, 16, juce::Justification::centredLeft);
}

void ArpPanel::drawEuclideanCircle(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    const float r  = std::min(area.getWidth(), area.getHeight()) * 0.45f;

    const int totalSteps = juce::jlimit(1, 32, (int)euclidStepsK.getValue());
    // ★ Matrix 変調 (dest 32: Euclid Hits) も円形ビジュアライザへライブ反映
    const int hits       = juce::jlimit(1, 32, (int)std::round(euclidHitsK.getValue() + (double)liveEuclidHitsMod * 16.0));
    const int offset     = (int)euclidOffsetK.getValue();
    const bool active    = euclidOn.getToggleState();
    const int playStep   = (euclidStepGetter && arpOn.getToggleState() && active) ? euclidStepGetter() : -1;

    g.setColour(WTColors::knobTrack.withAlpha(active ? 0.65f : 0.30f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);

    // ★ Euclid ON 時: ヒット点同士を結ぶ淡い幾何学ポリゴン（リズム構造を直感可視化）
    if (active)
    {
        juce::Path poly;
        bool firstPt = true;
        for (int i = 0; i < totalSteps; ++i)
        {
            const int s = ((i + offset) % totalSteps + totalSteps) % totalSteps;
            const bool isHit = (hits >= totalSteps) || (((s * hits) % totalSteps) < hits);
            if (!isHit) continue;
            const float angle = (float)i / (float)totalSteps * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
            const float px = cx + std::cos(angle) * r;
            const float py = cy + std::sin(angle) * r;
            if (firstPt) { poly.startNewSubPath(px, py); firstPt = false; }
            else         { poly.lineTo(px, py); }
        }
        if (!firstPt)
        {
            poly.closeSubPath();
            g.setColour(WTColors::accentColor.withAlpha(0.14f));
            g.fillPath(poly);
            g.setColour(WTColors::accentColor.withAlpha(0.42f));
            g.strokePath(poly, juce::PathStrokeType(1.1f));
        }
    }

    // 最大32ステップでも各点が美しく際立つよう、ステップ数に応じてサイズを最適化
    const float hitROuter = (totalSteps > 20) ? 3.5f : 4.5f;
    const float hitRInner = (totalSteps > 20) ? 1.5f : 2.0f;
    const float missR     = (totalSteps > 20) ? 1.8f : 2.5f;

    for (int i = 0; i < totalSteps; ++i)
    {
        const float angle = (float)i / (float)totalSteps * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
        const float px = cx + std::cos(angle) * r;
        const float py = cy + std::sin(angle) * r;

        const int s = ((i + offset) % totalSteps + totalSteps) % totalSteps;
        const bool isHit = (hits >= totalSteps) || (((s * hits) % totalSteps) < hits);
        const bool isCurrent = (i == playStep);

        if (isHit && active)
        {
            g.setColour(WTColors::accentColor);
            g.fillEllipse(px - hitROuter, py - hitROuter, hitROuter * 2.0f, hitROuter * 2.0f);
            g.setColour(juce::Colours::white);
            g.fillEllipse(px - hitRInner, py - hitRInner, hitRInner * 2.0f, hitRInner * 2.0f);
        }
        else
        {
            g.setColour(WTColors::textDim.withAlpha(active ? 0.45f : 0.25f));
            g.fillEllipse(px - missR, py - missR, missR * 2.0f, missR * 2.0f);
        }

        // ★ 独立 Euclid プレイヘッド（同時 ON 時のポリメトリック回転を視覚化）
        if (isCurrent)
        {
            const float ringR = (isHit ? hitROuter : missR) + 3.2f;
            const auto headCol = WTColors::isLight ? WTColors::text : juce::Colours::white;
            g.setColour(headCol.withAlpha(isHit ? 0.95f : 0.55f));
            g.drawEllipse(px - ringR, py - ringR, ringR * 2.0f, ringR * 2.0f, isHit ? 1.8f : 1.2f);
        }
    }

    // 中央に比率表示 (例: "5 / 16")
    const int effHits = std::min(hits, totalSteps);
    g.setColour(active ? WTColors::text.withAlpha(0.85f) : WTColors::textDim.withAlpha(0.4f));
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText(juce::String(effHits) + " / " + juce::String(totalSteps),
               cx - 32.0f, cy - 8.0f, 64.0f, 16.0f, juce::Justification::centred);
}

void ArpPanel::drawStepSequencer(juce::Graphics& g, juce::Rectangle<float> area)
{
    // 背景枠
    g.setColour(WTColors::bg.darker(0.25f));
    g.fillRoundedRectangle(area, 6.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);

    const float labelW = 34.0f;
    const float gridX = area.getX() + labelW;
    const float gridW = area.getWidth() - labelW;
    const float stepW = gridW / 16.0f;

    // 5段の座標配分 (有効高さ 198px 内、STEPボタン下の余白を解消)
    const float yLoop = area.getY() + 3.0f;
    const float hLoop = 14.0f;
    const float gap   = 5.0f;

    const float yVel  = yLoop + hLoop + gap;
    const float hVel  = 42.0f;

    const float yDur  = yVel + hVel + gap;
    const float hDur  = 42.0f;

    const float yOct  = yDur + hDur + gap;
    const float hOct  = 42.0f;

    const float yStep = yOct + hOct + 6.0f;
    const float hStep = 28.0f;

    const bool seqEnabled = stepSeqOn.getToggleState();
    const int currentStep = (stepGetter && arpOn.getToggleState() && seqEnabled) ? stepGetter() : -1;

    // --- 1. 左側ラベル列 ---
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));

    g.setColour(WTColors::accentColor);
    g.drawText("LOOP", area.getX() + 2.0f, yLoop + 1.0f, labelW - 4.0f, hLoop, juce::Justification::centredLeft);

    g.setColour(WTColors::accentOsc);
    g.drawText("VEL", area.getX() + 2.0f, yVel + 13.0f, labelW - 4.0f, 14.0f, juce::Justification::centredLeft);

    g.setColour(WTColors::accentFx);
    g.drawText("DUR", area.getX() + 2.0f, yDur + 13.0f, labelW - 4.0f, 14.0f, juce::Justification::centredLeft);

    g.setColour(WTColors::accentMaster);
    g.drawText("OCT", area.getX() + 2.0f, yOct + 13.0f, labelW - 4.0f, 14.0f, juce::Justification::centredLeft);

    g.setColour(WTColors::textDim);
    g.drawText("STEP", area.getX() + 2.0f, yStep + 7.0f, labelW - 4.0f, 14.0f, juce::Justification::centredLeft);

    // --- 2. 段1: Loop 指定レール (Startは左端1固定、Endのみ調整) ---
    const int lStart = 0; // 常に Step 1 固定
    const int lEnd   = juce::jlimit(1, 16, (int)dummyLoopEndSlider.getValue()) - 1;

    // レール背景
    g.setColour(WTColors::knobTrack.withAlpha(0.25f));
    g.fillRoundedRectangle(gridX, yLoop + 2.0f, gridW, hLoop - 4.0f, 3.0f);

    // ループアクティブ範囲 (左端 gridX から Step (lEnd+1) まで)
    const float lx1 = gridX;
    const float lx2 = gridX + (float)(lEnd + 1) * stepW;
    g.setColour(WTColors::accentColor.withAlpha(0.25f));
    g.fillRoundedRectangle(lx1, yLoop + 2.0f, lx2 - lx1, hLoop - 4.0f, 3.0f);
    g.setColour(WTColors::accentColor.withAlpha(0.85f));
    g.drawRoundedRectangle(lx1, yLoop + 2.0f, lx2 - lx1, hLoop - 4.0f, 3.0f, 1.0f);

    // 左端の固定開始マーク
    g.setColour(WTColors::accentColor);
    g.fillRect(lx1, yLoop + 3.0f, 3.0f, hLoop - 6.0f);

    // 終了マーカー「◀」 (調整可能な End 位置)
    juce::Path endMarker;
    endMarker.addTriangle(lx2 - 2.0f, yLoop + 2.5f, lx2 - 8.0f, yLoop + hLoop * 0.5f, lx2 - 2.0f, yLoop + hLoop - 2.5f);
    g.setColour(WTColors::accentColor);
    g.fillPath(endMarker);

    // --- 3. 各ステップの列描画 (VEL, DUR, OCT, STEP) ---
    for (int i = 0; i < 16; ++i)
    {
        const float x = gridX + (float)i * stepW;
        const bool act = dummyActiveBtns[(size_t)i].getToggleState();
        const bool inLoop = (i <= lEnd);

        // プレイヘッド（再生中ステップの縦ハイライト）
        if (i == currentStep)
        {
            g.setColour(WTColors::text.withAlpha(0.12f));
            g.fillRect(x, yLoop, stepW, (yStep + hStep) - yLoop);
        }

        // 縦区切りグリッド線
        g.setColour(WTColors::grid.withAlpha(i % 4 == 0 ? 0.35f : 0.15f));
        g.drawVerticalLine(juce::roundToInt(x), yLoop, yStep + hStep);

        // ==================== 段2: VELOCITY ====================
        auto velRect = juce::Rectangle<float>(x, yVel, stepW, hVel).reduced(1.2f, 1.0f);
        g.setColour(WTColors::knobTrack.withAlpha(inLoop ? 0.25f : 0.12f));
        g.fillRoundedRectangle(velRect, 2.0f);

        const float vel = (float)dummyVelSliders[(size_t)i].getValue();
        if (vel > 0.01f)
        {
            const float bh = velRect.getHeight() * vel;
            auto bRect = juce::Rectangle<float>(velRect.getX(), velRect.getBottom() - bh, velRect.getWidth(), bh);
            g.setColour(WTColors::accentOsc.withAlpha(act ? 0.85f : 0.25f));
            g.fillRoundedRectangle(bRect, 2.0f);

            // 上端ハイライト
            g.setColour(juce::Colours::white.withAlpha(act ? 0.7f : 0.2f));
            g.fillRect(bRect.getX(), bRect.getY(), bRect.getWidth(), 1.5f);

            if (vel > 0.35f && act)
            {
                g.setColour(juce::Colours::white.withAlpha(0.85f));
                g.setFont(juce::Font(juce::FontOptions(8.5f)));
                g.drawText(juce::String(juce::roundToInt(vel * 100.0f)), velRect.getX(), velRect.getBottom() - 11.0f, velRect.getWidth(), 10.0f, juce::Justification::centred);
            }
        }

        // ==================== 段3: DURATION ====================
        auto durRect = juce::Rectangle<float>(x, yDur, stepW, hDur).reduced(1.2f, 1.0f);
        g.setColour(WTColors::knobTrack.withAlpha(inLoop ? 0.25f : 0.12f));
        g.fillRoundedRectangle(durRect, 2.0f);

        const float dur = (float)dummyGateSliders[(size_t)i].getValue();
        if (dur > 0.01f)
        {
            const float bh = durRect.getHeight() * dur;
            auto bRect = juce::Rectangle<float>(durRect.getX(), durRect.getBottom() - bh, durRect.getWidth(), bh);
            g.setColour(WTColors::accentFx.withAlpha(act ? 0.85f : 0.25f));
            g.fillRoundedRectangle(bRect, 2.0f);

            // 上端ハイライト
            g.setColour(juce::Colours::white.withAlpha(act ? 0.7f : 0.2f));
            g.fillRect(bRect.getX(), bRect.getY(), bRect.getWidth(), 1.5f);

            if (dur > 0.35f && act)
            {
                g.setColour(juce::Colours::white.withAlpha(0.85f));
                g.setFont(juce::Font(juce::FontOptions(8.5f)));
                g.drawText(juce::String(juce::roundToInt(dur * 100.0f)), durRect.getX(), durRect.getBottom() - 11.0f, durRect.getWidth(), 10.0f, juce::Justification::centred);
            }
        }

        // ==================== 段4: OCTAVE (-2..+2) ====================
        auto octRect = juce::Rectangle<float>(x, yOct, stepW, hOct).reduced(1.2f, 1.0f);
        g.setColour(WTColors::knobTrack.withAlpha(inLoop ? 0.25f : 0.12f));
        g.fillRoundedRectangle(octRect, 2.0f);

        const float midY = octRect.getCentreY();
        g.setColour(WTColors::textDim.withAlpha(0.3f));
        g.drawHorizontalLine(juce::roundToInt(midY), octRect.getX() + 1.0f, octRect.getRight() - 1.0f);

        const int oct = (int)dummyOctSliders[(size_t)i].getValue();
        const float maxHalfH = (octRect.getHeight() * 0.5f) - 2.0f;
        if (oct != 0)
        {
            const float bh = ((float)std::abs(oct) / 2.0f) * maxHalfH;
            auto bRect = juce::Rectangle<float>(octRect.getX() + 1.0f,
                                                oct > 0 ? (midY - bh) : midY,
                                                octRect.getWidth() - 2.0f,
                                                bh).constrainedWithin(octRect);
            g.setColour(WTColors::accentMaster.withAlpha(act ? 0.85f : 0.25f));
            g.fillRoundedRectangle(bRect, 2.0f);
        }
        else
        {
            g.setColour(WTColors::textDim.withAlpha(act ? 0.7f : 0.25f));
            g.fillEllipse(octRect.getCentreX() - 1.5f, midY - 1.5f, 3.0f, 3.0f);
        }

        juce::String octStr = (oct > 0 ? "+" : "") + juce::String(oct);
        g.setColour(act ? (oct != 0 ? juce::Colours::white : WTColors::textDim) : WTColors::textDim.withAlpha(0.3f));
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.drawText(octStr, octRect.getX(), midY - 6.0f, octRect.getWidth(), 12.0f, juce::Justification::centred);

        // ==================== 段5: STEP ON/OFF トグルボタン ====================
        auto btnRect = juce::Rectangle<float>(x, yStep, stepW, hStep).reduced(1.0f, 1.0f);
        if (act)
        {
            g.setColour(WTColors::knobTrack.brighter(0.25f));
            g.fillRoundedRectangle(btnRect, 3.0f);
            g.setColour(WTColors::text);
        }
        else
        {
            g.setColour(WTColors::bg.darker(0.35f));
            g.fillRoundedRectangle(btnRect, 3.0f);
            g.setColour(WTColors::textDim.withAlpha(0.4f));
        }

        // プレイヘッド時のボタン外枠発光
        if (i == currentStep)
        {
            g.setColour(WTColors::isLight ? WTColors::text : juce::Colours::white);
            g.drawRoundedRectangle(btnRect, 3.0f, 1.5f);
        }

        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.drawText(juce::String(i + 1), btnRect, juce::Justification::centred);
    }

    // ★ STEP SEQ OFF 時は 16-Step エリアを上品に半透明ディムし、有効/無効を一目で判別可能に
    if (!seqEnabled)
    {
        g.setColour(WTColors::bg.withAlpha(0.48f));
        g.fillRoundedRectangle(area.reduced(1.0f), 5.0f);
    }
}

void ArpPanel::mouseDown(const juce::MouseEvent& e)
{
    if (stepSeqBounds.contains(e.getPosition()))
    {
        const float labelW = 34.0f;
        const float gridX = (float)stepSeqBounds.getX() + labelW;
        const float gridW = (float)stepSeqBounds.getWidth() - labelW;
        const float stepW = gridW / 16.0f;

        if (e.x < gridX) return;

        const int step = juce::jlimit(0, 15, (int)((float)(e.x - gridX) / stepW));
        dragStep = step;

        const float y = (float)e.y;
        const float yLoop = (float)stepSeqBounds.getY() + 3.0f;
        const float hLoop = 14.0f;
        const float gap   = 5.0f;
        const float yVel  = yLoop + hLoop + gap;
        const float hVel  = 42.0f;
        const float yDur  = yVel + hVel + gap;
        const float hDur  = 42.0f;
        const float yOct  = yDur + hDur + gap;
        const float hOct  = 42.0f;
        const float yStep = yOct + hOct + 6.0f;
        const float hStep = 28.0f;

        if (y >= yLoop && y < yVel)
        {
            currentDragRow = DragRow::Loop;
            const int s = juce::jlimit(1, 16, step + 1);
            dummyLoopStartSlider.setValue(1, juce::sendNotification);
            dummyLoopEndSlider.setValue(s, juce::sendNotification);
        }
        else if (y >= yVel && y < yDur)
        {
            currentDragRow = DragRow::Velocity;
            const float v = juce::jlimit(0.0f, 1.0f, 1.0f - ((y - yVel) / hVel));
            dummyVelSliders[(size_t)step].setValue(v, juce::sendNotification);
        }
        else if (y >= yDur && y < yOct)
        {
            currentDragRow = DragRow::Duration;
            const float d = juce::jlimit(0.0f, 1.0f, 1.0f - ((y - yDur) / hDur));
            dummyGateSliders[(size_t)step].setValue(d, juce::sendNotification);
        }
        else if (y >= yOct && y < yStep)
        {
            currentDragRow = DragRow::Octave;
            const float midY = yOct + hOct * 0.5f;
            const float norm = (midY - y) / (hOct * 0.44f);
            const int oct = juce::jlimit(-2, 2, (int)std::round(norm));
            dummyOctSliders[(size_t)step].setValue(oct, juce::sendNotification);
        }
        else if (y >= yStep && y <= yStep + hStep + 4.0f)
        {
            currentDragRow = DragRow::StepToggle;
            const bool cur = dummyActiveBtns[(size_t)step].getToggleState();
            dummyActiveBtns[(size_t)step].setToggleState(!cur, juce::sendNotification);
        }

        repaint();
    }
}

void ArpPanel::mouseDrag(const juce::MouseEvent& e)
{
    if (currentDragRow == DragRow::None) return;

    const float labelW = 34.0f;
    const float gridX = (float)stepSeqBounds.getX() + labelW;
    const float gridW = (float)stepSeqBounds.getWidth() - labelW;
    const float stepW = gridW / 16.0f;

    const int step = juce::jlimit(0, 15, (int)((float)(e.x - gridX) / stepW));
    const float y = (float)e.y;

    const float yLoop = (float)stepSeqBounds.getY() + 3.0f;
    const float hLoop = 14.0f;
    const float gap   = 5.0f;
    const float yVel  = yLoop + hLoop + gap;
    const float hVel  = 42.0f;
    const float yDur  = yVel + hVel + gap;
    const float hDur  = 42.0f;
    const float yOct  = yDur + hDur + gap;
    const float hOct  = 42.0f;

    switch (currentDragRow)
    {
    case DragRow::Loop:
    {
        const int s = juce::jlimit(1, 16, step + 1);
        dummyLoopStartSlider.setValue(1, juce::sendNotification);
        dummyLoopEndSlider.setValue(s, juce::sendNotification);
        break;
    }
    case DragRow::Velocity:
    {
        const float v = juce::jlimit(0.0f, 1.0f, 1.0f - ((y - yVel) / hVel));
        dummyVelSliders[(size_t)step].setValue(v, juce::sendNotification);
        break;
    }
    case DragRow::Duration:
    {
        const float d = juce::jlimit(0.0f, 1.0f, 1.0f - ((y - yDur) / hDur));
        dummyGateSliders[(size_t)step].setValue(d, juce::sendNotification);
        break;
    }
    case DragRow::Octave:
    {
        const float midY = yOct + hOct * 0.5f;
        const float norm = (midY - y) / (hOct * 0.44f); // ★ mouseDown と感度を完全一致
        const int oct = juce::jlimit(-2, 2, (int)std::round(norm));
        dummyOctSliders[(size_t)step].setValue(oct, juce::sendNotification);
        break;
    }
    case DragRow::StepToggle:
    {
        if (step != dragStep)
        {
            dragStep = step;
            const bool cur = dummyActiveBtns[(size_t)step].getToggleState();
            dummyActiveBtns[(size_t)step].setToggleState(!cur, juce::sendNotification);
        }
        break;
    }
    default:
        break;
    }

    repaint();
}

void ArpPanel::mouseUp(const juce::MouseEvent&)
{
    currentDragRow = DragRow::None;
    isDraggingLoopStart = false;
    isDraggingLoopEnd = false;
    dragStep = -1;
    repaint();
}

void ArpPanel::applyModRings(const float* mn, const float* mx, const float* lv)
{
    WTUI::applyModRing(gateK,       mn[30], mx[30], lv[30]);
    WTUI::applyModRing(swingK,      mn[31], mx[31], lv[31]);
    WTUI::applyModRing(euclidHitsK, mn[32], mx[32], lv[32]);
    WTUI::applyModRing(rateHzK,     mn[33], mx[33], lv[33]);
    liveEuclidHitsMod = lv[32];
}

