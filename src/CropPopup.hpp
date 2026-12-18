#pragma once
#include <Geode/Geode.hpp>
#include "Ui.hpp"
using namespace geode::prelude;

class CropPopup : public Popup {
protected:
    std::vector<ui::Slider*> m_sliders;
    std::vector<ui::Label*> m_valueLabels;
    ui::Label* m_selLabel = nullptr;

    bool init();
    ~CropPopup() override;
    void syncUI();
    void applySlider(int idx, float t);
    void onApply(CCObject*);
    void onResetCrop(CCObject*);
    void onCancel(CCObject*);
public:
    static CropPopup* create();
    static void toggle();
    static void closeIfOpen();
    void onClose(CCObject*) override;
};
