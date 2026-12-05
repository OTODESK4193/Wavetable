// ==============================================================================
// Source/PluginEditor.cpp
// ==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Logic/FactoryPresets.h"
#include "Logic/SoundGenerator.h"

namespace
{
    constexpr int kScopeY  = 70;
    constexpr int kScopeH  = 236;
    constexpr int kTabY    = 316;
    constexpr int kTabH    = 26;
    constexpr int kTabW    = 96;
    constexpr int kTabStep = 100;
    constexpr int kPanelY  = 350;

    // ★ Ver2.2c: 実際の信号順に合わせた並び (新設 ARP タブ追加)
    const char* kTabNames[] = { "MAIN", "FILTER", "LFO", "MSEG", "ENV", "MATRIX", "COLOR", "DYN", "FX", "ARP", "CONFIG" };

    juce::Colour tabAccent(int i)
    {
        switch (i)
        {
            case 0: return WTColors::accentOsc;
            case 1: return WTColors::accentFilter;
            case 2: return WTColors::accentMod;
            case 3: return WTColors::accentMod;
            case 4: return WTColors::accentEnv;
            case 5: return WTColors::accentMod;
            case 6: return WTColors::accentColor;
            case 7: return WTColors::accentFx;
            case 8: return WTColors::accentFx;
            case 9: return WTColors::accentOsc; // ★ ARP
            default: return WTColors::accentMaster;
        }
    }
}

