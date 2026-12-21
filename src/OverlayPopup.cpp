#include "OverlayPopup.hpp"
#include "CropPopup.hpp"
#include "CustomBackground.hpp"
#include "FloatingBall.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include "Community.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>

static OverlayPopup* s_current = nullptr;
static int s_lastTab = 0;
static int s_lastSub = 0;
static bool s_skipAnim = false;

namespace {
    constexpr char const* kCommunityTags[] = {
        "Art", "Character", "Anime", "Game",
        "Meme", "Background", "Overlay", "Other"
    };

    std::string trimInput(std::string value) {
        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
        return value;
    }

    std::string lowercase(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return value;
    }

    CCSprite* galleryPreviewSprite(std::string const& path) {
        auto dot = path.find_last_of('.');
        auto extension = dot == std::string::npos ? std::string() : lowercase(path.substr(dot + 1));
        if (extension != "gif") {
            if (auto sprite = CCSprite::create(path.c_str())) return sprite;
        }

        video::Player player;
        video::Frame frame;
        std::string error;
        if (!player.start(path, 256, frame, error)) return nullptr;
        player.stop();

        auto texture = new CCTexture2D();
        if (!texture->initWithData(
                frame.rgba.data(), kCCTexture2DPixelFormat_RGBA8888,
                frame.width, frame.height,
                CCSize(static_cast<float>(frame.width), static_cast<float>(frame.height)))) {
            delete texture;
            return nullptr;
        }
        texture->autorelease();
        return CCSprite::createWithTexture(texture);
    }

    struct Palette {
        char const* name;
        ccColor3B accent;
        ccColor3B panel;
        ccColor3B text;
        ccColor3B swatches[3];
        bool sakura;
    };

    Palette const kPalettes[] = {
        {"Aurora",       {98, 224, 198},  {16, 22, 34}, {238, 252, 250}, {{98, 224, 198}, {115, 168, 255}, {198, 130, 255}}, false},
        {"Cyberpunk",    {255, 72, 168},  {18, 12, 30}, {255, 240, 252}, {{255, 72, 168}, {72, 232, 255}, {255, 230, 95}}, false},
        {"Tokyo Night",  {122, 162, 247}, {22, 24, 38}, {224, 232, 255}, {{122, 162, 247}, {187, 154, 247}, {125, 207, 255}}, false},
        {"Midnight Rose",{244, 114, 182}, {26, 16, 30}, {255, 241, 248}, {{244, 114, 182}, {192, 132, 252}, {253, 186, 116}}, false},
        {"Oceanic",      {56, 189, 248},  {14, 26, 40}, {236, 250, 255}, {{56, 189, 248}, {45, 212, 191}, {129, 140, 248}}, false},
        {"Sunset Glow",  {251, 146, 60},  {34, 20, 26}, {255, 244, 236}, {{251, 146, 60}, {244, 63, 94}, {253, 224, 71}}, false},
        {"Emerald",      {52, 211, 153},  {14, 28, 26}, {236, 253, 245}, {{52, 211, 153}, {16, 185, 129}, {110, 231, 183}}, false},
        {"Sakura",       {245, 151, 190}, {38, 22, 36}, {255, 241, 248}, {{255, 190, 213}, {255, 232, 239}, {226, 164, 203}}, true},
        {"Obsidian",     {167, 139, 250}, {14, 14, 20}, {244, 244, 250}, {{167, 139, 250}, {244, 244, 250}, {100, 116, 139}}, false},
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
    char const* tabNames[kTabs] = {"Image", "Adjust", "Display", "Settings", "Backdrop", "Gallery", "Info"};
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

    // ===== Tab 5: Community gallery =====
    char const* galleryTabs[] = {"Account", "Browse", "Upload"};
    for (int i = 0; i < 3; i++) {
        m_galleryTabs[i] = CCMenuItemToggler::create(
            ui::tabNode(lang::tr(galleryTabs[i]), 86.f, 22.f, false, 9.5f),
            ui::tabNode(lang::tr(galleryTabs[i]), 86.f, 22.f, true, 9.5f),
            this,
            menu_selector(OverlayPopup::onGallerySub)
        );
        m_galleryTabs[i]->setTag(i);
        m_galleryTabs[i]->setPosition({size.width * (i + 1.f) / 4.f, 176.f});
        m_buttonMenu->addChild(m_galleryTabs[i]);
        m_pageItems[5].push_back(m_galleryTabs[i]);
        m_galleryPages[i] = CCNode::create();
        m_pages[5]->addChild(m_galleryPages[i]);
    }

    // -- Account sub-tab (0): Signed-Out vs Signed-In --
    m_accountSignedOutGroup = CCNode::create();
    m_galleryPages[0]->addChild(m_accountSignedOutGroup);
    m_accountSignedInGroup = CCNode::create();
    m_galleryPages[0]->addChild(m_accountSignedInGroup);

    m_communityEmailInput = TextInput::create(170.f, "Email", "chatFont.fnt");
    m_communityEmailInput->setPosition({110.f, 142.f});
    m_communityEmailInput->setTextColor({238, 241, 248, 255});
    m_accountSignedOutGroup->addChild(m_communityEmailInput);

    m_communityPasswordInput = TextInput::create(170.f, "Password (min 8)", "chatFont.fnt");
    m_communityPasswordInput->setPasswordMode(true);
    m_communityPasswordInput->setPosition({290.f, 142.f});
    m_communityPasswordInput->setTextColor({238, 241, 248, 255});
    m_accountSignedOutGroup->addChild(m_communityPasswordInput);

    {
        auto bIn = this->addButton(5, lang::tr("Sign in"), ui::Style::Primary, menu_selector(OverlayPopup::onCommunityLogin), 82.f, 108.f, 108.f, 24.f);
        auto bUp = this->addButton(5, lang::tr("Sign up"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityRegister), 200.f, 108.f, 108.f, 24.f);
        auto bDc = this->addButton(5, "Discord", ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityDiscord), 318.f, 108.f, 108.f, 24.f);
        m_gallerySubItems[0].push_back(bIn);
        m_gallerySubItems[0].push_back(bUp);
        m_gallerySubItems[0].push_back(bDc);
        m_galleryAccountSignedOutItems.push_back(bIn);
        m_galleryAccountSignedOutItems.push_back(bUp);
        m_galleryAccountSignedOutItems.push_back(bDc);
    }

