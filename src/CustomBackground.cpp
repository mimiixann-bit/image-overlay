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
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>

namespace custombg {
namespace {
    constexpr char kMenuKey[] = "custom_menu_backgrounds";
    constexpr char kLevelKey[] = "custom_level_backgrounds";
    constexpr char kLegacyMenuKey[] = "custom_menu_background";
    constexpr char kLegacyLevelKey[] = "custom_level_background";
    constexpr char kMenuNodeID[] = "mimiixann.image-overlay.menu-background";
    constexpr char kLevelNodeID[] = "mimiixann.image-overlay.level-background";

    struct Tile {
        float x, y, width, height;
    };

    constexpr Tile kTiles[] = {
        {0.000f, 0.680f, 0.124f, 0.320f}, {0.148f, 0.685f, 0.246f, 0.315f},
        {0.414f, 0.905f, 0.319f, 0.095f}, {0.754f, 0.619f, 0.246f, 0.381f},
        {0.414f, 0.456f, 0.237f, 0.422f}, {0.215f, 0.342f, 0.178f, 0.310f},
        {0.724f, 0.284f, 0.276f, 0.307f}, {0.000f, 0.284f, 0.197f, 0.150f},
        {0.414f, 0.000f, 0.237f, 0.424f}, {0.215f, 0.000f, 0.179f, 0.314f},
        {0.000f, 0.467f, 0.055f, 0.187f}, {0.084f, 0.467f, 0.106f, 0.187f},
        {0.670f, 0.752f, 0.065f, 0.122f}, {0.670f, 0.615f, 0.065f, 0.117f},
        {0.754f, 0.000f, 0.246f, 0.284f},
    };

    void removeSavedFile(std::string const& name);

    std::vector<std::string> savedFiles(bool menu) {
        auto mod = Mod::get();
        auto key = menu ? kMenuKey : kLevelKey;
        auto files = mod->getSavedValue<std::vector<std::string>>(key, {});
        if (!files.empty()) return files;

        auto legacyKey = menu ? kLegacyMenuKey : kLegacyLevelKey;
        auto legacy = mod->getSavedValue<std::string>(legacyKey, "");
        if (!legacy.empty()) {
            mod->setSavedValue<std::string>(legacyKey, "");
            if ((mod->getSaveDir() / legacy).exists()) {
                files.push_back(legacy);
                mod->setSavedValue<std::vector<std::string>>(key, files);
            }
        }
        return files;
    }

    std::vector<std::string> existingFiles(bool menu) {
        auto files = savedFiles(menu);
        files.erase(std::remove_if(files.begin(), files.end(), [](std::string const& name) {
            return name.empty() || !(Mod::get()->getSaveDir() / name).exists();
        }), files.end());
        return files;
    }

    void removeSavedFiles(std::vector<std::string> const& names) {
        for (auto const& name : names) removeSavedFile(name);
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
        CCTextureCache::get()->removeTextureForKey(path.string().c_str());
        auto native = fileutil::toStdPath(path);
        if (!native) return;
        std::error_code ec;
        std::filesystem::remove(*native, ec);
        if (ec) log::warn("Could not remove custom background '{}': {}", path.string(), ec.message());
    }

    void setBackgrounds(std::vector<asp::fs::Path> const& sources, bool menu) {
        size_t count = std::min(sources.size(), std::size(kTiles));
        if (count == 0) return;

        auto mod = Mod::get();
        auto previous = savedFiles(menu);
        std::vector<std::string> names;
        names.reserve(count);
        auto batch = std::chrono::steady_clock::now().time_since_epoch().count();
        for (size_t i = 0; i < count; ++i) {
            auto const& source = sources[i];
            auto extension = detectImageExtension(source);
            if (!extension) {
                removeSavedFiles(names);
                lang::alert(lang::tr("Error"), lang::tr("Image could not be read"));
                return;
            }
            if (extension->empty()) {
                removeSavedFiles(names);
                lang::alert(lang::tr("Unsupported image"), lang::tr("Choose PNG or JPEG image files."));
                return;
            }

            auto name = fmt::format("custom-{}-{}-{}{}", menu ? "menu" : "level", batch, i, *extension);
            auto destination = mod->getSaveDir() / name;
            auto nativeSource = fileutil::toStdPath(source);
            auto nativeDestination = fileutil::toStdPath(destination);
            if (!nativeSource || !nativeDestination) {
                removeSavedFiles(names);
                lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
                return;
            }

            std::error_code ec;
            std::filesystem::copy_file(*nativeSource, *nativeDestination, ec);
            if (ec) {
                log::error("Could not copy custom background '{}': {}", source.string(), ec.message());
                removeSavedFiles(names);
                lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
                return;
            }
            CCTextureCache::get()->removeTextureForKey(destination.string().c_str());
            names.push_back(name);
        }

        auto key = menu ? kMenuKey : kLevelKey;
        mod->setSavedValue<std::vector<std::string>>(key, names);
        refreshCurrentBackgrounds();
        removeSavedFiles(previous);
        ImageOverlay::get()->notifyChange();

        if (sources.size() > count) {
            lang::alert(lang::tr("Image limit reached"), lang::trf("Only the first {} images are used.", count));
        }
    }