// ==============================================================================
WavetableAudioProcessorEditor::WavetableAudioProcessorEditor(WavetableAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p),
      scope(p.getOutputScopePtr()),
      filterCurve(p),
      dynVisual(p),
      mainPanel(p.getAPVTS()),
      filterPanel(p.getAPVTS()),
      lfoPanel(p.getAPVTS()),
      msegPanel(p, p.getAPVTS()),
      envPanel(p.getAPVTS()),
      matrixPanel(p.getAPVTS()),
      fxPanel(p.getAPVTS()),
      arpPanel(p.getAPVTS()), // ★新設 ARP パネル
      colorPanel(p),
      dynPanel(p, p.getAPVTS()),
      configPanel(p.getAPVTS()),
      browser(p.getAPVTS()),
      presetBrowser(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                        .getChildFile("WavetablePresets"))
{
    // Content Component の設定 (SPECTRA8 準拠: アスペクト比固定スケーリング 75%〜200%)
    addAndMakeVisible(content);
    content.onPaint = [this](juce::Graphics& g) { paintContent(g); };
    content.onLayout = [this] { layoutContent(); };

    constrainer.setFixedAspectRatio((double)kBaseW / (double)kBaseH);
    constrainer.setSizeLimits(
        static_cast<int>(kBaseW * 0.75), static_cast<int>(kBaseH * 0.75),
        static_cast<int>(kBaseW * 2.00), static_cast<int>(kBaseH * 2.00));
    setConstrainer(&constrainer);
    setResizable(true, true);

    const int savedW = audioProcessor.getSavedEditorWidth();
    const int savedH = audioProcessor.getSavedEditorHeight();
    setSize(juce::jlimit(static_cast<int>(kBaseW * 0.75), static_cast<int>(kBaseW * 2.00), savedW),
            juce::jlimit(static_cast<int>(kBaseH * 0.75), static_cast<int>(kBaseH * 2.00), savedH));

    // --- カラーテーマの初期反映（LookAndFeel を貼る前に確定させる） ---
    lastThemeIndex = (int)audioProcessor.getAPVTS().getRawParameterValue("colorTheme")->load();
    WTColors::setTheme(lastThemeIndex);
    lnf.refreshColours();
    setLookAndFeel(&lnf);

    // --- ヘッダーボタン ---
    logoBtn.onClick = [this] { openGuide(); };
    content.addAndMakeVisible(logoBtn);

    for (juce::TextButton* b : { static_cast<juce::TextButton*>(&generateBtn), &presetBrowseBtn, &prevPresetBtn, &nextPresetBtn, &panicBtn, &wtBrowseBtn, &prevWaveBtn, &nextWaveBtn, &rndWaveBtn })
    {
        b->setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        b->setColour(juce::TextButton::textColourOffId, WTColors::text);
        content.addAndMakeVisible(*b);
    }

    generateBtn.setColour(juce::TextButton::buttonColourId, WTColors::accentOsc.withAlpha(0.20f));
    generateBtn.setColour(juce::TextButton::textColourOffId, WTColors::accentOsc.brighter(0.3f));
    generateBtn.setTooltip("Left-click: Generate random sound / Right-click: Filter categories (Bass, Plucks, etc.)");
    generateBtn.onClick = [this]
    {
        juce::String name = SoundGenerator::generate(audioProcessor, audioProcessor.generateCategoryMask);
        presetNameLabel.setText(name, juce::dontSendNotification);
        content.repaint();
    };
    generateBtn.onRightClick = [this](const juce::MouseEvent&)
    {
        struct GenerateTargetsPanel : public juce::Component
        {
            WavetableAudioProcessor& proc;
            std::function<void()> onGenerateNow;
            std::array<juce::ToggleButton, 7> toggles;
            juce::TextButton allOnBtn  { "All On" };
            juce::TextButton allOffBtn { "All Off" };
            juce::TextButton genNowBtn { "GENERATE" };
            juce::TextButton closeBtn  { "Close" };

            GenerateTargetsPanel(WavetableAudioProcessor& p, std::function<void()> genCb)
                : proc(p), onGenerateNow(std::move(genCb))
            {
                const char* catNames[] = { "Bass", "Brass", "Leads", "Mallets", "Organ", "Pads", "Plucks" };
                for (int i = 0; i < 7; ++i)
                {
                    toggles[i].setButtonText(catNames[i]);
                    toggles[i].setToggleState((proc.generateCategoryMask & (1 << i)) != 0, juce::dontSendNotification);
                    toggles[i].setColour(juce::ToggleButton::textColourId, WTColors::text);
                    toggles[i].setColour(juce::ToggleButton::tickColourId, WTColors::accentOsc.brighter(0.3f));
                    toggles[i].setColour(juce::ToggleButton::tickDisabledColourId, WTColors::panelLine);
                    toggles[i].onClick = [this, i]
                    {
                        if (toggles[i].getToggleState())
                            proc.generateCategoryMask |= (1 << i);
                        else
                            proc.generateCategoryMask &= ~(1 << i);
                    };
                    addAndMakeVisible(toggles[i]);
                }

                auto styleBtn = [](juce::TextButton& b, juce::Colour bg, juce::Colour fg)
                {
                    b.setColour(juce::TextButton::buttonColourId, bg);
                    b.setColour(juce::TextButton::textColourOffId, fg);
                };
                styleBtn(allOnBtn,  WTColors::knobTrack, WTColors::text);
                styleBtn(allOffBtn, WTColors::knobTrack, WTColors::textDim);
                styleBtn(genNowBtn, WTColors::accentOsc.withAlpha(WTColors::isLight ? 0.26f : 0.28f),
                         WTColors::isLight ? WTColors::accentOsc.darker(0.25f) : WTColors::accentOsc.brighter(0.35f));
                styleBtn(closeBtn,  WTColors::knobTrack, WTColors::text);

                allOnBtn.onClick = [this]
                {
                    proc.generateCategoryMask = 0x7F;
                    for (int i = 0; i < 7; ++i)
                        toggles[i].setToggleState(true, juce::dontSendNotification);
                };
                allOffBtn.onClick = [this]
                {
                    proc.generateCategoryMask = 0;
                    for (int i = 0; i < 7; ++i)
                        toggles[i].setToggleState(false, juce::dontSendNotification);
                };
                genNowBtn.onClick = [this]
                {
                    if (onGenerateNow) onGenerateNow();
                };
                closeBtn.onClick = [this]
                {
                    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                        box->dismiss();
                };

                addAndMakeVisible(allOnBtn);
                addAndMakeVisible(allOffBtn);
                addAndMakeVisible(genNowBtn);
                addAndMakeVisible(closeBtn);

                setSize(224, 300);
            }

            void paint(juce::Graphics& g) override
            {
                g.fillAll(WTColors::panel);
                g.setColour(WTColors::isLight ? WTColors::accentOsc.darker(0.2f) : WTColors::accentOsc.brighter(0.3f));
                g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
                g.drawText("GENERATE TARGETS", 12, 8, getWidth() - 24, 20, juce::Justification::centredLeft);

                g.setColour(WTColors::panelLine);
                g.drawHorizontalLine(31, 10.0f, static_cast<float>(getWidth() - 10));
                g.drawHorizontalLine(224, 10.0f, static_cast<float>(getWidth() - 10));
            }

            void resized() override
            {
                int y = 38;
                for (int i = 0; i < 7; ++i)
                {
                    toggles[i].setBounds(14, y, getWidth() - 28, 24);
                    y += 26;
                }

                int btnW = (getWidth() - 32) / 2;
                allOnBtn .setBounds(12, 232, btnW, 24);
                allOffBtn.setBounds(20 + btnW, 232, btnW, 24);

                genNowBtn.setBounds(12, 264, btnW, 26);
                closeBtn .setBounds(20 + btnW, 264, btnW, 26);
            }
        };

        auto panel = std::make_unique<GenerateTargetsPanel>(audioProcessor, [this]
        {
            juce::String name = SoundGenerator::generate(audioProcessor, audioProcessor.generateCategoryMask);
            presetNameLabel.setText(name, juce::dontSendNotification);
            content.repaint();
        });

        juce::CallOutBox::launchAsynchronously(std::move(panel), generateBtn.getBounds(), &content);
    };

    panicBtn.setColour(juce::TextButton::buttonColourId, WTColors::rose.withAlpha(0.22f));
    panicBtn.setColour(juce::TextButton::textColourOffId, WTColors::rose.brighter(0.35f));
    panicBtn.setTooltip("Audio Panic: Immediately stop all voices, arpeggiator, and clear all FX/filter tails");
    panicBtn.onClick = [this]
    {
        audioProcessor.requestPanic();
    };

    presetNameLabel.setFont(juce::Font(juce::FontOptions(13.5f, juce::Font::bold)));
    presetNameLabel.setColour(juce::Label::backgroundColourId, WTColors::knobTrack.darker(0.2f));
    presetNameLabel.setColour(juce::Label::textColourId, WTColors::peach);
    presetNameLabel.setColour(juce::Label::outlineColourId, WTColors::panelLine);
    presetNameLabel.setJustificationType(juce::Justification::centred);
    presetNameLabel.setText(audioProcessor.lastSelectedPresetName.isEmpty()
                                ? "Init" : audioProcessor.lastSelectedPresetName,
                            juce::dontSendNotification);
    content.addAndMakeVisible(presetNameLabel);

    presetBrowseBtn.setButtonText("PRESET");
    presetBrowseBtn.onClick = [this] { togglePresetBrowser(); };
    prevPresetBtn.onClick   = [this] { presetBrowser.selectPrev(); };
    nextPresetBtn.onClick   = [this] { presetBrowser.selectNext(); };

    wtBrowseBtn.onClick     = [this] { toggleWavetableBrowser(); };
    prevWaveBtn.onClick     = [this] { browser.selectPrev(); };
    nextWaveBtn.onClick     = [this] { browser.selectNext(); };
    rndWaveBtn.onClick      = [this] { browser.selectRandom(); };

    content.addAndMakeVisible(scope);
    content.addChildComponent(filterCurve); // ★Ver2.0 (FILTER タブでのみ表示)
    content.addChildComponent(dynVisual);   // ★Ver2.0 (DYN タブでのみ表示)

    // --- タブ ---
    for (int i = 0; i < kNumTabs; ++i)
    {
        auto& b = tabButtons[(size_t)i];
        b.setButtonText(kTabNames[i]);
        b.onClick = [this, i] { setActiveTab((Tab)i); };
        content.addAndMakeVisible(b);
    }

    content.addAndMakeVisible(mainPanel);
    for (auto* c : std::initializer_list<juce::Component*>{
             &filterPanel, &lfoPanel, &msegPanel, &envPanel,
             &matrixPanel, &fxPanel, &arpPanel, &colorPanel, &dynPanel, &configPanel })
        content.addChildComponent(*c);

    // ノブ右クリックメニュー用のタブ ID・マトリクス定数の整合をコンパイル時検証
    static_assert((int)Tab::Main   == WTUI::TabId::kMain);
    static_assert((int)Tab::Filter == WTUI::TabId::kFilter);
    static_assert((int)Tab::Lfo    == WTUI::TabId::kLfo);
    static_assert((int)Tab::Mseg   == WTUI::TabId::kMseg);
    static_assert((int)Tab::Env    == WTUI::TabId::kEnv);
    static_assert((int)Tab::Matrix == WTUI::TabId::kMatrix);
    static_assert((int)Tab::Color  == WTUI::TabId::kColor);
    static_assert((int)Tab::Dyn    == WTUI::TabId::kDyn);
    static_assert((int)Tab::Fx     == WTUI::TabId::kFx);
    static_assert((int)Tab::Arp    == WTUI::TabId::kArp);
    static_assert((int)Tab::Config == WTUI::TabId::kConfig);
    static_assert(WTUI::kMatrixSlotsCount   == WavetableAudioProcessor::kNumMatrixSlots);
    static_assert(WTUI::kMatrixSourcesCount == BassSynthVoice::kNumSources);
    static_assert(WTUI::kMatrixDestsCount   == BassSynthVoice::kNumDests);

    // 全パネルのノブ右クリックメニューからタブ切替（MATRIX / LFO / MSEG / ENV / CONFIG）を接続
    for (auto* panel : std::initializer_list<WTPanel*>{
             &mainPanel, &filterPanel, &lfoPanel, &msegPanel, &envPanel,
             &matrixPanel, &fxPanel, &arpPanel, &colorPanel, &dynPanel, &configPanel })
    {
        panel->onNavigateTab = [this](int tabId)
        {
            if (tabId >= 0 && tabId < kNumTabs)
                setActiveTab((Tab)tabId);
        };
    }

    arpPanel.setStepGetter([this] { return audioProcessor.getArpCurrentStep(); });
    arpPanel.setEuclidStepGetter([this] { return audioProcessor.getArpCurrentEuclidStep(); });

    // スケーリング切り替えコールバック (Config パネルから呼出)
    configPanel.onScaleRequested = [this](float scale)
    {
        const int newW = juce::roundToInt((float)kBaseW * scale);
        const int newH = juce::roundToInt((float)kBaseH * scale);
        setSize(newW, newH);
    };

    setActiveTab(Tab::Main);

    // --- ウェーブテーブル・ブラウザ ---
    content.addChildComponent(browser);
    browser.setVisible(false);
    browser.onCloseRequested = [this]
    {
        browser.deactivateFormulaPreview();
        browser.setVisible(false);
        wtBrowseBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
    };
    browser.loadUserFolders(audioProcessor.getUserFolders());
    browser.setFavorites(audioProcessor.getFavorites());
    browser.onUserFoldersChanged   = [this](const juce::StringArray& f) { audioProcessor.setUserFolders(f); };
    browser.onFavoritesChanged     = [this](const juce::StringArray& f) { audioProcessor.setFavorites(f); };
    browser.onCustomFileSelected   = [this](const juce::File& f) { audioProcessor.loadCustomWavetable(f); };
    browser.onFactoryIndexSelected = [this](int idx)             { audioProcessor.loadFactoryWavetable(idx); };
    browser.onPreviewModeToggled   = [this](bool active, const juce::File& f)
    {
        audioProcessor.setFormulaPreview(active, f);
        // ★ 追加: Preview Mode 中はメインの SOURCE 波形表示をグレーアウト＋フリーズし、
        //   「今鳴っている音（プレビュー）」と「表示（メイン波形）」の食い違いを分かりやすくする。
        scope.setSourceActive(!active);
    };

    // --- プリセット・ブラウザ ---
    content.addChildComponent(presetBrowser);
    presetBrowser.setVisible(false);

    juce::Array<PresetBrowser::FactoryItem> factoryItems;
    auto factoryList = FactoryPresets::getPresets();
    for (int i = 0; i < factoryList.size(); ++i)
    {
        PresetBrowser::FactoryItem item;
        item.name     = factoryList[i].name;
        item.category = factoryList[i].category;
        item.index    = i;
        factoryItems.add(item);
    }
    presetBrowser.setFactoryPresets(factoryItems);

    presetBrowser.onClose = [this] { presetBrowser.setVisible(false); };

    presetBrowser.onInit = [this]
    {
        for (auto* prm : audioProcessor.getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(prm))
                withId->setValueNotifyingHost(withId->getDefaultValue());

        audioProcessor.loadFactoryWavetable(0);
        audioProcessor.lastSelectedPresetName = "Init";
        presetNameLabel.setText("Init", juce::dontSendNotification);
        presetBrowser.setCurrentFile(juce::File());
        audioProcessor.presetLoadedFlag.store(true);
    };

    presetBrowser.onLoad = [this](const juce::File& file)
    {
        juce::MemoryBlock mb;
        if (file.loadFileAsData(mb))
        {
            audioProcessor.setStateInformation(mb.getData(), (int)mb.getSize());
            audioProcessor.lastSelectedPresetName = file.getFileNameWithoutExtension();
            presetNameLabel.setText(audioProcessor.lastSelectedPresetName, juce::dontSendNotification);
            presetBrowser.setCurrentFile(file);
            audioProcessor.presetLoadedFlag.store(true);
        }
    };

    presetBrowser.onLoadFactory = [this](int idx)
    {
        auto list = FactoryPresets::getPresets();
        if (idx >= 0 && idx < list.size())
        {
            auto& item = list.getReference(idx);
            audioProcessor.setStateInformation(item.xmlText, (int)std::strlen(item.xmlText));
            audioProcessor.lastSelectedPresetName = item.name;
            presetNameLabel.setText(item.name, juce::dontSendNotification);
            presetBrowser.setCurrentFactory(idx);
            audioProcessor.presetLoadedFlag.store(true);
        }
    };

    presetBrowser.onSave = [this](const juce::String& name, const juce::String& subCat)
    {
        auto dir = presetDirectory();
        if (!dir.exists()) dir.createDirectory();

        juce::File targetDir = dir;
        if (subCat.isNotEmpty() && subCat != "Uncategorized")
            targetDir = dir.getChildFile(subCat);
        if (!targetDir.exists()) targetDir.createDirectory();

        juce::File targetFile = targetDir.getChildFile(name + ".xml");

        juce::MemoryBlock mb;
        audioProcessor.getStateInformation(mb);
        targetFile.replaceWithData(mb.getData(), mb.getSize());

        audioProcessor.lastSelectedPresetName = name;
        presetNameLabel.setText(name, juce::dontSendNotification);
        presetBrowser.setCurrentFile(targetFile);
    };

    // --- テーマ変更バナー ---
    themeBanner.setText("Color theme changed - reopen the plugin window for full effect",
                        juce::dontSendNotification);
    themeBanner.setJustificationType(juce::Justification::centred);
    themeBanner.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    themeBanner.setColour(juce::Label::backgroundColourId, juce::Colours::black.withAlpha(0.78f));
    themeBanner.setColour(juce::Label::textColourId, juce::Colours::white);
    themeBanner.setColour(juce::Label::outlineColourId, WTColors::mint.withAlpha(0.9f));
    themeBanner.setInterceptsMouseClicks(false, false);
    content.addChildComponent(themeBanner);

    // 各パネルはメンバ初期化時（テーマ確定前）に構築されているため、ここで色を貼り直す
    applyTheme(lastThemeIndex, false);

    // ★ Ver2.5 (G3): MATRIX のパラメータポインタを 1 度だけ引いておく
    //   （従来は 60Hz のタイマー内で毎回 juce::String を組み立てて検索していた）
    {
        auto& ap = audioProcessor.getAPVTS();
        for (int i = 0; i < WavetableAudioProcessor::kNumMatrixSlots; ++i) {
            const juce::String si = juce::String(i);
            matrixPtrs[(size_t)i].src  = ap.getRawParameterValue("matrix_src_"  + si);
            matrixPtrs[(size_t)i].dest = ap.getRawParameterValue("matrix_dest_" + si);
            matrixPtrs[(size_t)i].amt  = ap.getRawParameterValue("matrix_amt_"  + si);
            matrixPtrs[(size_t)i].bip  = ap.getRawParameterValue("matrix_bip_"  + si);
        }
    }

    startTimerHz(60);
}