    m_discordTokenInput = TextInput::create(248.f, "Paste Discord login token here...", "chatFont.fnt");
    m_discordTokenInput->setPosition({150.f, 74.f});
    m_discordTokenInput->setTextColor({238, 241, 248, 255});
    m_accountSignedOutGroup->addChild(m_discordTokenInput);
    {
        auto bVerify = this->addButton(5, "Verify", ui::Style::Primary, menu_selector(OverlayPopup::onCommunityDiscordVerify), 328.f, 74.f, 88.f, 24.f);
        m_gallerySubItems[0].push_back(bVerify);
        m_galleryAccountSignedOutItems.push_back(bVerify);
    }

    // Signed-In card (replaces Sign in / Sign up / Discord once logged in)
    {
        auto card = ui::roundRect({352.f, 76.f}, ui::rad(76.f, 14.f), ui::kSurface(), 1.f, ui::kLine());
        card->setPosition({24.f, 78.f});
        m_accountSignedInGroup->addChild(card);

        auto badge = ui::roundRect({74.f, 18.f}, 9.f, {53, 142, 103, 220});
        badge->setPosition({38.f, 128.f});
        m_accountSignedInGroup->addChild(badge);
        auto badgeTxt = ui::Label::create("ACTIVE", 8.5f, {255, 255, 255}, 0.f, ui::Align::Center, true);
        badgeTxt->setPosition({75.f, 137.f});
        m_accountSignedInGroup->addChild(badgeTxt);

        m_accountUserLabel = ui::Label::create("", 12.f, ui::kText(), 230.f, ui::Align::Left, true);
        m_accountUserLabel->setAnchorPoint({0.f, 0.5f});
        m_accountUserLabel->setPosition({122.f, 137.f});
        m_accountSignedInGroup->addChild(m_accountUserLabel);

        auto hint = ui::Label::create(
            "Account connected. You can upload, view NSFW, and use AI.",
            9.5f, ui::kSubtext(), 328.f, ui::Align::Left);
        hint->setAnchorPoint({0.f, 0.5f});
        hint->setPosition({38.f, 100.f});
        m_accountSignedInGroup->addChild(hint);

        auto bOut = this->addButton(5, lang::tr("Sign out"), ui::Style::Danger, menu_selector(OverlayPopup::onCommunitySignOut), 200.f, 52.f, 150.f, 26.f);
        m_gallerySubItems[0].push_back(bOut);
        m_galleryAccountSignedInItems.push_back(bOut);
    }

    m_communityStatus = ui::Label::create("", 9.5f, ui::kSubtext(), 352.f, ui::Align::Center);
    m_communityStatus->setPosition({200.f, 24.f});
    m_galleryPages[0]->addChild(m_communityStatus);

    // -- Browse sub-tab (1) --
    m_galleryFilterInput = TextInput::create(264.f, "Search title or tag...", "chatFont.fnt");
    m_galleryFilterInput->setTextColor({238, 241, 248, 255});
    m_galleryFilterInput->setPosition({156.f, 146.f});
    m_galleryPages[1]->addChild(m_galleryFilterInput);
    m_gallerySubItems[1].push_back(this->addButton(5, lang::tr("Refresh"), ui::Style::Primary, menu_selector(OverlayPopup::onCommunityBrowse), 336.f, 146.f, 80.f, 24.f));
    m_gallerySubItems[1].push_back(this->addButton(5, lang::tr("Previous"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityPagePrev), 64.f, 20.f, 76.f, 22.f));
    m_gallerySubItems[1].push_back(this->addButton(5, lang::tr("Next"), ui::Style::Secondary, menu_selector(OverlayPopup::onCommunityPageNext), 336.f, 20.f, 76.f, 22.f));
    m_galleryPageLabel = ui::Label::create("0 images", 9.5f, ui::kSubtext(), 170.f, ui::Align::Center);
    m_galleryPageLabel->setPosition({200.f, 20.f});
    m_galleryPages[1]->addChild(m_galleryPageLabel);
    m_galleryStatus = ui::Label::create("", 9.f, ui::kSubtext(), 352.f, ui::Align::Center);
    m_galleryStatus->setPosition({200.f, 126.f});
    m_galleryPages[1]->addChild(m_galleryStatus);

    // -- Upload / Edit sub-tab (2) --
    m_uploadTitleInput = TextInput::create(268.f, "Image title", "chatFont.fnt");
    m_uploadTitleInput->setTextColor({238, 241, 248, 255});
    m_uploadTitleInput->setMaxCharCount(120);
    m_uploadTitleInput->setPosition({158.f, 148.f});
    m_galleryPages[2]->addChild(m_uploadTitleInput);
    m_uploadSafetyToggle = CCMenuItemToggler::create(
        ui::tabNode(lang::tr("SFW"), 64.f, 22.f, false, 8.5f),
        ui::tabNode(lang::tr("NSFW"), 64.f, 22.f, true, 8.5f),
        this, menu_selector(OverlayPopup::onCommunitySafetyToggle));
    m_uploadSafetyToggle->setPosition({340.f, 148.f});
    m_buttonMenu->addChild(m_uploadSafetyToggle);
    m_pageItems[5].push_back(m_uploadSafetyToggle);
    m_gallerySubItems[2].push_back(m_uploadSafetyToggle);
    m_uploadSafetyToggle->toggle(m_uploadIsNsfw);

