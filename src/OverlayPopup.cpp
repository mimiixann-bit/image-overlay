#include "OverlayPopup.hpp"
#include "CropPopup.hpp"
#include "CustomBackground.hpp"
#include "FloatingBall.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include "Community.hpp"
#include <algorithm>
#include <cmath>

static OverlayPopup* s_current = nullptr;
static int s_lastTab = 0;
static int s_lastSub = 0;
static bool s_skipAnim = false;

namespace {
    struct Palette {
        char const* name;
        ccColor3B accent;
        ccColor3B panel;
        ccColor3B text;
        ccColor3B swatches[3];
        bool sakura;
    };

    Palette const kPalettes[] = {
        {"Prism",        {222, 107, 178}, {30, 22, 43}, {255, 245, 252}, {{255, 104, 132}, {255, 221, 110}, {119, 170, 255}}, false},
        {"Daybreak",     {111, 190, 242}, {25, 31, 48}, {247, 246, 255}, {{111, 190, 242}, {241, 164, 196}, {255, 255, 255}}, false},
        {"Cloudburst",   {93, 210, 218},  {20, 35, 46}, {238, 252, 255}, {{115, 193, 255}, {114, 232, 214}, {231, 248, 255}}, false},
        {"Neon garden",  {176, 142, 255}, {29, 26, 43}, {249, 246, 255}, {{255, 224, 105}, {255, 255, 255}, {176, 142, 255}}, false},
        {"Coral reef",   {255, 135, 120}, {42, 27, 34}, {255, 243, 239}, {{255, 128, 96}, {255, 177, 128}, {255, 218, 230}}, false},
        {"Moonlight",    {171, 148, 255}, {24, 27, 45}, {240, 243, 255}, {{230, 120, 173}, {171, 148, 255}, {104, 190, 255}}, false},
        {"Sakura",       {245, 151, 190}, {43, 27, 42}, {255, 241, 248}, {{255, 190, 213}, {255, 232, 239}, {226, 164, 203}}, true},
    };

    bool sameColor(ccColor3B a, ccColor3B b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    }

    bool paletteSelected(Palette const& p) {
        auto const& t = ui::theme();
        return sameColor(t.accent, p.accent) && sameColor(t.panel, p.panel) &&
            sameColor(t.text, p.text) && t.sakura == p.sakura;
    }

    CCNode* paletteNode(Palette const& p, bool selected) {
        constexpr float w = 112.f, h = 40.f;
        auto root = CCNode::create();
        root->setContentSize({w, h});
        root->setAnchorPoint({0.5f, 0.5f});
        if (selected) root->addChild(ui::glow({w, h}, 10.f, p.accent, 0.45f));
        root->addChild(ui::roundRect({w, h}, ui::rad(h, 11.f), ui::kSurface(),
            selected ? 1.5f : 1.f, selected ? ui::kAccent() : ui::kLine()));
        auto label = ui::Label::create(lang::tr(p.name), 10.5f, ui::kText(), w - 18.f, ui::Align::Left, true);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({9.f, 27.f});
        root->addChild(label);
        for (int i = 0; i < 3; i++) {
            auto color = p.swatches[i];
            auto swatch = ui::roundRect({18.f, 7.f}, 3.5f, {color.r, color.g, color.b, 255},
                0.5f, {255, 255, 255, 55});
            swatch->setPosition({10.f + i * 34.f, 6.f});
            root->addChild(swatch);
        }
        return root;
    }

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
    m_noElasticity = true;   // animasi muncul diatur oleh tema (ui::popIn)
    m_sub = s_lastSub;
    // tampilan GD bawaan disembunyikan; seluruh GUI digambar oleh komponen ui::
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    m_closeBtn->setEnabled(false);
    auto mgr = ImageOverlay::get();
    mgr->load();
    auto size = m_mainLayer->getContentSize();

    m_mainLayer->addChild(ui::panel(size), -10);
    auto card = ui::roundRect({W - 24.f, 182.f}, ui::rad(182.f, 22.f), {255, 255, 255, 9}, 1.f, ui::kLine());
    card->setPosition({12.f, 8.f});
    m_mainLayer->addChild(card, -9);
    if (ui::theme().sakura && ui::theme().anim) {
        m_mainLayer->addChild(ui::SakuraEffect::create(size), -8);
    }

    auto title = ui::Label::create("Image Overlay", 16.f, ui::kText(), 0.f, ui::Align::Left, true);
    title->setAnchorPoint({0.f, 0.5f});
    title->setPosition({20.f, H - 20.f});
    m_mainLayer->addChild(title);
    auto sub = ui::Label::create("by mimiixann", 10.f, ui::kSubtext());
    sub->setAnchorPoint({0.f, 0.5f});
    sub->setPosition({20.f, H - 35.f});
    m_mainLayer->addChild(sub);
    ccColor3B spectrum[] = {
        {255, 104, 132}, {255, 177, 105}, {255, 224, 120},
        {107, 215, 164}, {105, 183, 255}, {181, 139, 255}
    };
    for (int i = 0; i < 6; i++) {
        auto segment = ui::roundRect({11.f, 3.f}, 1.5f,
            {spectrum[i].r, spectrum[i].g, spectrum[i].b, 230});
        segment->setPosition({20.f + i * 12.f, H - 48.f});
        m_mainLayer->addChild(segment);
    }
    auto closeBtn = ui::makeItem(ui::closeIcon(24.f), this, menu_selector(OverlayPopup::onClose));
    closeBtn->setPosition({W - 26.f, H - 26.f});
    m_buttonMenu->addChild(closeBtn);

