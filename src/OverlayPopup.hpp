#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
#include <vector>
using namespace geode::prelude;

class OverlayPopup : public Popup {
protected:
    async::TaskHolder<Result<std::optional<std::filesystem::path>>> m_pickTask;
    CCNode* m_pages[3] = {};
    std::vector<CCMenuItem*> m_pageItems[3];
    CCMenuItemToggler* m_tabs[3] = {};
    int m_tab = 0;
    CCLabelBMFont* m_fileLabel = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    Slider* m_sliders[6] = {};
    CCLabelBMFont* m_valueLabels[6] = {};
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCMenuItemToggler* m_flipXToggle = nullptr;
    CCMenuItemToggler* m_flipYToggle = nullptr;
    CCMenuItemToggler* m_bgToggle = nullptr;
    CCMenuItemToggler* m_ballToggle = nullptr;

    bool init();
    ~OverlayPopup() override;
    void addSliderRow(int page, int idx, char const* name, float y);
    CCMenuItemToggler* addToggle(int page, char const* text, SEL_MenuHandler cb, float x, float y);
    void addButton(int page, char const* text, char const* bg, SEL_MenuHandler cb, float x, float y);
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
    void onRatio(CCObject*);
    void onCrop(CCObject*);
    void onKeyboard(CCObject*);
    void onReset(CCObject*);
public:
    static OverlayPopup* create();
    static void toggle();   // buka kalau tertutup, tutup kalau terbuka
    void onClose(CCObject*) override;
};
