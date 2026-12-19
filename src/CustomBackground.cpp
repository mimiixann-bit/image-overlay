#include "CustomBackground.hpp"
#include "FilePath.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>

namespace custombg {
namespace {
    constexpr char kMenuKey[] = "custom_menu_background";
    constexpr char kLevelKey[] = "custom_level_background";
    constexpr char kMenuNodeID[] = "mimiixann.image-overlay.menu-background";
    constexpr char kLevelNodeID[] = "mimiixann.image-overlay.level-background";

    std::string savedName(bool menu) {
        return Mod::get()->getSavedValue<std::string>(menu ? kMenuKey : kLevelKey, "");
    }

    asp::fs::Path savedPath(bool menu) {
        auto name = savedName(menu);
        return name.empty() ? asp::fs::Path() : Mod::get()->getSaveDir() / name;
    }

    std::string fileName(asp::fs::Path const& path, bool menu) {
        auto extension = path.extension().value_or(".png");
        std::string ext(extension);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) {
            return (char)std::tolower(ch);
        });
        if (ext != ".png" && ext != ".jpg" && ext != ".jpeg") return "";
        return fmt::format("custom-{}-background{}", menu ? "menu" : "level", ext);
    }

    void removeSavedFile(std::string const& name) {
        if (name.empty()) return;
        auto path = Mod::get()->getSaveDir() / name;
        auto native = fileutil::toStdPath(path);
        if (!native) return;
        std::error_code ec;
        std::filesystem::remove(*native, ec);
        if (ec) log::warn("Could not remove custom background '{}': {}", path.string(), ec.message());
    }

    void setBackground(asp::fs::Path const& source, bool menu) {
        auto name = fileName(source, menu);
        if (name.empty()) {
            lang::alert(lang::tr("Unsupported image"), lang::tr("Choose a PNG or JPEG image."));
            return;
        }
        auto destination = Mod::get()->getSaveDir() / name;
        auto nativeSource = fileutil::toStdPath(source);
        auto nativeDestination = fileutil::toStdPath(destination);
        if (!nativeSource || !nativeDestination) {
            lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
            return;
        }

        std::error_code ec;
        bool sameFile = false;
        if (std::filesystem::exists(*nativeDestination, ec) && !ec) {
            sameFile = std::filesystem::equivalent(*nativeSource, *nativeDestination, ec);
        }
        if (ec) {
            log::error("Could not inspect custom background '{}': {}", source.string(), ec.message());
            lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
            return;
        }
        if (!sameFile) {
            std::filesystem::copy_file(*nativeSource, *nativeDestination,
                std::filesystem::copy_options::overwrite_existing, ec);
        }
        if (ec) {
            log::error("Could not copy custom background '{}': {}", source.string(), ec.message());
            lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
            return;
        }
        CCTextureCache::get()->removeTextureForKey(destination.string().c_str());

        auto key = menu ? kMenuKey : kLevelKey;
        auto previous = savedName(menu);
        Mod::get()->setSavedValue<std::string>(key, name);
        if (previous != name) removeSavedFile(previous);
        refreshCurrentBackgrounds();
        ImageOverlay::get()->notifyChange();
    }

    void pickBackground(bool menu) {
        static auto* menuTask = new async::TaskHolder<file::PickResult>();
        static auto* levelTask = new async::TaskHolder<file::PickResult>();
        auto* task = menu ? menuTask : levelTask;
        file::FilePickOptions options;
        options.filters.push_back({"Images", {"*.png", "*.jpg", "*.jpeg"}});
        task->spawn(file::pick(file::PickMode::OpenFile, options),
            [menu](file::PickResult result) {
                if (!result.isOk()) return;
                auto selected = result.unwrap();
                if (selected && !selected->empty()) setBackground(*selected, menu);
            });
    }

    CCSprite* coverSprite(std::string const& path) {
        auto sprite = CCSprite::create(path.c_str());
        if (!sprite) {
            log::error("Could not load custom background '{}'", path);
            return nullptr;
        }
        auto imageSize = sprite->getContentSize();
        auto screenSize = CCDirector::get()->getWinSize();
        if (imageSize.width <= 0.f || imageSize.height <= 0.f) return nullptr;
        float scale = std::max(screenSize.width / imageSize.width, screenSize.height / imageSize.height);
        sprite->setAnchorPoint({0.5f, 0.5f});
        sprite->setPosition({screenSize.width * 0.5f, screenSize.height * 0.5f});
        sprite->setScale(scale);
        return sprite;
    }

    void removeCustomChild(CCNode* parent, char const* id) {
        if (parent) {
            if (auto existing = parent->getChildByID(id)) existing->removeFromParentAndCleanup(true);
        }
    }
}

bool hasMenuBackground() {
    return !savedName(true).empty() && savedPath(true).exists();
}

bool hasLevelBackground() {
    return !savedName(false).empty() && savedPath(false).exists();
}

void pickMenuBackground() {
    pickBackground(true);
}

void pickLevelBackground() {
    pickBackground(false);
}

void clearMenuBackground() {
    auto previous = savedName(true);
    Mod::get()->setSavedValue<std::string>(kMenuKey, "");
    removeSavedFile(previous);
    refreshCurrentBackgrounds();
    ImageOverlay::get()->notifyChange();
}

void clearLevelBackground() {
    auto previous = savedName(false);
    Mod::get()->setSavedValue<std::string>(kLevelKey, "");
    removeSavedFile(previous);
    refreshCurrentBackgrounds();
    ImageOverlay::get()->notifyChange();
}

void applyMenuBackground(MenuLayer* layer) {
    if (!layer) return;
    auto name = savedName(true);
    if (name.empty() || !savedPath(true).exists()) {
        removeCustomChild(layer, kMenuNodeID);
        return;
    }

    auto sprite = coverSprite(savedPath(true).string());
    if (!sprite) return;
    removeCustomChild(layer, kMenuNodeID);
    sprite->setID(kMenuNodeID);
    layer->addChild(sprite, -1);
}

void applyLevelBackground(GJBaseGameLayer* layer) {
    if (!layer) return;
    auto background = layer->m_background;
    auto parent = background && background->getParent() ? background->getParent() : static_cast<CCNode*>(layer);
    auto name = savedName(false);
    if (name.empty() || !savedPath(false).exists()) {
        removeCustomChild(parent, kLevelNodeID);
        if (background) background->setVisible(true);
        return;
    }

    auto sprite = coverSprite(savedPath(false).string());
    if (!sprite) return;
    removeCustomChild(parent, kLevelNodeID);
    int zOrder = background ? background->getZOrder() : -100;
    if (background) background->setVisible(false);
    sprite->setID(kLevelNodeID);
    parent->addChild(sprite, zOrder);
}

void refreshCurrentBackgrounds() {
    applyMenuBackground(MenuLayer::get());
    auto manager = GameManager::get();
    if (manager->m_playLayer) applyLevelBackground(manager->m_playLayer);
    if (manager->m_levelEditorLayer) applyLevelBackground(manager->m_levelEditorLayer);
}
}
