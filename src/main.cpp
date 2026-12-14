// Image Overlay - dibuat oleh mimiixann
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include "ImageOverlay.hpp"
#include "OverlayPopup.hpp"
#include "FloatingBall.hpp"

using namespace geode::prelude;

// tombol di menu utama: bulat, ukuran dan warna sama dengan tombol bawah lainnya
class $modify(OverlayMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        ImageOverlay::get()->restoreIfNeeded();
        FloatingBall::refresh();

        if (auto menu = this->getChildByID("bottom-menu")) {
            auto top = CCSprite::create("logo.png"_spr);
            if (!top) top = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
            auto spr = CircleButtonSprite::create(top, CircleBaseColor::Pink, CircleBaseSize::MediumAlt);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(OverlayMenu::onOverlay));
            btn->setID("overlay-button"_spr);
            menu->addChild(btn);
            menu->updateLayout(); // tombol lain otomatis bergeser, tidak saling menimpa
        }
        return true;
    }
    void onOverlay(CCObject*) { OverlayPopup::toggle(); }
};

// keyboard (PC): F8 = Mode Edit, dan tombol kontrol saat popup/Mode Edit aktif
class $modify(OverlayKeys, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && ImageOverlay::get()->handleKey(key, this->getShiftKeyPressed())) {
            return true;
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};

// keybind buka menu (default K, bisa diganti di pengaturan mod)
$execute {
    listenForKeybindSettingPresses("open-menu", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) OverlayPopup::toggle();
        return false;
    });
}
