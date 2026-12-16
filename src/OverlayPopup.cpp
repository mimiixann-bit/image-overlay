#include "OverlayPopup.hpp"
#include "CropPopup.hpp"
#include "FloatingBall.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <algorithm>
#include <cmath>

static OverlayPopup* s_current = nullptr;
static int s_lastTab = 0;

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
    CCLabelBMFont* mkLabel(std::string const& t, char const* latinFont, float base) {
        auto l = CCLabelBMFont::create(t.c_str(), lang::font(latinFont));
        l->setScale(lang::fs(latinFont, base));
        return l;
    }
    void fit(CCLabelBMFont* l, float maxW) {
        float w = l->getContentSize().width * l->getScale();
        if (w > maxW && w > 0.f) l->setScale(l->getScale() * maxW / w);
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
    if (s_current) { s_current->onClose(nullptr); return; }
    auto mgr = ImageOverlay::get();
    mgr->setEditMode(false);
    mgr->endBrush();
    CropPopup::closeIfOpen();
    if (auto p = OverlayPopup::create()) p->show();
}

void OverlayPopup::closeIfOpen() {
    if (s_current) s_current->onClose(nullptr);
}

void OverlayPopup::reopenIfOpen() {
    if (!s_current) return;
    s_current->onClose(nullptr);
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
    if (!Popup::init(400.f, 360.f)) return false;
    this->setTitle("Image Overlay");
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    auto panel = NineSlice::create("square02_001.png");
    panel->setAnchorPoint({0.5f, 0.5f});
    panel->setContentSize({size.width - 30.f, 247.f});
    panel->setPosition({size.width / 2.f, 15.f + 247.f / 2.f});
    panel->setColor({0, 0, 0});
    panel->setOpacity(110);
    m_mainLayer->addChild(panel, -1);

    // ---- tab ----
    char const* tabNames[kTabs] = {"Image", "Adjust", "Display", "Info"};
    for (int i = 0; i < kTabs; i++) {
        float sc = lang::fs("goldFont.fnt", 0.6f);
        auto txt = lang::tr(tabNames[i]);
        auto off = ButtonSprite::create(txt.c_str(), 84, 84, sc, true, lang::font("goldFont.fnt"), "GJ_button_04.png");
        auto on = ButtonSprite::create(txt.c_str(), 84, 84, sc, true, lang::font("goldFont.fnt"), "GJ_button_01.png");
        m_tabs[i] = CCMenuItemToggler::create(off, on, this, menu_selector(OverlayPopup::onTab));
        m_tabs[i]->setTag(i);
        m_tabs[i]->setPosition({size.width / 2.f + (i - 1.5f) * 92.f, size.height - 48.f});
        m_buttonMenu->addChild(m_tabs[i]);
        m_pages[i] = CCNode::create();
        m_mainLayer->addChild(m_pages[i]);
    }

    // ---- baris layer ----
    float ly = size.height - 80.f;
    auto arrL = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    arrL->setScale(0.55f);
    auto bL = CCMenuItemSpriteExtra::create(arrL, this, menu_selector(OverlayPopup::onLayerPrev));
    bL->setPosition({28.f, ly});
    m_buttonMenu->addChild(bL);
    auto arrR = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    arrR->setScale(0.55f);
    arrR->setFlipX(true);
    auto bR = CCMenuItemSpriteExtra::create(arrR, this, menu_selector(OverlayPopup::onLayerNext));
    bR->setPosition({165.f, ly});
    m_buttonMenu->addChild(bR);
    m_layerLabel = mkLabel("", "bigFont.fnt", 0.4f);
    m_layerLabel->setPosition({96.f, ly});
    m_mainLayer->addChild(m_layerLabel);
    {
        float sc = lang::fs("goldFont.fnt", 0.5f);
        auto nb = CCMenuItemSpriteExtra::create(ButtonSprite::create(lang::tr("New").c_str(), lang::font("goldFont.fnt"), "GJ_button_01.png", sc), this, menu_selector(OverlayPopup::onLayerNew));
        nb->setPosition({245.f, ly});
        m_buttonMenu->addChild(nb);
        auto db = CCMenuItemSpriteExtra::create(ButtonSprite::create(lang::tr("Delete").c_str(), lang::font("goldFont.fnt"), "GJ_button_06.png", sc), this, menu_selector(OverlayPopup::onLayerDelete));
        db->setPosition({335.f, ly});
        m_buttonMenu->addChild(db);
    }

    // ===== Tab 0: Image =====
    m_fileLabel = mkLabel("", "chatFont.fnt", 0.65f);
    m_fileLabel->setPosition({size.width / 2.f, 236.f});
    m_pages[0]->addChild(m_fileLabel);
    this->addButton(0, lang::tr("Pick Image"), "GJ_button_01.png", menu_selector(OverlayPopup::onPick), size.width / 2.f, 202.f);
    m_enableToggle = this->addToggle(0, lang::tr("Enable"), menu_selector(OverlayPopup::onEnable), 55.f, 164.f);
    m_bgToggle = this->addToggle(0, lang::tr("Remove BG"), menu_selector(OverlayPopup::onBg), 215.f, 164.f);
    this->addSliderRow(0, 5, "BG transp.", 124.f);
    this->addButton(0, lang::tr("Ratio"), "GJ_button_02.png", menu_selector(OverlayPopup::onRatio), 80.f, 84.f);
    this->addButton(0, lang::tr("Crop"), "GJ_button_02.png", menu_selector(OverlayPopup::onCrop), 200.f, 84.f);
    this->addButton(0, lang::tr("Brush"), "GJ_button_02.png", menu_selector(OverlayPopup::onBrush), 320.f, 84.f);
    m_statusLabel = mkLabel("", "chatFont.fnt", 0.6f);
    m_statusLabel->setPosition({size.width / 2.f, 44.f});
    m_pages[0]->addChild(m_statusLabel);

    // ===== Tab 1: Adjust =====
    char const* names[5] = {"Size", "Tilt", "Pos X", "Pos Y", "Opacity"};
    for (int i = 0; i < 5; i++) this->addSliderRow(1, i, names[i], 230.f - i * 30.f);
    m_flipXToggle = this->addToggle(1, lang::tr("Flip H"), menu_selector(OverlayPopup::onFlipX), 55.f, 76.f);
    m_flipYToggle = this->addToggle(1, lang::tr("Flip V"), menu_selector(OverlayPopup::onFlipY), 215.f, 76.f);
    this->addButton(1, lang::tr("Edit Mode"), "GJ_button_02.png", menu_selector(OverlayPopup::onEditMode), 120.f, 40.f);
    this->addButton(1, lang::tr("Reset"), "GJ_button_06.png", menu_selector(OverlayPopup::onReset), 290.f, 40.f);

    // ===== Tab 2: Display =====
    m_hideLevelToggle = this->addToggle(2, lang::tr("Hide in level"), menu_selector(OverlayPopup::onHideLevel), 45.f, 226.f, 280.f);
    m_hideEditorToggle = this->addToggle(2, lang::tr("Hide in creator"), menu_selector(OverlayPopup::onHideEditor), 45.f, 190.f, 280.f);
    m_ballToggle = this->addToggle(2, lang::tr("Floating ball"), menu_selector(OverlayPopup::onBall), 45.f, 154.f, 280.f);
    this->addButton(2, lang::tr("Layer up"), "GJ_button_02.png", menu_selector(OverlayPopup::onLayerUp), 115.f, 96.f);
    this->addButton(2, lang::tr("Layer down"), "GJ_button_02.png", menu_selector(OverlayPopup::onLayerDown), 285.f, 96.f);

    // ===== Tab 3: Info =====
    auto info = mkLabel(lang::tr("All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default."), "chatFont.fnt", 0.54f);
    info->setAnchorPoint({0.f, 1.f});
    info->setAlignment(kCCTextAlignmentLeft);
    info->setPosition({28.f, 250.f});
    fit(info, size.width - 56.f);
    m_pages[3]->addChild(info);

    auto langTitle = mkLabel(lang::tr("Language:"), "bigFont.fnt", 0.38f);
    langTitle->setAnchorPoint({0.f, 0.5f});
    langTitle->setPosition({28.f, 148.f});
    fit(langTitle, 130.f);
    m_pages[3]->addChild(langTitle);

    char const* langLabels[5] = {"English", "Indonesia", "Español", "Português", "Русский"};
    float lx[5] = {88.f, 200.f, 312.f, 140.f, 260.f};
    float lyPos[5] = {118.f, 118.f, 118.f, 82.f, 82.f};
    int curLang = lang::index();
    for (int i = 0; i < 5; i++) {
        char const* fnt = (i >= 2) ? "chatFont.fnt" : "goldFont.fnt";
        float sc = (i >= 2) ? 0.55f * 2.2f : 0.55f;
        char const* bg = (i == curLang) ? "GJ_button_01.png" : "GJ_button_04.png";
        auto spr = ButtonSprite::create(langLabels[i], 92, 92, sc, true, fnt, bg);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(OverlayPopup::onLanguage));
        btn->setTag(i);
        btn->setPosition({lx[i], lyPos[i]});
        m_buttonMenu->addChild(btn);
        m_pageItems[3].push_back(btn);
    }

    auto credit = mkLabel("by mimiixann", "chatFont.fnt", 0.55f);
    credit->setOpacity(160);
    credit->setPosition({size.width - 70.f, 30.f});
    m_pages[3]->addChild(credit);

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };
    s_current = this;

    this->syncUI();
    this->switchTab(s_lastTab);
    return true;
}

