// Image Overlay - dibuat oleh mimiixann
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include "ImageOverlay.hpp"
#include "OverlayPopup.hpp"

using namespace geode::prelude;

static CCMenuItemSpriteExtra* makeButton(CCObject* target, SEL_MenuHandler cb) {
    auto spr = CCSprite::create("logo.png"_spr);
    if (!spr) spr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
    spr->setScale(0.9f);
    auto btn = CCMenuItemSpriteExtra::create(spr, target, cb);
    btn->setID("overlay-button"_spr);
    return btn;
}

class $modify(OverlayMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        ImageOverlay::get()->restoreIfNeeded();
        if (auto menu = this->getChildByID("bottom-menu")) {
            menu->addChild(makeButton(this, menu_selector(OverlayMenu::onOverlay)));
            menu->updateLayout();
        }
        return true;
    }
    void onOverlay(CCObject*) { OverlayPopup::create()->show(); }
};

class $modify(OverlayPause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (auto menu = this->getChildByID("right-button-menu")) {
            menu->addChild(makeButton(this, menu_selector(OverlayPause::onOverlay)));
            menu->updateLayout();
        }
    }
    void onOverlay(CCObject*) { OverlayPopup::create()->show(); }
};

// keyboard (PC): F8 = Mode Edit, dan semua tombol kontrol saat popup/Mode Edit aktif
class $modify(OverlayKeys, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && ImageOverlay::get()->handleKey(key, this->getShiftKeyPressed())) {
            return true;
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};
