#include "FloatingBall.hpp"
#include "Ui.hpp"
#include "ImageOverlay.hpp"
#include "OverlayPopup.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>

#ifdef GEODE_IS_MOBILE
static constexpr bool kBallDefault = true;
#else
static constexpr bool kBallDefault = false;
#endif

static Ref<FloatingBall> s_ball;
static constexpr float kRadius = 24.f;

FloatingBall* FloatingBall::create() {
    auto ret = new FloatingBall();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool FloatingBall::wanted() {
    return Mod::get()->getSavedValue<bool>("ball", kBallDefault);
}

void FloatingBall::setWanted(bool on) {
    Mod::get()->setSavedValue("ball", on);
    refresh();
    ImageOverlay::get()->notifyChange();
}

void FloatingBall::restyle() {
    if (s_ball) {
        s_ball->removeFromParent();
        s_ball = nullptr;
    }
    refresh();
}

void FloatingBall::refresh() {
    if (wanted()) {
        if (!s_ball) {
            s_ball = FloatingBall::create();
            if (s_ball) {
                s_ball->setZOrder(100400);
                geode::OverlayManager::get()->addChild(s_ball);
            }
        }
    } else if (s_ball) {
        s_ball->removeFromParent();
        s_ball = nullptr;
    }
}

bool FloatingBall::init() {
    if (!CCLayer::init()) return false;
    this->setTouchMode(kCCTouchesOneByOne);
    this->setTouchPriority(-700); // di atas popup (-500)
    this->setTouchEnabled(true);

    auto win = CCDirector::get()->getWinSize();
    m_icon = ui::ballIcon(kRadius);
    float nx = Mod::get()->getSavedValue<float>("ballx", 0.93f);
    float ny = Mod::get()->getSavedValue<float>("bally", 0.55f);
    m_icon->setPosition({win.width * nx, win.height * ny});
    this->addChild(m_icon);
    return true;
}

bool FloatingBall::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (!m_icon || !m_icon->isVisible()) return false;
    auto p = this->convertTouchToNodeSpace(touch);
    auto c = m_icon->getPosition();
    float dx = p.x - c.x, dy = p.y - c.y;
    if (std::sqrt(dx * dx + dy * dy) > kRadius + 8.f) return false;
    m_dragging = true;
    m_moved = 0.f;
    if (ui::theme().anim) {   // menciut halus saat ditekan
        m_icon->stopAllActions();
        m_icon->runAction(CCEaseOut::create(CCScaleTo::create(0.1f, 0.88f), 2.f));
    }
    return true; // sentuhan ini milik bola, tidak diteruskan ke game
}

void FloatingBall::ccTouchMoved(CCTouch* touch, CCEvent*) {
    if (!m_dragging) return;
    auto cur = touch->getLocation();
    auto prev = touch->getPreviousLocation();
    float dx = cur.x - prev.x, dy = cur.y - prev.y;
    m_moved += std::abs(dx) + std::abs(dy);
    auto win = CCDirector::get()->getWinSize();
    auto pos = m_icon->getPosition();
    pos.x = std::clamp(pos.x + dx, kRadius, win.width - kRadius);
    pos.y = std::clamp(pos.y + dy, kRadius, win.height - kRadius);
    m_icon->setPosition(pos);
}

void FloatingBall::ccTouchEnded(CCTouch*, CCEvent*) {
    if (!m_dragging) return;
    m_dragging = false;
    ui::popIn(m_icon, 0.88f);   // melenting kembali
    if (m_moved < 14.f) {
        OverlayPopup::toggle(); // tap = buka/tutup menu
    } else {
        this->savePos();
    }
}

void FloatingBall::ccTouchCancelled(CCTouch*, CCEvent*) {
    m_dragging = false;
    ui::popIn(m_icon, 0.88f);
    this->savePos();
}

void FloatingBall::savePos() {
    auto win = CCDirector::get()->getWinSize();
    auto p = m_icon->getPosition();
    Mod::get()->setSavedValue("ballx", p.x / win.width);
    Mod::get()->setSavedValue("bally", p.y / win.height);
}