void OverlayPopup::addSliderRow(int page, int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = mkLabel(lang::tr(name), "bigFont.fnt", 0.38f);
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({28.f, y});
    fit(label, 110.f);
    m_pages[page]->addChild(label);

    auto slider = Slider::create(this, menu_selector(OverlayPopup::onSlider), 0.7f);
    slider->m_touchLogic->m_thumb->setTag(idx);
    slider->setPosition({size.width / 2.f + 45.f, y});
    m_pages[page]->addChild(slider);
    m_sliders[idx] = slider;

    auto val = mkLabel("", "chatFont.fnt", 0.62f);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 28.f, y});
    m_pages[page]->addChild(val);
    m_valueLabels[idx] = val;
}

CCMenuItemToggler* OverlayPopup::addToggle(int page, std::string const& text, SEL_MenuHandler cb, float x, float y, float maxW) {
    auto t = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.7f);
    t->setPosition({x, y});
    m_buttonMenu->addChild(t);
    m_pageItems[page].push_back(t);
    auto l = mkLabel(text, "bigFont.fnt", 0.38f);
    l->setAnchorPoint({0.f, 0.5f});
    l->setPosition({x + 22.f, y});
    fit(l, maxW);
    m_pages[page]->addChild(l);
    return t;
}

CCMenuItem* OverlayPopup::addButton(int page, std::string const& text, char const* bg, SEL_MenuHandler cb, float x, float y) {
    auto spr = ButtonSprite::create(text.c_str(), lang::font("goldFont.fnt"), bg, lang::fs("goldFont.fnt", 0.7f));
    auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
    btn->setPosition({x, y});
    m_buttonMenu->addChild(btn);
    m_pageItems[page].push_back(btn);
    return btn;
}

