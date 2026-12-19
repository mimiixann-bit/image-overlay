// Image Overlay - dibuat oleh mimiixann
#include <Geode/Geode.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#ifndef GEODE_IS_IOS
#include <Geode/modify/CCMouseDispatcher.hpp>
#endif
#include <Geode/ui/BasedButtonSprite.hpp>
#include "CustomBackground.hpp"
#include "ImageOverlay.hpp"
#include "CropPopup.hpp"
#include "Lang.hpp"
#include "OverlayPopup.hpp"
#include "FloatingBall.hpp"

using namespace geode::prelude;

// tombol di menu utama: bulat, ukuran dan warna sama dengan tombol bawah lainnya
class $modify(OverlayMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        custombg::applyMenuBackground(this);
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

class $modify(OverlayPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        custombg::applyLevelBackground(this);
        return true;
    }
};

class $modify(OverlayEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) return false;
        custombg::applyLevelBackground(this);
        return true;
    }
};

// scroll mouse (PC): memperbesar/memperkecil saat Mode Edit atau kuas aktif
#ifndef GEODE_IS_IOS
class $modify(OverlayScroll, CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        auto m = ImageOverlay::get();
        if (m->editMode()) {
            m->scaleBy(y < 0.f ? 1.08f : 1.f / 1.08f);
            return true;
        }
        if (m->brushing()) {
            m->brushResize(y < 0.f ? 4.f : -4.f);
            return true;
        }
        return CCMouseDispatcher::dispatchScrollMSG(y, x);
    }
};
#endif

namespace {
    enum class Ctx { Global, Edit, EditOrBrush, Brush };

    struct Bind {
        char const* id;
        Ctx ctx;
        bool repeat;      // boleh diulang saat tombol ditahan
        void (*fn)(bool shift);
    };

    ImageOverlay* M() { return ImageOverlay::get(); }

    Bind const kBinds[] = {
        // --- umum ---
        {"open-menu", Ctx::Global, false, [](bool) { OverlayPopup::toggle(); }},
        {"pick-image", Ctx::Global, false, [](bool) { M()->pickImage(); }},
        {"toggle-overlay", Ctx::Global, false, [](bool) { M()->toggleOverlay(); }},
        {"toggle-bg-remove", Ctx::Global, false, [](bool) { M()->toggleBg(); }},
        {"toggle-hide-level", Ctx::Global, false, [](bool) { M()->setHideInLevel(!M()->hideInLevel()); }},
        {"toggle-hide-editor", Ctx::Global, false, [](bool) { M()->setHideInEditor(!M()->hideInEditor()); }},
        {"toggle-ball", Ctx::Global, false, [](bool) { FloatingBall::setWanted(!FloatingBall::wanted()); }},
        {"edit-mode", Ctx::Global, false, [](bool) { M()->setEditMode(!M()->editMode()); }},
        {"brush-mode", Ctx::Global, false, [](bool) {
            if (M()->brushing()) M()->endBrush();
            else M()->beginBrush();
        }},
        {"crop-mode", Ctx::Global, false, [](bool) {
            OverlayPopup::closeIfOpen();
            CropPopup::toggle();
        }},
        {"crop-reset", Ctx::Global, false, [](bool) { M()->resetCrop(); }},
        {"layer-next", Ctx::Global, false, [](bool) { M()->selectLayer(M()->layerIndex() + 1); }},
        {"layer-prev", Ctx::Global, false, [](bool) { M()->selectLayer(M()->layerIndex() - 1); }},
        {"layer-add", Ctx::Global, false, [](bool) { M()->addLayer(); }},
        {"layer-delete", Ctx::Global, false, [](bool) { M()->removeLayer(); }},
        {"layer-up", Ctx::Global, false, [](bool) { M()->moveLayer(1); }},
        {"layer-down", Ctx::Global, false, [](bool) { M()->moveLayer(-1); }},
        {"cycle-language", Ctx::Global, false, [](bool) { lang::cycle(); OverlayPopup::reopenIfOpen(); }},
        // --- saat kuas aktif ---
        {"brush-toggle-mode", Ctx::Brush, false, [](bool) { M()->brushToggleMode(); }},
        {"brush-clear", Ctx::Brush, false, [](bool) { M()->clearBrush(); }},
        // --- saat menu terbuka atau Mode Edit (dan ukuran kuas saat kuas aktif) ---
        {"move-left", Ctx::Edit, true, [](bool s) { M()->nudge(-1.f, 0.f, s); }},
        {"move-right", Ctx::Edit, true, [](bool s) { M()->nudge(1.f, 0.f, s); }},
        {"move-up", Ctx::Edit, true, [](bool s) { M()->nudge(0.f, 1.f, s); }},
        {"move-down", Ctx::Edit, true, [](bool s) { M()->nudge(0.f, -1.f, s); }},
        {"scale-up", Ctx::EditOrBrush, true, [](bool s) {
            if (M()->brushing()) M()->brushResize(s ? 2.f : 6.f);
            else M()->scaleBy(s ? 1.01f : 1.05f);
        }},
        {"scale-down", Ctx::EditOrBrush, true, [](bool s) {
            if (M()->brushing()) M()->brushResize(s ? -2.f : -6.f);
            else M()->scaleBy(s ? 1.f / 1.01f : 1.f / 1.05f);
        }},
        {"rotate-left", Ctx::Edit, true, [](bool s) { M()->rotateBy(s ? -1.f : -5.f); }},
        {"rotate-right", Ctx::Edit, true, [](bool s) { M()->rotateBy(s ? 1.f : 5.f); }},
        {"opacity-up", Ctx::Edit, true, [](bool) { M()->opacityBy(0.05f); }},
        {"opacity-down", Ctx::Edit, true, [](bool) { M()->opacityBy(-0.05f); }},
        {"flip-h", Ctx::Edit, false, [](bool) { M()->toggleFlipX(); }},
        {"flip-v", Ctx::Edit, false, [](bool) { M()->toggleFlipY(); }},
        {"ratio-cycle", Ctx::Edit, false, [](bool) { M()->cycleRatio(); }},
        {"reset-transform", Ctx::Edit, false, [](bool) { M()->resetTransform(); }},
        {"bg-transp-down", Ctx::Edit, true, [](bool) { M()->transpBy(-5); }},
        {"bg-transp-up", Ctx::Edit, true, [](bool) { M()->transpBy(5); }},
    };

    bool ctxActive(Ctx c) {
        auto m = ImageOverlay::get();
        switch (c) {
            case Ctx::Global: return true;
            case Ctx::Edit: return m->editContext();
            case Ctx::EditOrBrush: return m->editContext() || m->brushing();
            case Ctx::Brush: return m->brushing();
        }
        return false;
    }
}

$on_game(Loaded) {
    ImageOverlay::get()->restoreIfNeeded();
    FloatingBall::refresh();
}

// semua fitur bisa diatur tombolnya di pengaturan mod
$execute {
    for (auto const& b : kBinds) {
        listenForKeybindSettingPresses(b.id, [b](Keybind const&, bool down, bool repeat, double) {
            if (!down) return false;
            if (repeat && !b.repeat) return false;
            if (!ctxActive(b.ctx)) return false;
            b.fn(CCKeyboardDispatcher::get()->getShiftKeyPressed());
            return true;
        });
    }
    listenForSettingChanges<std::string>("language", [](std::string) {
        OverlayPopup::reopenIfOpen();
    });
    listenForSettingChanges<int64_t>("max-image-size", [](int64_t) {
        ImageOverlay::get()->reloadAllImages();
    });
}
