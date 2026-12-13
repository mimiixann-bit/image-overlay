#include "OverlayPopup.hpp"
#include "ImageOverlay.hpp"

namespace {
    // idx: 0 scale, 1 rotasi, 2 x, 3 y, 4 opacity
    struct Range { float lo, hi; };
    constexpr Range R[5] = { {0.1f, 5.f}, {-180.f, 180.f}, {0.f, 1.f}, {0.f, 1.f}, {0.05f, 1.f} };

    float* field(OverlayState& s, int i) {
        switch (i) {
            case 0: return &s.scale;
            case 1: return &s.rotation;
            case 2: return &s.x;
            case 3: return &s.y;
            default: return &s.opacity;
        }
    }
    float toSlider(int i, float v) { return (v - R[i].lo) / (R[i].hi - R[i].lo); }
    float fromSlider(int i, float t) { return R[i].lo + t * (R[i].hi - R[i].lo); }
    std::string fmtVal(int i, float v) {
        switch (i) {
            case 0: return fmt::format("{:.2f}x", v);
            case 1: return fmt::format("{:.0f}°", v);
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

bool OverlayPopup::init() {
    if (!Popup::init(360.f, 270.f)) return false;
    this->setTitle("Image Overlay");
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    // baris atas: nama file + tombol pilih gambar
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

    // slider
    char const* names[5] = {"Ukuran", "Miring", "Posisi X", "Posisi Y", "Transparan"};
    for (int i = 0; i < 5; i++)
        this->addSliderRow(i, names[i], size.height - 85.f - i * 30.f);

    // toggle: aktif, flip H, flip V
    auto addToggle = [&](CCMenuItemToggler*& out, char const* text, SEL_MenuHandler cb, float x) {
        out = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.6f);
        out->setPosition({x, 62.f});
        m_buttonMenu->addChild(out);
        auto l = CCLabelBMFont::create(text, "bigFont.fnt");
        l->setScale(0.35f);
        l->setPosition({x, 40.f});
        m_buttonMenu->addChild(l);
    };
    addToggle(m_enableToggle, "Aktifkan", menu_selector(OverlayPopup::onEnable), 70.f);
    addToggle(m_flipXToggle, "Flip H", menu_selector(OverlayPopup::onFlipX), 180.f);
    addToggle(m_flipYToggle, "Flip V", menu_selector(OverlayPopup::onFlipY), 290.f);

    auto resetBtn = CCMenuItemSpriteExtra::create(
        ButtonSprite::create("Reset", "goldFont.fnt", "GJ_button_06.png", 0.6f),
        this, menu_selector(OverlayPopup::onReset));
    resetBtn->setPosition({size.width / 2.f, 20.f});
    m_buttonMenu->addChild(resetBtn);

    this->syncUI();
    return true;
}

void OverlayPopup::addSliderRow(int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = CCLabelBMFont::create(name, "bigFont.fnt");
    label->setScale(0.4f);
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({18.f, y});
    m_mainLayer->addChild(label);

    auto slider = Slider::create(this, menu_selector(OverlayPopup::onSlider), 0.75f);
    slider->m_touchLogic->m_thumb->setTag(idx);
    slider->setPosition({size.width / 2.f + 25.f, y});
    m_mainLayer->addChild(slider);
    m_sliders.push_back(slider);

    auto val = CCLabelBMFont::create("", "chatFont.fnt");
    val->setScale(0.6f);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 18.f, y});
    m_mainLayer->addChild(val);
    m_valueLabels.push_back(val);
}

void OverlayPopup::syncUI() {
    auto& s = ImageOverlay::get()->state();
    m_fileLabel->setString(s.file.empty() ? "Belum ada gambar" : s.file.c_str());
    for (int i = 0; i < 5; i++) {
        float v = *field(s, i);
        m_sliders[i]->setValue(toSlider(i, v));
        m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    }
    m_enableToggle->toggle(s.enabled);
    m_flipXToggle->toggle(s.flipX);
    m_flipYToggle->toggle(s.flipY);
}

void OverlayPopup::onSlider(CCObject* sender) {
    auto thumb = static_cast<SliderThumb*>(sender);
    int i = thumb->getTag();
    if (i < 0 || i > 4) return;
    auto mgr = ImageOverlay::get();
    float v = fromSlider(i, thumb->getValue());
    *field(mgr->state(), i) = v;
    m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    mgr->refresh();       // update langsung saat digeser = halus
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

void OverlayPopup::onReset(CCObject*) {
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    s.scale = 1.f; s.rotation = 0.f; s.x = 0.5f; s.y = 0.5f;
    s.opacity = 1.f; s.flipX = false; s.flipY = false;
    mgr->refresh(); mgr->save();
    this->syncUI();
}