    m_uploadCaptionInput = TextInput::create(348.f, "Caption / description (optional)", "chatFont.fnt");
    m_uploadCaptionInput->setTextColor({238, 241, 248, 255});
    m_uploadCaptionInput->setMaxCharCount(200);
    m_uploadCaptionInput->setPosition({198.f, 122.f});
    m_galleryPages[2]->addChild(m_uploadCaptionInput);

    for (int i = 0; i < 8; i++) {
        auto tagName = lang::tr(kCommunityTags[i]);
        m_uploadTagToggles[i] = CCMenuItemToggler::create(
            ui::tabNode(tagName, 82.f, 19.f, false, 8.5f),
            ui::tabNode(tagName, 82.f, 19.f, true, 8.5f),
            this,
            menu_selector(OverlayPopup::onCommunityTagToggle)
        );
        m_uploadTagToggles[i]->setTag(i);
        m_uploadTagToggles[i]->setPosition({65.f + (i % 4) * 90.f, i < 4 ? 97.f : 75.f});
        m_buttonMenu->addChild(m_uploadTagToggles[i]);
        m_pageItems[5].push_back(m_uploadTagToggles[i]);
        m_gallerySubItems[2].push_back(m_uploadTagToggles[i]);
    }
    m_uploadTagsInput = TextInput::create(200.f, "Extra tags (comma)", "chatFont.fnt");
    m_uploadTagsInput->setTextColor({238, 241, 248, 255});
    m_uploadTagsInput->setMaxCharCount(160);
    m_uploadTagsInput->setPosition({124.f, 48.f});
    m_galleryPages[2]->addChild(m_uploadTagsInput);
    m_uploadStatus = ui::Label::create("", 9.f, ui::kSubtext(), 352.f, ui::Align::Center);
    m_uploadStatus->setPosition({200.f, 18.f});
    m_galleryPages[2]->addChild(m_uploadStatus);
    m_gallerySubItems[2].push_back(this->addButton(5, lang::tr("Choose & Upload"), ui::Style::Primary, menu_selector(OverlayPopup::onCommunityUpload), 286.f, 48.f, 108.f, 24.f));
    m_uploadCancelBtn = this->addButton(5, "Cancel", ui::Style::Ghost, menu_selector(OverlayPopup::onCommunityCancelEdit), 360.f, 48.f, 52.f, 24.f);
    m_gallerySubItems[2].push_back(m_uploadCancelBtn);
    this->onGallerySub(nullptr);

    // ===== Tab 6: Info and AI =====
    char const* infoTabs[] = {"Guide", "AI Chat"};
    for (int i = 0; i < 2; i++) {
        m_infoTabs[i] = CCMenuItemToggler::create(
            ui::tabNode(lang::tr(infoTabs[i]), 96.f, 22.f, false, 9.5f),
            ui::tabNode(lang::tr(infoTabs[i]), 96.f, 22.f, true, 9.5f),
            this,
            menu_selector(OverlayPopup::onInfoSub)
        );
        m_infoTabs[i]->setTag(i);
        m_infoTabs[i]->setPosition({size.width * (i + 1.f) / 3.f, 176.f});
        m_buttonMenu->addChild(m_infoTabs[i]);
        m_pageItems[6].push_back(m_infoTabs[i]);
        m_infoPages[i] = CCNode::create();
        m_pages[6]->addChild(m_infoPages[i]);
    }

    auto info = ui::Label::create(lang::tr("All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default."),
        11.f, ui::kText(), size.width - 48.f);
    info->setAnchorPoint({0.f, 1.f});
    info->setPosition({24.f, 150.f});
    {
        float ih = info->getContentSize().height;
        if (ih > 84.f) info->setScale(84.f / ih);
    }
    m_infoPages[0]->addChild(info);

    // -- AI Chat sub-tab (1) with Free Agents & Media Gen --
    char const* agentLabels[5] = {"Chat", "Free LLM", "Image", "GIF", "Video"};
    for (int i = 0; i < 5; i++) {
        auto chip = CCMenuItemToggler::create(
            ui::tabNode(agentLabels[i], 66.f, 20.f, false, 8.5f),
            ui::tabNode(agentLabels[i], 66.f, 20.f, true, 8.5f),
            this,
            menu_selector(OverlayPopup::onAiAgent)
        );
        chip->setTag(i);
        chip->setPosition({56.f + i * 72.f, 148.f});
        m_buttonMenu->addChild(chip);
        m_pageItems[6].push_back(chip);
        m_infoSubItems[1].push_back(chip);
        m_aiAgentChips.push_back(chip);
        chip->toggle(i == m_aiAgent);
    }

    auto aiBox = ui::roundRect({352.f, 66.f}, ui::rad(66.f, 12.f), ui::kSurface(), 1.f, ui::kLine());
    aiBox->setPosition({24.f, 64.f});
    m_infoPages[1]->addChild(aiBox);

