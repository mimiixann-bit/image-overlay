#include "OverlayPopup.hpp"
#include "CropPopup.hpp"
#include "FloatingBall.hpp"
#include "ImageOverlay.hpp"
#include <algorithm>
#include <cmath>

static OverlayPopup* s_current = nullptr;

namespace {
    // idx: 0 ukuran, 1 putar, 2 x, 3 y, 4 transparan, 5 transparansi bg
    struct Range { float lo, hi; };
    constexpr Range R[6] = { {0.1f, 5.f}, {-180.f, 180.f}, {0.f, 1.f}, {0.f, 1.f}, {0.05f, 1.f}, {0.f, 100.f} };

    float getVal(OverlayState& s, int i) {
        switch (i) {
            case 0: return s.scale;
            case 1: return s.rotation;
            case 2: return s.x;
            case 3: return s.y;
            case 4: return s.opacity;
            default: return (float)s.bgTransp;
        }
    }
    float toSlider(int i, float v) { return (v - R[i].lo) / (R[i].hi - R[i].lo); }
    float fromSlider(int i, float t) { return R[i].lo + t * (R[i].hi - R[i].lo); }
    std::string fmtVal(int i, float v) {
        switch (i) {
            case 0: return fmt::format("{:.2f}x", v);
            case 1: return fmt::format("{:.0f}", v);
            case 5: return fmt::format("{:.0f}%", v);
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

void OverlayPopup::toggle() {
    if (ImageOverlay::get()->cropEditing()) return;
    if (s_current) {
        s_current->onClose(nullptr);
        return;
    }
    if (auto p = OverlayPopup::create()) p->show();
}

void OverlayPopup::onClose(CCObject* sender) {
    if (s_current == this) s_current = nullptr;
    Popup::onClose(sender);
}

OverlayPopup::~OverlayPopup() {
    if (s_current == this) s_current = nullptr;
    auto mgr = ImageOverlay::get();
    mgr->onChange = nullptr;
    mgr->addKeyUser(-1);
}

bool OverlayPopup::init() {
    if (!Popup::init(400.f, 330.f)) return false;
    this->setTitle("Image Overlay");
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    // panel gelap di belakang isi tab
    auto panel = NineSlice::create("square02_001.png");
    panel->setAnchorPoint({0.5f, 0.5f});
    panel->setContentSize({size.width - 30.f, size.height - 87.f});
    panel->setPosition({size.width / 2.f, 15.f + (size.height - 87.f) / 2.f});
    panel->setColor({0, 0, 0});
    panel->setOpacity(110);
    m_mainLayer->addChild(panel, -1);

    // tab
    char const* tabNames[3] = {"Gambar", "Atur", "Info"};
    float tabX[3] = {size.width / 2.f - 105.f, size.width / 2.f, size.width / 2.f + 105.f};
    for (int i = 0; i < 3; i++) {
        auto off = ButtonSprite::create(tabNames[i], 90, 90, 0.7f, true, "goldFont.fnt", "GJ_button_04.png");
        auto on = ButtonSprite::create(tabNames[i], 90, 90, 0.7f, true, "goldFont.fnt", "GJ_button_01.png");
        m_tabs[i] = CCMenuItemToggler::create(off, on, this, menu_selector(OverlayPopup::onTab));
        m_tabs[i]->setTag(i);
        m_tabs[i]->setPosition({tabX[i], size.height - 48.f});
        m_buttonMenu->addChild(m_tabs[i]);
        m_pages[i] = CCNode::create();
        m_mainLayer->addChild(m_pages[i]);
    }

    // ===== Tab 0: Gambar =====
    m_fileLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_fileLabel->setScale(0.65f);
    m_fileLabel->setPosition({size.width / 2.f, 236.f});
    m_pages[0]->addChild(m_fileLabel);
    this->addButton(0, "Pilih Gambar", "GJ_button_01.png", menu_selector(OverlayPopup::onPick), size.width / 2.f, 202.f);
    m_enableToggle = this->addToggle(0, "Aktifkan", menu_selector(OverlayPopup::onEnable), 75.f, 162.f);
    m_bgToggle = this->addToggle(0, "Hapus BG", menu_selector(OverlayPopup::onBg), 235.f, 162.f);
    this->addSliderRow(0, 5, "Transparan BG", 124.f);
    this->addButton(0, "Rasio", "GJ_button_02.png", menu_selector(OverlayPopup::onRatio), 120.f, 84.f);
    this->addButton(0, "Crop", "GJ_button_02.png", menu_selector(OverlayPopup::onCrop), 280.f, 84.f);
    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_statusLabel->setScale(0.6f);
    m_statusLabel->setPosition({size.width / 2.f, 44.f});
    m_pages[0]->addChild(m_statusLabel);

    // ===== Tab 1: Atur =====
    char const* names[5] = {"Ukuran", "Miring", "Posisi X", "Posisi Y", "Transparan"};
    for (int i = 0; i < 5; i++)
        this->addSliderRow(1, i, names[i], 230.f - i * 30.f);
    m_flipXToggle = this->addToggle(1, "Flip H", menu_selector(OverlayPopup::onFlipX), 75.f, 76.f);
    m_flipYToggle = this->addToggle(1, "Flip V", menu_selector(OverlayPopup::onFlipY), 235.f, 76.f);
    this->addButton(1, "Keyboard", "GJ_button_02.png", menu_selector(OverlayPopup::onKeyboard), 120.f, 40.f);
    this->addButton(1, "Reset", "GJ_button_06.png", menu_selector(OverlayPopup::onReset), 280.f, 40.f);

    // ===== Tab 2: Info =====
    auto info = CCLabelBMFont::create(
        "Buka menu:  tombol K di PC (bisa diganti di\n"
        "pengaturan mod), atau bola melayang di HP.\n\n"
        "Mode Edit (PC):  tekan F8\n"
        "Panah = geser     + / - = ukuran\n"
        "Q / E = putar     PgUp / PgDn = transparan\n"
        "H / V = flip      B = hapus background\n"
        ", / . = transparansi BG   T = rasio\n"
        "R = reset         Shift = lebih halus",
        "chatFont.fnt");
    info->setScale(0.62f);
    info->setAnchorPoint({0.f, 1.f});
    info->setAlignment(kCCTextAlignmentLeft);
    info->setPosition({32.f, 246.f});
    m_pages[2]->addChild(info);
    m_ballToggle = this->addToggle(2, "Bola melayang", menu_selector(OverlayPopup::onBall), 75.f, 58.f);
    auto credit = CCLabelBMFont::create("by mimiixann", "chatFont.fnt");
    credit->setScale(0.55f);
    credit->setOpacity(160);
    credit->setPosition({size.width - 70.f, 30.f});
    m_pages[2]->addChild(credit);

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };
    s_current = this;

    this->syncUI();
    this->switchTab(0);
    return true;
}

void OverlayPopup::addSliderRow(int page, int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = CCLabelBMFont::create(name, "bigFont.fnt");
    label->setScale(0.38f);
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({30.f, y});
    m_pages[page]->addChild(label);

    auto slider = Slider::create(this, menu_selector(OverlayPopup::onSlider), 0.7f);
    slider->m_touchLogic->m_thumb->setTag(idx);
    slider->setPosition({size.width / 2.f + 40.f, y});
    m_pages[page]->addChild(slider);
    m_sliders[idx] = slider;

    auto val = CCLabelBMFont::create("", "chatFont.fnt");
    val->setScale(0.62f);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 28.f, y});
    m_pages[page]->addChild(val);
    m_valueLabels[idx] = val;
}

