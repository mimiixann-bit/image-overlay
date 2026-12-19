#pragma once
#include <Geode/Geode.hpp>
#include "Ui.hpp"
#include <vector>
using namespace geode::prelude;

class OverlayPopup : public Popup {
protected:
    static constexpr int kTabs = 6;
    CCNode* m_pages[kTabs] = {};
    std::vector<CCMenuItem*> m_pageItems[kTabs];
    CCMenuItemToggler* m_tabs[kTabs] = {};
    int m_tab = 0;
    // tab Settings
    int m_sub = 0, m_target = 0;
    bool m_replayAnim = false;
    CCNode* m_subPages[4] = {};
    std::vector<CCMenuItem*> m_subItems[4];
    CCMenuItemToggler* m_subChips[4] = {};
    CCMenuItemToggler* m_targetChips[3] = {};
    ui::Slider* m_rgb[3] = {};
    ui::Label* m_rgbVal[3] = {};
    ui::Slider* m_setSliders[4] = {};
    ui::Label* m_setVals[4] = {};
    TextInput* m_hexInput = nullptr;
    CCNode* m_swatch = nullptr;
    CCMenuItemToggler* m_glowToggle = nullptr;
    CCMenuItemToggler* m_animToggle = nullptr;
    ui::Label* m_fileLabel = nullptr;
    ui::Label* m_statusLabel = nullptr;
    ui::Label* m_layerLabel = nullptr;
    ui::Label* m_menuBackgroundStatus = nullptr;
    ui::Label* m_levelBackgroundStatus = nullptr;
    ui::Slider* m_sliders[6] = {};
    ui::Label* m_valueLabels[6] = {};
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCMenuItemToggler* m_flipXToggle = nullptr;
    CCMenuItemToggler* m_flipYToggle = nullptr;
    CCMenuItemToggler* m_bgToggle = nullptr;
    CCMenuItem* m_bgQualityButton = nullptr;
    ui::Label* m_bgQualityLabel = nullptr;
    CCMenuItemToggler* m_ballToggle = nullptr;
    CCMenuItemToggler* m_hideLevelToggle = nullptr;
    CCMenuItemToggler* m_hideEditorToggle = nullptr;

    bool init();
    ~OverlayPopup() override;
    void addSliderRow(int page, int idx, char const* name, float y);
    CCMenuItemToggler* addToggle(int page, std::string const& text, SEL_MenuHandler cb, float x, float y, float maxW = 118.f);
    CCMenuItem* addButton(int page, std::string const& text, ui::Style style, SEL_MenuHandler cb, float x, float y, float w = 108.f, float h = 28.f);
    void switchTab(int t);
    void buildSettings();
    void buildBackgrounds();
    CCMenuItem* addSubButton(int sub, std::string const& text, ui::Style style, SEL_MenuHandler cb, float x, float y, float w, float h);
    CCMenuItemToggler* addSubToggle(int sub, std::string const& text, SEL_MenuHandler cb, float x, float y, float maxW);
    void addSetRow(int sub, int idx, char const* name, float y);
    void applySetting(int idx, float t);
    void applyChannel(int ch, float t);
    void syncColor(bool setHex);
    void refreshSub();
    void scheduleRebuild();
    void doRebuild(float);
    void onSub(CCObject*);
    void onTarget(CCObject*);
    void onHexApply(CCObject*);
    void onPalette(CCObject*);
    void onPickMenuBackground(CCObject*);
    void onPickLevelBackground(CCObject*);
    void onClearMenuBackground(CCObject*);
    void onClearLevelBackground(CCObject*);
    void onResetTheme(CCObject*);
    void onGlowToggle(CCObject*);
    void onAnimToggle(CCObject*);
    void onPreviewAnim(CCObject*);
    void syncUI();
    void onTab(CCObject*);
    void applySlider(int idx, float t);
    void onPick(CCObject*);
    void onPickVideo(CCObject*);
    void onEnable(CCObject*);
    void onFlipX(CCObject*);
    void onFlipY(CCObject*);
    void onBg(CCObject*);
    void onBgQuality(CCObject*);
    void onBall(CCObject*);
    void onHideLevel(CCObject*);
    void onHideEditor(CCObject*);
    void onRatio(CCObject*);
    void onCrop(CCObject*);
    void onBrush(CCObject*);
    void onEditMode(CCObject*);
    void onReset(CCObject*);
    void onVideoPlay(CCObject*);
    void onVideoMute(CCObject*);
    void onVideoTrimStart(CCObject*);
    void onVideoTrimEnd(CCObject*);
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
    static void reopenIfOpen();
    void onClose(CCObject*) override;
};
