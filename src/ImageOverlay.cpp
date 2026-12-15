#include "ImageOverlay.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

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
    m_state.bgRemove = m->getSavedValue<bool>("bgremove", false);
    m_state.bgTol    = m->getSavedValue<int>("bgtol", 30);
    m_state.ratioMode = m->getSavedValue<int>("ratio", 0);
    m_state.crop[0]  = m->getSavedValue<float>("cropL", 0.f);
    m_state.crop[1]  = m->getSavedValue<float>("cropR", 0.f);
    m_state.crop[2]  = m->getSavedValue<float>("cropT", 0.f);
    m_state.crop[3]  = m->getSavedValue<float>("cropB", 0.f);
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
    m->setSavedValue("bgremove", m_state.bgRemove);
    m->setSavedValue("bgtol", m_state.bgTol);
    m->setSavedValue("ratio", m_state.ratioMode);
    m->setSavedValue("cropL", m_state.crop[0]);
    m->setSavedValue("cropR", m_state.crop[1]);
    m->setSavedValue("cropT", m_state.crop[2]);
    m->setSavedValue("cropB", m_state.crop[3]);
}

void ImageOverlay::restoreIfNeeded() {
    load();
    if (m_state.enabled && !m_sprite) createSprite();
}

void ImageOverlay::importImage(std::filesystem::path const& src) {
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
    // gambar baru: crop dan rasio dikembalikan
    for (auto& c : m_state.crop) c = 0.f;
    m_state.ratioMode = 0;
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
        if (m_editMode) setEditMode(false);
        destroySprite();
    }
    save();
}

// ---------- hapus background ----------

Ref<CCTexture2D> ImageOverlay::buildTexture() {
    auto path = (Mod::get()->getSaveDir() / m_state.file).string();
    auto plain = [&]() -> Ref<CCTexture2D> {
        return CCTextureCache::get()->addImage(path.c_str(), false);
    };
    if (!m_state.bgRemove) return plain();

    auto img = new CCImage();
    img->autorelease();
    if (!img->initWithImageFile(path.c_str(), CCImage::kFmtUnKnown)) return plain();

    int w = img->getWidth(), h = img->getHeight();
    unsigned char* src = img->getData();
    int len = img->getDataLen();
    if (w <= 0 || h <= 0 || !src) return plain();
    int bpp = len / (w * h);
    if (bpp != 3 && bpp != 4) return plain();

    std::vector<uint8_t> px((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        px[i * 4 + 0] = src[i * bpp + 0];
        px[i * 4 + 1] = src[i * bpp + 1];
        px[i * 4 + 2] = src[i * bpp + 2];
        px[i * 4 + 3] = bpp == 4 ? src[i * bpp + 3] : 255;
    }
    auto at = [&](int x, int y) { return &px[((size_t)y * w + x) * 4]; };

    // warna acuan = rata-rata 4 sudut
    int cx[4] = {0, w - 1, 0, w - 1}, cy[4] = {0, 0, h - 1, h - 1};
    int rr = 0, gg = 0, bb = 0;
    for (int k = 0; k < 4; k++) {
        auto p = at(cx[k], cy[k]);
        rr += p[0]; gg += p[1]; bb += p[2];
    }
    rr /= 4; gg /= 4; bb /= 4;
    float thr = m_state.bgTol * 2.55f;

    auto close = [&](uint8_t* p) {
        if (p[3] == 0) return true;
        float d = (std::abs(p[0] - rr) + std::abs(p[1] - gg) + std::abs(p[2] - bb)) / 3.f;
        return d <= thr;
    };

    std::vector<uint8_t> mask((size_t)w * h, 0);
    std::vector<size_t> stack;
    auto push = [&](int x, int y) {
        size_t i = (size_t)y * w + x;
        if (mask[i] || !close(at(x, y))) return;
        mask[i] = 1;
        stack.push_back(i);
    };
    for (int x = 0; x < w; x++) { push(x, 0); push(x, h - 1); }
    for (int y = 0; y < h; y++) { push(0, y); push(w - 1, y); }
    while (!stack.empty()) {
        size_t i = stack.back(); stack.pop_back();
        int x = (int)(i % w), y = (int)(i / w);
        if (x > 0) push(x - 1, y);
        if (x < w - 1) push(x + 1, y);
        if (y > 0) push(x, y - 1);
        if (y < h - 1) push(x, y + 1);
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            auto p = at(x, y);
            if (mask[i]) {
                p[0] = p[1] = p[2] = p[3] = 0;
            } else {
                bool nb = (x > 0 && mask[i - 1]) || (x < w - 1 && mask[i + 1]) ||
                          (y > 0 && mask[i - w]) || (y < h - 1 && mask[i + w]);
                if (nb) p[3] = p[3] / 2; // tepi dihaluskan
            }
        }
    }

    auto tex = new CCTexture2D();
    if (!tex->initWithData(px.data(), kCCTexture2DPixelFormat_RGBA8888, w, h, CCSize((float)w, (float)h))) {
        delete tex;
        return plain();
    }
    tex->autorelease();
    return tex;
}

