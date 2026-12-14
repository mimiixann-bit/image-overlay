// Image Overlay - dibuat oleh mimiixann
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CCMouseDispatcher.hpp>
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
            menu->updateLayout();
        }
        return true;
    }
    void onOverlay(CCObject*) { OverlayPopup::toggle(); }
};

// scroll mouse (PC): memperbesar/memperkecil saat Mode Edit atau kuas aktif
class $modify(OverlayScroll, CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        auto m = ImageOverlay::get();
        if (m->editMode()) {
            m->scaleBy(y < 0.f ? 1.08f : 1.f / 1.08f);
            return true;
        }
        return CCMouseDispatcher::dispatchScrollMSG(y, x);
    }
};

namespace {
    struct Bind {
        char const* id;
        bool global;      // true = berlaku di mana saja; false = hanya saat menu/Mode Edit aktif
        bool repeat;      // boleh diulang saat tombol ditahan
        void (*fn)(bool shift);
    };

    ImageOverlay* M() { return ImageOverlay::get(); }

    Bind const kBinds[] = {
        // --- umum ---
        {"open-menu", true, false, [](bool) { OverlayPopup::toggle(); }},
        {"toggle-overlay", true, false, [](bool) { M()->toggleOverlay(); }},
        {"toggle-bg-remove", true, false, [](bool) { M()->toggleBg(); }},
        {"toggle-hide-level", true, false, [](bool) { M()->setHideInLevel(!M()->hideInLevel()); }},
        {"toggle-hide-editor", true, false, [](bool) { M()->setHideInEditor(!M()->hideInEditor()); }},
        {"edit-mode", true, false, [](bool) { M()->setEditMode(!M()->editMode()); }},
        {"brush-mode", true, false, [](bool) {
            if (M()->brushing()) M()->endBrush();
            else { OverlayPopup::closeIfOpen(); M()->beginBrush(); }
        }},
        {"layer-next", true, false, [](bool) { M()->selectLayer(M()->layerIndex() + 1); }},
        {"layer-prev", true, false, [](bool) { M()->selectLayer(M()->layerIndex() - 1); }},
        {"layer-add", true, false, [](bool) { M()->addLayer(); }},
        {"layer-delete", true, false, [](bool) { M()->removeLayer(); }},
        // --- saat menu terbuka atau Mode Edit ---
        {"move-left", false, true, [](bool s) { M()->nudge(-1.f, 0.f, s); }},
        {"move-right", false, true, [](bool s) { M()->nudge(1.f, 0.f, s); }},
        {"move-up", false, true, [](bool s) { M()->nudge(0.f, 1.f, s); }},
        {"move-down", false, true, [](bool s) { M()->nudge(0.f, -1.f, s); }},
        {"scale-up", false, true, [](bool s) { M()->scaleBy(s ? 1.01f : 1.05f); }},
        {"scale-down", false, true, [](bool s) { M()->scaleBy(s ? 1.f / 1.01f : 1.f / 1.05f); }},
        {"rotate-left", false, true, [](bool s) { M()->rotateBy(s ? -1.f : -5.f); }},
        {"rotate-right", false, true, [](bool s) { M()->rotateBy(s ? 1.f : 5.f); }},
        {"opacity-up", false, true, [](bool) { M()->opacityBy(0.05f); }},
        {"opacity-down", false, true, [](bool) { M()->opacityBy(-0.05f); }},
        {"flip-h", false, false, [](bool) { M()->toggleFlipX(); }},
        {"flip-v", false, false, [](bool) { M()->toggleFlipY(); }},
        {"ratio-cycle", false, false, [](bool) { M()->cycleRatio(); }},
        {"reset-transform", false, false, [](bool) { M()->resetTransform(); }},
        {"bg-transp-down", false, true, [](bool) { M()->transpBy(-5); }},
        {"bg-transp-up", false, true, [](bool) { M()->transpBy(5); }},
    };
}

// semua fitur bisa diatur tombolnya di pengaturan mod
$execute {
    for (auto const& b : kBinds) {
        listenForKeybindSettingPresses(b.id, [b](Keybind const&, bool down, bool repeat, double) {
            if (!down) return false;
            if (repeat && !b.repeat) return false;
            if (!b.global && !ImageOverlay::get()->editContext()) return false;
            b.fn(CCKeyboardDispatcher::get()->getShiftKeyPressed());
            return true;
        });
    }
}