    m_aiStatus = ui::Label::create(lang::tr("Select a free agent above: Chat, Image, GIF, or Video."), 10.f, ui::kSubtext(), 336.f);
    m_aiStatus->setAnchorPoint({0.f, 1.f});
    m_aiStatus->setPosition({32.f, 124.f});
    m_infoPages[1]->addChild(m_aiStatus);

    m_aiInput = TextInput::create(266.f, "Ask AI or describe image/GIF/video...", "chatFont.fnt");
    m_aiInput->setPosition({157.f, 38.f});
    m_aiInput->setTextColor({238, 241, 248, 255});
    m_aiInput->setMaxCharCount(4000);
    m_infoPages[1]->addChild(m_aiInput);
    m_infoSubItems[1].push_back(this->addButton(6, lang::tr("Send"), ui::Style::Primary, menu_selector(OverlayPopup::onAiSend), 336.f, 38.f, 80.f, 26.f));
    this->onInfoSub(nullptr);

    mgr->addKeyUser(1);
    mgr->onChange = [this]() { this->syncUI(); };
    s_current = this;

    this->syncUI();
    this->switchTab(s_lastTab);
    bool compact = Mod::get()->getSavedValue<bool>("compact_menu", false);
    float targetScale = compact ? 0.78f : 1.f;
    m_mainLayer->setScale(targetScale);
    if (!s_skipAnim) ui::popIn(m_mainLayer, -1.f, targetScale);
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
    heading->setPosition({24.f, 174.f});
    m_pages[4]->addChild(heading);

    addRow("Main menu", 132.f, m_menuBackgroundStatus,
        menu_selector(OverlayPopup::onPickMenuBackground),
        menu_selector(OverlayPopup::onClearMenuBackground));
    addRow("Gameplay and editor", 68.f, m_levelBackgroundStatus,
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

    auto paletteHint = ui::Label::create(lang::tr("Choose a palette"), 10.5f, ui::kSubtext());
    paletteHint->setAnchorPoint({0.f, 0.5f});
    paletteHint->setPosition({24.f, 155.f});
    m_subPages[1]->addChild(paletteHint);
    for (int i = 0; i < (int)std::size(kPalettes); i++) {
        auto item = ui::makeItem(paletteNode(kPalettes[i], paletteSelected(kPalettes[i])), this, menu_selector(OverlayPopup::onPalette));
        item->setTag(i);
        item->setPosition({72.f + (i % 3) * 128.f, 126.f - (i / 3) * 44.f});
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
        24.f, 70.f, 200.f);
    m_compactToggle->toggle(Mod::get()->getSavedValue<bool>("compact_menu", false));

    auto ballLbl = ui::Label::create("Floating ball image", 11.f, ui::kSubtext());
    ballLbl->setAnchorPoint({0.f, 0.5f});
    ballLbl->setPosition({24.f, 34.f});
    m_subPages[4]->addChild(ballLbl);
    this->addSubButton(4, "Choose", ui::Style::Primary, menu_selector(OverlayPopup::onPickBallImage), 258.f, 34.f, 84.f, 24.f);
    this->addSubButton(4, "Reset", ui::Style::Ghost, menu_selector(OverlayPopup::onClearBallImage), 336.f, 34.f, 60.f, 24.f);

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
        if (on) ui::smoothIn(m_pages[p]);
        for (auto item : m_pageItems[p]) {
            item->setVisible(on);
            item->setEnabled(on);
        }
        m_tabs[p]->toggle(on);
    }
    this->refreshSub();
    this->onGallerySub(nullptr);
    this->onInfoSub(nullptr);
}

void OverlayPopup::onTab(CCObject* sender) {
    this->switchTab(static_cast<CCNode*>(sender)->getTag());
}

void OverlayPopup::onInfoSub(CCObject* sender) {
    if (sender) m_infoSub = static_cast<CCNode*>(sender)->getTag();
    for (int i = 0; i < 2; i++) {
        bool on = (i == m_infoSub);
        if (m_infoPages[i]) m_infoPages[i]->setVisible(on);
        if (m_infoTabs[i]) m_infoTabs[i]->toggle(on);
        for (auto item : m_infoSubItems[i]) {
            bool visible = (m_tab == 6 && on);
            item->setVisible(visible);
            item->setEnabled(visible);
        }
    }
    if (m_aiInput) m_aiInput->setEnabled(m_tab == 6 && m_infoSub == 1);
}

void OverlayPopup::refreshAccountState() {
    bool isSignedIn = community::signedIn();
    if (m_accountSignedOutGroup) m_accountSignedOutGroup->setVisible(!isSignedIn);
    if (m_accountSignedInGroup) m_accountSignedInGroup->setVisible(isSignedIn);
    if (m_accountUserLabel && isSignedIn) {
        m_accountUserLabel->setText(community::userDisplay());
    }
    bool accountVisible = (m_tab == 5 && m_gallerySub == 0);
    for (auto item : m_galleryAccountSignedOutItems) {
        bool on = accountVisible && !isSignedIn;
        item->setVisible(on);
        item->setEnabled(on);
    }
    for (auto item : m_galleryAccountSignedInItems) {
        bool on = accountVisible && isSignedIn;
        item->setVisible(on);
        item->setEnabled(on);
    }
    if (m_communityEmailInput) m_communityEmailInput->setEnabled(accountVisible && !isSignedIn);
    if (m_communityPasswordInput) m_communityPasswordInput->setEnabled(accountVisible && !isSignedIn);
    if (m_discordTokenInput) m_discordTokenInput->setEnabled(accountVisible && !isSignedIn);
}