void ImageOverlay::rebuild() {
    destroySprite();
    if (m_state.enabled) createSprite();
}

void ImageOverlay::setBgRemove(bool on) {
    m_state.bgRemove = on;
    rebuild();
    save();
}

void ImageOverlay::setBgTolerance(int tol) {
    tol = std::clamp(tol, 0, 100);
    if (tol == m_state.bgTol) return;
    m_state.bgTol = tol;
    if (m_state.bgRemove) rebuild();
    save();
}

// ---------- sprite ----------

void ImageOverlay::createSprite() {
    destroySprite();
    if (m_state.file.empty()) return;
    m_tex = buildTexture();
    if (!m_tex) return;
    m_sprite = CCSprite::createWithTexture(m_tex);
    if (!m_sprite) return;
    m_sprite->setZOrder(100000);
    geode::OverlayManager::get()->addChild(m_sprite);
    m_outline = CCDrawNode::create();
    m_sprite->addChild(m_outline);
    refresh();
}

void ImageOverlay::destroySprite() {
    if (m_sprite) {
        m_sprite->removeFromParent();
        m_sprite = nullptr;
    }
    m_outline = nullptr;
}

void ImageOverlay::refresh() {
    if (!m_sprite || !m_tex) return;
    auto win = CCDirector::get()->getWinSize();
    auto ts = m_tex->getContentSize();
    float tw = ts.width, th = ts.height;

    int ratio = m_cropEditing ? 0 : m_state.ratioMode;
    float L = m_cropEditing ? 0.f : m_state.crop[0];
    float R = m_cropEditing ? 0.f : m_state.crop[1];
    float T = m_cropEditing ? 0.f : m_state.crop[2];
    float B = m_cropEditing ? 0.f : m_state.crop[3];

    float rx = L * tw, ry = T * th;
    float rw = (1.f - L - R) * tw, rh = (1.f - T - B) * th;
    if (rw < 1.f) rw = 1.f;
    if (rh < 1.f) rh = 1.f;

    if (ratio == 2) {
        // potong bagian tengah supaya rasionya terbalik (misal 16:9 jadi 9:16)
        float target = rh / rw; // lebar/tinggi baru = tinggi/lebar lama
        float nw = rw, nh = rh;
        if (rw >= rh) nw = rh * target; else nh = rw / target;
        rx += (rw - nw) / 2.f;
        ry += (rh - nh) / 2.f;
        rw = nw; rh = nh;
    }

    m_sprite->setTextureRect(CCRect(rx, ry, rw, rh));

    float dispW = rw, dispH = rh;
    if (ratio == 1) { dispW = rh; dispH = rw; } // tukar dengan meregangkan
    float k = (win.height * 0.3f) / dispH;
    float sx = k * dispW / rw;
    float sy = k * dispH / rh;
    m_sprite->setScaleX(sx * m_state.scale);
    m_sprite->setScaleY(sy * m_state.scale);
    m_sprite->setRotation(m_state.rotation);
    m_sprite->setPosition({win.width * m_state.x, win.height * m_state.y});
    m_sprite->setOpacity(static_cast<GLubyte>(m_state.opacity * 255.f));
    m_sprite->setFlipX(m_cropEditing ? false : m_state.flipX);
    m_sprite->setFlipY(m_cropEditing ? false : m_state.flipY);

    if (m_outline) {
        m_outline->clear();
        if (m_cropEditing) {
            float xl = m_pc[0] * rw, xr = (1.f - m_pc[1]) * rw;
            float yt = (1.f - m_pc[2]) * rh, yb = m_pc[3] * rh;
            float rad = 2.f / std::max(0.01f, sx * m_state.scale);
            ccColor4F col = {1.f, 0.9f, 0.1f, 1.f};
            m_outline->drawSegment({xl, yb}, {xr, yb}, rad, col);
            m_outline->drawSegment({xr, yb}, {xr, yt}, rad, col);
            m_outline->drawSegment({xr, yt}, {xl, yt}, rad, col);
            m_outline->drawSegment({xl, yt}, {xl, yb}, rad, col);
        }
    }
    updateHint();
}

