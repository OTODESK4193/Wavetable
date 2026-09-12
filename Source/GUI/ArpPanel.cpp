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
    auto osc = [] { return WTColors::accentOsc; };
    auto mod = [] { return WTColors::accentMod; };
    auto flt = [] { return WTColors::accentFilter; };
    auto env = [] { return WTColors::accentEnv; };
    auto col = [] { return WTColors::accentColor; };
    auto fx  = [] { return WTColors::accentFx; };

    // ==========================================================================
    // 1. 左セクション: BASIC CONTROLS & PATTERN
    // ==========================================================================
    addToggle(arpOn,    "arp_on",    osc);
    addToggle(arpLatch, "arp_latch", mod);
    addToggle(arpSync,  "arp_sync",  flt);

    addCombo(patternC, patternL, "MODE", Arpeggiator::getPatternNames(), "arp_pattern");
    addCombo(beatC,    beatL,    "BEAT", Arpeggiator::getSyncRateNames(), "arp_beat");

    addKnob(rateHzK,  rateHzL,  "RATE",   "arp_rate_free", osc);
    addKnob(gateK,    gateL,    "GATE",   "arp_gate",      osc);
    addKnob(swingK,   swingL,   "SWING",  "arp_swing",     mod);
    addKnob(octavesK, octavesL, "OCTAVE", "arp_octaves",   osc);
    addKnob(offsetK,  offsetL,  "OFFSET", "arp_offset",    mod);
    addKnob(repeatK,  repeatL,  "REPEAT", "arp_repeat",    flt);
    addKnob(accentK,  accentL,  "ACCENT", "arp_accent",    env);

    // ==========================================================================
    // 2. 中央セクション: EUCLIDEAN RHYTHM & SCALE
    // ==========================================================================
    addToggle(euclidOn, "arp_euclid_on", col);

    addKnob(euclidStepsK,  euclidStepsL,  "STEPS",  "arp_euclid_steps",  col);
    addKnob(euclidHitsK,   euclidHitsL,   "HITS",   "arp_euclid_hits",   col);
    addKnob(euclidOffsetK, euclidOffsetL, "OFFSET", "arp_euclid_offset", col);

    addKnob(humanVelK,  humanVelL,  "RND VEL",  "arp_human_vel",  fx);
    addKnob(humanTimeK, humanTimeL, "RND TIME", "arp_human_time", fx);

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

    // ==========================================================================
    // 3. 右セクション: 16-STEP SEQUENCER
    // ==========================================================================
    addToggle(stepSeqOn, "arp_step_on", fx);

    for (int i = 0; i < 16; ++i)
    {
        juce::String idxStr = juce::String(i);
        addChildComponent(dummyVelSliders[(size_t)i]);
        addChildComponent(dummyGateSliders[(size_t)i]);
        addChildComponent(dummyActiveBtns[(size_t)i]);
        addChildComponent(dummyTieBtns[(size_t)i]);

        stepVelAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            vts, "arp_step_vel_" + idxStr, dummyVelSliders[(size_t)i]);
        stepGateAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            vts, "arp_step_gate_" + idxStr, dummyGateSliders[(size_t)i]);
        stepActiveAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            vts, "arp_step_act_" + idxStr, dummyActiveBtns[(size_t)i]);
        stepTieAtts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            vts, "arp_step_tie_" + idxStr, dummyTieBtns[(size_t)i]);
    }
}

