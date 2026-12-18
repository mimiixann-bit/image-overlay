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
    const float W = 400.f, H = 304.f;
    if (!Popup::init(W, H)) return false;
    // tampilan GD bawaan disembunyikan; seluruh GUI digambar oleh komponen ui::
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    m_closeBtn->setEnabled(false);
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    m_mainLayer->addChild(ui::panel(size), -10);
    auto card = ui::roundRect({W - 24.f, 182.f}, 12.f, {255, 255, 255, 9}, 1.f, ui::kLine());
    card->setPosition({12.f, 8.f});
    m_mainLayer->addChild(card, -9);

    auto title = ui::Label::create("Image Overlay", 16.f, ui::kText(), 0.f, ui::Align::Left, true);
    title->setAnchorPoint({0.f, 0.5f});
    title->setPosition({20.f, H - 20.f});
    m_mainLayer->addChild(title);
    auto sub = ui::Label::create("by mimiixann", 10.f, ui::kSubtext());
    sub->setAnchorPoint({0.f, 0.5f});
    sub->setPosition({20.f, H - 35.f});
    m_mainLayer->addChild(sub);
    auto closeBtn = ui::makeItem(ui::closeIcon(24.f), this, menu_selector(OverlayPopup::onClose));
    closeBtn->setPosition({W - 26.f, H - 26.f});
    m_buttonMenu->addChild(closeBtn);

    // ---- tab ----
    char const* tabNames[kTabs] = {"Image", "Adjust", "Display", "Info"};
    for (int i = 0; i < kTabs; i++) {
        auto txt = lang::tr(tabNames[i]);
        m_tabs[i] = CCMenuItemToggler::create(ui::tabNode(txt, 88.f, 26.f, false), ui::tabNode(txt, 88.f, 26.f, true), this, menu_selector(OverlayPopup::onTab));
        m_tabs[i]->setTag(i);
        m_tabs[i]->setPosition({size.width / 2.f + (i - 1.5f) * 94.f, H - 59.f});
        m_buttonMenu->addChild(m_tabs[i]);
        m_pages[i] = CCNode::create();
        m_mainLayer->addChild(m_pages[i]);
    }

    // ---- baris layer ----
    float ly = H - 93.f;
    auto bL = ui::makeItem(ui::arrowIcon(true, 22.f), this, menu_selector(OverlayPopup::onLayerPrev));
    bL->setPosition({30.f, ly});
    m_buttonMenu->addChild(bL);
    auto bR = ui::makeItem(ui::arrowIcon(false, 22.f), this, menu_selector(OverlayPopup::onLayerNext));
    bR->setPosition({170.f, ly});
    m_buttonMenu->addChild(bR);
    m_layerLabel = ui::Label::create("", 12.5f, ui::kText(), 0.f, ui::Align::Center, true);
    m_layerLabel->setPosition({100.f, ly});
    m_mainLayer->addChild(m_layerLabel);
    {
        auto nb = ui::makeItem(ui::buttonNode(lang::tr("New"), 70.f, 26.f, ui::Style::Primary), this, menu_selector(OverlayPopup::onLayerNew));
        nb->setPosition({262.f, ly});
        m_buttonMenu->addChild(nb);
        auto db = ui::makeItem(ui::buttonNode(lang::tr("Delete"), 70.f, 26.f, ui::Style::Danger), this, menu_selector(OverlayPopup::onLayerDelete));
        db->setPosition({342.f, ly});
        m_buttonMenu->addChild(db);
    }

    // ===== Tab 0: Image =====
    m_fileLabel = ui::Label::create("", 11.f, ui::kSubtext());
    m_fileLabel->fitWidth(352.f);
    m_fileLabel->setPosition({size.width / 2.f, 174.f});
    m_pages[0]->addChild(m_fileLabel);
    this->addButton(0, lang::tr("Pick Image"), ui::Style::Primary, menu_selector(OverlayPopup::onPick), size.width / 2.f, 146.f, 170.f, 30.f);
    m_enableToggle = this->addToggle(0, lang::tr("Enable"), menu_selector(OverlayPopup::onEnable), 24.f, 112.f);
    m_bgToggle = this->addToggle(0, lang::tr("Remove BG"), menu_selector(OverlayPopup::onBg), 208.f, 112.f);
    this->addSliderRow(0, 5, "BG transp.", 82.f);
    this->addButton(0, lang::tr("Ratio"), ui::Style::Secondary, menu_selector(OverlayPopup::onRatio), 76.f, 50.f);
    this->addButton(0, lang::tr("Crop"), ui::Style::Secondary, menu_selector(OverlayPopup::onCrop), 200.f, 50.f);
    this->addButton(0, lang::tr("Brush"), ui::Style::Secondary, menu_selector(OverlayPopup::onBrush), 324.f, 50.f);
    m_statusLabel = ui::Label::create("", 10.5f, ui::kSubtext());
    m_statusLabel->fitWidth(352.f);
    m_statusLabel->setPosition({size.width / 2.f, 22.f});
    m_pages[0]->addChild(m_statusLabel);

    // ===== Tab 1: Adjust =====
    char const* names[5] = {"Size", "Tilt", "Pos X", "Pos Y", "Opacity"};
    for (int i = 0; i < 5; i++) this->addSliderRow(1, i, names[i], 172.f - i * 24.f);
    m_flipXToggle = this->addToggle(1, lang::tr("Flip H"), menu_selector(OverlayPopup::onFlipX), 24.f, 52.f);
    m_flipYToggle = this->addToggle(1, lang::tr("Flip V"), menu_selector(OverlayPopup::onFlipY), 208.f, 52.f);
    this->addButton(1, lang::tr("Edit Mode"), ui::Style::Secondary, menu_selector(OverlayPopup::onEditMode), 124.f, 24.f, 140.f, 24.f);
    this->addButton(1, lang::tr("Reset"), ui::Style::Danger, menu_selector(OverlayPopup::onReset), 276.f, 24.f, 140.f, 24.f);

    // ===== Tab 2: Display =====
    m_hideLevelToggle = this->addToggle(2, lang::tr("Hide in level"), menu_selector(OverlayPopup::onHideLevel), 24.f, 164.f, 290.f);
    m_hideEditorToggle = this->addToggle(2, lang::tr("Hide in creator"), menu_selector(OverlayPopup::onHideEditor), 24.f, 130.f, 290.f);
    m_ballToggle = this->addToggle(2, lang::tr("Floating ball"), menu_selector(OverlayPopup::onBall), 24.f, 96.f, 290.f);
    this->addButton(2, lang::tr("Layer up"), ui::Style::Secondary, menu_selector(OverlayPopup::onLayerUp), 118.f, 48.f, 160.f, 28.f);
    this->addButton(2, lang::tr("Layer down"), ui::Style::Secondary, menu_selector(OverlayPopup::onLayerDown), 282.f, 48.f, 160.f, 28.f);

    // ===== Tab 3: Info =====
    auto info = ui::Label::create(lang::tr("All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default."),
        11.f, ui::kText(), size.width - 48.f);
    info->setAnchorPoint({0.f, 1.f});
    info->setPosition({24.f, 184.f});
    {
        float ih = info->getContentSize().height;
        if (ih > 84.f) info->setScale(84.f / ih);
    }
    m_pages[3]->addChild(info);

    auto langTitle = ui::Label::create(lang::tr("Language:"), 12.f, ui::kSubtext(), 0.f, ui::Align::Left, true);
    langTitle->setAnchorPoint({0.f, 0.5f});
    langTitle->setPosition({24.f, 90.f});
    langTitle->fitWidth(200.f);
    m_pages[3]->addChild(langTitle);

    char const* langLabels[5] = {"English", "Indonesia", "Español", "Português", "Русский"};
    float lx[5] = {76.f, 200.f, 324.f, 138.f, 262.f};
    float lyPos[5] = {62.f, 62.f, 62.f, 26.f, 26.f};
    int curLang = lang::index();
    for (int i = 0; i < 5; i++) {
        auto spr = ui::buttonNode(langLabels[i], 112.f, 28.f, i == curLang ? ui::Style::Primary : ui::Style::Secondary, 12.5f);
        auto btn = ui::makeItem(spr, this, menu_selector(OverlayPopup::onLanguage));
        btn->setTag(i);
        btn->setPosition({lx[i], lyPos[i]});
        m_buttonMenu->addChild(btn);
        m_pageItems[3].push_back(btn);
    }

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };
    s_current = this;

    this->syncUI();
    this->switchTab(s_lastTab);
    return true;
}