    // ---- tab ----
    char const* tabNames[kTabs] = {"Image", "Adjust", "Display", "Settings", "Backdrop", "AI", "Gallery", "Info"};
    for (int i = 0; i < kTabs; i++) {
        auto txt = lang::tr(tabNames[i]);
        m_tabs[i] = CCMenuItemToggler::create(ui::tabNode(txt, 46.f, 26.f, false, 9.5f), ui::tabNode(txt, 46.f, 26.f, true, 9.5f), this, menu_selector(OverlayPopup::onTab));
        m_tabs[i]->setTag(i);
        m_tabs[i]->setPosition({size.width * (i + 0.5f) / kTabs, H - 59.f});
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
    this->addButton(0, lang::tr("Pick Image"), ui::Style::Primary, menu_selector(OverlayPopup::onPick), 108.f, 146.f, 144.f, 30.f);
    this->addButton(0, lang::tr("Pick Video"), ui::Style::Secondary, menu_selector(OverlayPopup::onPickVideo), 292.f, 146.f, 144.f, 30.f);
    m_enableToggle = this->addToggle(0, lang::tr("Enable"), menu_selector(OverlayPopup::onEnable), 24.f, 112.f);
    m_bgToggle = this->addToggle(0, lang::tr("Remove BG"), menu_selector(OverlayPopup::onBg), 208.f, 112.f);
    this->addSliderRow(0, 5, "BG transp.", 82.f);
    this->addButton(0, lang::tr("Ratio"), ui::Style::Secondary, menu_selector(OverlayPopup::onRatio), 48.f, 50.f, 86.f);
    this->addButton(0, lang::tr("Crop"), ui::Style::Secondary, menu_selector(OverlayPopup::onCrop), 146.f, 50.f, 86.f);
    this->addButton(0, lang::tr("Brush"), ui::Style::Secondary, menu_selector(OverlayPopup::onBrush), 244.f, 50.f, 86.f);
    auto qualityNode = ui::buttonNode("", 100.f, 28.f, ui::Style::Secondary, 10.f);
    m_bgQualityLabel = ui::Label::create("", 9.5f, ui::kText(), 94.f, ui::Align::Center);
    m_bgQualityLabel->setPosition({50.f, 14.f});
    qualityNode->addChild(m_bgQualityLabel);
    m_bgQualityButton = ui::makeItem(qualityNode, this, menu_selector(OverlayPopup::onBgQuality));
    m_bgQualityButton->setPosition({348.f, 50.f});
    m_buttonMenu->addChild(m_bgQualityButton);
    m_pageItems[0].push_back(m_bgQualityButton);
    m_statusLabel = ui::Label::create("", 10.5f, ui::kSubtext());
    m_statusLabel->fitWidth(352.f);
    m_statusLabel->setPosition({size.width / 2.f, 22.f});
    m_pages[0]->addChild(m_statusLabel);

    // ===== Tab 1: Adjust =====
    char const* names[5] = {"Size", "Tilt", "Pos X", "Pos Y", "Opacity"};
    for (int i = 0; i < 5; i++) this->addSliderRow(1, i, names[i], 172.f - i * 24.f);
    m_flipXToggle = this->addToggle(1, lang::tr("Flip H"), menu_selector(OverlayPopup::onFlipX), 24.f, 52.f);
    m_flipYToggle = this->addToggle(1, lang::tr("Flip V"), menu_selector(OverlayPopup::onFlipY), 208.f, 52.f);
    this->addButton(1, lang::tr("Play"), ui::Style::Primary, menu_selector(OverlayPopup::onVideoPlay), 48.f, 24.f, 86.f, 24.f);
    this->addButton(1, lang::tr("Mute"), ui::Style::Secondary, menu_selector(OverlayPopup::onVideoMute), 146.f, 24.f, 86.f, 24.f);
    this->addButton(1, lang::tr("Set Start"), ui::Style::Secondary, menu_selector(OverlayPopup::onVideoTrimStart), 244.f, 24.f, 86.f, 24.f);
    this->addButton(1, lang::tr("Set End"), ui::Style::Secondary, menu_selector(OverlayPopup::onVideoTrimEnd), 342.f, 24.f, 86.f, 24.f);

    // ===== Tab 2: Display =====
    m_hideLevelToggle = this->addToggle(2, lang::tr("Hide in level"), menu_selector(OverlayPopup::onHideLevel), 24.f, 164.f, 290.f);
    m_hideEditorToggle = this->addToggle(2, lang::tr("Hide in creator"), menu_selector(OverlayPopup::onHideEditor), 24.f, 130.f, 290.f);
    m_ballToggle = this->addToggle(2, lang::tr("Floating ball"), menu_selector(OverlayPopup::onBall), 24.f, 96.f, 290.f);
    this->addButton(2, lang::tr("Layer up"), ui::Style::Secondary, menu_selector(OverlayPopup::onLayerUp), 118.f, 48.f, 160.f, 28.f);
    this->addButton(2, lang::tr("Layer down"), ui::Style::Secondary, menu_selector(OverlayPopup::onLayerDown), 282.f, 48.f, 160.f, 28.f);

    // ===== Tab 3: Settings =====
    this->buildSettings();

    // ===== Tab 4: Custom backgrounds =====
    this->buildBackgrounds();

    // ===== Tab 6: AI =====
    auto aiHeading = ui::Label::create(lang::tr("AI Chat"), 13.f, ui::kText(), 0.f, ui::Align::Left, true);
    aiHeading->setAnchorPoint({0.f, 0.5f});
    aiHeading->setPosition({24.f, 174.f});
    m_pages[6]->addChild(aiHeading);
    m_aiStatus = ui::Label::create(lang::tr("Ask about images, overlays, setup, or editing."), 10.5f, ui::kSubtext(), 352.f);
    m_aiStatus->setAnchorPoint({0.f, 1.f});
    m_aiStatus->setPosition({24.f, 148.f});
    m_pages[6]->addChild(m_aiStatus);
    m_aiInput = TextInput::create(286.f, "Type a message...", "chatFont.fnt");
    m_aiInput->setPosition({24.f, 48.f});
    m_aiInput->setTextColor({238, 241, 248, 255});
    m_aiInput->setMaxCharCount(4000);
    m_pages[6]->addChild(m_aiInput);
    this->addButton(6, lang::tr("Send"), ui::Style::Primary, menu_selector(OverlayPopup::onAiSend), 334.f, 48.f, 92.f, 28.f);

    // ===== Tab 7: Community gallery =====
    auto galleryHeading = ui::Label::create(lang::tr("Community Gallery"), 13.f, ui::kText(), 0.f, ui::Align::Left, true);
    galleryHeading->setAnchorPoint({0.f, 0.5f});
    galleryHeading->setPosition({24.f, 174.f});
    m_pages[7]->addChild(galleryHeading);
    m_communityStatus = ui::Label::create("", 10.5f, ui::kSubtext(), 352.f);
    m_communityStatus->setAnchorPoint({0.f, 1.f});
    m_communityStatus->setPosition({24.f, 36.f});
    m_pages[7]->addChild(m_communityStatus);

    m_communityUrlInput = TextInput::create(164.f, "Supabase project URL", "chatFont.fnt");
    m_communityUrlInput->setTextColor({238, 241, 248, 255});
    m_communityUrlInput->setPosition({86.f, 142.f});
    m_communityUrlInput->setString(community::baseUrl());
    m_pages[7]->addChild(m_communityUrlInput);
    m_communityKeyInput = TextInput::create(164.f, "Public / anon key", "chatFont.fnt");
    m_communityKeyInput->setTextColor({238, 241, 248, 255});
    m_communityKeyInput->setPosition({260.f, 142.f});
    m_communityKeyInput->setString(community::anonKey());
    m_pages[7]->addChild(m_communityKeyInput);
    this->addButton(7, lang::tr("Connect"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityConnect), 366.f, 142.f, 62.f, 26.f);

    m_communityEmailInput = TextInput::create(176.f, "Email", "chatFont.fnt");
    m_communityEmailInput->setPosition({104.f, 105.f});
    m_communityEmailInput->setTextColor({238, 241, 248, 255});
    m_pages[7]->addChild(m_communityEmailInput);
    m_communityPasswordInput = TextInput::create(176.f, "Password", "chatFont.fnt");
    m_communityPasswordInput->setPasswordMode(true);
    m_communityPasswordInput->setPosition({288.f, 105.f});
    m_communityPasswordInput->setTextColor({238, 241, 248, 255});
    m_pages[7]->addChild(m_communityPasswordInput);
    this->addButton(7, lang::tr("Sign up"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityRegister), 40.f, 68.f, 70.f, 26.f);
    this->addButton(7, lang::tr("Sign in"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityLogin), 120.f, 68.f, 70.f, 26.f);
    this->addButton(7, lang::tr("Sign out"), ui::Style::Ghost, menu_selector(OverlayPopup::onCommunitySignOut), 200.f, 68.f, 70.f, 26.f);
    this->addButton(7, lang::tr("Browse"), ui::Style::Primary, menu_selector(OverlayPopup::onCommunityBrowse), 280.f, 68.f, 70.f, 26.f);
    this->addButton(7, lang::tr("Upload"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityUpload), 360.f, 68.f, 70.f, 26.f);

    // ===== Tab 5: Info =====
    auto info = ui::Label::create(lang::tr("All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default."),
        11.f, ui::kText(), size.width - 48.f);
    info->setAnchorPoint({0.f, 1.f});
    info->setPosition({24.f, 184.f});
    {
        float ih = info->getContentSize().height;
        if (ih > 84.f) info->setScale(84.f / ih);
    }
    m_pages[5]->addChild(info);

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };
    s_current = this;