WavetableAudioProcessorEditor::~WavetableAudioProcessorEditor()
{
    browser.deactivateFormulaPreview();
    juce::PopupMenu::dismissAllActiveMenus();
    stopTimer();
    mainPanel.clearAttachments();
    filterPanel.clearAttachments();
    lfoPanel.clearAttachments();
    msegPanel.clearAttachments();
    envPanel.clearAttachments();
    matrixPanel.clearAttachments();
    fxPanel.clearAttachments();
    colorPanel.clearAttachments();
    dynPanel.clearAttachments();
    configPanel.clearAttachments();
    setLookAndFeel(nullptr);
}

// ==============================================================================
juce::File WavetableAudioProcessorEditor::presetDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
               .getChildFile("WavetablePresets");
}

juce::String WavetableAudioProcessorEditor::currentWavetableName() const
{
    if (audioProcessor.isCustomWavetableLoaded())
    {
        const juce::String customPath = audioProcessor.getCustomWavetablePath();
        if (customPath.startsWith("embedded://"))
            return juce::File::createLegalFileName(customPath.substring(11)).upToLastOccurrenceOf(".wav", false, true).replaceCharacter('_', ' ');
        const juce::File f(customPath);
        const juce::String fn = f.getFileNameWithoutExtension();
        if (fn.startsWith("bs_formula_temp_") || fn.startsWith("FormulaWavetable"))
            return "Formula Wave";
        if (fn.isNotEmpty()) return fn;
        return "Custom";
    }

    static const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build",
                                  "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade",
                                  "Metallic Sweep", "Noise Fade", "Drawbar Organ", "Brass Horns",
                                  "Metallic Mallet", "Electric Piano" };
    const int idx = audioProcessor.getFactoryIndex();
    if (idx >= 0 && idx < 14) return names[idx];
    return "-";
}

