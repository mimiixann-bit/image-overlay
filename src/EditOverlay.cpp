#include "EditOverlay.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include "OverlayPopup.hpp"
#include <cmath>

EditOverlay* EditOverlay::create() {
    auto ret = new EditOverlay();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool EditOverlay::init() {
    if (!CCLayer::init()) return false;
    this->setTouchMode(kCCTouchesOneByOne);
    this->setTouchPriority(-650);
    this->setTouchEnabled(true);

    auto win = CCDirector::get()->getWinSize();
    m_hint = ui::HudText::create(11.f, win.width - 24.f, ui::Align::Left);
    m_hint->setAnchorPoint({0.f, 1.f});
    m_hint->setPosition({8.f, win.height - 8.f});
    this->addChild(m_hint);

    m_status = ui::HudText::create(10.5f, win.width - 24.f);
    m_status->setAnchorPoint({0.5f, 0.f});
    m_status->setPosition({win.width / 2.f, 56.f});
    this->addChild(m_status);

    float sp = std::min(120.f, (win.width - 24.f) / 3.f);
    auto bar = ui::roundRect({sp * 3.f + 10.f, 44.f}, ui::rad(44.f, 22.f), {14, 16, 24, 225}, 1.f, ui::kLine());
    bar->setPosition({win.width / 2.f - sp * 1.5f - 5.f, 4.f});
    this->addChild(bar, -1);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setTouchPriority(-660);   // tombol lebih dulu dari gesture
    this->addChild(menu);
    auto mk = [&](std::string const& text, SEL_MenuHandler cb, float x, ui::Style st) {
        auto btn = ui::makeItem(ui::buttonNode(text, sp - 8.f, 28.f, st, 12.f), this, cb);
        btn->setPosition({win.width / 2.f + x, 26.f});
        menu->addChild(btn);
    };
    mk(lang::tr("Menu"), menu_selector(EditOverlay::onMenu), -sp, ui::Style::Secondary);
    mk(lang::tr("Brush"), menu_selector(EditOverlay::onBrush), 0.f, ui::Style::Secondary);
    mk(lang::tr("Done"), menu_selector(EditOverlay::onDone), sp, ui::Style::Primary);

    this->updateHint();
    return true;
}

void EditOverlay::updateHint() {
    auto mgr = ImageOverlay::get();
    auto& s = mgr->state();
    m_hint->setString((lang::tr("EDIT MODE") + "   " + lang::trf("Layer {}/{}", mgr->layerIndex() + 1, mgr->layerCount()) +
                       "\n" + lang::tr("Drag = move  |  Wheel / pinch = size  |  Two fingers = rotate")).c_str());
    m_status->setString(lang::trf("Size {:.2f}x | Rotation {:.0f} | Pos {:.0f}%,{:.0f}% | Opacity {:.0f}% | BG {}% | Ratio {}",
        s.scale, s.rotation, s.x * 100.f, s.y * 100.f, s.opacity * 100.f, s.bgTransp, lang::tr(mgr->ratioName())).c_str());
}

void EditOverlay::resetPinch() {
    m_lastDist = 0.f;
    m_lastAng = 0.f;
}

bool EditOverlay::ccTouchBegan(CCTouch* touch, CCEvent*) {
    auto loc = touch->getLocation();
    if (m_pos.empty()) {
        // sentuhan pertama: pilih layer yang disentuh
        auto mgr = ImageOverlay::get();
        int hit = mgr->hitLayer(loc);
        if (hit >= 0 && hit != mgr->layerIndex()) mgr->selectLayer(hit);
    }
    m_pos[touch->getID()] = loc;
    this->resetPinch();
    return true;   // semua sentuhan dipakai di sini selama Mode Edit
}

void EditOverlay::ccTouchMoved(CCTouch* touch, CCEvent*) {
    auto id = touch->getID();
    auto it = m_pos.find(id);
    if (it == m_pos.end()) return;
    auto cur = touch->getLocation();
    auto prev = touch->getPreviousLocation();
    it->second = cur;
    auto mgr = ImageOverlay::get();
    if (m_pos.size() == 1) {
        mgr->dragBy({cur.x - prev.x, cur.y - prev.y});
    } else if (m_pos.size() >= 2) {
        auto a = m_pos.begin()->second;
        auto b = std::next(m_pos.begin())->second;
        float dx = b.x - a.x, dy = b.y - a.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        float ang = std::atan2(dy, dx) * 180.f / 3.14159265f;
        if (m_lastDist > 1.f && dist > 1.f) {
            float dAng = ang - m_lastAng;
            while (dAng > 180.f) dAng -= 360.f;
            while (dAng < -180.f) dAng += 360.f;
            mgr->pinch(dist / m_lastDist, -dAng);
        }
        m_lastDist = dist;
        m_lastAng = ang;
    }
}

void EditOverlay::ccTouchEnded(CCTouch* touch, CCEvent*) {
    m_pos.erase(touch->getID());
    this->resetPinch();
}

void EditOverlay::ccTouchCancelled(CCTouch* touch, CCEvent*) {
    m_pos.erase(touch->getID());
    this->resetPinch();
}

void EditOverlay::onDone(CCObject*) { ImageOverlay::get()->setEditMode(false); }
void EditOverlay::onMenu(CCObject*) {
    ImageOverlay::get()->setEditMode(false);
    OverlayPopup::toggle();
}
void EditOverlay::onBrush(CCObject*) { ImageOverlay::get()->beginBrush(); }
