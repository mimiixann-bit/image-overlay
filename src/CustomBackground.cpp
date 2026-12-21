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

    // GD-style varied square/rectangular mosaic on a 12x8 grid (zero gaps, zero overlaps)
    // so custom backdrops look like authentic Geometry Dash block-collage backgrounds.
    constexpr int kGridCols = 12;
    constexpr int kGridRows = 8;
    constexpr int kGridCellCount = 14;

    std::vector<Tile> buildGridTiles() {
        struct Cell { int x, y, w, h; };
        static constexpr Cell kCells[kGridCellCount] = {
            {0, 4, 3, 4}, {3, 5, 2, 3}, {5, 4, 3, 4}, {8, 6, 2, 2}, {10, 4, 2, 4},
            {3, 3, 2, 2}, {8, 4, 2, 2}, {0, 2, 3, 2}, {2, 0, 3, 3}, {5, 2, 2, 2},
            {7, 0, 3, 4}, {10, 0, 2, 4}, {0, 0, 2, 2}, {5, 0, 2, 2},
        };
        std::vector<Tile> tiles;
        tiles.reserve(kGridCellCount);
        for (auto const& c : kCells) {
            tiles.push_back(Tile{
                static_cast<float>(c.x) / kGridCols,
                static_cast<float>(c.y) / kGridRows,
                static_cast<float>(c.w) / kGridCols,
                static_cast<float>(c.h) / kGridRows,
            });
        }
        return tiles;
    }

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
        size_t count = std::min(sources.size(), static_cast<size_t>(kGridCellCount));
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

    constexpr char kExperimentalWarningKey[] = "custom_backdrop_warning_seen";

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
                if (selected.empty()) return;
                setBackgrounds(selected, menu);
            });
    }

    class BackdropNode : public CCNode {
    public:
        CCSprite* m_bgRef = nullptr;
        std::vector<CCSprite*> m_sprites;

        static BackdropNode* create() {
            auto ret = new BackdropNode();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            CC_SAFE_DELETE(ret);
            return nullptr;
        }

        void bindBackground(CCSprite* bg) {
            m_bgRef = bg;
            if (bg) {
                this->syncTint();
                this->scheduleUpdate();
            }
        }

        void syncTint() {
            if (!m_bgRef) return;
            auto c = m_bgRef->getColor();
            ccColor3B tinted{
                static_cast<GLubyte>((static_cast<int>(c.r) * 3 + 255) / 4),
                static_cast<GLubyte>((static_cast<int>(c.g) * 3 + 255) / 4),
                static_cast<GLubyte>((static_cast<int>(c.b) * 3 + 255) / 4)
            };
            for (auto* spr : m_sprites) {
                if (spr) spr->setColor(tinted);
            }
        }

        void update(float) override {
            this->syncTint();
        }
    };

    BackdropNode* createImageTiles(std::vector<std::string> const& names) {
        auto screenSize = CCDirector::get()->getWinSize();
        if (names.empty() || screenSize.width <= 0.f || screenSize.height <= 0.f) return nullptr;

        auto root = BackdropNode::create();
        if (!root) return nullptr;
        root->setContentSize(screenSize);
        root->setAnchorPoint({0.f, 0.f});
        root->ignoreAnchorPointForPosition(false);

        auto borders = CCDrawNode::create();
        root->addChild(borders, 2);
        auto tiles = buildGridTiles();
        size_t count = tiles.size();
        for (size_t i = 0; i < count; ++i) {
            auto const& name = names[i % names.size()];
            auto path = Mod::get()->getSaveDir() / name;
            auto source = CCSprite::create(path.string().c_str());
            if (!source) {
                log::error("Could not load custom background '{}'", path.string());
                continue;
            }
            auto texture = source->getTexture();
            auto imageSize = source->getContentSize();
            if (!texture || imageSize.width <= 0.f || imageSize.height <= 0.f) continue;

            auto const& tile = tiles[i];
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
            float scale = std::max(width / imageSize.width, height / imageSize.height) * 1.01f;
            image->setScale(scale);
            image->setPosition({width * 0.5f, height * 0.5f});
            image->setOpacity(240);
            clip->addChild(image);
            root->addChild(clip, 1);
            root->m_sprites.push_back(image);

            CCPoint outline[] = {
                {centerX - width * 0.5f, centerY - height * 0.5f},
                {centerX + width * 0.5f, centerY - height * 0.5f},
                {centerX + width * 0.5f, centerY + height * 0.5f},
                {centerX - width * 0.5f, centerY + height * 0.5f}
            };
            borders->drawPolygon(outline, 4, {0.f, 0.f, 0.f, 0.f}, 1.25f, {0.06f, 0.08f, 0.14f, 0.48f});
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

void addBackgroundFromPath(std::string const& path, bool menu) {
    if (path.empty()) return;
    setBackgrounds({asp::fs::Path(path)}, menu);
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
    if (auto menuBg = layer->getChildByID("main-menu-bg")) {
        removeCustomChild(menuBg, kMenuNodeID);
    }
    auto names = existingFiles(true);
    if (names.empty()) {
        removeCustomChild(layer, kMenuNodeID);
        return;
    }

    auto tiles = createImageTiles(names);
    if (!tiles) return;
    removeCustomChild(layer, kMenuNodeID);
    tiles->setID(kMenuNodeID);
    tiles->setPosition({0.f, 0.f});
    // Attach directly to MenuLayer (z = -1) so tiles stay pinned across the entire screen
    // and never scroll away leaving gaps like MenuGameLayer does.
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
    int zOrder = background ? background->getZOrder() + 1 : -99;
    tiles->setID(kLevelNodeID);
    tiles->bindBackground(background);
    parent->addChild(tiles, zOrder);
}

void refreshCurrentBackgrounds() {
    applyMenuBackground(MenuLayer::get());
    auto manager = GameManager::get();
    if (manager->m_playLayer) applyLevelBackground(manager->m_playLayer);
    if (manager->m_levelEditorLayer) applyLevelBackground(manager->m_levelEditorLayer);
}
}