void WavetableAudioProcessorEditor::toggleWavetableBrowser()
{
    const bool show = !browser.isVisible();
    if (show)
    {
        presetBrowser.setVisible(false);
        browser.toFront(true);
    }
    else
    {
        browser.deactivateFormulaPreview();
    }
    browser.setVisible(show);
    wtBrowseBtn.setColour(juce::TextButton::textColourOffId, show ? WTColors::mint : WTColors::text);
}

void WavetableAudioProcessorEditor::togglePresetBrowser()
{
    const bool show = !presetBrowser.isVisible();
    if (show)
    {
        browser.deactivateFormulaPreview();
        browser.setVisible(false);
        wtBrowseBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
        presetBrowser.toFront(true);

        const juce::File currentFile = presetDirectory()
                                           .getChildFile(audioProcessor.lastSelectedPresetName + ".xml");
        if (currentFile.existsAsFile())
        {
            presetBrowser.setCurrentFile(currentFile);
        }
        else
        {
            auto list = FactoryPresets::getPresets();
            bool isFactory = false;
            for (int i = 0; i < list.size(); ++i)
            {
                if (list[i].name == audioProcessor.lastSelectedPresetName)
                {
                    presetBrowser.setCurrentFactory(i);
                    isFactory = true;
                    break;
                }
            }
            if (!isFactory) presetBrowser.setCurrentFile(juce::File());
        }
    }
    presetBrowser.setVisible(show);
}

void WavetableAudioProcessorEditor::openGuide()
{
    // ★ V1.1.5: ホストやマウスドライバからの連続クリック・二重発火を完全に防止（500ms ガード）
    static juce::int64 lastOpenMs = 0;
    const juce::int64 nowMs = juce::Time::currentTimeMillis();
    if (nowMs - lastOpenMs < 500)
        return;
    lastOpenMs = nowMs;

    // 1. 公式オンラインガイドURL（インターネット経由で誰でも・どのPCからでも閲覧可能）
    const juce::URL onlineUrl("https://otodesk4193.github.io/Wavetable/guide.html");

    // 2. ローカルファイルの探索（オフライン環境や開発環境用）
    juce::File guideFile("D:\\VST_Project\\Wavetable\\guide.html");
    if (!guideFile.existsAsFile())
    {
        auto exeFile = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
        if (exeFile.getSiblingFile("guide.html").existsAsFile())
            guideFile = exeFile.getSiblingFile("guide.html");
        else if (exeFile.getParentDirectory().getSiblingFile("guide.html").existsAsFile())
            guideFile = exeFile.getParentDirectory().getSiblingFile("guide.html");
        else if (exeFile.getParentDirectory().getParentDirectory().getChildFile("guide.html").existsAsFile())
            guideFile = exeFile.getParentDirectory().getParentDirectory().getChildFile("guide.html");
        else
        {
            auto docFile = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                               .getChildFile("WavetablePresets")
                               .getChildFile("guide.html");
            if (docFile.existsAsFile())
                guideFile = docFile;
        }
    }

    // ローカルファイルが存在すれば、Windows既定のブラウザで直接起動（最速・オフライン動作）
    // 存在しない場合（他のユーザーのPC等）は、オンライン公式ガイドサイトへジャンプ
    if (guideFile.existsAsFile())
    {
        if (!guideFile.startAsProcess())
            onlineUrl.launchInDefaultBrowser();
    }
    else
    {
        onlineUrl.launchInDefaultBrowser();
    }
}

// ==============================================================================
void WavetableAudioProcessorEditor::styleTabButton(juce::TextButton& b, bool active)
{
    b.setColour(juce::TextButton::buttonColourId,
                active ? WTColors::panel : juce::Colours::transparentBlack);
    b.setColour(juce::TextButton::textColourOffId,
                active ? WTColors::text : WTColors::textDim);
}

void WavetableAudioProcessorEditor::setActiveTab(Tab t)
{
    activeTab = t;

    if (browser.isVisible())
    {
        browser.deactivateFormulaPreview();
        browser.setVisible(false);
        wtBrowseBtn.setColour(juce::TextButton::textColourOffId, WTColors::text);
    }
    if (presetBrowser.isVisible())
        presetBrowser.setVisible(false);

    mainPanel  .setVisible(t == Tab::Main);
    filterPanel.setVisible(t == Tab::Filter);
    lfoPanel   .setVisible(t == Tab::Lfo);
    msegPanel  .setVisible(t == Tab::Mseg);
    envPanel   .setVisible(t == Tab::Env);
    matrixPanel.setVisible(t == Tab::Matrix);
    fxPanel    .setVisible(t == Tab::Fx);
    arpPanel   .setVisible(t == Tab::Arp);
    colorPanel .setVisible(t == Tab::Color);
    dynPanel   .setVisible(t == Tab::Dyn);
    configPanel.setVisible(t == Tab::Config);

    for (int i = 0; i < kNumTabs; ++i)
        styleTabButton(tabButtons[(size_t)i], (int)t == i);

    // ★ Ver2.0: FILTER / DYN タブでは OUTPUT 欄を専用の表示に差し替える
    const bool showCurve = (t == Tab::Filter);
    const bool showDyn   = (t == Tab::Dyn);
    filterCurve.setVisible(showCurve);
    dynVisual.setVisible(showDyn);
    scope.setOutputVisible(!showCurve && !showDyn);

    content.repaint(0, kTabY, kBaseW, kTabH + 8);
}