void OverlayPopup::onGallerySub(CCObject* sender) {
    if (sender) m_gallerySub = static_cast<CCNode*>(sender)->getTag();
    for (int i = 0; i < 3; i++) {
        bool on = i == m_gallerySub;
        m_galleryPages[i]->setVisible(on);
        if (on && m_tab == 5) ui::popIn(m_galleryPages[i], 0.97f);
        m_galleryTabs[i]->toggle(on);
        for (auto item : m_gallerySubItems[i]) {
            bool visible = m_tab == 5 && on;
            item->setVisible(visible);
            item->setEnabled(visible);
        }
    }
    this->refreshAccountState();
    if (m_uploadCancelBtn) {
        bool showCancel = (m_tab == 5 && m_gallerySub == 2 && !m_editingImageId.empty());
        m_uploadCancelBtn->setVisible(showCancel);
        m_uploadCancelBtn->setEnabled(showCancel);
    }
    if (m_tab == 5 && m_gallerySub == 1) this->onCommunityBrowse(nullptr);
}

void OverlayPopup::refreshGalleryBrowse() {
    auto generation = ++m_galleryGeneration;
    for (auto row : m_galleryBrowseRows) {
        auto& pageItems = m_pageItems[5];
        pageItems.erase(std::remove(pageItems.begin(), pageItems.end(), row), pageItems.end());
        auto& subItems = m_gallerySubItems[1];
        subItems.erase(std::remove(subItems.begin(), subItems.end(), row), subItems.end());
        row->removeFromParentAndCleanup(true);
    }
    m_galleryBrowseRows.clear();
    m_galleryThumbnailTargets.clear();
    m_galleryVisibleItems.clear();

    auto query = m_galleryFilterInput
        ? lowercase(trimInput(m_galleryFilterInput->getString()))
        : std::string();
    for (size_t i = 0; i < m_galleryItems.size(); i++) {
        if (m_galleryItems[i].nsfw && !community::signedIn()) continue;
        auto searchable = lowercase(m_galleryItems[i].title);
        for (auto const& tag : m_galleryItems[i].tags) {
            searchable += " " + lowercase(tag);
        }
        if (query.empty() || searchable.find(query) != std::string::npos) {
            m_galleryVisibleItems.push_back(i);
        }
    }

    constexpr size_t pageSize = 2;
    auto pageCount = std::max<size_t>(1, (m_galleryVisibleItems.size() + pageSize - 1) / pageSize);
    m_galleryPage = std::min(m_galleryPage, static_cast<int>(pageCount - 1));
    if (m_galleryPageLabel) {
        m_galleryPageLabel->setText(lang::trf(
            "Page {}/{} - {} images",
            m_galleryPage + 1,
            pageCount,
            m_galleryVisibleItems.size()
        ));
    }
    if (m_gallerySubItems[1].size() >= 3) {
        m_gallerySubItems[1][1]->setEnabled(m_galleryPage > 0);
        m_gallerySubItems[1][2]->setEnabled(static_cast<size_t>(m_galleryPage + 1) < pageCount);
    }

    auto first = static_cast<size_t>(m_galleryPage) * pageSize;
    auto last = std::min(first + pageSize, m_galleryVisibleItems.size());
    for (size_t rowIndex = first; rowIndex < last; rowIndex++) {
        auto itemIndex = m_galleryVisibleItems[rowIndex];
        auto const& image = m_galleryItems[itemIndex];
        bool isOwner = community::signedIn() && !image.ownerId.empty() && image.ownerId == community::userId();

        auto rowNode = ui::buttonNode("", 356.f, 44.f, ui::Style::Secondary, 10.f);
        auto thumbnail = ui::roundRect({48.f, 36.f}, 6.f, ui::kSurface(), 0.8f, ui::kLine());
        thumbnail->setPosition({4.f, 4.f});
        rowNode->addChild(thumbnail, 1);

        float textMaxW = isOwner ? 176.f : 238.f;
        auto title = ui::Label::create(image.title, 10.5f, ui::kText(), textMaxW, ui::Align::Left, true);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({58.f, 30.f});
        rowNode->addChild(title, 1);

        std::string dateStr = image.createdAt.size() >= 16
            ? image.createdAt.substr(5, 11) // "MM-DDTHH:MM"
            : std::string("now");
        auto tPos = dateStr.find('T');
        if (tPos != std::string::npos) dateStr[tPos] = ' ';

        std::string meta = fmt::format("{} DL | {}", image.downloads, dateStr);
        if (!image.caption.empty()) {
            meta += " | " + image.caption;
        } else if (!image.tags.empty()) {
            meta += " | " + image.tags[0];
        }
        auto subLine = ui::Label::create(meta, 8.f, ui::kSubtext(), textMaxW, ui::Align::Left);
        subLine->setAnchorPoint({0.f, 0.5f});
        subLine->setPosition({58.f, 13.f});
        rowNode->addChild(subLine, 1);

        auto badge = ui::roundRect(
            {42.f, 16.f}, 7.f,
            image.nsfw ? ccColor4B{173, 64, 86, 220} : ccColor4B{53, 142, 103, 210});
        badge->setPosition({308.f, 14.f});
        rowNode->addChild(badge, 1);
        auto rating = ui::Label::create(image.nsfw ? "NSFW" : "SFW", 8.f, {255, 255, 255});
        rating->setPosition({329.f, 22.f});
        rowNode->addChild(rating, 2);

        auto row = ui::makeItem(rowNode, this, menu_selector(OverlayPopup::onCommunitySelect));
        row->setPosition({200.f, 96.f - static_cast<float>(rowIndex - first) * 48.f});
        m_buttonMenu->addChild(row);
        m_pageItems[5].push_back(row);
        row->setTag(static_cast<int>(itemIndex));
        m_galleryBrowseRows.push_back(row);
        m_gallerySubItems[1].push_back(row);
        bool visible = m_tab == 5 && m_gallerySub == 1;
        row->setVisible(visible);
        row->setEnabled(visible);

        if (isOwner) {
            float rowY = 96.f - static_cast<float>(rowIndex - first) * 48.f;
            auto editBtn = ui::makeItem(
                ui::buttonNode("Edit", 34.f, 20.f, ui::Style::Secondary, 8.f),
                this, menu_selector(OverlayPopup::onCommunityEditRow));
            editBtn->setTag(static_cast<int>(itemIndex));
            editBtn->setPosition({280.f, rowY});
            editBtn->setVisible(visible);
            editBtn->setEnabled(visible);
            m_buttonMenu->addChild(editBtn);
            m_pageItems[5].push_back(editBtn);
            m_galleryBrowseRows.push_back(editBtn);
            m_gallerySubItems[1].push_back(editBtn);

            auto delBtn = ui::makeItem(
                ui::buttonNode("Del", 30.f, 20.f, ui::Style::Danger, 8.f),
                this, menu_selector(OverlayPopup::onCommunityDeleteRow));
            delBtn->setTag(static_cast<int>(itemIndex));
            delBtn->setPosition({315.f, rowY});
            delBtn->setVisible(visible);
            delBtn->setEnabled(visible);
            m_buttonMenu->addChild(delBtn);
            m_pageItems[5].push_back(delBtn);
            m_galleryBrowseRows.push_back(delBtn);
            m_gallerySubItems[1].push_back(delBtn);
        }

        m_galleryThumbnailTargets.emplace_back(image.id, rowNode);
        auto imageId = image.id;
        auto objectPath = image.objectPath;
        auto nsfw = image.nsfw;
        community::preview(imageId, objectPath, nsfw,
            [this, imageId, generation](bool success, std::string const&, std::string const& path) {
                if (!success || s_current != this || generation != m_galleryGeneration) return;
                auto target = std::find_if(
                    m_galleryThumbnailTargets.begin(), m_galleryThumbnailTargets.end(),
                    [&imageId](auto const& entry) { return entry.first == imageId; });
                if (target == m_galleryThumbnailTargets.end() || !target->second) return;
                auto sprite = galleryPreviewSprite(path);
                if (!sprite) return;
                auto size = sprite->getContentSize();
                if (size.width <= 0.f || size.height <= 0.f) return;

                auto stencil = CCDrawNode::create();
                CCPoint mask[] = {{0.f, 0.f}, {46.f, 0.f}, {46.f, 34.f}, {0.f, 34.f}};
                stencil->drawPolygon(mask, 4, {1.f, 1.f, 1.f, 1.f}, 0.f, {0.f, 0.f, 0.f, 0.f});
                auto clip = CCClippingNode::create(stencil);
                if (!clip) return;
                clip->setAlphaThreshold(0.05f);
                clip->setContentSize({46.f, 34.f});
                clip->setAnchorPoint({0.5f, 0.5f});
                clip->setPosition({28.f, 22.f});

                sprite->setPosition({23.f, 17.f});
                sprite->setScale(std::max(46.f / size.width, 34.f / size.height));
                clip->addChild(sprite);
                target->second->addChild(clip, 2);
            });
    }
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

void OverlayPopup::onAiAgent(CCObject* sender) {
    m_aiAgent = static_cast<CCNode*>(sender)->getTag();
    for (int i = 0; i < static_cast<int>(m_aiAgentChips.size()); i++) {
        if (m_aiAgentChips[i]) m_aiAgentChips[i]->toggle(i == m_aiAgent);
    }
    if (!m_aiStatus) return;
    switch (m_aiAgent) {
        case 0: m_aiStatus->setText("Agent: Auto Free LLM (Chat & help)"); break;
        case 1: m_aiStatus->setText("Agent: Pollinations Free LLM (No limits)"); break;
        case 2: m_aiStatus->setText("Agent: Free Image Generator -> loads into Overlay"); break;
        case 3: m_aiStatus->setText("Agent: Free GIF Loop Generator -> loads into Overlay"); break;
        case 4: m_aiStatus->setText("Agent: Free Video Loop Generator -> loads into Overlay"); break;
        default: break;
    }
}

void OverlayPopup::onAiSend(CCObject*) {
    if (!m_aiInput || !m_aiStatus) return;
    auto prompt = trimInput(m_aiInput->getString());
    if (prompt.empty()) {
        m_aiStatus->setText("Type a message or prompt first.");
        return;
    }
    m_aiInput->setString("");

    if (m_aiAgent >= 2) {
        char const* kind = m_aiAgent == 2 ? "image" : (m_aiAgent == 3 ? "gif" : "video");
        m_aiStatus->setText(fmt::format("Generating free AI {}...", kind));
        community::generateMedia(prompt, kind, [this](bool success, std::string const& message) {
            if (s_current != this || !m_aiStatus) return;
            m_aiStatus->setText(message);
            if (success) ui::Toast::create(message, 2.5f)->show();
        });
        return;
    }

    static std::vector<std::pair<std::string, std::string>> s_messages;
    s_messages.push_back({"user", prompt});
    if (s_messages.size() > 18) {
        s_messages.erase(s_messages.begin(), s_messages.begin() + 2);
    }
    std::string agent = (m_aiAgent == 1) ? "pollinations" : "auto";
    m_aiStatus->setText("AI is thinking...");

    community::chat(s_messages, agent, [this](bool success, std::string const& content) {
        if (s_current != this || !m_aiStatus) return;
        if (!success) {
            m_aiStatus->setText(content);
            return;
        }
        s_messages.push_back({"assistant", content});
        auto shown = content;
        if (shown.size() > 260) shown.resize(257), shown += "...";
        m_aiStatus->setText(shown);
    });
}

void OverlayPopup::onCommunityBrowse(CCObject*) {
    if (!m_galleryStatus) return;
    auto generation = ++m_galleryGeneration;
    m_galleryStatus->setText("Loading community gallery...");
    community::browse([this, generation](bool success, std::string const& message,
                             std::vector<community::ImageItem> const& items) {
        if (s_current != this || generation != m_galleryGeneration) return;
        if (!success) {
            m_galleryStatus->setText(message);
            return;
        }
        m_galleryItems = items;
        m_galleryPage = 0;
        this->refreshGalleryBrowse();
        if (items.empty()) m_galleryStatus->setText("No published images yet.");
        else m_galleryStatus->setText(fmt::format("{} image(s) loaded. Click a row to load it.", items.size()));
    });
}

void OverlayPopup::onCommunityPagePrev(CCObject*) {
    if (m_galleryPage > 0) {
        m_galleryPage--;
        this->refreshGalleryBrowse();
    }
}

void OverlayPopup::onCommunityPageNext(CCObject*) {
    m_galleryPage++;
    this->refreshGalleryBrowse();
}

void OverlayPopup::onCommunitySelect(CCObject* sender) {
    auto index = static_cast<CCNode*>(sender)->getTag();
    if (index < 0 || static_cast<size_t>(index) >= m_galleryItems.size()) return;
    auto title = m_galleryItems[index].title;
    auto objectPath = m_galleryItems[index].objectPath;
    if (m_galleryStatus) m_galleryStatus->setText(fmt::format("Loading {}...", title));
    community::download(m_galleryItems[index].id, objectPath,
        [this, index, title](bool success, std::string const& message, int newDownloads) {
            if (s_current != this) return;
            if (success && static_cast<size_t>(index) < m_galleryItems.size()) {
                m_galleryItems[index].downloads = newDownloads > 0
                    ? newDownloads
                    : (m_galleryItems[index].downloads + 1);
                this->refreshGalleryBrowse();
            }
            if (m_galleryStatus) {
                m_galleryStatus->setText(success
                    ? fmt::format("{}: {} ({} DL)", title, message, newDownloads)
                    : message);
            }
        });
}

void OverlayPopup::onCommunityEditRow(CCObject* sender) {
    auto index = static_cast<CCNode*>(sender)->getTag();
    if (index < 0 || static_cast<size_t>(index) >= m_galleryItems.size()) return;
    auto const& item = m_galleryItems[index];
    m_editingImageId = item.id;
    if (m_uploadTitleInput) m_uploadTitleInput->setString(item.title);
    if (m_uploadCaptionInput) m_uploadCaptionInput->setString(item.caption);
    m_uploadIsNsfw = item.nsfw;
    if (m_uploadSafetyToggle) m_uploadSafetyToggle->toggle(m_uploadIsNsfw);

    std::string extraTags;
    for (int i = 0; i < 8; i++) m_uploadTagSelected[i] = false;
    for (auto const& tag : item.tags) {
        bool matched = false;
        for (int i = 0; i < 8; i++) {
            if (lowercase(tag) == lowercase(kCommunityTags[i])) {
                m_uploadTagSelected[i] = true;
                matched = true;
                break;
            }
        }
        if (!matched) {
            if (!extraTags.empty()) extraTags += ", ";
            extraTags += tag;
        }
    }
    for (int i = 0; i < 8; i++) {
        if (m_uploadTagToggles[i]) m_uploadTagToggles[i]->toggle(m_uploadTagSelected[i]);
    }
    if (m_uploadTagsInput) m_uploadTagsInput->setString(extraTags);
    if (m_uploadStatus) m_uploadStatus->setText("Editing image. Update details and press Choose & Upload to save.");
    m_gallerySub = 2;
    this->onGallerySub(nullptr);
}

void OverlayPopup::onCommunityCancelEdit(CCObject*) {
    m_editingImageId.clear();
    if (m_uploadTitleInput) m_uploadTitleInput->setString("");
    if (m_uploadCaptionInput) m_uploadCaptionInput->setString("");
    if (m_uploadTagsInput) m_uploadTagsInput->setString("");
    if (m_uploadStatus) m_uploadStatus->setText("");
    m_gallerySub = 1;
    this->onGallerySub(nullptr);
}

void OverlayPopup::onCommunityDeleteRow(CCObject* sender) {
    auto index = static_cast<CCNode*>(sender)->getTag();
    if (index < 0 || static_cast<size_t>(index) >= m_galleryItems.size()) return;
    auto id = m_galleryItems[index].id;
    auto objectPath = m_galleryItems[index].objectPath;
    auto title = m_galleryItems[index].title;
    lang::confirm(
        "Delete image?",
        fmt::format("Permanently delete '{}' from Community Gallery?", title),
        lang::tr("Cancel"),
        "Delete",
        [this, id, objectPath]() {
            if (m_galleryStatus) m_galleryStatus->setText("Deleting...");
            community::deleteImage(id, objectPath, [this](bool success, std::string const& message) {
                if (s_current != this) return;
                if (m_galleryStatus) m_galleryStatus->setText(message);
                if (success) this->onCommunityBrowse(nullptr);
            });
        });
}

void OverlayPopup::onCommunityTagToggle(CCObject* sender) {
    auto index = static_cast<CCNode*>(sender)->getTag();
    if (index < 0 || index >= 8) return;
    m_uploadTagSelected[index] = !m_uploadTagSelected[index];
}

void OverlayPopup::onCommunitySafetyToggle(CCObject*) {
    m_uploadIsNsfw = !m_uploadIsNsfw;
}

void OverlayPopup::onCommunityUpload(CCObject*) {
    if (!community::signedIn()) {
        if (m_communityStatus) m_communityStatus->setText("Sign in before uploading.");
        m_gallerySub = 0;
        this->onGallerySub(nullptr);
        return;
    }
    std::vector<std::string> tags;
    for (int i = 0; i < 8; i++) {
        if (m_uploadTagSelected[i]) tags.emplace_back(kCommunityTags[i]);
    }
    auto customTags = m_uploadTagsInput ? m_uploadTagsInput->getString() : std::string();
    size_t start = 0;
    while (start <= customTags.size()) {
        auto end = customTags.find(',', start);
        auto tag = trimInput(customTags.substr(start, end == std::string::npos ? end : end - start));
        if (!tag.empty() && std::find(tags.begin(), tags.end(), tag) == tags.end()) {
            tags.push_back(tag);
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (tags.empty()) {
        if (m_uploadStatus) m_uploadStatus->setText("Choose at least one tag.");
        return;
    }
    if (tags.size() > 8) {
        if (m_uploadStatus) m_uploadStatus->setText("Choose up to 8 tags.");
        return;
    }
    auto title = m_uploadTitleInput ? trimInput(m_uploadTitleInput->getString()) : std::string();
    if (title.empty()) title = "Community image";
    auto caption = m_uploadCaptionInput ? trimInput(m_uploadCaptionInput->getString()) : std::string();

    if (!m_editingImageId.empty()) {
        if (m_uploadStatus) m_uploadStatus->setText("Saving changes...");
        community::updateImage(m_editingImageId, title, caption, tags, m_uploadIsNsfw,
            [this](bool success, std::string const& message) {
                if (s_current != this) return;
                if (!success) {
                    if (m_uploadStatus) m_uploadStatus->setText(message);
                    return;
                }
                m_editingImageId.clear();
                if (m_galleryStatus) m_galleryStatus->setText(message);
                m_gallerySub = 1;
                this->onGallerySub(nullptr);
            });
        return;
    }

    if (m_uploadStatus) m_uploadStatus->setText("Choose an image to upload...");
    file::FilePickOptions options;
    options.filters.push_back({"Community images", {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif"}});
    static auto* s_task = new async::TaskHolder<file::PickResult>();
    s_task->spawn(
        file::pick(file::PickMode::OpenFile, options),
        [this, title, caption, tags](file::PickResult result) {
            if (s_current != this) return;
            if (!result.isOk() || !result.unwrap()) {
                if (m_uploadStatus) m_uploadStatus->setText("Image selection was cancelled or failed.");
                return;
            }
            auto path = result.unwrap().value();
            if (m_uploadStatus) m_uploadStatus->setText("Uploading...");
            community::upload(path.string(), title, caption, tags, m_uploadIsNsfw,
                [this](bool success, std::string const& message) {
                    if (s_current != this) return;
                    if (!success) {
                        if (m_uploadStatus) m_uploadStatus->setText(message);
                        return;
                    }
                    if (m_galleryStatus) m_galleryStatus->setText(message);
                    m_gallerySub = 1;
                    this->onGallerySub(nullptr);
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
        if (s_current != this) return;
        if (m_communityStatus) m_communityStatus->setText(message);
        if (success) this->refreshAccountState();
    });
}

void OverlayPopup::onCommunityRegister(CCObject*) {
    if (!m_communityEmailInput || !m_communityPasswordInput || !m_communityStatus) return;
    auto email = m_communityEmailInput->getString();
    auto password = m_communityPasswordInput->getString();
    m_communityStatus->setText("Creating account...");
    community::registerAccount(email, password, [this](bool success, std::string const& message) {
        if (s_current != this) return;
        if (m_communityStatus) m_communityStatus->setText(message);
        if (success && community::signedIn()) this->refreshAccountState();
    });
}

void OverlayPopup::onCommunityDiscord(CCObject*) {
    community::loginWithDiscord();
    if (m_communityStatus) {
        m_communityStatus->setText("Browser opened! After Discord login, copy the token and click Verify.");
    }
}

void OverlayPopup::onCommunityDiscordVerify(CCObject*) {
    if (!m_discordTokenInput || !m_communityStatus) return;
    auto token = m_discordTokenInput->getString();
    m_communityStatus->setText("Verifying Discord session...");
    community::completeOAuthToken(token, [this](bool success, std::string const& message) {
        if (s_current != this) return;
        if (m_communityStatus) m_communityStatus->setText(message);
        if (success) {
            if (m_discordTokenInput) m_discordTokenInput->setString("");
            this->refreshAccountState();
        }
    });
}

void OverlayPopup::onCommunitySignOut(CCObject*) {
    community::signOut();
    this->refreshAccountState();
    if (m_communityStatus) m_communityStatus->setText("Signed out.");
}

void OverlayPopup::onCompactToggle(CCObject*) {
    bool compact = !Mod::get()->getSavedValue<bool>("compact_menu", false);
    Mod::get()->setSavedValue("compact_menu", compact);
    float targetScale = compact ? 0.78f : 1.f;
    ui::popIn(m_mainLayer, m_mainLayer->getScale(), targetScale);
}

void OverlayPopup::onPickBallImage(CCObject*) {
    FloatingBall::pickCustomImage();
}

void OverlayPopup::onClearBallImage(CCObject*) {
    FloatingBall::clearCustomImage();
}