void ImageOverlay::resetTransform() {
    m_state.scale = 1.f; m_state.rotation = 0.f;
    m_state.x = 0.5f; m_state.y = 0.5f;
    m_state.opacity = 1.f; m_state.flipX = false; m_state.flipY = false;
    refresh();
    save();
}

// ---------- rasio ----------

void ImageOverlay::cycleRatio() {
    m_state.ratioMode = (m_state.ratioMode + 1) % 3;
    refresh();
    save();
}

char const* ImageOverlay::ratioName() const {
    switch (m_state.ratioMode) {
        case 1: return "Tukar (regang)";
        case 2: return "Tukar (potong tengah)";
        default: return "Asli";
    }
}

// ---------- crop ----------

bool ImageOverlay::hasCrop() const {
    for (auto c : m_state.crop) if (c > 0.001f) return true;
    return false;
}

void ImageOverlay::beginCropEdit() {
    m_cropEditing = true;
    cropSel = 0;
    for (int i = 0; i < 4; i++) m_pc[i] = m_state.crop[i];
    refresh();
}

void ImageOverlay::endCropEdit() {
    if (!m_cropEditing) return;
    m_cropEditing = false;
    refresh();
}

void ImageOverlay::cropPreviewChanged() {
    refresh();
}

void ImageOverlay::applyCrop() {
    for (int i = 0; i < 4; i++) m_state.crop[i] = m_pc[i];
    m_cropEditing = false;
    refresh();
    save();
}

void ImageOverlay::resetCrop() {
    for (int i = 0; i < 4; i++) { m_state.crop[i] = 0.f; m_pc[i] = 0.f; }
    refresh();
    save();
}

bool ImageOverlay::handleCropKey(enumKeyCodes key, bool shift) {
    float st = shift ? 0.002f : 0.01f;
    float d = 0.f;
    switch (key) {
        case KEY_One: cropSel = 0; break;
        case KEY_Two: cropSel = 1; break;
        case KEY_Three: cropSel = 2; break;
        case KEY_Four: cropSel = 3; break;
        case KEY_Left: case KEY_Down: d = -st; break;
        case KEY_Right: case KEY_Up: d = st; break;
        default: return false;
    }
    int s = cropSel;
    int other = s ^ 1; // pasangan: kiri-kanan, atas-bawah
    m_pc[s] = std::clamp(m_pc[s] + d, 0.f, 0.9f);
    if (m_pc[s] + m_pc[other] > 0.95f) m_pc[s] = 0.95f - m_pc[other];
    refresh();
    if (onCropChange) onCropChange();
    return true;
}

// ---------- keyboard ----------