// ==============================================================================
void WavetableAudioProcessorEditor::refreshAllChildren(juce::Component* c)
{
    if (c == nullptr) return;
    if (auto* cb = dynamic_cast<juce::ComboBox*>(c))
        cb->lookAndFeelChanged();
    c->repaint();
    for (auto* child : c->getChildren()) refreshAllChildren(child);
}

void WavetableAudioProcessorEditor::applyTheme(int themeIndex, bool showBanner)
{
    lastThemeIndex = themeIndex;
    WTColors::setTheme(themeIndex);
    lnf.refreshColours();

    // ★ V1.1.4: LookAndFeel の色変更を全階層へ通知し、ComboBox 内部 Label 等の文字色焼き付きを完全根絶
    sendLookAndFeelChange();

    mainPanel.refreshTheme();
    filterPanel.refreshTheme();
    lfoPanel.refreshTheme();
    msegPanel.refreshTheme();
    envPanel.refreshTheme();
    matrixPanel.refreshTheme();
    fxPanel.refreshTheme();
    colorPanel.refreshTheme();
    dynPanel.refreshTheme();
    arpPanel.refreshTheme();
    configPanel.refreshTheme();
    browser.refreshTheme();
    presetBrowser.refreshTheme();

    for (auto* b : { &presetBrowseBtn, &prevPresetBtn, &nextPresetBtn, &wtBrowseBtn, &prevWaveBtn, &nextWaveBtn, &rndWaveBtn })
    {
        b->setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        b->setColour(juce::TextButton::textColourOffId, WTColors::text);
    }
    generateBtn.setColour(juce::TextButton::buttonColourId, WTColors::accentOsc.withAlpha(WTColors::isLight ? 0.24f : 0.20f));
    generateBtn.setColour(juce::TextButton::textColourOffId, WTColors::isLight ? WTColors::accentOsc.darker(0.25f) : WTColors::accentOsc.brighter(0.3f));
    panicBtn.setColour(juce::TextButton::buttonColourId, WTColors::rose.withAlpha(WTColors::isLight ? 0.24f : 0.22f));
    panicBtn.setColour(juce::TextButton::textColourOffId, WTColors::isLight ? WTColors::rose.darker(0.15f) : WTColors::rose.brighter(0.35f));
    presetNameLabel.setColour(juce::Label::backgroundColourId, WTColors::isLight ? WTColors::panel.brighter(0.12f) : WTColors::knobTrack.darker(0.2f));
    presetNameLabel.setColour(juce::Label::textColourId, WTColors::isLight ? WTColors::text : WTColors::peach);
    presetNameLabel.setColour(juce::Label::outlineColourId, WTColors::panelLine);
    themeBanner.setColour(juce::Label::outlineColourId, WTColors::mint.withAlpha(0.9f));

    for (int i = 0; i < kNumTabs; ++i)
        styleTabButton(tabButtons[(size_t)i], (int)activeTab == i);

    if (showBanner) themeMsgFrames = 240; // 約4秒（60Hz）
    refreshAllChildren(this);
}

