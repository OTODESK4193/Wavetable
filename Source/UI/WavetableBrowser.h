#pragma once
#include <JuceHeader.h>
#include "../GUI/ColorPalette.h"
#include "../Logic/FormulaParser.h"

class FormulaPanel : public juce::Component
{
public:
    std::function<void(const juce::File&)> onFileGenerated;

    FormulaPanel()
    {
        addAndMakeVisible(formulaEditor);
        formulaEditor.setMultiLine(true);
        formulaEditor.setReturnKeyStartsNewLine(true);
        formulaEditor.setTabKeyUsedAsCharacter(false);
        formulaEditor.setColour(juce::TextEditor::backgroundColourId, WTColors::panel);
        formulaEditor.setColour(juce::TextEditor::textColourId, WTColors::text);
        formulaEditor.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
        formulaEditor.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
        formulaEditor.setTextToShowWhenEmpty("Paste DUNE 3 Formula here...\ne.g. sin(x * pi * 2) * (1 - y)", WTColors::textDim);

        // デフォルトでユーザーが提示したGrowlベースの数式を設定
        formulaEditor.setText("((sin((x*6.28+sin((x*6.28))*(2*y)*8)))*sin((x*6.28+sin((x*6.28))*(2*y)*8)*(1+(2*y)*10)))*max(sgn(abs(((sin((x*6.28+sin((x*6.28))*(2*y)*8)))*sin((x*6.28+sin((x*6.28))*(2*y)*8)*(1+(2*y)*10))))-(.34*y)*.5),0)");

        addAndMakeVisible(webLinkBtn);
        webLinkBtn.setColour(juce::TextButton::buttonColourId, WTColors::lavender.withMultipliedBrightness(0.45f));
        webLinkBtn.onClick = [] {
            juce::URL("https://otodesk4193.github.io/wavetable-generator/").launchInDefaultBrowser();
        };

        addAndMakeVisible(generateBtn);
        generateBtn.setColour(juce::TextButton::buttonColourId, WTColors::mint.withMultipliedBrightness(0.45f));
        generateBtn.onClick = [this] { generateWavetable(); };

        addAndMakeVisible(saveBtn);
        saveBtn.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
        saveBtn.onClick = [this] { saveWavetable(); };
        saveBtn.setEnabled(false);

        addAndMakeVisible(statusLabel);
        statusLabel.setColour(juce::Label::textColourId, WTColors::textDim);
        statusLabel.setFont(14.0f);
        statusLabel.setText("Enter a formula and click Generate", juce::dontSendNotification);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        formulaEditor.setBounds(area.removeFromTop(area.getHeight() - 144));
        
        area.removeFromTop(10);
        webLinkBtn.setBounds(area.removeFromTop(24));

        area.removeFromTop(10);
        statusLabel.setBounds(area.removeFromTop(24));
        
        area.removeFromTop(10);
        int btnW = (area.getWidth() - 10) / 2;
        generateBtn.setBounds(area.removeFromLeft(btnW));
        area.removeFromLeft(10);
        saveBtn.setBounds(area);
    }

    // ★ Ver2.0: 生成は 64 x 2048 = 131072 回の数式評価でメッセージスレッドを数百 ms 占有するため、
    //   先に "Generating..." を表示してから、描画が済むだけの猶予を置いて本処理へ入る。
    //   （同期実行のままだと表示が塗られる前にブロックされ、ユーザーには何も見えない）
    void generateWavetable()
    {
        juce::String formulaText = formulaEditor.getText().trim();
        if (formulaText.isEmpty())
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Formula is empty!", juce::dontSendNotification);
            return;
        }

        statusLabel.setColour(juce::Label::textColourId, WTColors::babyBlue);
        statusLabel.setText("Generating...", juce::dontSendNotification);
        generateBtn.setEnabled(false);
        saveBtn.setEnabled(false);
        statusLabel.repaint();

        juce::Timer::callAfterDelay(40,
            [safe = juce::Component::SafePointer<FormulaPanel>(this)]
            {
                if (safe != nullptr) safe->runGeneration();
            });
    }

    void runGeneration()
    {
        // 終了時に必ずボタンを戻す
        struct ScopedReenable
        {
            juce::TextButton& b;
            ~ScopedReenable() { b.setEnabled(true); }
        } reenable{ generateBtn };

        juce::String formulaText = formulaEditor.getText().trim();

        FormulaParser parser;
        if (!parser.setFormula(formulaText.toStdString()))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Invalid formula string!", juce::dontSendNotification);
            return;
        }

        std::string errMsg;
        if (!parser.validate(errMsg))
        {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("Parser Error: " + juce::String(errMsg), juce::dontSendNotification);
            return;
        }

        const int numFrames = 64;
        const int frameSize = 2048;
        const int totalSamples = numFrames * frameSize;

        juce::AudioBuffer<float> buffer(1, totalSamples);
        auto* writePtr = buffer.getWritePointer(0);

        bool hasError = false;
        try {
            for (int f = 0; f < numFrames; ++f)
            {
                double yVal = (numFrames == 1) ? 0.0 : (double)f / (double)(numFrames - 1);
                for (int i = 0; i < frameSize; ++i)
                {
                    double xVal = (double)i / (double)frameSize;
                    double val = parser.evaluate(xVal, yVal);
                    writePtr[f * frameSize + i] = (float)val;
                }
            }

            float maxVal = 0.0f;
            for (int i = 0; i < totalSamples; ++i) {
                maxVal = std::max(maxVal, std::abs(writePtr[i]));
            }
            if (maxVal > 0.0001f) {
                buffer.applyGain(0.95f / maxVal);
            }
        }
        catch (const std::exception& e) {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText(juce::String("Error: ") + e.what(), juce::dontSendNotification);
            hasError = true;
        }
        catch (...) {
            statusLabel.setColour(juce::Label::textColourId, juce::Colours::red);
            statusLabel.setText("An unknown parsing error occurred.", juce::dontSendNotification);
            hasError = true;
        }

        if (hasError)
        {
            saveBtn.setEnabled(false);
            return;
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
                    writer->writeFromAudioSampleBuffer(buffer, 0, totalSamples);
                    writer.reset();

                    statusLabel.setColour(juce::Label::textColourId, WTColors::mint);
                    statusLabel.setText("Wavetable generated successfully!", juce::dontSendNotification);
                    
                    saveBtn.setEnabled(true);
                    
                    if (onFileGenerated)
                        onFileGenerated(tempFile);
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
    juce::TextButton generateBtn{ "Generate & Preview" };
    juce::TextButton saveBtn{ "Save as WAV..." };
    juce::TextButton webLinkBtn{ "Open Online Generator..." };
    juce::Label statusLabel;
    juce::File tempFile;
    std::unique_ptr<juce::FileChooser> chooser;
};

class WavetableBrowser : public juce::Component
{
public:
    std::function<void(const juce::File&)> onCustomFileSelected;
    std::function<void(int)> onFactoryIndexSelected;
    std::function<void(const juce::StringArray&)> onUserFoldersChanged;
    std::function<void(const juce::StringArray&)> onFavoritesChanged;
    std::function<void()> onCloseRequested;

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
            if (onCustomFileSelected)
                onCustomFileSelected(f);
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
                const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build", "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade", "Metallic Sweep", "Noise Fade" };
                for (int i = 0; i < 10; ++i) {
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
                    const char* names[] = { "Basic Morph", "PWM Sweep", "Sync Sweep", "Harmonic Build", "FM Sweep", "Saw Sync", "Vowel Sweep", "Sub Fade", "Metallic Sweep", "Noise Fade" };
                    if (idx >= 0 && idx < 10) {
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