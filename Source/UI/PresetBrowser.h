#pragma once
#include <JuceHeader.h>
#include "../GUI/ColorPalette.h"

// ============================================================================
//  PresetBrowser  -  3カラムのプリセットブラウザ
//   ・左:   カテゴリ（All / User / Favorites）
//   ・中央: サブカテゴリ（保存時に作られるフォルダ）
//   ・右:   検索ボックス＋プリセット一覧（★お気に入り / シングルクリックで即読込）
//   ・下:   プリセット名入力 ＋ サブカテゴリ入力 ＋ Save / Init / Close
//
//  プリセットは presetDir 以下の *.xml。サブカテゴリ＝サブフォルダ名。
// ============================================================================
class PresetBrowser : public juce::Component
{
public:
    std::function<void(const juce::File&)> onLoad;   // シングルクリックで読込
    std::function<void()> onInit;                    // Init / Default
    std::function<void(const juce::String& name, const juce::String& subCat)> onSave;
    std::function<void()> onClose;
    std::function<void(int)> onLoadFactory;          // Factory プリセットを index で読込

    // Factory プリセット（コード埋め込み）を登録
    struct FactoryItem { juce::String name, category; int index = 0; };
    void setFactoryPresets(const juce::Array<FactoryItem>& items) { factoryAll = items; refresh(); }

    explicit PresetBrowser(juce::File presetDir) : rootDir(presetDir)
    {
        catModel.owner = this; subModel.owner = this; fileModel.owner = this;
        categories = { "All", "Factory", "User", "Favorites" };

        catList.setModel(&catModel); subList.setModel(&subModel); fileList.setModel(&fileModel);
        catList.setRowHeight(38); subList.setRowHeight(34); fileList.setRowHeight(30);
        for (auto* l : { &catList, &subList, &fileList }) addAndMakeVisible(*l);

        addAndMakeVisible(searchBox);
        searchBox.onTextChange = [this] { updateFiles(); };
        addAndMakeVisible(nameBox);
        addAndMakeVisible(subBox);

        addAndMakeVisible(saveBtn);  saveBtn.setButtonText("Save");
        addAndMakeVisible(initBtn);  initBtn.setButtonText("Init");
        addAndMakeVisible(closeBtn); closeBtn.setButtonText("Close");
        saveBtn.onClick  = [this] { doSave(); };
        initBtn.onClick  = [this] { if (onInit) onInit(); };
        closeBtn.onClick = [this] { if (onClose) onClose(); };

        refreshTheme();
        refresh();
    }

    // ★ V1.1.4: テーマ切替時に全リスト・エディタ・ボタンの色を確実に再適用
    void refreshTheme()
    {
        const auto catBg = WTColors::isLight ? WTColors::panel.darker(0.10f) : WTColors::panel.darker(0.35f);
        const auto subBg = WTColors::isLight ? WTColors::panel.darker(0.05f) : WTColors::panel.darker(0.20f);
        catList.setColour(juce::ListBox::backgroundColourId, catBg);
        subList.setColour(juce::ListBox::backgroundColourId, subBg);
        fileList.setColour(juce::ListBox::backgroundColourId, WTColors::panel);

        auto styleEdit = [](juce::TextEditor& e, const juce::String& hint) {
            e.setColour(juce::TextEditor::backgroundColourId, WTColors::isLight ? WTColors::panel.brighter(0.08f) : WTColors::bg);
            e.setColour(juce::TextEditor::textColourId, WTColors::text);
            e.setColour(juce::TextEditor::outlineColourId, WTColors::panelLine);
            e.setColour(juce::TextEditor::focusedOutlineColourId, WTColors::mint);
            e.applyColourToAllText(WTColors::text, true);
            e.setTextToShowWhenEmpty(hint, WTColors::textDim);
            e.repaint();
        };
        styleEdit(searchBox, "Search...");
        styleEdit(nameBox,   "Preset name");
        styleEdit(subBox,    "Subcategory (optional)");

        auto styleBtn = [](juce::TextButton& b, juce::Colour on) {
            b.setColour(juce::TextButton::buttonColourId, WTColors::knobTrack);
            b.setColour(juce::TextButton::buttonOnColourId, on);
            b.setColour(juce::TextButton::textColourOffId, WTColors::text);
            b.setColour(juce::TextButton::textColourOnId, WTColors::text);
            b.repaint();
        };
        styleBtn(saveBtn,  WTColors::isLight ? WTColors::mint.withAlpha(0.30f) : WTColors::mint.withMultipliedBrightness(0.55f));
        styleBtn(initBtn,  WTColors::textDim);
        styleBtn(closeBtn, WTColors::textDim);

        catList.repaint();
        subList.repaint();
        fileList.repaint();
        repaint();
    }

