#include "CropPopup.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <algorithm>

static CropPopup* s_cropCurrent = nullptr;

namespace {
    char const* kNames[4] = {"Left", "Right", "Top", "Bottom"};

    CCLabelBMFont* mkLabel(std::string const& t, char const* latinFont, float base) {
        auto l = CCLabelBMFont::create(t.c_str(), lang::font(latinFont));
        l->setScale(lang::fs(latinFont, base));
        return l;
    }
}

CropPopup* CropPopup::create() {
    auto ret = new CropPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

void CropPopup::toggle() {
    if (s_cropCurrent) {
        s_cropCurrent->onClose(nullptr);
        return;
    }
    if (!ImageOverlay::get()->hasSprite()) {
        FLAlertLayer::create(lang::tr("Not active").c_str(), lang::tr("Pick an image and enable it first.").c_str(), "OK")->show();
        return;
    }
    if (auto p = CropPopup::create()) p->show();
}

void CropPopup::closeIfOpen() {
    if (s_cropCurrent) s_cropCurrent->onClose(nullptr);
}

CropPopup::~CropPopup() {
    if (s_cropCurrent == this) s_cropCurrent = nullptr;
    auto mgr = ImageOverlay::get();
    mgr->onCropChange = nullptr;
    mgr->endCropEdit();
    mgr->addKeyUser(-1);
}

void CropPopup::onClose(CCObject* sender) {
    if (s_cropCurrent == this) s_cropCurrent = nullptr;
    ImageOverlay::get()->endCropEdit();
    Popup::onClose(sender);
}

bool CropPopup::init() {
    if (!Popup::init(340.f, 270.f)) return false;
    this->setTitle(lang::tr("Crop Image"));
    auto size = m_mainLayer->getContentSize();
    auto mgr = ImageOverlay::get();

    auto info = mkLabel(lang::tr("Yellow line = area that is kept"), "chatFont.fnt", 0.6f);
    info->setPosition({size.width / 2.f, size.height - 45.f});
    m_mainLayer->addChild(info);

    for (int i = 0; i < 4; i++) {
        float y = size.height - 80.f - i * 30.f;
        auto label = mkLabel(lang::tr(kNames[i]), "bigFont.fnt", 0.4f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({16.f, y});
        m_mainLayer->addChild(label);

        auto slider = Slider::create(this, menu_selector(CropPopup::onSlider), 0.65f);
        slider->m_touchLogic->m_thumb->setTag(i);
        slider->setPosition({size.width / 2.f + 28.f, y});
        m_mainLayer->addChild(slider);
        m_sliders.push_back(slider);

        auto val = mkLabel("", "chatFont.fnt", 0.6f);
        val->setAnchorPoint({1.f, 0.5f});
        val->setPosition({size.width - 14.f, y});
        m_mainLayer->addChild(val);
        m_valueLabels.push_back(val);
    }

    m_selLabel = mkLabel("", "chatFont.fnt", 0.55f);
    m_selLabel->setPosition({size.width / 2.f, 98.f});
    m_mainLayer->addChild(m_selLabel);

    auto mk = [&](std::string const& text, SEL_MenuHandler cb, float x, char const* bg) {
        auto spr = ButtonSprite::create(text.c_str(), lang::font("goldFont.fnt"), bg, lang::fs("goldFont.fnt", 0.6f));
        auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
        btn->setPosition({x, 55.f});
        m_buttonMenu->addChild(btn);
    };
    mk(lang::tr("Apply"), menu_selector(CropPopup::onApply), 70.f, "GJ_button_01.png");
    mk(lang::tr("Reset Crop"), menu_selector(CropPopup::onResetCrop), 175.f, "GJ_button_06.png");
    mk(lang::tr("Cancel"), menu_selector(CropPopup::onCancel), 280.f, "GJ_button_04.png");

    auto tip = mkLabel(lang::tr("Move keys adjust, rotate keys switch side (Shift = fine)"), "chatFont.fnt", 0.5f);
    tip->setOpacity(160);
    tip->setPosition({size.width / 2.f, 20.f});
    float w = tip->getContentSize().width * tip->getScale();
    if (w > size.width - 20.f) tip->setScale(tip->getScale() * (size.width - 20.f) / w);
    m_mainLayer->addChild(tip);

    mgr->addKeyUser(1);
    mgr->beginCropEdit();
    mgr->onCropChange = [this]() { this->syncUI(); };
    s_cropCurrent = this;
    this->syncUI();
    return true;
}

void CropPopup::syncUI() {
    auto mgr = ImageOverlay::get();
    float* pc = mgr->pendingCrop();
    for (int i = 0; i < 4; i++) {
        m_sliders[i]->setValue(pc[i] / 0.9f);
        m_valueLabels[i]->setString(fmt::format("{:.0f}%", pc[i] * 100.f).c_str());
    }
    m_selLabel->setString(lang::trf("Selected side: {}", lang::tr(kNames[mgr->cropSel])).c_str());
}

void CropPopup::onSlider(CCObject* sender) {
    auto thumb = static_cast<SliderThumb*>(sender);
    int i = thumb->getTag();
    if (i < 0 || i > 3) return;
    auto mgr = ImageOverlay::get();
    float* pc = mgr->pendingCrop();
    pc[i] = std::clamp(thumb->getValue() * 0.9f, 0.f, 0.9f);
    int other = i ^ 1;
    if (pc[i] + pc[other] > 0.95f) pc[i] = 0.95f - pc[other];
    mgr->cropSel = i;
    mgr->cropPreviewChanged();
    m_valueLabels[i]->setString(fmt::format("{:.0f}%", pc[i] * 100.f).c_str());
    m_selLabel->setString(lang::trf("Selected side: {}", lang::tr(kNames[i])).c_str());
}

void CropPopup::onApply(CCObject*) {
    Ref<CropPopup> self = this;
    createQuickPopup(
        lang::tr("Crop Warning").c_str(),
        lang::tr("After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?"),
        lang::tr("Cancel").c_str(), lang::tr("Crop").c_str(),
        [self](FLAlertLayer*, bool confirmed) {
            if (!confirmed) return;
            ImageOverlay::get()->applyCrop();
            self->onClose(nullptr);
        }
    );
}

void CropPopup::onResetCrop(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->resetCrop();
    mgr->beginCropEdit();
    this->syncUI();
}

void CropPopup::onCancel(CCObject*) {
    this->onClose(nullptr);
}
