#include "ImageOverlay.hpp"
#include <Geode/ui/OverlayManager.hpp>

ImageOverlay* ImageOverlay::get() {
    static ImageOverlay inst;
    return &inst;
}

void ImageOverlay::load() {
    if (m_loaded) return;
    m_loaded = true;
    auto m = Mod::get();
    m_state.enabled  = m->getSavedValue<bool>("enabled", false);
    m_state.scale    = m->getSavedValue<float>("scale", 1.f);
    m_state.rotation = m->getSavedValue<float>("rotation", 0.f);
    m_state.x        = m->getSavedValue<float>("x", 0.5f);
    m_state.y        = m->getSavedValue<float>("y", 0.5f);
    m_state.opacity  = m->getSavedValue<float>("opacity", 1.f);
    m_state.flipX    = m->getSavedValue<bool>("flipx", false);
    m_state.flipY    = m->getSavedValue<bool>("flipy", false);
    m_state.file     = m->getSavedValue<std::string>("file", "");
}

void ImageOverlay::save() {
    auto m = Mod::get();
    m->setSavedValue("enabled", m_state.enabled);
    m->setSavedValue("scale", m_state.scale);
    m->setSavedValue("rotation", m_state.rotation);
    m->setSavedValue("x", m_state.x);
    m->setSavedValue("y", m_state.y);
    m->setSavedValue("opacity", m_state.opacity);
    m->setSavedValue("flipx", m_state.flipX);
    m->setSavedValue("flipy", m_state.flipY);
    m->setSavedValue("file", m_state.file);
}

void ImageOverlay::restoreIfNeeded() {
    load();
    if (m_state.enabled && !m_sprite) createSprite();
}

void ImageOverlay::importImage(std::filesystem::path const& src) {
    // salin ke save dir mod supaya tetap bisa dibaca (penting di Android)
    auto ext = src.extension().string();
    auto name = "overlay" + ext;
    auto dst = Mod::get()->getSaveDir() / name;
    std::error_code ec;
    if (!m_state.file.empty() && m_state.file != name) {
        auto oldPath = Mod::get()->getSaveDir() / m_state.file;
        CCTextureCache::get()->removeTextureForKey(oldPath.string().c_str());
        std::filesystem::remove(oldPath, ec);
    }
    CCTextureCache::get()->removeTextureForKey(dst.string().c_str());
    std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        FLAlertLayer::create("Gagal", "Tidak bisa menyalin gambar.", "OK")->show();
        return;
    }
    m_state.file = name;
    destroySprite();
    if (m_state.enabled) createSprite();
    save();
}

void ImageOverlay::setEnabled(bool on) {
    m_state.enabled = on;
    if (on) {
        if (m_state.file.empty()) {
            m_state.enabled = false;
            FLAlertLayer::create("Belum ada gambar", "Pilih gambar dulu lewat tombol 'Pilih Gambar'.", "OK")->show();
            return;
        }
        if (!m_sprite) createSprite();
    } else {
        destroySprite();
    }
    save();
}

void ImageOverlay::createSprite() {
    if (m_state.file.empty()) return;
    auto path = (Mod::get()->getSaveDir() / m_state.file).string();
    auto tex = CCTextureCache::get()->addImage(path.c_str(), false);
    if (!tex) return;
    m_sprite = CCSprite::createWithTexture(tex);
    if (!m_sprite) return;
    m_sprite->setZOrder(100000);
    // OverlayManager milik Geode 5: node ini bertahan di semua scene dan selalu di atas
    geode::OverlayManager::get()->addChild(m_sprite);
    refresh();
}

void ImageOverlay::destroySprite() {
    if (!m_sprite) return;
    m_sprite->removeFromParent();
    m_sprite = nullptr;
}

void ImageOverlay::refresh() {
    if (!m_sprite) return;
    auto win = CCDirector::get()->getWinSize();
    auto size = m_sprite->getContentSize();
    // basis: tinggi gambar = 30% tinggi layar, dikali slider scale
    float base = size.height > 0 ? (win.height * 0.3f) / size.height : 1.f;
    m_sprite->setScale(base * m_state.scale);
    m_sprite->setRotation(m_state.rotation);
    m_sprite->setPosition({ win.width * m_state.x, win.height * m_state.y });
    m_sprite->setOpacity(static_cast<GLubyte>(m_state.opacity * 255.f));
    m_sprite->setFlipX(m_state.flipX);
    m_sprite->setFlipY(m_state.flipY);
}