void ImageOverlay::setEditMode(bool on) {
    if (on && !m_sprite) return;
    m_editMode = on;
    if (on) {
        if (!m_hint) {
            m_hint = CCLabelBMFont::create("", "chatFont.fnt");
            m_hint->setAnchorPoint({0.f, 1.f});
            m_hint->setScale(0.6f);
            m_hint->setOpacity(220);
            m_hint->setZOrder(100001);
            auto win = CCDirector::get()->getWinSize();
            m_hint->setPosition({8.f, win.height - 8.f});
            geode::OverlayManager::get()->addChild(m_hint);
        }
        updateHint();
    } else if (m_hint) {
        m_hint->removeFromParent();
        m_hint = nullptr;
    }
}

void ImageOverlay::updateHint() {
    if (!m_hint || !m_editMode) return;
    auto& s = m_state;
    m_hint->setString(fmt::format(
        "MODE EDIT  (Enter / Esc / F8 = selesai)\n"
        "Panah=geser  +/-=ukuran  Q/E=putar  PgUp/PgDn=transparan  Shift=halus\n"
        "H/V=flip  B=hapus BG  ,/.=toleransi  T=rasio  R=reset\n"
        "Ukuran {:.2f}x | Putar {:.0f} | Posisi {:.0f}%,{:.0f}% | Transparan {:.0f}% | BG {} ({}) | Rasio {}",
        s.scale, s.rotation, s.x * 100.f, s.y * 100.f, s.opacity * 100.f,
        s.bgRemove ? "hapus" : "asli", s.bgTol, ratioName()
    ).c_str());
}

bool ImageOverlay::handleKey(enumKeyCodes key, bool shift) {
    if (key == KEY_F8 && m_sprite && !m_cropEditing) {
        setEditMode(!m_editMode);
        return true;
    }
    bool active = m_editMode || m_keyUsers > 0;
    if (!active || !m_sprite) return false;
    if (m_cropEditing) return handleCropKey(key, shift);

    auto& s = m_state;
    float st = shift ? 0.002f : 0.01f;
    bool rebuilt = false;
    switch (key) {
        case KEY_Left: s.x -= st; break;
        case KEY_Right: s.x += st; break;
        case KEY_Up: s.y += st; break;
        case KEY_Down: s.y -= st; break;
        case KEY_Add: case KEY_OEMPlus: s.scale *= shift ? 1.01f : 1.05f; break;
        case KEY_Subtract: case KEY_OEMMinus: s.scale /= shift ? 1.01f : 1.05f; break;
        case KEY_Q: s.rotation -= shift ? 1.f : 5.f; break;
        case KEY_E: s.rotation += shift ? 1.f : 5.f; break;
        case KEY_PageUp: s.opacity += 0.05f; break;
        case KEY_PageDown: s.opacity -= 0.05f; break;
        case KEY_H: s.flipX = !s.flipX; break;
        case KEY_V: s.flipY = !s.flipY; break;
        case KEY_T: cycleRatio(); break;
        case KEY_R:
            s.scale = 1.f; s.rotation = 0.f; s.x = 0.5f; s.y = 0.5f;
            s.opacity = 1.f; s.flipX = false; s.flipY = false;
            break;
        case KEY_B: setBgRemove(!s.bgRemove); rebuilt = true; break;
        case KEY_OEMComma: setBgTolerance(s.bgTol - 5); rebuilt = true; break;
        case KEY_OEMPeriod: setBgTolerance(s.bgTol + 5); rebuilt = true; break;
        case KEY_Enter: case KEY_Escape:
            if (m_editMode) { setEditMode(false); return true; }
            return false;
        default: return false;
    }
    s.scale = std::clamp(s.scale, 0.1f, 5.f);
    s.opacity = std::clamp(s.opacity, 0.05f, 1.f);
    s.x = std::clamp(s.x, 0.f, 1.f);
    s.y = std::clamp(s.y, 0.f, 1.f);
    if (s.rotation > 180.f) s.rotation -= 360.f;
    if (s.rotation < -180.f) s.rotation += 360.f;
    (void)rebuilt;
    refresh();
    save();
    if (onChange) onChange();
    return true;
}
