#include "OverlayPopup.hpp"
#include "CropPopup.hpp"
#include "ImageOverlay.hpp"
#include <algorithm>
#include <cmath>

namespace {
    // idx: 0 ukuran, 1 putar, 2 x, 3 y, 4 transparan, 5 toleransi bg
    struct Range { float lo, hi; };
    constexpr Range R[6] = { {0.1f, 5.f}, {-180.f, 180.f}, {0.f, 1.f}, {0.f, 1.f}, {0.05f, 1.f}, {0.f, 100.f} };

    float getVal(OverlayState& s, int i) {
        switch (i) {
            case 0: return s.scale;
            case 1: return s.rotation;
            case 2: return s.x;
            case 3: return s.y;
            case 4: return s.opacity;
            default: return (float)s.bgTol;
        }
    }
    float toSlider(int i, float v) { return (v - R[i].lo) / (R[i].hi - R[i].lo); }
    float fromSlider(int i, float t) { return R[i].lo + t * (R[i].hi - R[i].lo); }
    std::string fmtVal(int i, float v) {
        switch (i) {
            case 0: return fmt::format("{:.2f}x", v);
            case 1: return fmt::format("{:.0f}", v);
            case 5: return fmt::format("{:.0f}", v);
            default: return fmt::format("{:.0f}%", v * 100.f);
        }
    }
}

OverlayPopup* OverlayPopup::create() {
    auto ret = new OverlayPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

OverlayPopup::~OverlayPopup() {
    auto mgr = ImageOverlay::get();
    mgr->onChange = nullptr;
    mgr->addKeyUser(-1);
}

bool OverlayPopup::init() {
    if (!Popup::init(380.f, 360.f)) return false;
    this->setTitle("Image Overlay");
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    m_fileLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_fileLabel->setScale(0.6f);
    m_fileLabel->setAnchorPoint({0.f, 0.5f});
    m_fileLabel->setPosition({20.f, size.height - 50.f});
    m_mainLayer->addChild(m_fileLabel);

    auto pickBtn = CCMenuItemSpriteExtra::create(
        ButtonSprite::create("Pilih Gambar", "goldFont.fnt", "GJ_button_01.png", 0.7f),
        this, menu_selector(OverlayPopup::onPick));
    pickBtn->setPosition({size.width - 80.f, size.height - 50.f});
    m_buttonMenu->addChild(pickBtn);

    char const* names[6] = {"Ukuran", "Miring", "Posisi X", "Posisi Y", "Transparan", "Toleransi BG"};
    for (int i = 0; i < 6; i++)
        this->addSliderRow(i, names[i], size.height - 85.f - i * 27.f);

    this->addToggle(m_enableToggle, "Aktifkan", menu_selector(OverlayPopup::onEnable), 55.f);
    this->addToggle(m_flipXToggle, "Flip H", menu_selector(OverlayPopup::onFlipX), 145.f);
    this->addToggle(m_flipYToggle, "Flip V", menu_selector(OverlayPopup::onFlipY), 235.f);
    this->addToggle(m_bgToggle, "Hapus BG", menu_selector(OverlayPopup::onBg), 325.f);

    this->addButton("Rasio", menu_selector(OverlayPopup::onRatio), 60.f, 52.f);
    this->addButton("Crop", menu_selector(OverlayPopup::onCrop), 140.f, 52.f);
    this->addButton("Keyboard", menu_selector(OverlayPopup::onKeyboard), 235.f, 52.f);
    this->addButton("Reset", menu_selector(OverlayPopup::onReset), 320.f, 52.f);

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_statusLabel->setScale(0.55f);
    m_statusLabel->setPosition({size.width / 2.f, 22.f});
    m_mainLayer->addChild(m_statusLabel);

    auto credit = CCLabelBMFont::create("by mimiixann", "chatFont.fnt");
    credit->setScale(0.45f);
    credit->setOpacity(150);
    credit->setPosition({size.width - 45.f, 10.f});
    m_mainLayer->addChild(credit);

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };

    this->syncUI();
    return true;
}

void OverlayPopup::addSliderRow(int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = CCLabelBMFont::create(name, "bigFont.fnt");
    label->setScale(0.38f);
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({16.f, y});
    m_mainLayer->addChild(label);

    auto slider = Slider::create(this, menu_selector(OverlayPopup::onSlider), 0.7f);
    slider->m_touchLogic->m_thumb->setTag(idx);
    slider->setPosition({size.width / 2.f + 28.f, y});
    m_mainLayer->addChild(slider);
    m_sliders.push_back(slider);

    auto val = CCLabelBMFont::create("", "chatFont.fnt");
    val->setScale(0.6f);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 14.f, y});
    m_mainLayer->addChild(val);
    m_valueLabels.push_back(val);
}

