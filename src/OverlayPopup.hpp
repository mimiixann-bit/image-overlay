#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
using namespace geode::prelude;

class OverlayPopup : public Popup {
protected:
    async::TaskHolder<Result<std::optional<std::filesystem::path>>> m_pickTask;
    CCLabelBMFont* m_fileLabel = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    std::vector<Slider*> m_sliders;
    std::vector<CCLabelBMFont*> m_valueLabels;
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCMenuItemToggler* m_flipXToggle = nullptr;
    CCMenuItemToggler* m_flipYToggle = nullptr;
    CCMenuItemToggler* m_bgToggle = nullptr;

    bool init();
    ~OverlayPopup() override;
    void addSliderRow(int idx, char const* name, float y);
    void addToggle(CCMenuItemToggler*& out, char const* text, SEL_MenuHandler cb, float x);
    void addButton(char const* text, SEL_MenuHandler cb, float x, float y);
    void syncUI();
    void onSlider(CCObject*);
    void onPick(CCObject*);
    void onEnable(CCObject*);
    void onFlipX(CCObject*);
    void onFlipY(CCObject*);
    void onBg(CCObject*);
    void onRatio(CCObject*);
    void onCrop(CCObject*);
    void onKeyboard(CCObject*);
    void onReset(CCObject*);
public:
    static OverlayPopup* create();
};
