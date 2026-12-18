#include "BrushLayer.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <algorithm>
#include <cmath>

BrushLayer* BrushLayer::create() {
    auto ret = new BrushLayer();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool BrushLayer::init() {
    if (!CCLayer::init()) return false;
    this->setTouchMode(kCCTouchesOneByOne);
    this->setTouchPriority(-680);
    this->setTouchEnabled(true);
    this->scheduleUpdate();

    auto win = CCDirector::get()->getWinSize();
    m_cursor = CCDrawNode::create();
    this->addChild(m_cursor, 5);

    auto hint = ui::HudText::create(11.5f, win.width - 40.f);
    hint->setText(lang::tr("Paint over the image: Erase hides, Restore brings it back."));
    hint->setAnchorPoint({0.5f, 1.f});
    hint->setPosition({win.width / 2.f, win.height - 8.f});
    this->addChild(hint);

    m_sizeLabel = ui::HudText::create(11.f);
    m_sizeLabel->setAnchorPoint({0.5f, 0.f});
    m_sizeLabel->setPosition({win.width / 2.f, 58.f});
    this->addChild(m_sizeLabel);

    // tombol: jarak menyesuaikan lebar layar
    float sp = std::min(92.f, (win.width - 24.f) / 6.f);
    float bw = sp - 6.f;
    auto bar = ui::roundRect({sp * 6.f + 10.f, 44.f}, ui::rad(44.f, 22.f), {14, 16, 24, 225}, 1.f, ui::kLine());
    bar->setPosition({win.width / 2.f - sp * 3.f - 5.f, 4.f});
    this->addChild(bar, -1);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setTouchPriority(-690);
    this->addChild(menu);

    char const* names[2] = {"Erase", "Restore"};
    for (int i = 0; i < 2; i++) {
        auto txt = lang::tr(names[i]);
        auto off = ui::buttonNode(txt, bw, 28.f, ui::Style::Secondary, 11.5f);
        auto on = ui::buttonNode(txt, bw, 28.f, ui::Style::Primary, 11.5f);
        m_modeBtn[i] = CCMenuItemToggler::create(off, on, this, menu_selector(BrushLayer::onMode));
        m_modeBtn[i]->setTag(i + 1);
        m_modeBtn[i]->setPosition({win.width / 2.f + (i - 2.5f) * sp, 26.f});
        menu->addChild(m_modeBtn[i]);
    }
    auto mk = [&](char const* text, SEL_MenuHandler cb, int slot, int tag, ui::Style st) {
        auto btn = ui::makeItem(ui::buttonNode(lang::tr(text), bw, 28.f, st, 11.5f), this, cb);
        btn->setTag(tag);
        btn->setPosition({win.width / 2.f + (slot - 2.5f) * sp, 26.f});
        menu->addChild(btn);
    };
    mk("Smaller", menu_selector(BrushLayer::onSize), 2, -1, ui::Style::Secondary);
    mk("Bigger", menu_selector(BrushLayer::onSize), 3, 1, ui::Style::Secondary);
    mk("Clear", menu_selector(BrushLayer::onClear), 4, 0, ui::Style::Danger);
    mk("Done", menu_selector(BrushLayer::onDone), 5, 0, ui::Style::Primary);

    this->syncModes();
    return true;
}

void BrushLayer::syncModes() {
    for (int i = 0; i < 2; i++) m_modeBtn[i]->toggle(m_mode == i + 1);
    if (m_sizeLabel) {
        m_sizeLabel->setString(lang::trf("Brush size: {}px", (int)std::lround(m_radius)).c_str());
    }
}

void BrushLayer::adjustSize(float delta) {
    m_radius = std::clamp(m_radius + delta, 6.f, 90.f);
    this->syncModes();
    if (!m_down) {
        auto win = CCDirector::get()->getWinSize();
        this->drawCursor({win.width / 2.f, win.height / 2.f}, true);
        m_previewTimer = 0.6f;
    } else {
        this->drawCursor(m_last, true);
    }
}

void BrushLayer::toggleMode() {
    m_mode = (m_mode == 1) ? 2 : 1;
    this->syncModes();
}

void BrushLayer::onMode(CCObject* sender) {
    m_mode = (uint8_t)static_cast<CCNode*>(sender)->getTag();
    this->syncModes();
}

void BrushLayer::onSize(CCObject* sender) {
    int dir = static_cast<CCNode*>(sender)->getTag();
    this->adjustSize(dir * 6.f);
}

void BrushLayer::onClear(CCObject*) { ImageOverlay::get()->clearBrush(); }
void BrushLayer::onDone(CCObject*) { ImageOverlay::get()->endBrush(); }

void BrushLayer::update(float dt) {
    ImageOverlay::get()->brushFlush(false);
    if (m_previewTimer > 0.f && !m_down) {
        m_previewTimer -= dt;
        if (m_previewTimer <= 0.f) this->drawCursor({0.f, 0.f}, false);
    }
}

void BrushLayer::drawCursor(CCPoint p, bool show) {
    m_cursor->clear();
    if (!show) return;
    ccColor4F col = m_mode == 1 ? ccColor4F{1.f, 0.35f, 0.35f, 1.f} : ccColor4F{0.4f, 1.f, 0.4f, 1.f};
    const int N = 28;
    for (int i = 0; i < N; i++) {
        float a0 = i * 6.2831853f / N, a1 = (i + 1) * 6.2831853f / N;
        m_cursor->drawSegment({p.x + std::cos(a0) * m_radius, p.y + std::sin(a0) * m_radius},
                              {p.x + std::cos(a1) * m_radius, p.y + std::sin(a1) * m_radius}, 1.2f, col);
    }
}

bool BrushLayer::ccTouchBegan(CCTouch* touch, CCEvent*) {
    m_down = true;
    m_previewTimer = 0.f;
    m_last = touch->getLocation();
    ImageOverlay::get()->paint(m_last, m_radius, m_mode);
    this->drawCursor(m_last, true);
    return true;
}

void BrushLayer::ccTouchMoved(CCTouch* touch, CCEvent*) {
    if (!m_down) return;
    auto p = touch->getLocation();
    float dx = p.x - m_last.x, dy = p.y - m_last.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    float step = std::max(2.f, m_radius * 0.35f);
    int n = std::max(1, (int)std::ceil(dist / step));
    auto mgr = ImageOverlay::get();
    for (int i = 1; i <= n; i++)
        mgr->paint({m_last.x + dx * i / n, m_last.y + dy * i / n}, m_radius, m_mode);
    m_last = p;
    this->drawCursor(p, true);
}

void BrushLayer::ccTouchEnded(CCTouch*, CCEvent*) {
    m_down = false;
    this->drawCursor({0.f, 0.f}, false);
    auto mgr = ImageOverlay::get();
    mgr->brushFlush(true);
    mgr->saveBrush();
}

void BrushLayer::ccTouchCancelled(CCTouch* t, CCEvent* e) { this->ccTouchEnded(t, e); }
