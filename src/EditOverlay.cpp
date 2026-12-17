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
    m_hint = CCLabelBMFont::create("", lang::font("chatFont.fnt"));
    m_hint->setAnchorPoint({0.f, 1.f});
    m_hint->setScale(lang::fs("chatFont.fnt", 0.6f));
    m_hint->setOpacity(230);
    m_hint->setPosition({8.f, win.height - 8.f});
    this->addChild(m_hint);

    m_status = CCLabelBMFont::create("", lang::font("chatFont.fnt"));
    m_status->setAnchorPoint({0.5f, 0.f});
    m_status->setScale(lang::fs("chatFont.fnt", 0.55f));
    m_status->setOpacity(230);
    m_status->setPosition({win.width / 2.f, 52.f});
    this->addChild(m_status);

    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setTouchPriority(-660);   // tombol lebih dulu dari gesture
    this->addChild(menu);
    auto mk = [&](std::string const& text, SEL_MenuHandler cb, float x, char const* bg) {
        auto spr = ButtonSprite::create(text.c_str(), lang::font("goldFont.fnt"), bg, lang::fs("goldFont.fnt", 0.55f));
        auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
        btn->setPosition({win.width / 2.f + x, 26.f});
        menu->addChild(btn);
    };
    mk(lang::tr("Menu"), menu_selector(EditOverlay::onMenu), -110.f, "GJ_button_02.png");
    mk(lang::tr("Brush"), menu_selector(EditOverlay::onBrush), 0.f, "GJ_button_02.png");
    mk(lang::tr("Done"), menu_selector(EditOverlay::onDone), 110.f, "GJ_button_01.png");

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
