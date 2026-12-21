#include "FloatingBall.hpp"
#include "Ui.hpp"
#include "FilePath.hpp"
#include "ImageOverlay.hpp"
#include "Lang.hpp"
#include "OverlayPopup.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>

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

bool FloatingBall::hasCustomImage() {
    auto name = Mod::get()->getSavedValue<std::string>("ball_custom_image", "");
    return !name.empty() && (Mod::get()->getSaveDir() / name).exists();
}

void FloatingBall::pickCustomImage() {
    static auto* s_task = new async::TaskHolder<file::PickResult>();
    file::FilePickOptions options;
    options.filters.push_back({"Images", {"*.png", "*.jpg", "*.jpeg", "*.webp"}});
    s_task->spawn(file::pick(file::PickMode::OpenFile, options), [](file::PickResult result) {
        if (!result.isOk() || !result.unwrap()) return;
        auto src = result.unwrap().value();
        auto extOpt = src.extension();
        std::string ext = extOpt ? std::string(*extOpt) : ".png";
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (ext.empty() || ext[0] != '.') ext = "." + ext;
        if (ext == ".jpeg") ext = ".jpg";
        if (ext != ".png" && ext != ".jpg" && ext != ".webp") {
            lang::alert(lang::tr("Unsupported image"), lang::tr("Choose PNG, JPEG, or WebP."));
            return;
        }
        auto name = "custom-ball" + ext;
        auto dst = Mod::get()->getSaveDir() / name;
        auto nativeSrc = fileutil::toStdPath(src);
        auto nativeDst = fileutil::toStdPath(dst);
        if (!nativeSrc || !nativeDst) return;
        std::error_code ec;
        std::filesystem::copy_file(*nativeSrc, *nativeDst, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
            return;
        }
        CCTextureCache::get()->removeTextureForKey(dst.string().c_str());
        Mod::get()->setSavedValue<std::string>("ball_custom_image", name);
        FloatingBall::restyle();
        ui::Toast::create("Custom floating ball applied!", 2.f)->show();
    });
}

void FloatingBall::clearCustomImage() {
    auto name = Mod::get()->getSavedValue<std::string>("ball_custom_image", "");
    if (!name.empty()) {
        auto dst = Mod::get()->getSaveDir() / name;
        CCTextureCache::get()->removeTextureForKey(dst.string().c_str());
        if (auto native = fileutil::toStdPath(dst)) {
            std::error_code ec;
            std::filesystem::remove(*native, ec);
        }
    }
    Mod::get()->setSavedValue<std::string>("ball_custom_image", "");
    FloatingBall::restyle();
    ui::Toast::create("Floating ball reset to default.", 2.f)->show();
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