    this->syncUI();
    this->switchTab(s_lastTab);
    if (Mod::get()->getSavedValue<bool>("compact_menu", false)) {
        m_mainLayer->setScale(0.78f);
    }
    if (!s_skipAnim) ui::popIn(m_mainLayer);
    s_skipAnim = false;
    return true;
}

void OverlayPopup::buildBackgrounds() {
    auto addRow = [this](char const* title, float centerY, ui::Label*& status,
                         SEL_MenuHandler choose, SEL_MenuHandler clear) {
        auto card = ui::roundRect({368.f, 56.f}, ui::rad(56.f, 12.f), ui::kSurface(), 1.f, ui::kLine());
        card->setPosition({16.f, centerY - 28.f});
        m_pages[4]->addChild(card);

        auto label = ui::Label::create(lang::tr(title), 12.f, ui::kText(), 160.f, ui::Align::Left, true);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({28.f, centerY + 13.f});
        m_pages[4]->addChild(label);

        status = ui::Label::create("", 10.5f, ui::kSubtext(), 160.f);
        status->setAnchorPoint({0.f, 0.5f});
        status->setPosition({28.f, centerY - 9.f});
        m_pages[4]->addChild(status);

        this->addButton(4, lang::tr("Choose"), ui::Style::Primary, choose, 260.f, centerY, 88.f, 25.f);
        this->addButton(4, lang::tr("Clear"), ui::Style::Ghost, clear, 350.f, centerY, 58.f, 25.f);
    };

    auto heading = ui::Label::create(lang::tr("Choose multiple images; one fills each background box."), 11.f, ui::kSubtext());
    heading->setAnchorPoint({0.f, 0.5f});
    heading->fitWidth(352.f);
    heading->setPosition({24.f, 175.f});
    m_pages[4]->addChild(heading);

    addRow("Main menu", 132.f, m_menuBackgroundStatus,
        menu_selector(OverlayPopup::onPickMenuBackground),
        menu_selector(OverlayPopup::onClearMenuBackground));
    addRow("Gameplay and editor", 66.f, m_levelBackgroundStatus,
        menu_selector(OverlayPopup::onPickLevelBackground),
        menu_selector(OverlayPopup::onClearLevelBackground));

    auto note = ui::Label::create(lang::tr("Menu has its own set; gameplay and editor share a set."), 10.f, ui::kSubtext());
    note->fitWidth(352.f);
    note->setPosition({200.f, 22.f});
    m_pages[4]->addChild(note);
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

namespace {
    ccColor3B& targetColor(int t) {
        auto& th = ui::theme();
        return t == 0 ? th.accent : t == 1 ? th.panel : th.text;
    }
    // idx: 0 kebulatan, 1 opasitas panel, 2 kekuatan glow, 3 bounciness
    struct SetRange { float lo, hi; char const* suffix; };
    constexpr SetRange SR[4] = { {1.f, 100.f, ""}, {40.f, 100.f, "%"}, {0.f, 100.f, "%"}, {0.f, 100.f, "%"} };
    int getSetting(int i) {
        auto& t = ui::theme();
        return i == 0 ? t.round : i == 1 ? t.panelAlpha : i == 2 ? t.glowAmt : t.bounce;
    }
    void putSetting(int i, int v) {
        auto& t = ui::theme();
        if (i == 0) t.round = v; else if (i == 1) t.panelAlpha = v; else if (i == 2) t.glowAmt = v; else t.bounce = v;
    }
}

void OverlayPopup::scheduleRebuild() {
    ui::saveTheme();
    this->scheduleOnce(schedule_selector(OverlayPopup::doRebuild), 0.f);
}

void OverlayPopup::doRebuild(float) {
    s_skipAnim = !m_replayAnim;
    FloatingBall::restyle();
    OverlayPopup::reopenIfOpen();
}

CCMenuItem* OverlayPopup::addSubButton(int sub, std::string const& text, ui::Style style, SEL_MenuHandler cb, float x, float y, float w, float h) {
    auto btn = ui::makeItem(ui::buttonNode(text, w, h, style, 12.f), this, cb);
    btn->setPosition({x, y});
    m_buttonMenu->addChild(btn);
    m_subItems[sub].push_back(btn);
    return btn;
}

CCMenuItemToggler* OverlayPopup::addSubToggle(int sub, std::string const& text, SEL_MenuHandler cb, float x, float y, float maxW) {
    auto t = CCMenuItemToggler::create(ui::switchNode(false), ui::switchNode(true), this, cb);
    t->setPosition({x + 26.f, y});
    m_buttonMenu->addChild(t);
    m_subItems[sub].push_back(t);
    auto l = ui::Label::create(text, 12.f, ui::kText());
    l->setAnchorPoint({0.f, 0.5f});
    l->setPosition({x + 60.f, y});
    l->fitWidth(maxW);
    m_subPages[sub]->addChild(l);
    return t;
}

void OverlayPopup::addSetRow(int sub, int idx, char const* name, float y) {
    auto size = m_mainLayer->getContentSize();
    auto label = ui::Label::create(lang::tr(name), 12.f, ui::kText());
    label->setAnchorPoint({0.f, 0.5f});
    label->setPosition({24.f, y});
    label->fitWidth(104.f);
    m_subPages[sub]->addChild(label);

    auto slider = ui::Slider::create(170.f, m_buttonMenu->getTouchPriority());
    slider->setPosition({236.f, y});
    slider->onChange = [this, idx](float t) { this->applySetting(idx, t); };
    slider->onRelease = [this]() { this->scheduleRebuild(); };
    float cur = (getSetting(idx) - SR[idx].lo) / (SR[idx].hi - SR[idx].lo);
    slider->setValue(cur);
    m_subPages[sub]->addChild(slider);
    m_setSliders[idx] = slider;

    auto val = ui::Label::create(fmt::format("{}{}", getSetting(idx), SR[idx].suffix), 11.5f, ui::kText(), 0.f, ui::Align::Right, true);
    val->setAnchorPoint({1.f, 0.5f});
    val->setPosition({size.width - 24.f, y});
    val->fitWidth(52.f);
    m_subPages[sub]->addChild(val);
    m_setVals[idx] = val;
}

void OverlayPopup::applySetting(int idx, float t) {
    int v = (int)std::lround(SR[idx].lo + t * (SR[idx].hi - SR[idx].lo));
    putSetting(idx, v);
    m_setVals[idx]->setString(fmt::format("{}{}", v, SR[idx].suffix).c_str());
}

void OverlayPopup::buildSettings() {
    auto size = m_mainLayer->getContentSize();
    auto& th = ui::theme();

    char const* subNames[5] = {"Color", "Palette", "Shape", "Effects", "General"};
    for (int i = 0; i < 5; i++) {
        auto txt = lang::tr(subNames[i]);
        auto chip = CCMenuItemToggler::create(ui::tabNode(txt, 52.f, 22.f, false, 9.5f), ui::tabNode(txt, 52.f, 22.f, true, 9.5f), this, menu_selector(OverlayPopup::onSub));
        chip->setTag(i);
        chip->setPosition({35.f + i * 55.f, 174.f});
        m_buttonMenu->addChild(chip);
        m_pageItems[3].push_back(chip);
        m_subChips[i] = chip;
        m_subPages[i] = CCNode::create();
        m_pages[3]->addChild(m_subPages[i]);
    }
    this->addButton(3, lang::tr("Reset theme"), ui::Style::Danger, menu_selector(OverlayPopup::onResetTheme), 350.f, 174.f, 88.f, 22.f);

    // ===== sub 0: warna =====
    char const* targets[3] = {"Accent", "Panel", "Text"};
    for (int i = 0; i < 3; i++) {
        auto txt = lang::tr(targets[i]);
        auto chip = CCMenuItemToggler::create(ui::tabNode(txt, 100.f, 22.f, false, 11.f), ui::tabNode(txt, 100.f, 22.f, true, 11.f), this, menu_selector(OverlayPopup::onTarget));
        chip->setTag(i);
        chip->setPosition({size.width / 2.f + (i - 1) * 108.f, 148.f});
        m_buttonMenu->addChild(chip);
        m_subItems[0].push_back(chip);
        m_targetChips[i] = chip;
    }
    char const* chNames[3] = {"Red", "Green", "Blue"};
    ccColor4B chColors[3] = {{235, 80, 80, 255}, {70, 200, 110, 255}, {90, 140, 255, 255}};
    for (int c = 0; c < 3; c++) {
        float y = 122.f - c * 24.f;
        auto label = ui::Label::create(lang::tr(chNames[c]), 12.f, ui::kText());
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({24.f, y});
        label->fitWidth(80.f);
        m_subPages[0]->addChild(label);
        auto slider = ui::Slider::create(190.f, m_buttonMenu->getTouchPriority());
        slider->setFill(chColors[c]);
        slider->setPosition({216.f, y});
        slider->onChange = [this, c](float t) { this->applyChannel(c, t); };
        slider->onRelease = [this]() { this->scheduleRebuild(); };
        m_subPages[0]->addChild(slider);
        m_rgb[c] = slider;
        auto val = ui::Label::create("0", 11.5f, ui::kText(), 0.f, ui::Align::Right, true);
        val->setAnchorPoint({1.f, 0.5f});
        val->setPosition({size.width - 24.f, y});
        m_subPages[0]->addChild(val);
        m_rgbVal[c] = val;
    }
    auto hexLabel = ui::Label::create(lang::tr("Hex code"), 12.f, ui::kText());
    hexLabel->setAnchorPoint({0.f, 0.5f});
    hexLabel->setPosition({24.f, 42.f});
    hexLabel->fitWidth(78.f);
    m_subPages[0]->addChild(hexLabel);
    auto hexBg = ui::roundRect({108.f, 26.f}, ui::rad(26.f, 13.f), ui::kSurface(), 1.f, ui::kLine());
    hexBg->setPosition({106.f, 29.f});
    m_subPages[0]->addChild(hexBg);
    m_hexInput = TextInput::create(100.f, "#RRGGBB", "chatFont.fnt");
    m_hexInput->setFilter("0123456789abcdefABCDEF#");
    m_hexInput->setMaxCharCount(7);
    m_hexInput->setScale(0.8f);
    m_hexInput->getBGSprite()->setVisible(false);
    m_hexInput->setPosition({160.f, 42.f});
    m_hexInput->setCallback([this](std::string const& s) {
        ccColor3B c;
        if (ui::parseHex(s, c)) {
            targetColor(m_target) = c;
            this->syncColor(false);
        }
    });
    m_subPages[0]->addChild(m_hexInput);
    this->addSubButton(0, lang::tr("Apply"), ui::Style::Primary, menu_selector(OverlayPopup::onHexApply), 268.f, 42.f, 74.f, 26.f);
    m_swatch = CCNode::create();
    m_swatch->setPosition({size.width - 24.f - 48.f, 29.f});
    m_subPages[0]->addChild(m_swatch);

    auto paletteHint = ui::Label::create(lang::tr("Choose a palette"), 11.f, ui::kSubtext());
    paletteHint->setAnchorPoint({0.f, 0.5f});
    paletteHint->setPosition({24.f, 159.f});
    m_subPages[1]->addChild(paletteHint);
    for (int i = 0; i < (int)std::size(kPalettes); i++) {
        auto item = ui::makeItem(paletteNode(kPalettes[i], paletteSelected(kPalettes[i])), this, menu_selector(OverlayPopup::onPalette));
        item->setTag(i);
        item->setPosition({68.f + (i % 3) * 132.f, 123.f - (i / 3) * 45.f});
        m_buttonMenu->addChild(item);
        m_subItems[1].push_back(item);
    }

    // ===== sub 2: bentuk =====
    this->addSetRow(2, 0, "Roundness", 138.f);
    this->addSetRow(2, 1, "Panel opacity", 108.f);
    {
        auto lbl = ui::Label::create(lang::tr("Preview"), 11.f, ui::kSubtext());
        lbl->setAnchorPoint({0.f, 0.5f});
        lbl->setPosition({24.f, 70.f});
        m_subPages[2]->addChild(lbl);
        auto b1 = ui::buttonNode(lang::tr("Apply"), 96.f, 28.f, ui::Style::Primary);
        b1->setPosition({136.f, 44.f});
        m_subPages[2]->addChild(b1);
        auto b2 = ui::buttonNode(lang::tr("Cancel"), 96.f, 28.f, ui::Style::Secondary);
        b2->setPosition({244.f, 44.f});
        m_subPages[2]->addChild(b2);
        auto sw = ui::switchNode(true);
        sw->setPosition({328.f, 44.f});
        m_subPages[2]->addChild(sw);
    }

    // ===== sub 3: efek =====
    m_glowToggle = this->addSubToggle(3, lang::tr("Glow"), menu_selector(OverlayPopup::onGlowToggle), 24.f, 146.f, 250.f);
    this->addSetRow(3, 2, "Glow strength", 120.f);
    m_animToggle = this->addSubToggle(3, lang::tr("Animations"), menu_selector(OverlayPopup::onAnimToggle), 24.f, 92.f, 250.f);
    this->addSetRow(3, 3, "Bounciness", 64.f);
    this->addSubButton(3, lang::tr("Preview animation"), ui::Style::Secondary, menu_selector(OverlayPopup::onPreviewAnim), size.width / 2.f, 28.f, 190.f, 26.f);
    m_glowToggle->toggle(th.glow);
    m_animToggle->toggle(th.anim);

    auto languageTitle = ui::Label::create(lang::tr("Language:"), 12.f, ui::kSubtext());
    languageTitle->setAnchorPoint({0.f, 0.5f});
    languageTitle->setPosition({24.f, 143.f});
    m_subPages[4]->addChild(languageTitle);
    char const* languageNames[5] = {"English", "Indonesia", "Español", "Português", "Русский"};
    for (int i = 0; i < 5; i++) {
        auto item = this->addSubButton(
            4, languageNames[i],
            i == lang::index() ? ui::Style::Primary : ui::Style::Secondary,
            menu_selector(OverlayPopup::onLanguage),
            48.f + i * 76.f, 112.f, 70.f, 26.f);
        item->setTag(i);
    }
    m_compactToggle = this->addSubToggle(
        4, lang::tr("Compact menu"), menu_selector(OverlayPopup::onCompactToggle),
        24.f, 64.f, 260.f);
    m_compactToggle->toggle(Mod::get()->getSavedValue<bool>("compact_menu", false));
    auto compactNote = ui::Label::create(
        lang::tr("Scale down the menu to use less screen space."),
        10.5f, ui::kSubtext(), 340.f);
    compactNote->setAnchorPoint({0.f, 0.5f});
    compactNote->setPosition({24.f, 34.f});
    m_subPages[4]->addChild(compactNote);

    this->syncColor(true);
}

void OverlayPopup::syncColor(bool setHex) {
    auto c = targetColor(m_target);
    int v[3] = {c.r, c.g, c.b};
    for (int i = 0; i < 3; i++) {
        m_rgb[i]->setValue(v[i] / 255.f);
        m_rgbVal[i]->setString(fmt::format("{}", v[i]).c_str());
        m_targetChips[i]->toggle(i == m_target);
    }
    m_swatch->removeAllChildren();
    auto sw = ui::roundRect({48.f, 26.f}, ui::rad(26.f, 13.f), {c.r, c.g, c.b, 255}, 1.f, {255, 255, 255, 70});
    sw->setPosition({0.f, -13.f});
    m_swatch->addChild(sw);
    if (setHex && m_hexInput) m_hexInput->setString(ui::toHex(c), false);
}

void OverlayPopup::applyChannel(int ch, float t) {
    auto& c = targetColor(m_target);
    GLubyte v = (GLubyte)std::clamp((int)std::lround(t * 255.f), 0, 255);
    if (ch == 0) c.r = v; else if (ch == 1) c.g = v; else c.b = v;
    m_rgbVal[ch]->setString(fmt::format("{}", v).c_str());
    m_swatch->removeAllChildren();
    auto sw = ui::roundRect({48.f, 26.f}, ui::rad(26.f, 13.f), {c.r, c.g, c.b, 255}, 1.f, {255, 255, 255, 70});
    sw->setPosition({0.f, -13.f});
    m_swatch->addChild(sw);
    m_hexInput->setString(ui::toHex(c), false);
}

void OverlayPopup::onSub(CCObject* sender) {
    m_sub = static_cast<CCNode*>(sender)->getTag();
    s_lastSub = m_sub;
    this->refreshSub();
}

void OverlayPopup::onTarget(CCObject* sender) {
    m_target = static_cast<CCNode*>(sender)->getTag();
    this->syncColor(true);
}

void OverlayPopup::onHexApply(CCObject*) {
    ccColor3B c;
    if (!ui::parseHex(std::string(m_hexInput->getString()), c)) {
        ui::Toast::create(lang::tr("Invalid color code"), 2.f)->show();
        return;
    }
    targetColor(m_target) = c;
    this->scheduleRebuild();
}

void OverlayPopup::onPalette(CCObject* sender) {
    int i = static_cast<CCNode*>(sender)->getTag();
    if (i < 0 || i >= (int)std::size(kPalettes)) return;
    auto const& p = kPalettes[i];
    auto& t = ui::theme();
    t.accent = p.accent;
    t.panel = p.panel;
    t.text = p.text;
    t.sakura = p.sakura;
    this->scheduleRebuild();
}

void OverlayPopup::onPickMenuBackground(CCObject*) {
    custombg::pickMenuBackground();
}

void OverlayPopup::onPickLevelBackground(CCObject*) {
    custombg::pickLevelBackground();
}

void OverlayPopup::onClearMenuBackground(CCObject*) {
    custombg::clearMenuBackground();
}

void OverlayPopup::onClearLevelBackground(CCObject*) {
    custombg::clearLevelBackground();
}

void OverlayPopup::onResetTheme(CCObject*) {
    ui::resetTheme();
    this->scheduleRebuild();
}

void OverlayPopup::onGlowToggle(CCObject*) {
    ui::theme().glow = !ui::theme().glow;
    this->scheduleRebuild();
}

void OverlayPopup::onAnimToggle(CCObject*) {
    ui::theme().anim = !ui::theme().anim;
    this->scheduleRebuild();
}

void OverlayPopup::onPreviewAnim(CCObject*) {
    m_replayAnim = true;
    this->scheduleRebuild();
}

void OverlayPopup::refreshSub() {
    for (int i = 0; i < 5; i++) {
        bool on = (m_tab == 3 && m_sub == i);
        if (m_subPages[i]) m_subPages[i]->setVisible(on);
        for (auto item : m_subItems[i]) {
            item->setVisible(on);
            item->setEnabled(on);
        }
        if (m_subChips[i]) m_subChips[i]->toggle(m_sub == i);
    }
    if (m_hexInput) m_hexInput->setEnabled(m_tab == 3 && m_sub == 0);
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
    this->refreshSub();
}

void OverlayPopup::onTab(CCObject* sender) {
    this->switchTab(static_cast<CCNode*>(sender)->getTag());
}

void OverlayPopup::syncUI() {
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    m_layerLabel->setString(lang::trf("Layer {}/{}", mgr->layerIndex() + 1, mgr->layerCount()).c_str());
    m_fileLabel->setString((s.file.empty() ? lang::tr("No image or video") : lang::trf("File: {}", s.file)).c_str());
    for (int i = 0; i < 6; i++) {
        float v = getVal(s, i);
        m_sliders[i]->setValue(toSlider(i, v));
        m_valueLabels[i]->setString(fmtVal(i, v).c_str());
    }
    m_enableToggle->toggle(s.enabled);
    m_flipXToggle->toggle(s.flipX);
    m_flipYToggle->toggle(s.flipY);
    m_bgToggle->toggle(s.bgRemove);
    m_bgQualityLabel->setString(lang::trf("Quality: {}", lang::tr(mgr->bgQualityName())).c_str());
    m_ballToggle->toggle(FloatingBall::wanted());
    m_hideLevelToggle->toggle(mgr->hideInLevel());
    m_hideEditorToggle->toggle(mgr->hideInEditor());
    m_statusLabel->setString(lang::trf("Ratio: {}  |  Crop: {}",
        lang::tr(mgr->ratioName()), lang::tr(mgr->hasCrop() ? "on" : "none")).c_str());
    if (m_menuBackgroundStatus) {
        int count = custombg::menuBackgroundCount();
        m_menuBackgroundStatus->setString((count ? lang::trf("{} images selected", count) : lang::tr("No custom images")).c_str());
    }
    if (m_levelBackgroundStatus) {
        int count = custombg::levelBackgroundCount();
        m_levelBackgroundStatus->setString((count ? lang::trf("{} images selected", count) : lang::tr("No custom images")).c_str());
    }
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

void OverlayPopup::onPickVideo(CCObject*) {
    ImageOverlay::get()->pickVideo();
}

void OverlayPopup::onVideoPlay(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->toggleVideoPaused();
    this->syncUI();
}

void OverlayPopup::onVideoMute(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->toggleVideoMuted();
    this->syncUI();
}

void OverlayPopup::onVideoTrimStart(CCObject*) {
    ImageOverlay::get()->setVideoTrimStartToPosition();
}

void OverlayPopup::onVideoTrimEnd(CCObject*) {
    ImageOverlay::get()->setVideoTrimEndToPosition();
}

void OverlayPopup::onEnable(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->setEnabled(!mgr->state().enabled);
    this->syncUI();
}

void OverlayPopup::onFlipX(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->state().flipX = !mgr->state().flipX;
    mgr->refresh(); mgr->save();
    this->syncUI();
}

void OverlayPopup::onFlipY(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->state().flipY = !mgr->state().flipY;
    mgr->refresh(); mgr->save();
    this->syncUI();
}

void OverlayPopup::onBg(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->setBgRemove(!mgr->state().bgRemove);
    this->syncUI();
}

void OverlayPopup::onBgQuality(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->cycleBgQuality();
    if (mgr->state().bgQuality == BackgroundQuality::Precise)
        ui::Toast::create(lang::tr("Very accurate mode can take much longer."), 3.f)->show();
    this->syncUI();
}

void OverlayPopup::onBall(CCObject*) {
    FloatingBall::setWanted(!FloatingBall::wanted());
    this->syncUI();
}

void OverlayPopup::onHideLevel(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->setHideInLevel(!mgr->hideInLevel());
}

void OverlayPopup::onHideEditor(CCObject*) {
    auto mgr = ImageOverlay::get();
    mgr->setHideInEditor(!mgr->hideInEditor());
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

void OverlayPopup::onAiSend(CCObject*) {
    if (!m_aiInput || !m_aiStatus) return;
    auto prompt = m_aiInput->getString();
    while (!prompt.empty() && std::isspace(static_cast<unsigned char>(prompt.front()))) prompt.erase(prompt.begin());
    while (!prompt.empty() && std::isspace(static_cast<unsigned char>(prompt.back()))) prompt.pop_back();
    if (prompt.empty()) {
        m_aiStatus->setText("Type a message first.");
        return;
    }

    static std::vector<std::pair<std::string, std::string>> s_messages;
    s_messages.push_back({"user", prompt});
    if (s_messages.size() > 18) {
        s_messages.erase(s_messages.begin(), s_messages.begin() + 2);
    }
    m_aiStatus->setText("AI is thinking...");
    m_aiInput->setString("");

    community::chat(s_messages, [this, prompt](bool success, std::string const& content) {
        if (!success) {
            m_aiStatus->setText(content);
            return;
        }
        s_messages.push_back({"assistant", content});
        auto shown = content;
        if (shown.size() > 330) shown.resize(327), shown += "...";
        m_aiStatus->setText(shown);
        static_cast<void>(prompt);
    });
}

void OverlayPopup::onCommunityBrowse(CCObject*) {
    if (!m_communityStatus) return;
    m_communityStatus->setText("Loading community gallery...");
    community::browse([this](bool success, std::string const& message,
                             std::vector<community::ImageItem> const& items) {
        if (!success) {
            m_communityStatus->setText(message);
            return;
        }
        if (items.empty()) {
            m_communityStatus->setText("No published images yet.");
            return;
        }
        std::string shown = fmt::format("{}: ", message);
        size_t count = 0;
        for (auto const& item : items) {
            if (count++ >= 3) break;
            if (count > 1) shown += " | ";
            shown += item.title;
        }
        if (items.size() > 3) shown += fmt::format(" (+{} more)", items.size() - 3);
        m_communityStatus->setText(shown);
    });
}

void OverlayPopup::onCommunityUpload(CCObject*) {
    if (!community::signedIn()) {
        if (m_communityStatus) m_communityStatus->setText("Sign in before uploading.");
        return;
    }
    file::FilePickOptions options;
    options.filters.push_back({"Community images", {"*.png", "*.jpg", "*.jpeg", "*.webp"}});
    static auto* s_task = new async::TaskHolder<file::PickResult>();
    s_task->spawn(
        file::pick(file::PickMode::OpenFile, options),
        [this](file::PickResult result) {
            if (!result.isOk() || !result.unwrap()) {
                if (m_communityStatus) m_communityStatus->setText("Could not open the image picker.");
                return;
            }
            auto path = result.unwrap().value();
            if (m_communityStatus) m_communityStatus->setText("Uploading...");
            community::upload(path.string(), "Community image", {}, false,
                [this](bool success, std::string const& message) {
                    if (m_communityStatus) m_communityStatus->setText(message);
                });
        }
    );
}

void OverlayPopup::onCommunityLogin(CCObject*) {
    if (!m_communityEmailInput || !m_communityPasswordInput || !m_communityStatus) return;
    auto email = m_communityEmailInput->getString();
    auto password = m_communityPasswordInput->getString();
    m_communityStatus->setText("Signing in...");
    community::login(email, password, [this](bool success, std::string const& message) {
        m_communityStatus->setText(message);
    });
}

void OverlayPopup::onCommunityRegister(CCObject*) {
    if (!m_communityEmailInput || !m_communityPasswordInput || !m_communityStatus) return;
    auto email = m_communityEmailInput->getString();
    auto password = m_communityPasswordInput->getString();
    m_communityStatus->setText("Creating account...");
    community::registerAccount(email, password, [this](bool, std::string const& message) {
        if (m_communityStatus) m_communityStatus->setText(message);
    });
}

void OverlayPopup::onCommunitySignOut(CCObject*) {
    community::signOut();
    if (m_communityStatus) m_communityStatus->setText("Signed out.");
}

void OverlayPopup::onCommunityConnect(CCObject*) {
    if (!m_communityUrlInput || !m_communityKeyInput || !m_communityStatus) return;
    auto url = m_communityUrlInput->getString();
    auto key = m_communityKeyInput->getString();
    if (url.rfind("https://", 0) != 0 || key.empty()) {
        m_communityStatus->setText("Enter the HTTPS Supabase URL and public anon key.");
        return;
    }
    community::configure(url, key);
    m_communityStatus->setText("Supabase connected. Sign in or browse the gallery.");
}

void OverlayPopup::onCompactToggle(CCObject*) {
    bool compact = !Mod::get()->getSavedValue<bool>("compact_menu", false);
    Mod::get()->setSavedValue("compact_menu", compact);
    OverlayPopup::reopenIfOpen();
}