    void visibilityChanged() override
    {
        if (isVisible())
        {
            catList.selectRow(selCat, false, true);
            subList.selectRow(selSub, false, true);
            catList.repaint();
            subList.repaint();
            fileList.repaint();
        }
    }

    void refresh() { scan(); updateSubCategories(); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(WTColors::bg);
        g.setColour(WTColors::knobTrack.brighter(0.12f));
        g.drawRect(getLocalBounds(), 1);
        g.setColour(WTColors::text.withAlpha(0.5f));
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.drawText("CATEGORY", colX(0) + 8, 4, 120, 14, juce::Justification::left);
        g.drawText("SUBCATEGORY", colX(1) + 8, 4, 160, 14, juce::Justification::left);
        g.drawText("PRESETS", colX(2) + 8, 4, 120, 14, juce::Justification::left);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(4);
        area.removeFromTop(18); // 見出し
        auto bottom = area.removeFromBottom(34);
        area.removeFromBottom(4);

        // 下部バー: [name ........] [sub ....] [Save][Init][Close]
        closeBtn.setBounds(bottom.removeFromRight(66).reduced(2));
        initBtn.setBounds(bottom.removeFromRight(66).reduced(2));
        saveBtn.setBounds(bottom.removeFromRight(66).reduced(2));
        subBox.setBounds(bottom.removeFromRight(170).reduced(2));
        nameBox.setBounds(bottom.reduced(2));

        const int w = area.getWidth() / 4;
        catW = w; subW = w;
        catList.setBounds(area.removeFromLeft(w).reduced(2));
        subList.setBounds(area.removeFromLeft(w).reduced(2));
        searchBox.setBounds(area.removeFromTop(30).reduced(2));
        fileList.setBounds(area.reduced(2));
    }

private:
    int colX(int i) const { return i == 0 ? 4 : i == 1 ? 4 + getWidth() / 4 : 4 + getWidth() / 2; }

    juce::File rootDir;
    juce::ListBox catList{ "cat", nullptr }, subList{ "sub", nullptr }, fileList{ "file", nullptr };
    juce::TextEditor searchBox, nameBox, subBox;
    juce::TextButton saveBtn, initBtn, closeBtn;
    int catW = 100, subW = 100;

    juce::StringArray categories, subCategories, favorites;
    int selCat = 0, selSub = 0;
    juce::File currentFile;   // 現在読込中のユーザープリセット（ハイライト用）
    int currentFactoryIndex = -1;   // 現在読込中のFactoryプリセット index（ハイライト用）

public:
    // 外部（エディタ）から現在のプリセットを設定してハイライト同期
    void setCurrentFile(const juce::File& f) { currentFile = f; currentFactoryIndex = -1; fileList.repaint(); }
    void setCurrentFactory(int idx) { currentFactoryIndex = idx; currentFile = juce::File(); fileList.repaint(); }

