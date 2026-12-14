#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
#include <vector>
using namespace geode::prelude;

class OverlayPopup : public Popup {
protected:
    static constexpr int kTabs = 4;
    async::TaskHolder<Result<std::optional<std::filesystem::path>>> m_pickTask;
    CCNode* m_pages[kTabs] = {};
    std::vector<CCMenuItem*> m_pageItems[kTabs];
    CCMenuItemToggler* m_tabs[kTabs] = {};
    int m_tab = 0;
    CCLabelBMFont* m_fileLabel = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    CCLabelBMFont* m_layerLabel = nullptr;
    Slider* m_sliders[6] = {};
    CCLabelBMFont* m_valueLabels[6] = {};
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCMenuItemToggler* m_flipXToggle = nullptr;
    CCMenuItemToggler* m_flipYToggle = nullptr;
    CCMenuItemToggler* m_bgToggle = nullptr;
    CCMenuItemToggler* m_ballToggle = nullptr;
    CCMenuItemToggler* m_hideLevelToggle = nullptr;
    CCMenuItemToggler* m_hideEditorToggle = nullptr;

    bool init();
    ~OverlayPopup() override;
    void addSliderRow(int page, int idx, char const* name, float y);
    CCMenuItemToggler* addToggle(int page, std::string const& text, SEL_MenuHandler cb, float x, float y);
    CCMenuItem* addButton(int page, std::string const& text, char const* bg, SEL_MenuHandler cb, float x, float y);
    void switchTab(int t);
    void syncUI();
    void onTab(CCObject*);
    void onSlider(CCObject*);
    void onPick(CCObject*);
    void onEnable(CCObject*);
    void onFlipX(CCObject*);
    void onFlipY(CCObject*);
    void onBg(CCObject*);
    void onBall(CCObject*);
    void onHideLevel(CCObject*);
    void onHideEditor(CCObject*);
    void onRatio(CCObject*);
    void onCrop(CCObject*);
    void onBrush(CCObject*);
    void onEditMode(CCObject*);
    void onReset(CCObject*);
    void onLayerPrev(CCObject*);
    void onLayerNext(CCObject*);
    void onLayerNew(CCObject*);
    void onLayerDelete(CCObject*);
    void onLayerUp(CCObject*);
    void onLayerDown(CCObject*);
    void onLanguage(CCObject*);
public:
    static OverlayPopup* create();
    static void toggle();         // buka kalau tertutup, tutup kalau terbuka
    static void closeIfOpen();
    void onClose(CCObject*) override;
};