void ArpPanel::resized()
{
    // パネル全体: 1180 x 450
    // 左セクション: X = 16 .. 380 (幅 364)
    // 中央セクション: X = 396 .. 760 (幅 364)
    // 右セクション: X = 776 .. 1164 (幅 388)

    // --- 左セクション ---
    arpOn.setBounds(28, 20, 80, 22);
    arpLatch.setBounds(114, 20, 70, 22);
    arpSync.setBounds(190, 20, 64, 22);

    placeCombo(patternL, patternC, 28, 50, 150);
    placeCombo(beatL,    beatC,    190, 50, 150);

    constexpr int kLCol0 = 28, kLCol1 = 110, kLCol2 = 192, kLCol3 = 274;
    placeKnob(rateHzK,  rateHzL,  kLCol0, 102);
    placeKnob(gateK,    gateL,    kLCol1, 102);
    placeKnob(swingK,   swingL,   kLCol2, 102);
    placeKnob(octavesK, octavesL, kLCol3, 102);

    placeKnob(offsetK,  offsetL,  kLCol0, 192);
    placeKnob(repeatK,  repeatL,  kLCol1, 192);
    placeKnob(accentK,  accentL,  kLCol2, 192);

    // --- 中央セクション ---
    euclidOn.setBounds(408, 20, 84, 22);

    constexpr int kCCol0 = 408, kCCol1 = 490, kCCol2 = 572;
    placeKnob(euclidStepsK,  euclidStepsL,  kCCol0, 50);
    placeKnob(euclidHitsK,   euclidHitsL,   kCCol1, 50);
    placeKnob(euclidOffsetK, euclidOffsetL, kCCol2, 50);

    placeKnob(humanVelK,  humanVelL,  kCCol0, 136);
    placeKnob(humanTimeK, humanTimeL, kCCol1, 136);

    // Scale Controls
    placeCombo(scaleKeyL, scaleKeyC, 408, 220, 80);
    scaleTypeL.setBounds(496, 220, 80, 14);
    scaleSelector.setBounds(496, 236, 240, 24);

    // --- 右セクション: 16-Step Sequencer ---
    stepSeqOn.setBounds(788, 20, 96, 22);
    stepSeqBounds = juce::Rectangle<int>(788, 54, 360, 210);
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

void ArpPanel::paint(juce::Graphics& g)
{
    WTPanel::paint(g);

    // 3つのカード背景
    drawCard(g, juce::Rectangle<int>(16, 10, 364, 276));
    drawCard(g, juce::Rectangle<int>(396, 10, 364, 276));
    drawCard(g, juce::Rectangle<int>(776, 10, 388, 276));

    drawSection(g, "BASIC & PATTERN", 24, 14, 200, WTColors::accentOsc);
    drawSection(g, "EUCLID & SCALE", 404, 14, 200, WTColors::accentColor);
    drawSection(g, "16-STEP SEQUENCER", 784, 14, 200, WTColors::accentFx);

    // ユークリッド円形ビジュアライザー描画
    drawEuclideanCircle(g, juce::Rectangle<float>(600.0f, 130.0f, 130.0f, 80.0f));

    // スケール構成音の表示
    g.setColour(WTColors::textDim);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("Notes: " + scaleNotesText, 408, 258, 330, 16, juce::Justification::centredLeft, true);

    // 16ステップシーケンサー描画
    drawStepSequencer(g, stepSeqBounds.toFloat());
}

void ArpPanel::drawEuclideanCircle(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    const float r  = std::min(area.getWidth(), area.getHeight()) * 0.45f;

    const int totalSteps = juce::jlimit(1, 16, (int)euclidStepsK.getValue());
    const int hits       = juce::jlimit(1, 16, (int)euclidHitsK.getValue());
    const int offset     = (int)euclidOffsetK.getValue();
    const bool active    = euclidOn.getToggleState();

    g.setColour(WTColors::knobTrack.withAlpha(0.6f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);

    for (int i = 0; i < totalSteps; ++i)
    {
        const float angle = (float)i / (float)totalSteps * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
        const float px = cx + std::cos(angle) * r;
        const float py = cy + std::sin(angle) * r;

        const int s = ((i + offset) % totalSteps + totalSteps) % totalSteps;
        const bool isHit = ((s * hits) % totalSteps) < hits;

        if (isHit && active)
        {
            g.setColour(WTColors::accentColor);
            g.fillEllipse(px - 4.5f, py - 4.5f, 9.0f, 9.0f);
            g.setColour(juce::Colours::white);
            g.fillEllipse(px - 2.0f, py - 2.0f, 4.0f, 4.0f);
        }
        else
        {
            g.setColour(WTColors::textDim.withAlpha(0.4f));
            g.fillEllipse(px - 2.5f, py - 2.5f, 5.0f, 5.0f);
        }
    }
}

void ArpPanel::drawStepSequencer(juce::Graphics& g, juce::Rectangle<float> area)
{
    // 背景枠
    g.setColour(WTColors::bg.darker(0.25f));
    g.fillRoundedRectangle(area, 6.0f);
    g.setColour(WTColors::panelLine);
    g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);

    const float stepW = area.getWidth() / 16.0f;
    const float barH  = area.getHeight() - 32.0f; // 下部 32px は Tie/Rest 表示領域

    for (int i = 0; i < 16; ++i)
    {
        const float x = area.getX() + (float)i * stepW;
        const auto stepRect = juce::Rectangle<float>(x, area.getY(), stepW, barH).reduced(1.5f, 2.0f);

        const float vel = (float)dummyVelSliders[(size_t)i].getValue();
        const bool act  = dummyActiveBtns[(size_t)i].getToggleState();
        const bool tie  = dummyTieBtns[(size_t)i].getToggleState();

        // 背景グリッド
        g.setColour(WTColors::grid.withAlpha(0.2f));
        g.drawVerticalLine(juce::roundToInt(x), area.getY(), area.getBottom());

        // ベロシティバー
        if (act)
        {
            const float h = stepRect.getHeight() * vel;
            const auto barRect = juce::Rectangle<float>(stepRect.getX(), stepRect.getBottom() - h, stepRect.getWidth(), h);

            juce::Colour barCol = (i == hoveredStep) ? WTColors::accentFx.brighter(0.3f) : WTColors::accentFx;
            g.setColour(barCol.withAlpha(0.85f));
            g.fillRoundedRectangle(barRect, 2.0f);

            // トップエッジハイライト
            g.setColour(juce::Colours::white.withAlpha(0.6f));
            g.fillRect(barRect.getX(), barRect.getY(), barRect.getWidth(), 2.0f);
        }
        else
        {
            // Rest (休符) 表示
            g.setColour(WTColors::textDim.withAlpha(0.25f));
            g.drawLine(stepRect.getX() + 2.0f, stepRect.getCentreY(), stepRect.getRight() - 2.0f, stepRect.getCentreY(), 1.5f);
        }

        // 下部: TIE / REST インジケータ
        const float btnY = area.getY() + barH + 4.0f;
        if (tie)
        {
            g.setColour(WTColors::accentMod);
            g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
            g.drawText("TIE", x, btnY, stepW, 12.0f, juce::Justification::centred);
        }

        // ステップ番号 (4つおきに強調)
        g.setColour((i % 4 == 0) ? WTColors::text : WTColors::textDim.withAlpha(0.5f));
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(juce::String(i + 1), x, btnY + 12.0f, stepW, 12.0f, juce::Justification::centred);
    }
}

void ArpPanel::mouseDown(const juce::MouseEvent& e)
{
    if (stepSeqBounds.contains(e.getPosition()))
    {
        const float relX = (float)(e.x - stepSeqBounds.getX());
        const int step = juce::jlimit(0, 15, (int)(relX / ((float)stepSeqBounds.getWidth() / 16.0f)));
        hoveredStep = step;

        const float relY = (float)(e.y - stepSeqBounds.getY());
        const float barH = (float)stepSeqBounds.getHeight() - 32.0f;

        if (e.mods.isRightButtonDown())
        {
            // 右クリック: Tie トグル
            bool curTie = dummyTieBtns[(size_t)step].getToggleState();
            dummyTieBtns[(size_t)step].setToggleState(!curTie, juce::sendNotification);
        }
        else if (relY > barH)
        {
            // 最下部クリック: Active (Rest/Note) トグル
            bool curAct = dummyActiveBtns[(size_t)step].getToggleState();
            dummyActiveBtns[(size_t)step].setToggleState(!curAct, juce::sendNotification);
        }
        else
        {
            // バー内ドラッグ: ベロシティ変更
            const float newVel = juce::jlimit(0.05f, 1.0f, 1.0f - (relY / barH));
            dummyVelSliders[(size_t)step].setValue(newVel, juce::sendNotification);
            dummyActiveBtns[(size_t)step].setToggleState(true, juce::sendNotification);
        }
        repaint();
    }
}

void ArpPanel::mouseDrag(const juce::MouseEvent& e)
{
    if (stepSeqBounds.contains(e.getPosition()))
    {
        const float relX = (float)(e.x - stepSeqBounds.getX());
        const int step = juce::jlimit(0, 15, (int)(relX / ((float)stepSeqBounds.getWidth() / 16.0f)));
        hoveredStep = step;

        const float relY = (float)(e.y - stepSeqBounds.getY());
        const float barH = (float)stepSeqBounds.getHeight() - 32.0f;

        if (relY <= barH && !e.mods.isRightButtonDown())
        {
            const float newVel = juce::jlimit(0.05f, 1.0f, 1.0f - (relY / barH));
            dummyVelSliders[(size_t)step].setValue(newVel, juce::sendNotification);
            dummyActiveBtns[(size_t)step].setToggleState(true, juce::sendNotification);
            repaint();
        }
    }
}