// ==============================================================================
void WavetableAudioProcessorEditor::timerCallback()
{
    blinkCounter = (blinkCounter + 1) % 60;
    auto& apvts = audioProcessor.getAPVTS();

    // --- カラーテーマ切替の検知 ---
    const int themeIdx = (int)apvts.getRawParameterValue("colorTheme")->load();
    if (themeIdx != lastThemeIndex)
        applyTheme(themeIdx, true);

    if (themeMsgFrames > 0)
    {
        themeBanner.setVisible(true);
        if (--themeMsgFrames == 0) themeBanner.setVisible(false);
    }

    // --- プリセット読み込み後の同期 ---
    if (audioProcessor.presetLoadedFlag.exchange(false))
    {
        msegPanel.updateFromProcessor();
        browser.setFavorites(audioProcessor.getFavorites());
        browser.loadUserFolders(audioProcessor.getUserFolders());
        presetNameLabel.setText(audioProcessor.lastSelectedPresetName.isEmpty()
                                    ? "Init" : audioProcessor.lastSelectedPresetName,
                                juce::dontSendNotification);
    }
    audioProcessor.forceScopeUpdate.exchange(false);

    // --- ヘッダーのウェーブテーブル名を必要なときだけ再描画 ---
    if (blinkCounter % 6 == 0)
    {
        const auto wtName = currentWavetableName();
        if (wtName != lastWtName)
        {
            lastWtName = wtName;
            content.repaint(540, 34, kBaseW - 560, 24);
        }
    }

    // --- COLOR パネルの学習ステータス ---
    if (apvts.getRawParameterValue("color_on")->load() > 0.5f)
    {
        const auto state = audioProcessor.getColorEngine().getLearnState();
        const auto text  = audioProcessor.getColorEngine().getLearnedChordNames();
        colorPanel.updateState(state, text, blinkCounter < 30);
    }

    // --- 変調マトリクスの深度を集計（BassSynth と同一ロジック） ---
    constexpr int kNumDests = BassSynthVoice::kNumDests;
    float modMin[kNumDests] = { 0.0f };
    float modMax[kNumDests] = { 0.0f };

    for (int slot = 0; slot < WavetableAudioProcessor::kNumMatrixSlots; ++slot)
    {
        // ★ Ver2.5 (G3): 文字列検索をやめ、キャッシュ済みポインタを使う
        const auto& mp = matrixPtrs[(size_t)slot];
        if (mp.src == nullptr) continue;
        const int srcIdx  = (int)mp.src->load(std::memory_order_relaxed);
        const int destIdx = (int)mp.dest->load(std::memory_order_relaxed);
        const float amt   = mp.amt->load(std::memory_order_relaxed);

        if (srcIdx > 0 && destIdx > 0 && destIdx < kNumDests)
        {
            // ★ Ver2.0: 極性はレーン毎に持つ
            const bool isBipolar = mp.bip->load(std::memory_order_relaxed) > 0.5f;

            float minDelta = 0.0f, maxDelta = 0.0f;
            if (isBipolar)
            {
                const float absAmt = std::abs(amt);
                minDelta = -absAmt;
                maxDelta =  absAmt;
            }
            else if (amt >= 0.0f) { minDelta = 0.0f; maxDelta = amt; }
            else                  { minDelta = amt;  maxDelta = 0.0f; }

            modMin[destIdx] += minDelta;
            modMax[destIdx] += maxDelta;
        }
    }

    // ★ Ver2.0: いま実際に掛かっている変調量（アーク上の白ドット位置になる）
    float modLive[kNumDests] = { 0.0f };
    for (int d = 1; d < kNumDests; ++d)
        modLive[d] = juce::jlimit(modMin[d], modMax[d], audioProcessor.getLiveDestMod(d));

    // ★ Ver2.0: フィルターカーブへ「変調後の実効値」を渡す。
    //   計算式は BassSynthVoice::renderNextBlock と完全に同じなので、
    //   フィルター ENV / Matrix の動きにカーブがそのまま追従する。
    //     mc = cutoff * 2^(cutMod*8) + filterEnv * envAmt * 10000
    if (filterCurve.isVisible())
    {
        auto get = [&](const char* id) { return apvts.getRawParameterValue(id)->load(); };

        FilterCurveComponent::Live lv;

        const float envA = audioProcessor.getLiveFilterEnv(0);
        const float envB = audioProcessor.getLiveFilterEnv(1);
        const float effEnvAmtA = juce::jlimit(0.0f, 1.0f, get("flt_a_env_amt") + modLive[52]);
        const float effEnvAmtB = juce::jlimit(0.0f, 1.0f, get("flt_b_env_amt") + modLive[53]);

        lv.cutoffA = juce::jlimit(20.0f, 20000.0f,
            get("flt_a_cutoff") * std::exp2(modLive[9] * 8.0f) + envA * effEnvAmtA * 10000.0f);
        lv.cutoffB = juce::jlimit(20.0f, 20000.0f,
            get("flt_b_cutoff") * std::exp2(modLive[11] * 8.0f) + envB * effEnvAmtB * 10000.0f);

        lv.resA = juce::jlimit(0.0f, 1.0f, get("flt_a_res") + modLive[10]);
        lv.resB = juce::jlimit(0.0f, 1.0f, get("flt_b_res") + modLive[12]);

        lv.vowelA = juce::jlimit(0.0f, 1.0f, get("flt_a_formant") + modLive[27]);
        lv.vowelB = juce::jlimit(0.0f, 1.0f, get("flt_b_formant") + modLive[28]);

        lv.combMixA = juce::jlimit(0.0f, 1.0f, get("flt_a_combmix") + modLive[57]);
        lv.combMixB = juce::jlimit(0.0f, 1.0f, get("flt_b_combmix") + modLive[58]);
        lv.mix      = juce::jlimit(0.0f, 1.0f, get("flt_mix")       + modLive[29]);

        filterCurve.setLiveValues(lv);
    }

    // ★ Ver2.2b: LFO のカーブ表示（再生位置は発音中ならボイス、無音時は
    //   グローバル・クロックの位相。どちらも表示専用でロックフリー）
    if (lfoPanel.isVisible())
    {
        const float lfoPhases[3] = { audioProcessor.getLiveLfoPhase(0),
                                     audioProcessor.getLiveLfoPhase(1),
                                     audioProcessor.getLiveLfoPhase(2) };
        lfoPanel.updateCurves(lfoPhases);
    }

    // ★ Ver2.2e: Mod Env のカーブ表示。エンベロープはトリガーでしか動かないので、
    //   発音していないときはプロセッサ側が最後の値を保持している。
    if (envPanel.isVisible())
    {
        const float vals[3]  = { audioProcessor.getLiveModEnvValue(0),
                                 audioProcessor.getLiveModEnvValue(1),
                                 audioProcessor.getLiveModEnvValue(2) };
        const int   stages[3] = { audioProcessor.getLiveModEnvStage(0),
                                  audioProcessor.getLiveModEnvStage(1),
                                  audioProcessor.getLiveModEnvStage(2) };
        envPanel.updateCurves(vals, stages);
    }

    mainPanel  .applyModRings(modMin, modMax, modLive);
    filterPanel.applyModRings(modMin, modMax, modLive);
    lfoPanel   .applyModRings(modMin, modMax, modLive);
    msegPanel  .applyModRings(modMin, modMax, modLive);
    colorPanel .applyModRings(modMin, modMax, modLive);
    configPanel.applyModRings(modMin, modMax, modLive);
    arpPanel   .applyModRings(modMin, modMax, modLive);
    fxPanel    .applyModRings(modMin, modMax, modLive);
    dynPanel   .applyModRings(modMin, modMax, modLive);

    // --- SOURCE 波形の更新 ---
    // ★ Ver2.5 (G2): ここは 512 点の Morph ワープ + Hermite 補間に加えて
    //   1024 点 FFT（processSingleCycleForDisplay）まで走る、GUI で一番重い処理。
    //   60Hz で回す必要はまったくないので 20Hz に間引く。
    //   見た目の滑らかさは変わらず、GUI スレッドの負荷は 1/3 になる。
    if (++scopeUpdateCounter >= 3)
    {
        scopeUpdateCounter = 0;
        std::array<float, 512> tempBuffer;
        audioProcessor.getStaticWaveform(tempBuffer);
        scope.updateStaticWave(tempBuffer.data(), 512);
    }

    // --- ヘッダー最終 OUT メーター & Limiter GR の更新 (60Hz バリスティクス) ---
    {
        float rawPeakL = 0.0f, rawPeakR = 0.0f, rawMinGain = 1.0f;
        bool limOn = true;
        audioProcessor.consumeOutputMeter(rawPeakL, rawPeakR, rawMinGain, limOn);

        const bool wasActive = (meterLevelL > 1.0e-5f || meterLevelR > 1.0e-5f
                             || meterHoldL > 1.0e-5f  || meterHoldR > 1.0e-5f
                             || meterReadoutPeak > 1.0e-5f || meterGrDb < -0.02f
                             || limOn != meterLimiterOn);
        meterLimiterOn = limOn;

        // Instant attack, smooth exponential decay
        if (rawPeakL >= meterLevelL) meterLevelL = rawPeakL;
        else                         meterLevelL *= 0.86f;
        if (meterLevelL < 1.0e-5f)   meterLevelL = 0.0f;

        if (rawPeakR >= meterLevelR) meterLevelR = rawPeakR;
        else                         meterLevelR *= 0.86f;
        if (meterLevelR < 1.0e-5f)   meterLevelR = 0.0f;

        // Peak hold needles (~0.75s hold)
        if (rawPeakL >= meterHoldL) { meterHoldL = rawPeakL; meterHoldFramesL = 45; }
        else if (meterHoldFramesL > 0) { --meterHoldFramesL; }
        else { meterHoldL *= 0.93f; if (meterHoldL < 1.0e-5f) meterHoldL = 0.0f; }

        if (rawPeakR >= meterHoldR) { meterHoldR = rawPeakR; meterHoldFramesR = 45; }
        else if (meterHoldFramesR > 0) { --meterHoldFramesR; }
        else { meterHoldR *= 0.93f; if (meterHoldR < 1.0e-5f) meterHoldR = 0.0f; }

        // Steady numeric dB peak readout (~0.5s hold)
        const float rawMaxLR = std::max(rawPeakL, rawPeakR);
        if (rawMaxLR >= meterReadoutPeak) { meterReadoutPeak = rawMaxLR; meterReadoutHoldFrames = 30; }
        else if (meterReadoutHoldFrames > 0) { --meterReadoutHoldFrames; }
        else { meterReadoutPeak *= 0.90f; if (meterReadoutPeak < 1.0e-4f) meterReadoutPeak = 0.0f; }

        // Limiter Gain Reduction (dB, negative value e.g. -1.0f)
        if (limOn)
        {
            const float rawGrDb = (rawMinGain < 0.9988f)
                                    ? juce::Decibels::gainToDecibels(std::max(1.0e-4f, rawMinGain))
                                    : 0.0f;
            if (rawGrDb <= meterGrDb && rawGrDb < -0.02f)
            {
                meterGrDb = rawGrDb;
                meterGrHoldFrames = 24;
            }
            else if (meterGrHoldFrames > 0)
            {
                --meterGrHoldFrames;
            }
            else
            {
                meterGrDb *= 0.86f;
                if (meterGrDb > -0.03f) meterGrDb = 0.0f;
            }
        }
        else
        {
            meterGrDb = 0.0f;
            meterGrHoldFrames = 0;
        }

        const bool isActive = (meterLevelL > 1.0e-5f || meterLevelR > 1.0e-5f
                            || meterHoldL > 1.0e-5f  || meterHoldR > 1.0e-5f
                            || meterReadoutPeak > 1.0e-5f || meterGrDb < -0.02f);
        if (wasActive || isActive)
            content.repaint(410, 36, 496, 22);
    }
}