void OverlayPopup::switchTab(int t) {
    m_tab = t;
    s_lastTab = t;
    for (int p = 0; p < kTabs; p++) {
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
    m_layerLabel->setString(lang::trf("Layer {}/{}", mgr->layerIndex() + 1, mgr->layerCount()).c_str());
    m_fileLabel->setString((s.file.empty() ? lang::tr("No image") : lang::trf("File: {}", s.file)).c_str());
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
    m_hideLevelToggle->toggle(mgr->hideInLevel());
    m_hideEditorToggle->toggle(mgr->hideInEditor());
    m_statusLabel->setString(lang::trf("Ratio: {}  |  Crop: {}",
        lang::tr(mgr->ratioName()), lang::tr(mgr->hasCrop() ? "on" : "none")).c_str());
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
    ImageOverlay::get()->pickImage();
}

void OverlayPopup::onEnable(CCObject* sender) {
    ImageOverlay::get()->setEnabled(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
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
    ImageOverlay::get()->setBgRemove(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
    this->syncUI();
}

void OverlayPopup::onBall(CCObject* sender) {
    FloatingBall::setWanted(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void OverlayPopup::onHideLevel(CCObject* sender) {
    ImageOverlay::get()->setHideInLevel(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void OverlayPopup::onHideEditor(CCObject* sender) {
    ImageOverlay::get()->setHideInEditor(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void OverlayPopup::onRatio(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasImage()) {
        FLAlertLayer::create(lang::tr("No image yet").c_str(), lang::tr("Pick an image first.").c_str(), "OK")->show();
        return;
    }
    mgr->cycleRatio();
    this->syncUI();
}

void OverlayPopup::onCrop(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        FLAlertLayer::create(lang::tr("Not active").c_str(), lang::tr("Pick an image and enable it first.").c_str(), "OK")->show();
        return;
    }
    this->onClose(nullptr);
    CropPopup::create()->show();
}

void OverlayPopup::onBrush(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        FLAlertLayer::create(lang::tr("Not active").c_str(), lang::tr("Pick an image and enable it first.").c_str(), "OK")->show();
        return;
    }
    this->onClose(nullptr);
    mgr->beginBrush();
}

void OverlayPopup::onEditMode(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        FLAlertLayer::create(lang::tr("Not active").c_str(), lang::tr("Pick an image and enable it first.").c_str(), "OK")->show();
        return;
    }
    this->onClose(nullptr);
    mgr->setEditMode(true);
}

void OverlayPopup::onReset(CCObject*) {
    ImageOverlay::get()->resetTransform();
    this->syncUI();
}

void OverlayPopup::onLayerPrev(CCObject*) { auto m = ImageOverlay::get(); m->selectLayer(m->layerIndex() - 1); }
void OverlayPopup::onLayerNext(CCObject*) { auto m = ImageOverlay::get(); m->selectLayer(m->layerIndex() + 1); }
void OverlayPopup::onLayerNew(CCObject*) { ImageOverlay::get()->addLayer(); }
void OverlayPopup::onLayerDelete(CCObject*) { ImageOverlay::get()->removeLayer(); }
void OverlayPopup::onLayerUp(CCObject*) { ImageOverlay::get()->moveLayer(1); }
void OverlayPopup::onLayerDown(CCObject*) { ImageOverlay::get()->moveLayer(-1); }

void OverlayPopup::onLanguage(CCObject* sender) {
    int idx = static_cast<CCNode*>(sender)->getTag();
    lang::setIndex(idx);
    OverlayPopup::reopenIfOpen();
}