CCMenuItemToggler* OverlayPopup::addToggle(int page, char const* text, SEL_MenuHandler cb, float x, float y) {
    auto t = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.7f);
    t->setPosition({x, y});
    m_buttonMenu->addChild(t);
    m_pageItems[page].push_back(t);
    auto l = CCLabelBMFont::create(text, "bigFont.fnt");
    l->setScale(0.38f);
    l->setAnchorPoint({0.f, 0.5f});
    l->setPosition({x + 22.f, y});
    m_pages[page]->addChild(l);
    return t;
}

void OverlayPopup::addButton(int page, char const* text, char const* bg, SEL_MenuHandler cb, float x, float y) {
    auto btn = CCMenuItemSpriteExtra::create(
        ButtonSprite::create(text, "goldFont.fnt", bg, 0.7f), this, cb);
    btn->setPosition({x, y});
    m_buttonMenu->addChild(btn);
    m_pageItems[page].push_back(btn);
}

void OverlayPopup::switchTab(int t) {
    m_tab = t;
    for (int p = 0; p < 3; p++) {
        bool on = (p == t);
        m_pages[p]->setVisible(on);
        for (auto item : m_pageItems[p]) {
            item->setVisible(on);
            item->setEnabled(on);
        }
        m_tabs[p]->toggle(on);
    }
}

void OverlayPopup::onTab(CCObject* sender) {
    this->switchTab(static_cast<CCNode*>(sender)->getTag());
}

void OverlayPopup::syncUI() {
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    m_fileLabel->setString(s.file.empty() ? "Belum ada gambar" : fmt::format("File: {}", s.file).c_str());
    for (int i = 0; i < 6; i++) {
        float v = getVal(s, i);
        m_sliders[i]->setValue(toSlider(i, v));
        m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    }
    m_enableToggle->toggle(s.enabled);
    m_flipXToggle->toggle(s.flipX);
    m_flipYToggle->toggle(s.flipY);
    m_bgToggle->toggle(s.bgRemove);
    m_ballToggle->toggle(FloatingBall::wanted());
    m_statusLabel->setString(fmt::format(
        "Rasio: {}  |  Crop: {}", mgr->ratioName(), mgr->hasCrop() ? "aktif" : "tidak ada").c_str());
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
        default: mgr->setBgTransparency((int)std::round(v)); break;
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

void OverlayPopup::onBall(CCObject* sender) {
    bool on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    FloatingBall::setWanted(on);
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