    void selectNext()
    {
        const int fc = factoryRowCount();
        const int total = fc + currentList.size();
        if (total <= 0) return;

        int currentSelectedRow = -1;
        if (currentFactoryIndex >= 0)
        {
            for (int r = 0; r < fc; ++r) {
                if (factoryCur[r].index == currentFactoryIndex) {
                    currentSelectedRow = r;
                    break;
                }
            }
        }
        else if (currentFile != juce::File())
        {
            for (int r = 0; r < currentList.size(); ++r) {
                if (currentList[r].file == currentFile) {
                    currentSelectedRow = fc + r;
                    break;
                }
            }
        }

        int nextRow = (currentSelectedRow + 1) % total;
        if (nextRow < 0) nextRow = 0;
        loadRow(nextRow);
    }

    void selectPrev()
    {
        const int fc = factoryRowCount();
        const int total = fc + currentList.size();
        if (total <= 0) return;

        int currentSelectedRow = -1;
        if (currentFactoryIndex >= 0)
        {
            for (int r = 0; r < fc; ++r) {
                if (factoryCur[r].index == currentFactoryIndex) {
                    currentSelectedRow = r;
                    break;
                }
            }
        }
        else if (currentFile != juce::File())
        {
            for (int r = 0; r < currentList.size(); ++r) {
                if (currentList[r].file == currentFile) {
                    currentSelectedRow = fc + r;
                    break;
                }
            }
        }

        int prevRow = (currentSelectedRow - 1 + total) % total;
        if (prevRow < 0) prevRow = 0;
        loadRow(prevRow);
    }

    void loadRow(int r)
    {
        const int fc = factoryRowCount();
        if (r >= 0 && r < fc)
        {
            auto& fi = factoryCur.getReference(r);
            currentFactoryIndex = fi.index;
            currentFile = juce::File();
            if (onLoadFactory) onLoadFactory(fi.index);
            fileList.repaint();
        }
        else
        {
            int ui = r - fc;
            if (ui >= 0 && ui < currentList.size())
            {
                auto& it = currentList.getReference(ui);
                currentFile = it.file;
                currentFactoryIndex = -1;
                if (onLoad) onLoad(it.file);
                fileList.repaint();
            }
        }
    }

private:
    struct PItem { juce::File file; juce::String name; juce::String subCat; };
    juce::Array<PItem> allPresets, currentList;

    juce::Array<FactoryItem> factoryAll, factoryCur;   // Factory プリセット（全体／表示中）
    bool allMode = false;   // "All" カテゴリ（Factory＋User を併記）
    bool isFactory() const { return selCat >= 0 && selCat < categories.size() && categories[selCat] == "Factory"; }
    bool isFavorites() const { return selCat >= 0 && selCat < categories.size() && categories[selCat] == "Favorites"; }
    bool showsFactory() const { return isFactory() || allMode || isFavorites(); }
    int  factoryRowCount() const { return showsFactory() ? factoryCur.size() : 0; }

    static juce::String factoryFavId(const FactoryItem& fi)
    {
        return "factory://" + fi.category + "/" + fi.name;
    }

    bool isFactoryFav(const FactoryItem& fi) const
    {
        return favorites.contains(factoryFavId(fi)) ||
               favorites.contains("factory://" + fi.name);
    }

    juce::File favFile() const { return rootDir.getChildFile("_favorites.txt"); }
    void loadFavorites()
    {
        favorites.clear();
        auto f = favFile();
        if (f.existsAsFile()) { favorites.addLines(f.loadFileAsString()); favorites.removeEmptyStrings(); }
    }
    void saveFavorites() { favFile().replaceWithText(favorites.joinIntoString("\n"), false, false, "\n"); }

    void scan()
    {
        allPresets.clear();
        if (rootDir.isDirectory())
        {
            auto files = rootDir.findChildFiles(juce::File::findFiles, true, "*.xml");
            for (auto& f : files)
            {
                juce::String sub = "Uncategorized";
                auto parent = f.getParentDirectory();
                if (parent != rootDir) sub = parent.getFileName();
                allPresets.add({ f, f.getFileNameWithoutExtension(), sub });
            }
        }
        loadFavorites();
    }