void OverlayPopup::addSliderRow(int page, int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = ui::Label::create(lang::tr(name), 12.f, ui::kText());
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({24.f, y});
    label->fitWidth(88.f);
    m_pages[page]->addChild(label);

    auto slider = ui::Slider::create(190.f, m_buttonMenu->getTouchPriority());
    slider->setPosition({216.f, y});
    slider->onChange = [this, idx](float t) { this->applySlider(idx, t); };
    m_pages[page]->addChild(slider);
    m_sliders[idx] = slider;

    auto val = ui::Label::create("", 11.5f, ui::kText(), 0.f, ui::Align::Right, true);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 24.f, y});
    val->fitWidth(56.f);
    m_pages[page]->addChild(val);
    m_valueLabels[idx] = val;
}

CCMenuItemToggler* OverlayPopup::addToggle(int page, std::string const& text, SEL_MenuHandler cb, float x, float y, float maxW) {
    auto t = CCMenuItemToggler::create(ui::switchNode(false), ui::switchNode(true), this, cb);
    t->setPosition({x + 26.f, y});   // x = tepi kiri switch
    m_buttonMenu->addChild(t);
    m_pageItems[page].push_back(t);
    auto l = ui::Label::create(text, 12.f, ui::kText());
    l->setAnchorPoint({0.f, 0.5f});
    l->setPosition({x + 60.f, y});
    l->fitWidth(maxW);
    m_pages[page]->addChild(l);
    return t;
}

CCMenuItem* OverlayPopup::addButton(int page, std::string const& text, ui::Style style, SEL_MenuHandler cb, float x, float y, float w, float h) {
    auto btn = ui::makeItem(ui::buttonNode(text, w, h, style, 12.f), this, cb);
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

void OverlayPopup::applySlider(int i, float t) {
    if (i < 0 || i > 5) return;
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    float v = fromSlider(i, t);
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
        lang::alert(lang::tr("No image yet"), lang::tr("Pick an image first."));
        return;
    }
    mgr->cycleRatio();
    this->syncUI();
}

void OverlayPopup::onCrop(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        lang::alert(lang::tr("Not active"), lang::tr("Pick an image and enable it first."));
        return;
    }
    this->onClose(nullptr);
    CropPopup::create()->show();
}

void OverlayPopup::onBrush(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        lang::alert(lang::tr("Not active"), lang::tr("Pick an image and enable it first."));
        return;
    }
    this->onClose(nullptr);
    mgr->beginBrush();
}

void OverlayPopup::onEditMode(CCObject*) {
    auto mgr = ImageOverlay::get();
    if (!mgr->hasSprite()) {
        lang::alert(lang::tr("Not active"), lang::tr("Pick an image and enable it first."));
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