// ==============================================================================
void WavetableAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(WTColors::bg);
}

void WavetableAudioProcessorEditor::drawHeaderOutputMeter(juce::Graphics& g)
{
    const juce::Rectangle<float> box(412.0f, 38.0f, 492.0f, 18.0f);

    // 1. カプセル背景 & 枠線
    g.setColour(WTColors::bg.darker(0.38f));
    g.fillRoundedRectangle(box, 4.5f);
    g.setColour(WTColors::panelLine.withAlpha(0.75f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.5f, 1.0f);

    auto dbToNorm = [](float linear) noexcept -> float
    {
        if (linear <= 1.0e-5f) return 0.0f;
        const float db = juce::Decibels::gainToDecibels(linear, -48.0f);
        return juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 51.0f); // -48dB .. +3dB
    };

    const float normL = dbToNorm(meterLevelL);
    const float normR = dbToNorm(meterLevelR);
    const float holdNormL = dbToNorm(meterHoldL);
    const float holdNormR = dbToNorm(meterHoldR);
    const bool isClipping = (meterHoldL > 1.001f || meterHoldR > 1.001f);
    const bool hasSignal  = (normL > 0.005f || normR > 0.005f);

    // 2. 左端ステータスLED + "OUT" ラベル
    const juce::Colour ledCol = isClipping ? WTColors::rose
                              : (hasSignal ? WTColors::mint : WTColors::textDim.withAlpha(0.30f));
    g.setColour(ledCol);
    g.fillEllipse(418.0f, 45.0f, 4.0f, 4.0f);
    if (hasSignal || isClipping)
    {
        g.setColour(ledCol.withAlpha(0.28f));
        g.fillEllipse(416.5f, 43.5f, 7.0f, 7.0f);
    }

    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(hasSignal ? WTColors::text : WTColors::textDim);
    g.drawText("OUT", 424, 38, 24, 18, juce::Justification::centredLeft);

    // 3. ステレオ横長バー (L / R 2段)
    const float barX = 450.0f;
    const float barW = 264.0f;
    const float barH = 4.2f;
    const float barYL = 41.8f;
    const float barYR = 48.0f;

    g.setColour(WTColors::knobTrack.darker(0.38f));
    g.fillRoundedRectangle(barX, barYL, barW, barH, 1.5f);
    g.fillRoundedRectangle(barX, barYR, barW, barH, 1.5f);

    // dB目盛りガイド線 (-36, -24, -12, -6, 0dB)
    for (float tickDb : { -36.0f, -24.0f, -12.0f, -6.0f, 0.0f })
    {
        const float tNorm = (tickDb + 48.0f) / 51.0f;
        const float tx = barX + barW * tNorm;
        g.setColour(tickDb == 0.0f ? WTColors::peach.withAlpha(0.55f)
                                   : WTColors::panelLine.withAlpha(0.35f));
        g.drawVerticalLine((int)std::round(tx), barYL - 0.5f, barYR + barH + 0.5f);
    }

    auto drawChannelFill = [&](float y, float norm, float holdNorm)
    {
        if (norm > 0.002f)
        {
            const float fillW = juce::jlimit(1.5f, barW, barW * norm);
            juce::ColourGradient grad(WTColors::mint, barX, y,
                                      WTColors::rose, barX + barW, y, false);
            grad.addColour(0.55, WTColors::babyBlue);
            grad.addColour(0.84, WTColors::lavender);
            grad.addColour(0.94, WTColors::peach);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(barX, y, fillW, barH, 1.5f);

            // お洒落なマイクロLEDセグメントスリット
            g.setColour(WTColors::bg.darker(0.45f).withAlpha(0.55f));
            for (float sx = barX + 4.0f; sx < barX + fillW - 1.0f; sx += 4.0f)
                g.fillRect(sx, y, 0.8f, barH);
        }
        if (holdNorm > 0.005f)
        {
            const float hx = juce::jlimit(barX, barX + barW - 1.5f, barX + barW * holdNorm);
            const bool holdClip = (holdNorm >= (48.0f / 51.0f));
            g.setColour(holdClip ? WTColors::rose.brighter(0.3f) : WTColors::text.withAlpha(0.92f));
            g.fillRect(hx, y - 0.3f, 1.6f, barH + 0.6f);
        }
    };

    drawChannelFill(barYL, normL, holdNormL);
    drawChannelFill(barYR, normR, holdNormR);

    // 4. 最終 OUT ピーク dB 数値表示
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    if (meterReadoutPeak > 1.0e-4f)
    {
        const float peakDb = juce::Decibels::gainToDecibels(meterReadoutPeak, -99.0f);
        const juce::String dbStr = (peakDb >= 0.0f ? "+" : "") + juce::String(peakDb, 1) + "dB";
        g.setColour(peakDb > 0.05f ? WTColors::rose.brighter(0.25f) : WTColors::text.withAlpha(0.90f));
        g.drawText(dbStr, 716, 38, 56, 18, juce::Justification::centredRight);
    }
    else
    {
        g.setColour(WTColors::textDim.withAlpha(0.55f));
        g.drawText("-inf dB", 716, 38, 56, 18, juce::Justification::centredRight);
    }

    // 5. セパレータ
    g.setColour(WTColors::panelLine.withAlpha(0.75f));
    g.drawVerticalLine(778, 41.0f, 53.0f);

    // 6. Limiter Gain Reduction (GR) セクション
    if (meterLimiterOn)
    {
        const bool isReducing = (meterGrDb <= -0.05f);
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(isReducing ? WTColors::peach : WTColors::textDim);
        g.drawText("GR", 784, 38, 18, 18, juce::Justification::centredLeft);

        // 右から左へ伸びる GR アッテネーションバー (0 .. -12dB フルスケール)
        const float grBarX = 803.0f;
        const float grBarW = 42.0f;
        const float grBarY = 44.2f;
        const float grBarH = 5.6f;
        g.setColour(WTColors::knobTrack.darker(0.38f));
        g.fillRoundedRectangle(grBarX, grBarY, grBarW, grBarH, 1.8f);

        if (isReducing)
        {
            const float grNorm = juce::jlimit(0.0f, 1.0f, std::abs(meterGrDb) / 12.0f);
            const float fillW = juce::jlimit(1.5f, grBarW, grBarW * grNorm);
            juce::ColourGradient grGrad(WTColors::peach, grBarX + grBarW, grBarY,
                                        WTColors::rose,  grBarX,          grBarY, false);
            g.setGradientFill(grGrad);
            g.fillRoundedRectangle(grBarX + grBarW - fillW, grBarY, fillW, grBarH, 1.8f);
        }

        // GR 数値表示 (例: "-1.0dB" / "0.0dB")
        const float dispGr = isReducing ? meterGrDb : 0.0f;
        const juce::String grStr = (isReducing ? juce::String(dispGr, 1) : "0.0") + "dB";
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.setColour(isReducing ? WTColors::rose.brighter(0.3f) : WTColors::textDim.withAlpha(0.75f));
        g.drawText(grStr, 847, 38, 52, 18, juce::Justification::centredRight);
    }
    else
    {
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(WTColors::textDim.withAlpha(0.45f));
        g.drawText("LIMITER OFF", 784, 38, 114, 18, juce::Justification::centred);
    }
}