    void updateSubCategories()
    {
        subCategories.clear();
        subCategories.add("All");
        if (isFactory() || categories[selCat] == "All")
            for (auto& it : factoryAll) if (!subCategories.contains(it.category)) subCategories.add(it.category);
        if (categories[selCat] == "Favorites")
        {
            for (auto& it : factoryAll)
                if (isFactoryFav(it) && !subCategories.contains(it.category))
                    subCategories.add(it.category);
            for (auto& p : allPresets)
                if (favorites.contains(p.file.getFullPathName()) && !subCategories.contains(p.subCat))
                    subCategories.add(p.subCat);
        }
        else if (!isFactory())
        {
            for (auto& p : allPresets) if (!subCategories.contains(p.subCat)) subCategories.add(p.subCat);
        }
        selSub = 0;
        subList.updateContent();
        subList.selectRow(0, false, true);
        subList.repaint();
        catList.repaint();
        updateFiles();
    }

    void updateFiles()
    {
        currentList.clear();
        factoryCur.clear();
        const juce::String c = categories[selCat];
        allMode = (c == "All");
        const juce::String s = (selSub >= 0 && selSub < subCategories.size()) ? subCategories[selSub] : "All";
        const juce::String q = searchBox.getText().trim().toLowerCase();
        auto match = [&](const juce::String& n) { return q.isEmpty() || n.toLowerCase().contains(q); };

        // Factory（"All", "Factory", "Favorites" のとき）
        if (showsFactory())
            for (auto& it : factoryAll) {
                if (c == "Favorites" && !isFactoryFav(it)) continue;
                if (s != "All" && it.category != s) continue;
                if (!match(it.name)) continue;
                factoryCur.add(it);
            }
        // User ファイル（"Factory" 以外）
        if (!isFactory())
            for (auto& p : allPresets) {
                if (c == "Favorites" && !favorites.contains(p.file.getFullPathName())) continue;
                if (s != "All" && p.subCat != s) continue;
                if (!match(p.name)) continue;
                currentList.add(p);
            }
        fileList.updateContent();
        fileList.repaint();
    }

    void doSave()
    {
        if (!onSave) return;
        juce::String name = nameBox.getText().trim();
        if (name.isEmpty()) name = "Preset";
        onSave(name, subBox.getText().trim());
        refresh();
    }

    // 右クリックメニュー（Delete）
    void showItemMenu(juce::File file)
    {
        juce::PopupMenu m;
        m.addItem(1, "Delete \"" + file.getFileNameWithoutExtension() + "\"");
        m.showMenuAsync(juce::PopupMenu::Options(),
            [this, file](int result)
            {
                if (result != 1) return;
                juce::NativeMessageBox::showYesNoBox(juce::AlertWindow::WarningIcon,
                    "Delete Preset",
                    "Delete \"" + file.getFileNameWithoutExtension() + "\" permanently?",
                    nullptr,
                    juce::ModalCallbackFunction::create([this, file](int yes)
                    {
                        if (yes != 1) return;
                        auto id = file.getFullPathName();
                        if (favorites.contains(id)) { favorites.removeString(id); saveFavorites(); }
                        if (currentFile == file) currentFile = juce::File();
                        file.deleteFile();
                        refresh();
                    }));
            });
    }