    void pickBackgrounds(bool menu) {
        static auto* menuTask = new async::TaskHolder<file::PickManyResult>();
        static auto* levelTask = new async::TaskHolder<file::PickManyResult>();
        auto* task = menu ? menuTask : levelTask;
        file::FilePickOptions options;
        options.filters.push_back({"Images", {"*.png", "*.jpg", "*.jpeg"}});
        task->spawn(file::pickMany(options),
            [menu](file::PickManyResult result) {
                if (!result.isOk()) {
                    log::error("Could not open custom background picker: {}", result.unwrapErr());
                    lang::alert(lang::tr("Error"), lang::tr("Could not open the image picker."));
                    return;
                }
                auto selected = result.unwrap();
                if (!selected.empty()) setBackgrounds(selected, menu);
            });
    }

    CCNode* createImageTiles(std::vector<std::string> const& names) {
        auto screenSize = CCDirector::get()->getWinSize();
        if (names.empty() || screenSize.width <= 0.f || screenSize.height <= 0.f) return nullptr;

        auto root = CCNode::create();
        root->setContentSize(screenSize);
        root->setAnchorPoint({0.f, 0.f});
        root->ignoreAnchorPointForPosition(false);

        auto borders = CCDrawNode::create();
        root->addChild(borders, 1);
        size_t count = std::min(names.size(), std::size(kTiles));
        for (size_t i = 0; i < count; ++i) {
            auto path = Mod::get()->getSaveDir() / names[i];
            auto source = CCSprite::create(path.string().c_str());
            if (!source) {
                log::error("Could not load custom background '{}'", path.string());
                continue;
            }
            auto texture = source->getTexture();
            auto imageSize = source->getContentSize();
            if (!texture || imageSize.width <= 0.f || imageSize.height <= 0.f) continue;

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
            image->setScale(scale);
            image->setPosition({width * 0.5f, height * 0.5f});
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
    return menuBackgroundCount() > 0;
}

bool hasLevelBackground() {
    return levelBackgroundCount() > 0;
}

int menuBackgroundCount() {
    return static_cast<int>(existingFiles(true).size());
}

int levelBackgroundCount() {
    return static_cast<int>(existingFiles(false).size());
}

void pickMenuBackground() {
    pickBackgrounds(true);
}

void pickLevelBackground() {
    pickBackgrounds(false);
}

void clearMenuBackground() {
    auto previous = savedFiles(true);
    Mod::get()->setSavedValue<std::vector<std::string>>(kMenuKey, {});
    removeSavedFiles(previous);
    refreshCurrentBackgrounds();
    ImageOverlay::get()->notifyChange();
}

void clearLevelBackground() {
    auto previous = savedFiles(false);
    Mod::get()->setSavedValue<std::vector<std::string>>(kLevelKey, {});
    removeSavedFiles(previous);
    refreshCurrentBackgrounds();
    ImageOverlay::get()->notifyChange();
}

void applyMenuBackground(MenuLayer* layer) {
    if (!layer) return;
    auto names = existingFiles(true);
    if (names.empty()) {
        removeCustomChild(layer, kMenuNodeID);
        return;
    }

    auto tiles = createImageTiles(names);
    if (!tiles) return;
    removeCustomChild(layer, kMenuNodeID);
    tiles->setID(kMenuNodeID);
    layer->addChild(tiles, -1);
}

void applyLevelBackground(GJBaseGameLayer* layer) {
    if (!layer) return;
    auto background = layer->m_background;
    auto parent = background && background->getParent() ? background->getParent() : static_cast<CCNode*>(layer);
    auto names = existingFiles(false);
    if (names.empty()) {
        removeCustomChild(parent, kLevelNodeID);
        return;
    }

    auto tiles = createImageTiles(names);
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
