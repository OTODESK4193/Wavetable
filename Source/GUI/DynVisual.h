// ==========================================
// File: DynVisual.h
// DYN タブ選択時に OUTPUT 欄へ重ねて表示するダイナミクス可視化 & 操作 GUI。
//   左半分 = OTT   : 3 バンド・インタラクティブ OTT Visualizer（Colors 同等マウス操作対応）
//   右半分 = SOOTHE: 16 バンド・スペクトル & 突出抑制量（Wavetable 従前のバーグラフ表示）
// ==========================================
#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>

#include "../PluginProcessor.h"
#include "../DSP/DynamicsEngine.h"
#include "ColorPalette.h"

class DynVisualComponent : public juce::Component,
                           private juce::Timer
{
public:
    explicit DynVisualComponent(WavetableAudioProcessor& p) : proc(p)
    {
        setInterceptsMouseClicks(true, true);

        auto& apvts = proc.getAPVTS();
        paramXLow  = apvts.getParameter("ott_xlo");
        paramXHigh = apvts.getParameter("ott_xhi");
        paramUp[0] = apvts.getParameter("ott_up_lo");
        paramUp[1] = apvts.getParameter("ott_up_mid");
        paramUp[2] = apvts.getParameter("ott_up_hi");
        paramDown[0] = apvts.getParameter("ott_dn_lo");
        paramDown[1] = apvts.getParameter("ott_dn_mid");
        paramDown[2] = apvts.getParameter("ott_dn_hi");
        paramGain[0] = apvts.getParameter("ott_g_lo");
        paramGain[1] = apvts.getParameter("ott_g_mid");
        paramGain[2] = apvts.getParameter("ott_g_hi");

        smoothedOttGain.fill(1.0f);
        smoothedOttEnv.fill(0.0f);
        smoothedSootheEnv.fill(0.0f);
        smoothedSootheGain.fill(1.0f);

        startTimerHz(30);
    }

    ~DynVisualComponent() override { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() < 60.0f || bounds.getHeight() < 40.0f) return;

        // 背景カード
        g.setColour(WTColors::panel.withAlpha(0.65f));
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(WTColors::panelLine.withAlpha(0.5f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

        // 左右2等分（中央に 8px の隙間）
        auto area = bounds.reduced(10.0f, 8.0f);
        const float halfW = (area.getWidth() - 8.0f) * 0.5f;
        auto leftArea  = area.removeFromLeft(halfW);
        area.removeFromLeft(8.0f);
        auto rightArea = area;

        // 区切り線
        g.setColour(WTColors::panelLine.withAlpha(0.7f));
        g.drawVerticalLine((int)(leftArea.getRight() + 4.0f), area.getY(), area.getBottom());

        drawOtt(g, leftArea);
        drawSoothe(g, rightArea);
    }

    // =========================================================================
    // マウス操作（Colors 同等の 3-Band インタラクティブ操作）
    // =========================================================================
    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        juce::Rectangle<int> ottPlot;
        int bandX[3], bandW[3];
        getOttLayout(ottPlot, bandX, bandW);

        int oldHoverBand = hoveredBand;
        int oldHoverBound = hoveredBoundary;

        hoveredBoundary = -1;
        hoveredBand = -1;

        if (ottPlot.contains(pos))
        {
            hoveredBoundary = getBoundaryAtPosition(pos, ottPlot, bandX, bandW);
            if (hoveredBoundary >= 0)
            {
                setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            }
            else
            {
                hoveredBand = getBandAtPosition(pos, ottPlot, bandX, bandW);
                setMouseCursor(juce::MouseCursor::NormalCursor);
            }
        }
        else
        {
            setMouseCursor(juce::MouseCursor::NormalCursor);
        }

        if (hoveredBand != oldHoverBand || hoveredBoundary != oldHoverBound)
            repaint();
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoveredBand != -1 || hoveredBoundary != -1)
        {
            hoveredBand = -1;
            hoveredBoundary = -1;
            setMouseCursor(juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        juce::Rectangle<int> ottPlot;
        int bandX[3], bandW[3];
        getOttLayout(ottPlot, bandX, bandW);

        if (!ottPlot.contains(pos)) return;

        draggedBoundary = getBoundaryAtPosition(pos, ottPlot, bandX, bandW);
        if (draggedBoundary >= 0)
        {
            if (draggedBoundary == 0 && paramXLow != nullptr)
                paramXLow->beginChangeGesture();
            else if (draggedBoundary == 1 && paramXHigh != nullptr)
                paramXHigh->beginChangeGesture();
            return;
        }

        draggedBand = getBandAtPosition(pos, ottPlot, bandX, bandW);
        if (draggedBand >= 0)
        {
            const bool isGainMod = e.mods.isShiftDown() || e.mods.isAltDown() || e.mods.isMiddleButtonDown();
            if (isGainMod)
            {
                dragTarget = TargetGain;
                if (paramGain[draggedBand] != nullptr)
                {
                    paramGain[draggedBand]->beginChangeGesture();
                    dragStartValue = paramGain[draggedBand]->getValue();
                }
            }
            else
            {
                const int cy = ottPlot.getCentreY();
                if (pos.y < cy)
                {
                    dragTarget = TargetUpward;
                    if (paramUp[draggedBand] != nullptr)
                    {
                        paramUp[draggedBand]->beginChangeGesture();
                        dragStartValue = paramUp[draggedBand]->getValue();
                    }
                }
                else
                {
                    dragTarget = TargetDownward;
                    if (paramDown[draggedBand] != nullptr)
                    {
                        paramDown[draggedBand]->beginChangeGesture();
                        dragStartValue = paramDown[draggedBand]->getValue();
                    }
                }
            }
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        juce::Rectangle<int> ottPlot;
        int bandX[3], bandW[3];
        getOttLayout(ottPlot, bandX, bandW);

        if (draggedBoundary >= 0)
        {
            applyBoundaryDrag(draggedBoundary, e.getPosition().x, ottPlot);
            repaint();
            return;
        }

        if (draggedBand >= 0)
        {
            const float deltaY = (float)e.getDistanceFromDragStartY();
            constexpr float sensitivity = 0.006f;

            if (dragTarget == TargetGain && paramGain[draggedBand] != nullptr)
            {
                // 上へドラッグでゲイン増加、下へドラッグで減少
                float newVal = juce::jlimit(0.0f, 1.0f, dragStartValue - deltaY * sensitivity);
                paramGain[draggedBand]->setValueNotifyingHost(newVal);
            }
            else if (dragTarget == TargetUpward && paramUp[draggedBand] != nullptr)
            {
                float newVal = juce::jlimit(0.0f, 1.0f, dragStartValue - deltaY * sensitivity);
                paramUp[draggedBand]->setValueNotifyingHost(newVal);
            }
            else if (dragTarget == TargetDownward && paramDown[draggedBand] != nullptr)
            {
                // 下へドラッグで圧縮強化、上へドラッグで緩和
                float newVal = juce::jlimit(0.0f, 1.0f, dragStartValue + deltaY * sensitivity);
                paramDown[draggedBand]->setValueNotifyingHost(newVal);
            }
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (draggedBoundary >= 0)
        {
            if (draggedBoundary == 0 && paramXLow != nullptr)
                paramXLow->endChangeGesture();
            else if (draggedBoundary == 1 && paramXHigh != nullptr)
                paramXHigh->endChangeGesture();
            draggedBoundary = -1;
        }

        if (draggedBand >= 0)
        {
            if (dragTarget == TargetGain && paramGain[draggedBand] != nullptr)
                paramGain[draggedBand]->endChangeGesture();
            else if (dragTarget == TargetUpward && paramUp[draggedBand] != nullptr)
                paramUp[draggedBand]->endChangeGesture();
            else if (dragTarget == TargetDownward && paramDown[draggedBand] != nullptr)
                paramDown[draggedBand]->endChangeGesture();
            draggedBand = -1;
        }
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        juce::Rectangle<int> ottPlot;
        int bandX[3], bandW[3];
        getOttLayout(ottPlot, bandX, bandW);

        int b = getBandAtPosition(e.getPosition(), ottPlot, bandX, bandW);
        if (b >= 0 && paramGain[b] != nullptr)
        {
            // Gain を 0dB (デフォルト値) にリセット
            paramGain[b]->beginChangeGesture();
            paramGain[b]->setValueNotifyingHost(paramGain[b]->getDefaultValue());
            paramGain[b]->endChangeGesture();
            repaint();
        }
    }

private:
    void timerCallback() override
    {
        const auto& ott = proc.getColorEngine().getOtt();
        const auto& soo = proc.getColorEngine().getSoothe();

        constexpr float a = 0.45f;
        for (int b = 0; b < 3; ++b)
        {
            smoothedOttGain[(size_t)b] += a * (ott.getVisGain(b) - smoothedOttGain[(size_t)b]);
            smoothedOttEnv[(size_t)b]  += a * (ott.getVisEnv(b)  - smoothedOttEnv[(size_t)b]);
        }
        for (int b = 0; b < SootheResonance::kNumBands; ++b)
        {
            smoothedSootheEnv[(size_t)b]  += a * (soo.getVisEnv(b)  - smoothedSootheEnv[(size_t)b]);
            smoothedSootheGain[(size_t)b] += a * (soo.getVisGain(b) - smoothedSootheGain[(size_t)b]);
        }
        sootheActive = soo.isActive();
        repaint();
    }

    static float levelToNorm(float lin) noexcept
    {
        const float db = juce::Decibels::gainToDecibels(juce::jmax(1.0e-5f, lin), -60.0f);
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    void drawTitle(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t, juce::Colour c)
    {
        g.setColour(c);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(t, (int)r.getX(), (int)r.getY(), (int)r.getWidth(), 14, juce::Justification::topLeft);
    }

    // --- 対数周波数変換 ---
    static float logFreqToNorm(float f) noexcept
    {
        constexpr float minLog = 1.30102999566f; // log10(20)
        constexpr float maxLog = 4.30102999566f; // log10(20000)
        const float clampF = juce::jlimit(20.0f, 20000.0f, f);
        return (std::log10(clampF) - minLog) / (maxLog - minLog);
    }

    static float normToLogFreq(float n) noexcept
    {
        constexpr float minLog = 1.30102999566f;
        constexpr float maxLog = 4.30102999566f;
        return std::pow(10.0f, minLog + juce::jlimit(0.0f, 1.0f, n) * (maxLog - minLog));
    }

    float getLoFreq() const noexcept
    {
        if (paramXLow == nullptr) return 140.0f;
        return paramXLow->convertFrom0to1(paramXLow->getValue());
    }

    float getHiFreq() const noexcept
    {
        if (paramXHigh == nullptr) return 3800.0f;
        return paramXHigh->convertFrom0to1(paramXHigh->getValue());
    }

    void getOttLayout(juce::Rectangle<int>& plotArea, int bandX[3], int bandW[3]) const
    {
        const auto bounds = getLocalBounds();
        const int halfW = (bounds.getWidth() - 20 - 8) / 2;
        plotArea = juce::Rectangle<int>(10, 10, halfW, bounds.getHeight() - 20)
                   .withTrimmedTop(18).withTrimmedBottom(14);

        const float normLo = logFreqToNorm(getLoFreq());
        const float normHi = logFreqToNorm(getHiFreq());

        constexpr int gap = 4;
        const int availW = plotArea.getWidth() - gap * 2;
        constexpr int minW = 36;

        bandW[0] = juce::jlimit(minW, availW - minW * 2, (int)(availW * normLo));
        bandW[1] = juce::jlimit(minW, availW - bandW[0] - minW, (int)(availW * (normHi - normLo)));
        bandW[2] = std::max(minW, availW - bandW[0] - bandW[1]);

        bandX[0] = plotArea.getX();
        bandX[1] = bandX[0] + bandW[0] + gap;
        bandX[2] = bandX[1] + bandW[1] + gap;
    }

    int getBandAtPosition(juce::Point<int> pos, const juce::Rectangle<int>& plotArea,
                          const int bandX[3], const int bandW[3]) const
    {
        if (pos.y < plotArea.getY() || pos.y > plotArea.getBottom()) return -1;
        for (int i = 0; i < 3; ++i)
        {
            if (pos.x >= bandX[i] && pos.x <= bandX[i] + bandW[i])
                return i;
        }
        return -1;
    }

    int getBoundaryAtPosition(juce::Point<int> pos, const juce::Rectangle<int>& plotArea,
                              const int bandX[3], const int bandW[3]) const
    {
        if (pos.y < plotArea.getY() || pos.y > plotArea.getBottom()) return -1;
        constexpr int grab = 6;
        const int b0 = bandX[0] + bandW[0] + 2;
        if (std::abs(pos.x - b0) <= grab) return 0;
        const int b1 = bandX[1] + bandW[1] + 2;
        if (std::abs(pos.x - b1) <= grab) return 1;
        return -1;
    }

    void applyBoundaryDrag(int boundary, int mouseX, const juce::Rectangle<int>& plotArea)
    {
        constexpr int gap = 4;
        const int availW = plotArea.getWidth() - gap * 2;
        float norm = juce::jlimit(0.01f, 0.99f, (float)(mouseX - plotArea.getX()) / (float)availW);
        float freq = normToLogFreq(norm);

        if (boundary == 0 && paramXLow != nullptr)
        {
            float maxF = getHiFreq() - 50.0f;
            freq = juce::jlimit(40.0f, maxF, freq);
            paramXLow->setValueNotifyingHost(paramXLow->convertTo0to1(freq));
        }
        else if (boundary == 1 && paramXHigh != nullptr)
        {
            float minF = getLoFreq() + 50.0f;
            freq = juce::jlimit(minF, 15000.0f, freq);
            paramXHigh->setValueNotifyingHost(paramXHigh->convertTo0to1(freq));
        }
    }

    static juce::String freqToString(float f)
    {
        if (f >= 1000.0f)
            return juce::String(f / 1000.0f, 1) + "k";
        return juce::String((int)f) + "Hz";
    }

    // -------------------------------------------------------------------------
    // OTT: 3 バンド・インタラクティブ描画
    // -------------------------------------------------------------------------
    void drawOtt(juce::Graphics& g, juce::Rectangle<float> r)
    {
        drawTitle(g, r, "OTT   /   3-BAND INTERACTIVE", WTColors::accentFx);

        juce::Rectangle<int> plotArea;
        int bandX[3], bandW[3];
        getOttLayout(plotArea, bandX, bandW);

        const float cy = (float)plotArea.getCentreY();
        static const char* names[3] = { "LOW", "MID", "HIGH" };

        for (int b = 0; b < 3; ++b)
        {
            auto slot = juce::Rectangle<float>((float)bandX[b], (float)plotArea.getY(),
                                               (float)bandW[b], (float)plotArea.getHeight());

            const bool isHovered = (hoveredBand == b && draggedBoundary < 0);
            const bool isDragged = (draggedBand == b);

            // バンド枠背景
            g.setColour(WTColors::panel.withAlpha(isHovered || isDragged ? 0.85f : 0.45f));
            g.fillRoundedRectangle(slot, 4.0f);

            // 1) 入力レベル（背景メーター）
            const float lvl = levelToNorm(smoothedOttEnv[(size_t)b]);
            const float lh = slot.getHeight() * lvl;
            g.setColour(WTColors::text.withAlpha(0.08f));
            g.fillRoundedRectangle(slot.getX(), slot.getBottom() - lh, slot.getWidth(), lh, 4.0f);

            // 中央基準線 (0 dB)
            g.setColour(WTColors::grid.withAlpha(0.35f));
            g.drawHorizontalLine((int)cy, slot.getX(), slot.getRight());

            // 2) ゲイン変化: 1.0 より上 = 引き上げ / 下 = 引き下げ
            const float gain = juce::jlimit(0.05f, 8.0f, smoothedOttGain[(size_t)b]);
            const float gDb = juce::Decibels::gainToDecibels(gain);
            const float gNorm = juce::jlimit(-1.0f, 1.0f, gDb / 18.0f);
            const float barH = std::abs(gNorm) * (slot.getHeight() * 0.5f - 2.0f);

            const bool boosting = (gNorm >= 0.0f);
            const auto col = boosting ? WTColors::mint : WTColors::pink;

            if (barH > 0.5f)
            {
                const float top = boosting ? (cy - barH) : cy;
                g.setColour(col.withAlpha(0.30f));
                g.fillRoundedRectangle(slot.getX() + 2.0f, top, slot.getWidth() - 4.0f, barH, 2.0f);
                g.setColour(col);
                g.fillRoundedRectangle(slot.getX() + 2.0f, boosting ? top : (cy + barH - 2.0f),
                                       slot.getWidth() - 4.0f, 2.0f, 1.0f);
            }

            // バンド境界枠線
            g.setColour(isDragged ? WTColors::accentFx : (isHovered ? WTColors::accentFx.withAlpha(0.6f) : WTColors::panelLine.withAlpha(0.4f)));
            g.drawRoundedRectangle(slot.reduced(0.5f), 4.0f, isDragged ? 1.5f : 1.0f);

            // 3) ラベルと dB 値
            g.setColour(WTColors::textDim);
            g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
            g.drawText(names[b], (int)slot.getX(), (int)plotArea.getBottom() + 1,
                       (int)slot.getWidth(), 12, juce::Justification::centred);

            g.setColour(col.withAlpha(0.95f));
            g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
            g.drawText((gDb >= 0.0f ? "+" : "") + juce::String(gDb, 1) + "dB",
                       (int)slot.getX(), (int)plotArea.getY() + 2,
                       (int)slot.getWidth(), 12, juce::Justification::centred);
        }

        // クロスオーバー境界ハンドル表示
        for (int bound = 0; bound < 2; ++bound)
        {
            const float bx = (float)(bandX[bound] + bandW[bound] + 2);
            const bool isBndHover = (hoveredBoundary == bound);
            const bool isBndDrag  = (draggedBoundary == bound);

            g.setColour(isBndDrag ? WTColors::accentFx : (isBndHover ? WTColors::mint : WTColors::accentFx.withAlpha(0.5f)));
            g.drawVerticalLine((int)bx, (float)plotArea.getY() + 4.0f, (float)plotArea.getBottom() - 4.0f);

            // ダイヤ型ハンドル
            juce::Path p;
            p.addTriangle(bx - 3.0f, cy, bx, cy - 4.0f, bx + 3.0f, cy);
            p.addTriangle(bx - 3.0f, cy, bx, cy + 4.0f, bx + 3.0f, cy);
            g.fillPath(p);
        }

        // クロスオーバー周波数テキスト
        g.setColour(WTColors::textDim.withAlpha(0.7f));
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(freqToString(getLoFreq()) + "  /  " + freqToString(getHiFreq()),
                   (int)r.getX(), (int)r.getBottom() - 13, (int)r.getWidth(), 12,
                   juce::Justification::centredRight);
    }

    // -------------------------------------------------------------------------
    // SOOTHE: 16 バンド・スペクトル & 突出抑制量（Wavetable 従前のバーグラフ表示）
    // -------------------------------------------------------------------------
    void drawSoothe(juce::Graphics& g, juce::Rectangle<float> r)
    {
        drawTitle(g, r, "SOOTHE   /   16-BAND", WTColors::accentColor);

        auto plot = r.withTrimmedTop(18.0f).withTrimmedBottom(14.0f);

        if (!sootheActive)
        {
            g.setColour(WTColors::textDim.withAlpha(0.45f));
            g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
            g.drawText("BYPASSED  (DEPTH 0)", plot, juce::Justification::centred);
            return;
        }

        constexpr int N = SootheResonance::kNumBands;
        const float slotW = plot.getWidth() / (float)N;

        // 平均線（この高さより突出したバンドが抑制される）
        float mean = 0.0f;
        for (int b = 0; b < N; ++b) mean += smoothedSootheEnv[(size_t)b];
        mean /= (float)N;
        const float meanY = plot.getBottom() - plot.getHeight() * levelToNorm(mean);

        for (int b = 0; b < N; ++b)
        {
            auto slot = plot.withX(plot.getX() + slotW * (float)b).withWidth(slotW).reduced(1.5f, 0.0f);

            const float lvl = levelToNorm(smoothedSootheEnv[(size_t)b]);
            const float h = plot.getHeight() * lvl;
            const float top = plot.getBottom() - h;

            // バンドのレベル
            const auto base = WTColors::waveformGradient((float)b / (float)(N - 1));
            g.setColour(base.withAlpha(0.55f));
            g.fillRoundedRectangle(slot.getX(), top, slot.getWidth(), h, 2.0f);

            // 抑制量（gain < 1 のぶんを赤/ピンク系で上乗せ）
            const float cut = 1.0f - juce::jlimit(0.0f, 1.0f, smoothedSootheGain[(size_t)b]);
            if (cut > 0.01f)
            {
                const float ch = h * cut;
                g.setColour(WTColors::pink.withAlpha(0.85f));
                g.fillRoundedRectangle(slot.getX(), top, slot.getWidth(), juce::jmax(2.0f, ch), 2.0f);
            }
        }

        // 平均線
        g.setColour(WTColors::text.withAlpha(0.35f));
        g.drawHorizontalLine((int)meanY, plot.getX(), plot.getRight());
        g.setFont(juce::Font(juce::FontOptions(8.5f)));
        g.setColour(WTColors::textDim.withAlpha(0.75f));
        g.drawText("avg", (int)plot.getX() + 2, (int)meanY - 10, 30, 10, juce::Justification::left);

        // 周波数の目安
        const auto& soo = proc.getColorEngine().getSoothe();
        g.setColour(WTColors::textDim.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(juce::String((int)soo.getBandCentre(0)) + " Hz",
                   (int)plot.getX(), (int)plot.getBottom() + 1, 60, 12, juce::Justification::left);
        g.drawText(juce::String(juce::roundToInt(soo.getBandCentre(N - 1) / 100.0f) / 10.0f, 1) + " kHz",
                   (int)plot.getRight() - 60, (int)plot.getBottom() + 1, 60, 12, juce::Justification::right);
    }

    WavetableAudioProcessor& proc;

    // OTT パラメータポインタ
    juce::RangedAudioParameter* paramXLow  = nullptr;
    juce::RangedAudioParameter* paramXHigh = nullptr;
    juce::RangedAudioParameter* paramUp[3]   = { nullptr, nullptr, nullptr };
    juce::RangedAudioParameter* paramDown[3] = { nullptr, nullptr, nullptr };
    juce::RangedAudioParameter* paramGain[3] = { nullptr, nullptr, nullptr };

    // インタラクティブ操作状態
    int hoveredBand = -1;
    int draggedBand = -1;
    int hoveredBoundary = -1;
    int draggedBoundary = -1;

    enum DragTarget { TargetGain, TargetUpward, TargetDownward } dragTarget = TargetGain;
    float dragStartValue = 0.0f;

    std::array<float, 3> smoothedOttGain {}, smoothedOttEnv {};
    std::array<float, SootheResonance::kNumBands> smoothedSootheEnv {}, smoothedSootheGain {};
    bool sootheActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DynVisualComponent)
};