void WavetableAudioProcessorEditor::paintContent(juce::Graphics& g)
{
    // --- ヘッダー ---
    g.setFont(juce::Font(juce::FontOptions(26.0f, juce::Font::bold)));
    juce::ColourGradient titleGrad(WTColors::mint, 20.0f, 20.0f,
                                   WTColors::pink, 360.0f, 40.0f, false);
    titleGrad.addColour(0.5, WTColors::lavender);
    g.setGradientFill(titleGrad);
    g.drawText("W A V E T A B L E", 20, 12, 380, 30, juce::Justification::centredLeft);

    g.setColour(WTColors::textDim);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("OTODESK  |  Polyphonic Wavetable Synthesizer V1.1.5", 22, 40, 385, 14,
               juce::Justification::centredLeft);

    // ★ V1.1.0B045: 最終 OUT 横長ステレオメーター & Limiter GR 表示
    drawHeaderOutputMeter(g);

    // 現在のウェーブテーブル名
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.setColour(WTColors::text.withAlpha(0.85f));
    g.drawText("WT:  " + currentWavetableName(), 914, 40, kBaseW - 934, 16,
               juce::Justification::centredRight);

    // --- アクティブタブのアンダーライン ---
    const auto r = tabButtons[(size_t)activeTab].getBounds();
    g.setColour(tabAccent((int)activeTab));
    g.fillRoundedRectangle((float)r.getX() + 6.0f, (float)r.getBottom() + 2.0f,
                           (float)r.getWidth() - 12.0f, 2.5f, 1.25f);
}

// ==============================================================================
void WavetableAudioProcessorEditor::resized()
{
    const float scale = juce::jmax(0.25f, (float)getWidth() / (float)kBaseW);
    content.setTransform(juce::AffineTransform::scale(scale));
    content.setBounds(0, 0, kBaseW, kBaseH);
    audioProcessor.setSavedEditorSize(getWidth(), getHeight());
}

void WavetableAudioProcessorEditor::layoutContent()
{
    const int w = kBaseW;

    // 左上ロゴ（クリックでガイド表示）
    logoBtn.setBounds(18, 10, 386, 48);

    // ヘッダー: [GENERATE] [Preset] [◀] [ プリセット名 ] [▶] [PANIC]    [WT BROWSE] [◀] [▶] [RND]
    generateBtn    .setBounds(412, 8, 82, 24);
    presetBrowseBtn.setBounds(500, 8, 76, 24);
    prevPresetBtn  .setBounds(580, 8, 28, 24);
    presetNameLabel.setBounds(612, 8, 196, 24);
    nextPresetBtn  .setBounds(812, 8, 28, 24);
    panicBtn       .setBounds(846, 8, 58, 24);

    wtBrowseBtn    .setBounds(w - 240, 8, 100, 24);
    prevWaveBtn    .setBounds(w - 136, 8, 28, 24);
    nextWaveBtn    .setBounds(w - 104, 8, 28, 24);
    rndWaveBtn     .setBounds(w - 72, 8, 52, 24);

    scope.setBounds(16, kScopeY, w - 32, kScopeH);
    // ★ Ver2.0: フィルターカーブはスコープの OUTPUT カードにぴたりと重ねる
    const auto outArea = scope.getOutputAreaBounds().translated(scope.getX(), scope.getY());
    filterCurve.setBounds(outArea);
    dynVisual.setBounds(outArea);

    for (int i = 0; i < kNumTabs; ++i)
        tabButtons[(size_t)i].setBounds(20 + i * kTabStep, kTabY, kTabW, kTabH);

    const auto panelBounds = juce::Rectangle<int>(0, kPanelY, w, kBaseH - kPanelY);
    mainPanel  .setBounds(panelBounds);
    filterPanel.setBounds(panelBounds);
    lfoPanel   .setBounds(panelBounds);
    msegPanel  .setBounds(panelBounds);
    envPanel   .setBounds(panelBounds);
    matrixPanel.setBounds(panelBounds);
    fxPanel    .setBounds(panelBounds);
    arpPanel   .setBounds(panelBounds); // ★新設 ARP パネル
    colorPanel .setBounds(panelBounds);
    dynPanel   .setBounds(panelBounds);
    configPanel.setBounds(panelBounds);

    // オーバーレイはパネル領域に重ねる（タブは常にクリック可能なまま残す）
    browser.setBounds(panelBounds);
    presetBrowser.setBounds(panelBounds);

    themeBanner.setBounds(w / 2 - 260, kScopeY + 12, 520, 28);
}
