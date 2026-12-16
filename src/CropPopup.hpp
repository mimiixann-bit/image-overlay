#pragma once
#include <Geode/Geode.hpp>
using namespace geode::prelude;

class CropPopup : public Popup {
protected:
    std::vector<Slider*> m_sliders;
    std::vector<CCLabelBMFont*> m_valueLabels;
    CCLabelBMFont* m_selLabel = nullptr;

    bool init();
    ~CropPopup() override;
    void syncUI();
    void onSlider(CCObject*);
    void onApply(CCObject*);
    void onResetCrop(CCObject*);
    void onCancel(CCObject*);
public:
    static CropPopup* create();
    static void toggle();
    static void closeIfOpen();
    void onClose(CCObject*) override;
};