    // --- ListBox Models ---
    struct CatM : juce::ListBoxModel {
        PresetBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->categories.size() : 0; }
        void paintListBoxItem(int r, juce::Graphics& g, int w, int h, bool) override {
            if (!owner || r < 0 || r >= owner->categories.size()) return;
            bool a = (r == owner->selCat);
            const auto activeBg   = WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::knobTrack.brighter(0.12f);
            const auto inactiveBg = WTColors::isLight ? WTColors::panel.darker(0.10f)   : WTColors::panel.darker(0.35f);
            g.fillAll(a ? activeBg : inactiveBg);
            g.setColour(a ? WTColors::text : WTColors::textDim);
            g.setFont(juce::Font(16.0f, juce::Font::bold));
            g.drawText(owner->categories[r], 12, 0, w - 20, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged(int lastRowSelected) override {
            if (owner && lastRowSelected >= 0 && lastRowSelected < owner->categories.size()) {
                if (owner->selCat != lastRowSelected) {
                    owner->selCat = lastRowSelected;
                    owner->catList.repaint();
                    owner->updateSubCategories();
                }
            }
        }
        void listBoxItemClicked(int r, const juce::MouseEvent&) override {
            if (owner && r >= 0 && r < owner->categories.size() && owner->selCat != r) {
                owner->selCat = r;
                owner->catList.selectRow(r, false, true);
                owner->catList.repaint();
                owner->updateSubCategories();
            }
        }
    } catModel;

    struct SubM : juce::ListBoxModel {
        PresetBrowser* owner = nullptr;
        int getNumRows() override { return owner ? owner->subCategories.size() : 0; }
        void paintListBoxItem(int r, juce::Graphics& g, int w, int h, bool) override {
            if (!owner || r < 0 || r >= owner->subCategories.size()) return;
            bool a = (r == owner->selSub);
            const auto activeBg   = WTColors::isLight ? WTColors::mint.withAlpha(0.22f) : WTColors::knobTrack.brighter(0.22f);
            const auto inactiveBg = WTColors::isLight ? WTColors::panel.darker(0.05f)   : WTColors::panel.darker(0.20f);
            g.fillAll(a ? activeBg : inactiveBg);
            g.setColour(a ? WTColors::text : WTColors::textDim);
            g.setFont(juce::Font(15.0f));
            g.drawText(owner->subCategories[r], 12, 0, w - 20, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged(int lastRowSelected) override {
            if (owner && lastRowSelected >= 0 && lastRowSelected < owner->subCategories.size()) {
                if (owner->selSub != lastRowSelected) {
                    owner->selSub = lastRowSelected;
                    owner->subList.repaint();
                    owner->updateFiles();
                }
            }
        }
        void listBoxItemClicked(int r, const juce::MouseEvent&) override {
            if (owner && r >= 0 && r < owner->subCategories.size() && owner->selSub != r) {
                owner->selSub = r;
                owner->subList.selectRow(r, false, true);
                owner->subList.repaint();
                owner->updateFiles();
            }
        }
    } subModel;

    struct FileM : juce::ListBoxModel {
        PresetBrowser* owner = nullptr;
        int getNumRows() override {
            if (!owner) return 0;
            return owner->factoryRowCount() + owner->currentList.size();
        }
        void paintListBoxItem(int r, juce::Graphics& g, int w, int h, bool) override {
            if (!owner || r < 0) return;
            const int fc = owner->factoryRowCount();
            if (r < fc) {   // Factory 行: ★お気に入り可能、名前＋カテゴリ
                auto& fi = owner->factoryCur.getReference(r);
                bool sel = (fi.index == owner->currentFactoryIndex);   // ユーザープリセットと同じ選択ハイライト
                if (sel) {
                    g.fillAll(WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::lavender.withMultipliedBrightness(0.30f));
                    g.setColour(WTColors::isLight ? WTColors::accentFilter : WTColors::babyBlue);
                    g.fillRect(0, 0, 3, h);
                }
                bool fav = owner->isFactoryFav(fi);
                g.setColour(fav ? WTColors::peach : WTColors::textDim.withAlpha(0.45f));
                g.setFont(juce::Font(18.0f));
                g.drawText(fav ? juce::String::fromUTF8("\xE2\x98\x85") : juce::String::fromUTF8("\xE2\x98\x86"),
                           6, 0, 22, h, juce::Justification::centred);
                g.setColour(sel ? WTColors::text : WTColors::textDim);
                g.setFont(juce::Font(14.0f, sel ? juce::Font::bold : juce::Font::plain));
                g.drawText(fi.name + "    [" + fi.category + "]", 32, 0, w - 38, h, juce::Justification::centredLeft);
                return;
            }
            const int ui = r - fc;
            if (ui < 0 || ui >= owner->currentList.size()) return;
            auto& it = owner->currentList.getReference(ui);
            bool sel = (it.file == owner->currentFile);
            if (sel) {   // 選択中プリセットをハイライト（左に縦アクセントバー＋背景）
                g.fillAll(WTColors::isLight ? WTColors::mint.withAlpha(0.24f) : WTColors::lavender.withMultipliedBrightness(0.30f));
                g.setColour(WTColors::isLight ? WTColors::accentFilter : WTColors::babyBlue);
                g.fillRect(0, 0, 3, h);
            }
            bool fav = owner->favorites.contains(it.file.getFullPathName());
            g.setColour(fav ? WTColors::peach : WTColors::textDim.withAlpha(0.45f));
            g.setFont(juce::Font(18.0f));
            g.drawText(fav ? juce::String::fromUTF8("\xE2\x98\x85") : juce::String::fromUTF8("\xE2\x98\x86"),
                       6, 0, 22, h, juce::Justification::centred);
            g.setColour(sel ? WTColors::text : WTColors::textDim);
            g.setFont(juce::Font(14.0f, sel ? juce::Font::bold : juce::Font::plain));
            juce::String label = it.name;
            if (it.subCat.isNotEmpty() && it.subCat != "Uncategorized") label += "    [" + it.subCat + "]";
            g.drawText(label, 32, 0, w - 38, h, juce::Justification::centredLeft);
        }
        void listBoxItemClicked(int r, const juce::MouseEvent& e) override {
            if (!owner || r < 0) return;
            const int fc = owner->factoryRowCount();
            if (r < fc) {   // Factory 行: ★トグル または シングルクリックで読込
                auto& fi = owner->factoryCur.getReference(r);
                if (e.x < 30) { // ★トグル
                    auto id = owner->factoryFavId(fi);
                    if (owner->isFactoryFav(fi)) {
                        owner->favorites.removeString(id);
                        owner->favorites.removeString("factory://" + fi.name);
                    } else {
                        owner->favorites.add(id);
                    }
                    owner->saveFavorites();
                    if (owner->categories[owner->selCat] == "Favorites") owner->updateFiles();
                    else owner->fileList.repaintRow(r);
                } else { // シングルクリックで即読込
                    int idx = fi.index;
                    owner->currentFactoryIndex = idx;   // 選択ハイライト更新
                    owner->currentFile = juce::File();
                    if (owner->onLoadFactory) owner->onLoadFactory(idx);
                    owner->fileList.repaint();
                }
                return;
            }
            const int ui = r - fc;
            if (ui < 0 || ui >= owner->currentList.size()) return;
            auto& it = owner->currentList.getReference(ui);
            if (e.mods.isPopupMenu()) { owner->showItemMenu(it.file); return; }  // 右クリック→Deleteメニュー
            if (e.x < 30) { // ★トグル
                auto id = it.file.getFullPathName();
                if (owner->favorites.contains(id)) owner->favorites.removeString(id);
                else owner->favorites.add(id);
                owner->saveFavorites();
                if (owner->categories[owner->selCat] == "Favorites") owner->updateFiles();
                else owner->fileList.repaintRow(r);
            }
            else { // シングルクリックで即読込
                owner->currentFile = it.file;   // ハイライト更新
                owner->currentFactoryIndex = -1;
                if (owner->onLoad) owner->onLoad(it.file);
                owner->fileList.repaint();
            }
        }
    } fileModel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBrowser)
};
