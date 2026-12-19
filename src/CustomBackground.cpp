#include "CustomBackground.hpp"
#include "FilePath.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/cocos/misc_nodes/CCClippingNode.h>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>

namespace custombg {
namespace {
    constexpr char kMenuKey[] = "custom_menu_background";
    constexpr char kLevelKey[] = "custom_level_background";
    constexpr char kMenuNodeID[] = "mimiixann.image-overlay.menu-background";
    constexpr char kLevelNodeID[] = "mimiixann.image-overlay.level-background";

    struct Tile {
        float x, y, width, height;
    };

    constexpr Tile kTiles[] = {
        {0.02f, 0.76f, 0.16f, 0.17f}, {0.20f, 0.76f, 0.29f, 0.20f},
        {0.51f, 0.77f, 0.18f, 0.16f}, {0.72f, 0.75f, 0.25f, 0.19f},
        {0.04f, 0.49f, 0.24f, 0.21f}, {0.31f, 0.50f, 0.17f, 0.18f},
        {0.50f, 0.48f, 0.30f, 0.22f}, {0.83f, 0.49f, 0.14f, 0.20f},
        {0.02f, 0.20f, 0.20f, 0.20f}, {0.25f, 0.18f, 0.29f, 0.22f},
        {0.57f, 0.19f, 0.17f, 0.19f}, {0.77f, 0.17f, 0.21f, 0.23f},
    };

    std::string savedName(bool menu) {
        return Mod::get()->getSavedValue<std::string>(menu ? kMenuKey : kLevelKey, "");
    }

    asp::fs::Path savedPath(bool menu) {
        auto name = savedName(menu);
        return name.empty() ? asp::fs::Path() : Mod::get()->getSaveDir() / name;
    }

    std::optional<std::string> detectImageExtension(asp::fs::Path const& path) {
        auto nativePath = fileutil::toStdPath(path);
        if (!nativePath) return std::nullopt;
        std::ifstream stream(*nativePath, std::ios::binary);
        if (!stream) {
            log::error("Could not read custom background '{}'", path.string());
            return std::nullopt;
        }

        unsigned char signature[8] = {};
        stream.read(reinterpret_cast<char*>(signature), sizeof(signature));
        auto bytesRead = stream.gcount();
        if (bytesRead >= 8 &&
            signature[0] == 0x89 && signature[1] == 'P' &&
            signature[2] == 'N' && signature[3] == 'G' &&
            signature[4] == 0x0D && signature[5] == 0x0A &&
            signature[6] == 0x1A && signature[7] == 0x0A) {
            return ".png";
        }
        if (bytesRead >= 2 && signature[0] == 0xFF && signature[1] == 0xD8) {
            return ".jpg";
        }
        return std::string();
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
        auto extension = detectImageExtension(source);
        if (!extension) {
            lang::alert(lang::tr("Error"), lang::tr("Image could not be read"));
            return;
        }
        if (extension->empty()) {
            lang::alert(lang::tr("Unsupported image"), lang::tr("Choose a PNG or JPEG image."));
            return;
        }
        auto name = fmt::format("custom-{}-background{}", menu ? "menu" : "level", *extension);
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
                if (!result.isOk()) {
                    log::error("Could not open custom background picker: {}", result.unwrapErr());
                    lang::alert(lang::tr("Error"), lang::tr("Could not open the image picker."));
                    return;
                }
                auto selected = result.unwrap();
                if (selected && !selected->empty()) setBackground(*selected, menu);
            });
    }

    CCNode* createImageTiles(std::string const& path) {
        auto source = CCSprite::create(path.c_str());
        if (!source) {
            log::error("Could not load custom background '{}'", path);
            return nullptr;
        }
        auto texture = source->getTexture();
        auto imageSize = source->getContentSize();
        auto screenSize = CCDirector::get()->getWinSize();
        if (!texture || imageSize.width <= 0.f || imageSize.height <= 0.f ||
            screenSize.width <= 0.f || screenSize.height <= 0.f) {
            return nullptr;
        }

        auto root = CCNode::create();
        root->setContentSize(screenSize);
        root->setAnchorPoint({0.f, 0.f});
        root->ignoreAnchorPointForPosition(false);

        auto borders = CCDrawNode::create();
        root->addChild(borders, 1);
        for (size_t i = 0; i < std::size(kTiles); ++i) {
            auto const& tile = kTiles[i];
            float width = screenSize.width * tile.width;
            float height = screenSize.height * tile.height;
            float centerX = screenSize.width * (tile.x + tile.width * 0.5f);
            float centerY = screenSize.height * (tile.y + tile.height * 0.5f);

            auto stencil = CCDrawNode::create();
            CCPoint mask[] = {{0.f, 0.f}, {width, 0.f}, {width, height}, {0.f, height}};
            stencil->drawPolygon(mask, 4, {1.f, 1.f, 1.f, 1.f}, 0.f, {0.f, 0.f, 0.f, 0.f});

            auto clip = CCClippingNode::create(stencil);
            if (!clip) continue;
            clip->setAlphaThreshold(0.05f);
            clip->setContentSize({width, height});
            clip->setAnchorPoint({0.5f, 0.5f});
            clip->setPosition({centerX, centerY});

            auto image = CCSprite::createWithTexture(texture);
            if (!image) continue;
            float scale = std::max(width / imageSize.width, height / imageSize.height);
            float excessX = imageSize.width * scale - width;
            float excessY = imageSize.height * scale - height;
            float sampleX = std::fmod(i * 0.6180339f, 1.f);
            float sampleY = std::fmod(i * 0.381966f, 1.f);
            image->setScale(scale);
            image->setPosition({
                width * 0.5f + excessX * (0.5f - sampleX),
                height * 0.5f + excessY * (0.5f - sampleY)
            });
            clip->addChild(image);
            root->addChild(clip);

            CCPoint outline[] = {
                {centerX - width * 0.5f, centerY - height * 0.5f},
                {centerX + width * 0.5f, centerY - height * 0.5f},
                {centerX + width * 0.5f, centerY + height * 0.5f},
                {centerX - width * 0.5f, centerY + height * 0.5f}
            };
            borders->drawPolygon(outline, 4, {0.f, 0.f, 0.f, 0.f}, 1.25f, {0.9f, 0.9f, 1.f, 0.38f});
        }
        return root;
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

    auto tiles = createImageTiles(savedPath(true).string());
    if (!tiles) return;
    removeCustomChild(layer, kMenuNodeID);
    tiles->setID(kMenuNodeID);
    layer->addChild(tiles, -1);
}

void applyLevelBackground(GJBaseGameLayer* layer) {
    if (!layer) return;
    auto background = layer->m_background;
    auto parent = background && background->getParent() ? background->getParent() : static_cast<CCNode*>(layer);
    auto name = savedName(false);
    if (name.empty() || !savedPath(false).exists()) {
        removeCustomChild(parent, kLevelNodeID);
        return;
    }

    auto tiles = createImageTiles(savedPath(false).string());
    if (!tiles) return;
    removeCustomChild(parent, kLevelNodeID);
    int zOrder = background ? background->getZOrder() : -100;
    tiles->setID(kLevelNodeID);
    parent->addChild(tiles, zOrder);
}

void refreshCurrentBackgrounds() {
    applyMenuBackground(MenuLayer::get());
    auto manager = GameManager::get();
    if (manager->m_playLayer) applyLevelBackground(manager->m_playLayer);
    if (manager->m_levelEditorLayer) applyLevelBackground(manager->m_levelEditorLayer);
}
}
