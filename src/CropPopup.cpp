#include "CropPopup.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <algorithm>

static CropPopup* s_cropCurrent = nullptr;

namespace {
    char const* kNames[4] = {"Left", "Right", "Top", "Bottom"};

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
        lang::alert(lang::tr("Not active"), lang::tr("Pick an image and enable it first."));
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
    const float W = 360.f, H = 268.f;
    if (!Popup::init(W, H)) return false;
    m_noElasticity = true;
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    m_closeBtn->setEnabled(false);
    auto size = m_mainLayer->getContentSize();
    auto mgr = ImageOverlay::get();

    m_mainLayer->addChild(ui::panel(size), -10);
    auto title = ui::Label::create(lang::tr("Crop Image"), 16.f, ui::kText(), 0.f, ui::Align::Left, true);
    title->setAnchorPoint({0.f, 0.5f});
    title->setPosition({20.f, H - 22.f});
    title->fitWidth(250.f);
    m_mainLayer->addChild(title);
    auto closeBtn = ui::makeItem(ui::closeIcon(24.f), this, menu_selector(CropPopup::onClose));
    closeBtn->setPosition({W - 26.f, H - 26.f});
    m_buttonMenu->addChild(closeBtn);

    auto info = ui::Label::create(lang::tr("Yellow line = area that is kept"), 11.f, ui::kSubtext());
    info->fitWidth(W - 40.f);
    info->setAnchorPoint({0.f, 0.5f});
    info->setPosition({20.f, H - 46.f});
    m_mainLayer->addChild(info);

    auto card = ui::roundRect({W - 24.f, 118.f}, ui::rad(118.f, 22.f), {255, 255, 255, 9}, 1.f, ui::kLine());
    card->setPosition({12.f, H - 62.f - 118.f});
    m_mainLayer->addChild(card, -9);

    for (int i = 0; i < 4; i++) {
        float y = H - 82.f - i * 28.f;
        auto label = ui::Label::create(lang::tr(kNames[i]), 12.f, ui::kText());
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({24.f, y});
        label->fitWidth(72.f);
        m_mainLayer->addChild(label);

        auto slider = ui::Slider::create(170.f, m_buttonMenu->getTouchPriority());
        slider->setPosition({size.width / 2.f + 10.f, y});
        slider->onChange = [this, i](float t) { this->applySlider(i, t); };
        m_mainLayer->addChild(slider);
        m_sliders.push_back(slider);

        auto val = ui::Label::create("", 11.5f, ui::kText(), 0.f, ui::Align::Right, true);
        val->setAnchorPoint({1.f, 0.5f});
        val->setPosition({size.width - 24.f, y});
        m_mainLayer->addChild(val);
        m_valueLabels.push_back(val);
    }

    m_selLabel = ui::Label::create("", 11.f, ui::kSubtext());
    m_selLabel->fitWidth(W - 40.f);
    m_selLabel->setPosition({size.width / 2.f, 78.f});
    m_mainLayer->addChild(m_selLabel);

    auto mk = [&](std::string const& text, SEL_MenuHandler cb, float x, ui::Style st) {
        auto btn = ui::makeItem(ui::buttonNode(text, 100.f, 30.f, st, 12.f), this, cb);
        btn->setPosition({x, 46.f});
        m_buttonMenu->addChild(btn);
    };
    mk(lang::tr("Apply"), menu_selector(CropPopup::onApply), 62.f, ui::Style::Primary);
    mk(lang::tr("Reset Crop"), menu_selector(CropPopup::onResetCrop), 180.f, ui::Style::Secondary);
    mk(lang::tr("Cancel"), menu_selector(CropPopup::onCancel), 298.f, ui::Style::Ghost);

    auto tip = ui::Label::create(lang::tr("Move keys adjust, rotate keys switch side (Shift = fine)"), 10.f, ui::kSubtext());
    tip->setOpacity(190);
    tip->fitWidth(W - 28.f);
    tip->setPosition({size.width / 2.f, 16.f});
    m_mainLayer->addChild(tip);

    ui::popIn(m_mainLayer);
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

void CropPopup::applySlider(int i, float t) {
    if (i < 0 || i > 3) return;
    auto mgr = ImageOverlay::get();
    float* pc = mgr->pendingCrop();
    pc[i] = std::clamp(t * 0.9f, 0.f, 0.9f);
    int other = i ^ 1;
    if (pc[i] + pc[other] > 0.95f) pc[i] = 0.95f - pc[other];
    mgr->cropSel = i;
    mgr->cropPreviewChanged();
    m_valueLabels[i]->setString(fmt::format("{:.0f}%", pc[i] * 100.f).c_str());
    m_selLabel->setString(lang::trf("Selected side: {}", lang::tr(kNames[i])).c_str());
}

void CropPopup::onApply(CCObject*) {
    Ref<CropPopup> self = this;
    lang::confirm(
        lang::tr("Crop Warning"),
        lang::tr("After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?"),
        lang::tr("Cancel"), lang::tr("Crop"),
        [self]() {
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
