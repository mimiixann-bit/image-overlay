#include "ImageOverlay.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>
#include <vector>
#include <fstream>
#include "Segment.hpp"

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
    m_state.bgTransp = m->getSavedValue<int>("bgtransp", 100);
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
    m->setSavedValue("bgtransp", m_state.bgTransp);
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
    m_cutKey.clear(); m_cut.clear(); m_srcPx.clear();
    std::filesystem::remove(Mod::get()->getSaveDir() / "overlay.cut", ec);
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

namespace {
    constexpr uint32_t kCutMagic = 0x54434F49; // "IOCT"

    bool readCutCache(std::filesystem::path const& p, int w, int h, uint64_t srcSize, std::vector<uint8_t>& out) {
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        uint32_t magic = 0; int cw = 0, ch = 0; uint64_t sz = 0;
        f.read((char*)&magic, 4); f.read((char*)&cw, 4); f.read((char*)&ch, 4); f.read((char*)&sz, 8);
        if (!f || magic != kCutMagic || cw != w || ch != h || sz != srcSize) return false;
        out.resize((size_t)w * h);
        f.read((char*)out.data(), out.size());
        return (bool)f;
    }

    void writeCutCache(std::filesystem::path const& p, int w, int h, uint64_t srcSize, std::vector<uint8_t> const& data) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f.write((char const*)&kCutMagic, 4); f.write((char const*)&w, 4); f.write((char const*)&h, 4);
        f.write((char const*)&srcSize, 8);
        f.write((char const*)data.data(), data.size());
    }
}

Ref<CCTexture2D> ImageOverlay::buildTexture() {
    auto path = (Mod::get()->getSaveDir() / m_state.file).string();
    auto plain = [&]() -> Ref<CCTexture2D> {
        return CCTextureCache::get()->addImage(path.c_str(), false);
    };
    if (!m_state.bgRemove) {
        // bebaskan memori hasil pemrosesan
        std::vector<uint8_t>().swap(m_srcPx);
        std::vector<uint8_t>().swap(m_cut);
        m_cutKey.clear();
        return plain();
    }

    std::error_code ec;
    uint64_t fsize = std::filesystem::file_size(path, ec);
    std::string key = fmt::format("{}|{}", m_state.file, fsize);

    if (m_cutKey != key || m_srcPx.empty() || m_cut.empty()) {
        auto fail = [&](char const* why) -> Ref<CCTexture2D> {
            log::error("Hapus BG gagal: {}", why);
            m_state.bgRemove = false;
            save();
            FLAlertLayer::create("Hapus BG gagal",
                fmt::format("Gambar tidak bisa diproses ({}). Hapus background dinonaktifkan.", why).c_str(), "OK")->show();
            return plain();
        };

        auto ext = std::filesystem::path(path).extension().string();
        for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        auto fmtType = CCImage::kFmtUnKnown;
        if (ext == ".png") fmtType = CCImage::kFmtPng;
        else if (ext == ".jpg" || ext == ".jpeg") fmtType = CCImage::kFmtJpg;

        auto img = new CCImage();
        img->autorelease();
        if (!img->initWithImageFile(path.c_str(), fmtType)) return fail("format tidak terbaca");
        int w = img->getWidth(), h = img->getHeight();
        unsigned char* src = img->getData();
        if (w <= 0 || h <= 0 || !src) return fail("data gambar kosong");
        // catatan: CCImage::getDataLen() hanya jumlah piksel (w*h), bukan byte
        int bpp = img->hasAlpha() ? 4 : 3;

        std::vector<uint8_t> px((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; i++) {
            px[i * 4 + 0] = src[i * bpp + 0];
            px[i * 4 + 1] = src[i * bpp + 1];
            px[i * 4 + 2] = src[i * bpp + 2];
            px[i * 4 + 3] = bpp == 4 ? src[i * bpp + 3] : 255;
        }

        std::vector<uint8_t> cut;
        auto cachePath = Mod::get()->getSaveDir() / "overlay.cut";
        if (!readCutCache(cachePath, w, h, fsize, cut)) {
            cut = seg::cutSubject(px.data(), w, h);   // sekitar 1 detik untuk gambar besar
            if (cut.empty()) {
                m_state.bgRemove = false;
                save();
                FLAlertLayer::create("Subjek tidak terdeteksi",
                    "Mod tidak bisa menemukan subjek di gambar ini. Coba gambar dengan subjek yang jelas di tengah, "
                    "atau hapus background-nya dulu dengan alat lain lalu impor PNG transparan.", "OK")->show();
                return plain();
            }
            writeCutCache(cachePath, w, h, fsize, cut);
        }
        m_srcPx = std::move(px);
        m_cut = std::move(cut);
        m_cw = w; m_ch = h;
        m_cutKey = key;
    }

    // transparansi BG: 100% = latar hilang total, 0% = latar tampil seperti asli
    int w = m_cw, h = m_ch;
    float keepBg = 1.f - m_state.bgTransp / 100.f;
    std::vector<uint8_t> out = m_srcPx;
    for (size_t i = 0; i < (size_t)w * h; i++) {
        float c = m_cut[i] / 255.f;
        float a = c + (1.f - c) * keepBg;
        out[i * 4 + 3] = (uint8_t)std::lround(out[i * 4 + 3] * a);
    }

    auto tex = new CCTexture2D();
    if (!tex->initWithData(out.data(), kCCTexture2DPixelFormat_RGBA8888, w, h, CCSize((float)w, (float)h))) {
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

void ImageOverlay::setBgTransparency(int pct) {
    pct = std::clamp(pct, 0, 100);
    if (pct == m_state.bgTransp) return;
    m_state.bgTransp = pct;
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
        "H/V=flip  B=hapus BG  ,/.=transparansi BG  T=rasio  R=reset\n"
        "Ukuran {:.2f}x | Putar {:.0f} | Posisi {:.0f}%,{:.0f}% | Transparan {:.0f}% | BG {} (transparan {}%) | Rasio {}",
        s.scale, s.rotation, s.x * 100.f, s.y * 100.f, s.opacity * 100.f,
        s.bgRemove ? "hapus" : "asli", s.bgTransp, ratioName()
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
        case KEY_OEMComma: setBgTransparency(s.bgTransp - 5); rebuilt = true; break;
        case KEY_OEMPeriod: setBgTransparency(s.bgTransp + 5); rebuilt = true; break;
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