void OverlayPopup::addToggle(CCMenuItemToggler*& out, char const* text, SEL_MenuHandler cb, float x) {
    out = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.6f);
    out->setPosition({x, 112.f});
    m_buttonMenu->addChild(out);
    auto l = CCLabelBMFont::create(text, "bigFont.fnt");
    l->setScale(0.33f);
    l->setPosition({x, 90.f});
    m_buttonMenu->addChild(l);
}

void OverlayPopup::addButton(char const* text, SEL_MenuHandler cb, float x, float y) {
    auto btn = CCMenuItemSpriteExtra::create(
        ButtonSprite::create(text, "goldFont.fnt", "GJ_button_01.png", 0.6f), this, cb);
    btn->setPosition({x, y});
    m_buttonMenu->addChild(btn);
}

void OverlayPopup::syncUI() {
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    m_fileLabel->setString(s.file.empty() ? "Belum ada gambar" : s.file.c_str());
    for (int i = 0; i < 6; i++) {
        float v = getVal(s, i);
        m_sliders[i]->setValue(toSlider(i, v));
        m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    }
    m_enableToggle->toggle(s.enabled);
    m_flipXToggle->toggle(s.flipX);
    m_flipYToggle->toggle(s.flipY);
    m_bgToggle->toggle(s.bgRemove);
    m_statusLabel->setString(fmt::format(
        "Rasio: {} | Crop: {} | F8 = Mode Edit keyboard",
        mgr->ratioName(), mgr->hasCrop() ? "aktif" : "tidak ada").c_str());
}

void OverlayPopup::onSlider(CCObject* sender) {
    auto thumb = static_cast<SliderThumb*>(sender);
    int i = thumb->getTag();
    if (i < 0 || i > 5) return;
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    float v = fromSlider(i, thumb->getValue());
    switch (i) {
        case 0: s.scale = v; break;
        case 1: s.rotation = v; break;
        case 2: s.x = v; break;
        case 3: s.y = v; break;
        case 4: s.opacity = v; break;
        default: mgr->setBgTolerance((int)std::round(v)); break;
    }
    m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    mgr->refresh();
    mgr->save();
}

void OverlayPopup::onPick(CCObject*) {
    file::FilePickOptions opts;
    opts.filters.push_back({"Gambar", {"*.png", "*.jpg", "*.jpeg"}});
    m_pickTask.spawn(
        file::pick(file::PickMode::OpenFile, opts),
        [this](Result<std::optional<std::filesystem::path>> result) {
            if (result.isOk()) {
                auto opt = result.unwrap();
                if (opt) {
                    ImageOverlay::get()->importImage(*opt);
                    this->syncUI();
                }
            }
        }
    );
}

void OverlayPopup::onEnable(CCObject* sender) {
    bool on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ImageOverlay::get()->setEnabled(on);
    this->syncUI();
}

void OverlayPopup::onFlipX(CCObject* sender) {
    auto mgr = ImageOverlay::get();
    mgr->state().flipX = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    mgr->refresh(); mgr->save();
}

void OverlayPopup::onFlipY(CCObject* sender) {
    auto mgr = ImageOverlay::get();
    mgr->state().flipY = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    mgr->refresh(); mgr->save();
}

void OverlayPopup::onBg(CCObject* sender) {
    bool on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ImageOverlay::get()->setBgRemove(on);
    this->syncUI();
}

void OverlayPopup::onRatio(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasImage()) {
        FLAlertLayer::create("Belum ada gambar", "Pilih gambar dulu.", "OK")->show();
        return;
    }
    mgr->cycleRatio();
    this->syncUI();
}

void OverlayPopup::onCrop(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasImage() || !mgr->state().enabled) {
        FLAlertLayer::create("Belum aktif", "Pilih gambar dan aktifkan dulu supaya bisa di-crop.", "OK")->show();
        return;
    }
    this->onClose(nullptr);
    CropPopup::create()->show();
}

void OverlayPopup::onKeyboard(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasImage() || !mgr->state().enabled) {
        FLAlertLayer::create("Belum aktif", "Pilih gambar dan aktifkan dulu.", "OK")->show();
        return;
    }
    this->onClose(nullptr);
    mgr->setEditMode(true);
}

void OverlayPopup::onReset(CCObject*) {
    ImageOverlay::get()->resetTransform();
    this->syncUI();
}
