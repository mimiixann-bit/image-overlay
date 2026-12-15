#include "CropPopup.hpp"
#include "ImageOverlay.hpp"
#include <algorithm>
#include <cmath>

namespace {
    char const* kNames[4] = {"Kiri", "Kanan", "Atas", "Bawah"};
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

CropPopup::~CropPopup() {
    auto mgr = ImageOverlay::get();
    mgr->onCropChange = nullptr;
    mgr->endCropEdit();
    mgr->addKeyUser(-1);
}

void CropPopup::onClose(CCObject* sender) {
    ImageOverlay::get()->endCropEdit();
    Popup::onClose(sender);
}

bool CropPopup::init() {
    if (!Popup::init(340.f, 270.f)) return false;
    this->setTitle("Crop Gambar");
    auto size = m_mainLayer->getContentSize();
    auto mgr = ImageOverlay::get();

    auto info = CCLabelBMFont::create("Garis kuning = area yang dipertahankan", "chatFont.fnt");
    info->setScale(0.6f);
    info->setPosition({size.width / 2.f, size.height - 45.f});
    m_mainLayer->addChild(info);

    for (int i = 0; i < 4; i++) {
        float y = size.height - 80.f - i * 30.f;
        auto label = CCLabelBMFont::create(kNames[i], "bigFont.fnt");
        label->setScale(0.4f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({16.f, y});
        m_mainLayer->addChild(label);

        auto slider = Slider::create(this, menu_selector(CropPopup::onSlider), 0.65f);
        slider->m_touchLogic->m_thumb->setTag(i);
        slider->setPosition({size.width / 2.f + 22.f, y});
        m_mainLayer->addChild(slider);
        m_sliders.push_back(slider);

        auto val = CCLabelBMFont::create("", "chatFont.fnt");
        val->setScale(0.6f);
        val->setAnchorPoint({1.f, 0.5f});
        val->setPosition({size.width - 14.f, y});
        m_mainLayer->addChild(val);
        m_valueLabels.push_back(val);
    }

    m_selLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_selLabel->setScale(0.55f);
    m_selLabel->setPosition({size.width / 2.f, 98.f});
    m_mainLayer->addChild(m_selLabel);

    auto mk = [&](char const* text, SEL_MenuHandler cb, float x) {
        auto btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create(text, "goldFont.fnt", "GJ_button_01.png", 0.6f), this, cb);
        btn->setPosition({x, 55.f});
        m_buttonMenu->addChild(btn);
    };
    mk("Terapkan", menu_selector(CropPopup::onApply), 70.f);
    mk("Reset Crop", menu_selector(CropPopup::onResetCrop), 170.f);
    mk("Batal", menu_selector(CropPopup::onCancel), 275.f);

    auto tip = CCLabelBMFont::create("Keyboard: 1-4 pilih sisi, panah atur, Shift halus", "chatFont.fnt");
    tip->setScale(0.5f);
    tip->setOpacity(160);
    tip->setPosition({size.width / 2.f, 20.f});
    m_mainLayer->addChild(tip);

    mgr->addKeyUser(1);
    mgr->beginCropEdit();
    mgr->onCropChange = [this]() { this->syncUI(); };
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
    m_selLabel->setString(fmt::format("Sisi dipilih (keyboard): {}", kNames[mgr->cropSel]).c_str());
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
    m_selLabel->setString(fmt::format("Sisi dipilih (keyboard): {}", kNames[i]).c_str());
}

void CropPopup::onApply(CCObject*) {
    Ref<CropPopup> self = this;
    createQuickPopup(
        "Peringatan Crop",
        "Setelah di-crop, <cy>hanya bagian di dalam garis kuning</c> yang ditampilkan.\n"
        "File gambar asli tidak diubah, dan kamu bisa mengembalikannya lewat <cy>Reset Crop</c>.\n\n"
        "Lanjutkan crop?",
        "Batal", "Crop",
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
