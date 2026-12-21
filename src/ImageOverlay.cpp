#include "ImageOverlay.hpp"
#include "BrushLayer.hpp"
#include "Community.hpp"
#include "CropPopup.hpp"
#include "EditOverlay.hpp"
#include "FilePath.hpp"
#include "Lang.hpp"
#include "OverlayPopup.hpp"
#include "Segment.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <thread>

namespace {
    constexpr uint32_t kCutMagic = 0x54434F49;     // "IOCT"
    constexpr uint32_t kBrushMagic = 0x48535242;   // "BRSH"

    int maxSide() {
        return std::clamp((int)Mod::get()->getSettingValue<int64_t>("max-image-size"), 256, 4096);
    }

    double nowSec() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    // baca 4 byte pertama: ".png", ".jpg", atau "" jika tidak dikenali
    std::string sniffImageExt(asp::fs::PathView p) {
        auto nativePath = fileutil::toStdPath(p);
        if (!nativePath) return "";
        std::ifstream f(*nativePath, std::ios::binary);
        unsigned char m[4] = {0, 0, 0, 0};
        if (f) f.read(reinterpret_cast<char*>(m), 4);
        if (m[0] == 0x89 && m[1] == 'P' && m[2] == 'N' && m[3] == 'G') return ".png";
        if (m[0] == 0xFF && m[1] == 0xD8) return ".jpg";
        return "";
    }

    bool isVideoFile(std::string const& file) {
        auto extension = asp::fs::Path(file).extension();
        if (extension) {
            std::string ext(*extension);
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) {
                return (char)std::tolower(ch);
            });
            if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
            if (ext == "mp4" || ext == "mov" || ext == "m4v" || ext == "gif") return true;
        }
        return file.find("-video-") != std::string::npos;
    }

    bool decodeFile(std::string const& path, int maxSidePx, std::vector<uint8_t>& out, int& w, int& h, bool& resized) {
        auto extension = asp::fs::Path(path).extension();
        auto ext = extension ? std::string(*extension) : std::string();
        for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        auto type = CCImage::kFmtUnKnown;
        if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
        if (ext == "png") type = CCImage::kFmtPng;
        else if (ext == "jpg" || ext == "jpeg") type = CCImage::kFmtJpg;
        // Android: file picker bisa memberi file tanpa/salah ekstensi, jadi isi file yang dipercaya
        {
            auto magic = sniffImageExt(asp::fs::Path(path));
            if (magic == ".png") type = CCImage::kFmtPng;
            else if (magic == ".jpg") type = CCImage::kFmtJpg;
        }

        auto img = new CCImage();
        img->autorelease();
        if (!img->initWithImageFile(path.c_str(), type)) return false;
        int iw = img->getWidth(), ih = img->getHeight();
        unsigned char* src = img->getData();
        if (iw <= 0 || ih <= 0 || !src) return false;
        int bpp = img->hasAlpha() ? 4 : 3;   // getDataLen() hanya jumlah piksel

        float sc = std::max(1.f, std::max(iw, ih) / (float)maxSidePx);
        resized = sc > 1.f;
        w = resized ? std::max(1, (int)std::lround(iw / sc)) : iw;
        h = resized ? std::max(1, (int)std::lround(ih / sc)) : ih;
        out.assign((size_t)w * h * 4, 0);

        if (!resized) {
            for (size_t i = 0; i < (size_t)w * h; i++) {
                out[i * 4 + 0] = src[i * bpp + 0];
                out[i * 4 + 1] = src[i * bpp + 1];
                out[i * 4 + 2] = src[i * bpp + 2];
                out[i * 4 + 3] = bpp == 4 ? src[i * bpp + 3] : 255;
            }
            return true;
        }
        // perkecil: rata-rata kotak, berbobot alpha supaya tepi tidak gelap
        for (int y = 0; y < h; y++) {
            int y0 = (int)((long long)y * ih / h), y1 = std::max(y0 + 1, (int)((long long)(y + 1) * ih / h));
            for (int x = 0; x < w; x++) {
                int x0 = (int)((long long)x * iw / w), x1 = std::max(x0 + 1, (int)((long long)(x + 1) * iw / w));
                double r = 0, g = 0, b = 0, a = 0; int cnt = 0;
                for (int yy = y0; yy < y1 && yy < ih; yy++)
                    for (int xx = x0; xx < x1 && xx < iw; xx++) {
                        unsigned char const* p = src + ((size_t)yy * iw + xx) * bpp;
                        double al = bpp == 4 ? p[3] : 255;
                        r += p[0] * al; g += p[1] * al; b += p[2] * al; a += al; cnt++;
                    }
                auto o = &out[((size_t)y * w + x) * 4];
                if (a > 0 && cnt > 0) {
                    o[0] = (uint8_t)(r / a); o[1] = (uint8_t)(g / a); o[2] = (uint8_t)(b / a);
                    o[3] = (uint8_t)(a / cnt);
                }
            }
        }
        return true;
    }

    bool readBlob(asp::fs::PathView p, uint32_t magic, int w, int h, uint64_t extra, std::vector<uint8_t>& out) {
        auto nativePath = fileutil::toStdPath(p);
        if (!nativePath) return false;
        std::ifstream f(*nativePath, std::ios::binary);
        if (!f) return false;
        uint32_t m = 0; int cw = 0, ch = 0; uint64_t ex = 0;
        f.read((char*)&m, 4); f.read((char*)&cw, 4); f.read((char*)&ch, 4); f.read((char*)&ex, 8);
        if (!f || m != magic || cw != w || ch != h || ex != extra) return false;
        out.resize((size_t)w * h);
        f.read((char*)out.data(), out.size());
        return (bool)f;
    }

    void writeBlob(asp::fs::PathView p, uint32_t magic, int w, int h, uint64_t extra, std::vector<uint8_t> const& data) {
        auto nativePath = fileutil::toStdPath(p);
        if (!nativePath) return;
        std::ofstream f(*nativePath, std::ios::binary | std::ios::trunc);
        if (!f) {
            log::error("Could not open '{}' for writing", p.string());
            return;
        }
        f.write((char const*)&magic, 4); f.write((char const*)&w, 4); f.write((char const*)&h, 4);
        f.write((char const*)&extra, 8);
        f.write((char const*)data.data(), data.size());
        if (!f) log::error("Could not write '{}' completely", p.string());
    }

    uint64_t fileSize(asp::fs::PathView p) {
        auto nativePath = fileutil::toStdPath(p);
        if (!nativePath) return 0;
        std::error_code ec;
        auto size = std::filesystem::file_size(*nativePath, ec);
        if (ec) {
            log::error("Could not read size of '{}': {}", p.string(), ec.message());
            return 0;
        }
        return size;
    }

    uint64_t cutCacheKey(Layer const& layer) {
        auto path = Mod::get()->getSaveDir() / layer.s.file;
        return fileSize(path) ^ (0x9E3779B97F4A7C15ULL * (static_cast<uint64_t>(layer.s.bgQuality) + 1));
    }

    void removeFile(asp::fs::PathView p) {
        auto nativePath = fileutil::toStdPath(p);
        if (!nativePath) return;
        std::error_code ec;
        std::filesystem::remove(*nativePath, ec);
        if (ec) log::warn("Could not remove '{}': {}", p.string(), ec.message());
    }
}

// penjaga: tiap frame memastikan gambar tetap terpasang di atas dan mengatur sembunyi di level/creator
class OverlayTicker : public CCNode {
public:
    static OverlayTicker* create() {
        auto r = new OverlayTicker();
        if (r->init()) { r->autorelease(); r->scheduleUpdate(); return r; }
        delete r;
        return nullptr;
    }
    void update(float) override { ImageOverlay::get()->tick(); }
};

ImageOverlay* ImageOverlay::get() {
    static ImageOverlay inst;
    return &inst;
}

// ---------- layer & penyimpanan ----------

Layer& ImageOverlay::cur() {
    if (!m_loaded) load();
    if (m_layers.empty()) {
        auto L = std::make_unique<Layer>();
        L->id = m_nextId++;
        m_layers.push_back(std::move(L));
    }
    m_sel = std::clamp(m_sel, 0, (int)m_layers.size() - 1);
    return *m_layers[m_sel];
}

Layer* ImageOverlay::byId(int id) {
    for (auto& L : m_layers) if (L->id == id) return L.get();
    return nullptr;
}

asp::fs::Path ImageOverlay::fileOf(Layer& L, char const* ext) {
    return Mod::get()->getSaveDir() / fmt::format("overlay{}{}", L.id, ext);
}

void ImageOverlay::readState(OverlayState& s, std::string const& p) {
    auto m = Mod::get();
    s.enabled   = m->getSavedValue<bool>(p + "enabled", false);
    s.scale     = m->getSavedValue<float>(p + "scale", 1.f);
    s.rotation  = m->getSavedValue<float>(p + "rotation", 0.f);
    s.x         = m->getSavedValue<float>(p + "x", 0.5f);
    s.y         = m->getSavedValue<float>(p + "y", 0.5f);
    s.opacity   = m->getSavedValue<float>(p + "opacity", 1.f);
    s.flipX     = m->getSavedValue<bool>(p + "flipx", false);
    s.flipY     = m->getSavedValue<bool>(p + "flipy", false);
    s.file      = m->getSavedValue<std::string>(p + "file", "");
    s.bgRemove  = m->getSavedValue<bool>(p + "bgremove", false);
    s.bgQuality = static_cast<BackgroundQuality>(std::clamp(
        m->getSavedValue<int>(p + "bgquality", static_cast<int>(BackgroundQuality::Balanced)), 0, 2));
    s.bgTransp  = m->getSavedValue<int>(p + "bgtransp", 100);
    s.videoPaused = m->getSavedValue<bool>(p + "videopaused", false);
    s.videoMuted = m->getSavedValue<bool>(p + "videomuted", false);
    s.videoTrimStart = std::clamp(m->getSavedValue<float>(p + "videotrimstart", 0.f), 0.f, 1.f);
    s.videoTrimEnd = std::clamp(m->getSavedValue<float>(p + "videotrimend", 1.f), 0.f, 1.f);
    if (s.videoTrimEnd < s.videoTrimStart) s.videoTrimEnd = s.videoTrimStart;
    s.ratioMode = m->getSavedValue<int>(p + "ratio", 0);
    s.crop[0]   = m->getSavedValue<float>(p + "cropL", 0.f);
    s.crop[1]   = m->getSavedValue<float>(p + "cropR", 0.f);
    s.crop[2]   = m->getSavedValue<float>(p + "cropT", 0.f);
    s.crop[3]   = m->getSavedValue<float>(p + "cropB", 0.f);
}

void ImageOverlay::writeState(OverlayState const& s, std::string const& p) {
    auto m = Mod::get();
    m->setSavedValue(p + "enabled", s.enabled);
    m->setSavedValue(p + "scale", s.scale);
    m->setSavedValue(p + "rotation", s.rotation);
    m->setSavedValue(p + "x", s.x);
    m->setSavedValue(p + "y", s.y);
    m->setSavedValue(p + "opacity", s.opacity);
    m->setSavedValue(p + "flipx", s.flipX);
    m->setSavedValue(p + "flipy", s.flipY);
    m->setSavedValue(p + "file", s.file);
    m->setSavedValue(p + "bgremove", s.bgRemove);
    m->setSavedValue(p + "bgquality", static_cast<int>(s.bgQuality));
    m->setSavedValue(p + "bgtransp", s.bgTransp);
    m->setSavedValue(p + "videopaused", s.videoPaused);
    m->setSavedValue(p + "videomuted", s.videoMuted);
    m->setSavedValue(p + "videotrimstart", s.videoTrimStart);
    m->setSavedValue(p + "videotrimend", s.videoTrimEnd);
    m->setSavedValue(p + "ratio", s.ratioMode);
    m->setSavedValue(p + "cropL", s.crop[0]);
    m->setSavedValue(p + "cropR", s.crop[1]);
    m->setSavedValue(p + "cropT", s.crop[2]);
    m->setSavedValue(p + "cropB", s.crop[3]);
}

void ImageOverlay::load() {
    if (m_loaded) return;
    m_loaded = true;
    auto m = Mod::get();
    auto ids = m->getSavedValue<std::vector<int>>("layer_ids", std::vector<int>{});
    if (ids.empty()) {
        // versi lama (satu gambar): pindahkan ke layer pertama
        auto L = std::make_unique<Layer>();
        L->id = 0;
        readState(L->s, "");
        m_layers.push_back(std::move(L));
        m_nextId = 1;
    } else {
        int maxId = 0;
        for (int id : ids) {
            auto L = std::make_unique<Layer>();
            L->id = id;
            readState(L->s, fmt::format("l{}_", id));
            maxId = std::max(maxId, id);
            m_layers.push_back(std::move(L));
        }
        m_nextId = maxId + 1;
    }
    m_sel = std::clamp(m->getSavedValue<int>("layer_sel", 0), 0, (int)m_layers.size() - 1);
    m_hideLevel = m->getSavedValue<bool>("hide_level", false);
    m_hideEditor = m->getSavedValue<bool>("hide_editor", false);
}

void ImageOverlay::save() {
    if (!m_loaded) return;
    std::vector<int> ids;
    for (auto& L : m_layers) {
        ids.push_back(L->id);
        writeState(L->s, fmt::format("l{}_", L->id));
    }
    Mod::get()->setSavedValue("layer_ids", ids);
    Mod::get()->setSavedValue("layer_sel", m_sel);
    Mod::get()->setSavedValue("hide_level", m_hideLevel);
    Mod::get()->setSavedValue("hide_editor", m_hideEditor);
}

void ImageOverlay::restoreIfNeeded() {
    load();
    for (auto& L : m_layers)
        if (L->s.enabled && !L->s.file.empty() && !L->sprite) createSprite(*L);
    updateZ();
    if (!m_ticker) {
        m_ticker = OverlayTicker::create();
        if (m_ticker) geode::OverlayManager::get()->addChild(m_ticker);
    }
}

void ImageOverlay::setHideInLevel(bool on) { cur(); m_hideLevel = on; save(); tick(); notifyChange(); }
void ImageOverlay::setHideInEditor(bool on) { cur(); m_hideEditor = on; save(); tick(); notifyChange(); }

void ImageOverlay::tick() {
    if (!m_loaded) return;
    auto gm = GameManager::get();
    bool hide = (m_hideLevel && gm->m_playLayer) || (m_hideEditor && gm->m_levelEditorLayer);
    // saat menu terbuka atau sedang mengedit, gambar selalu terlihat
    bool force = m_editMode || m_brushing || m_cropEditing || m_keyUsers > 0;
    bool vis = !hide || force;
    auto parent = geode::OverlayManager::get();
    bool reorder = false;
    for (auto& L : m_layers) {
        if (!L->sprite) continue;
        if (L->sprite->getParent() != parent) {
            L->sprite->removeFromParentAndCleanup(false);
            parent->addChild(L->sprite);
            reorder = true;
        }
        if (L->sprite->isVisible() != vis) L->sprite->setVisible(vis);
        if (L->videoPlayer) {
            video::Frame frame;
            if (L->videoPlayer->takeFrame(frame)) {
                if (frame.width != L->w || frame.height != L->h) {
                    log::warn("Video '{}' changed dimensions; clearing its brush mask", L->s.file);
                    L->brush.clear();
                    L->cut.clear();
                }
                L->px = std::move(frame.rgba);
                L->w = frame.width;
                L->h = frame.height;
                applyTexture(*L);
                if (L->s.bgRemove && !L->busy) {
                    L->videoCutInterval++;
                    if (L->videoCutInterval >= 30) {
                        L->videoCutInterval = 0;
                        startCutJob(*L);
                    }
                }
            }
        }
    }
    if (reorder) updateZ();
    if (m_note && m_note->getParent() && m_note->getZOrder() != 100800) {
        m_note->setZOrder(100800);
    }
}

void ImageOverlay::updateZ() {
    int base = m_keyUsers > 0 ? -1000 : 100000;
    for (size_t i = 0; i < m_layers.size(); i++)
        if (m_layers[i]->sprite) m_layers[i]->sprite->setZOrder(base + (int)i);
}

void ImageOverlay::changed() {
    refresh();
    save();
    if (onChange) onChange();
}

// ---------- impor gambar ----------

void ImageOverlay::pickImage() {
    static auto* s_pickTask = new async::TaskHolder<file::PickResult>();
    file::FilePickOptions opts;
    opts.filters.push_back({"Images", {"*.png", "*.jpg", "*.jpeg"}});
    s_pickTask->spawn(
        file::pick(file::PickMode::OpenFile, opts),
        [](file::PickResult result) {
            if (result.isOk()) {
                auto opt = result.unwrap();
                if (opt && !opt->empty()) {
                    auto mgr = ImageOverlay::get();
                    mgr->importImage(*opt);
                    mgr->notifyChange();
                }
            }
        }
    );
}

void ImageOverlay::pickVideo() {
    static auto* s_pickTask = new async::TaskHolder<file::PickResult>();
    file::FilePickOptions opts;
    opts.filters.push_back({"Videos and GIFs", {"*.mp4", "*.mov", "*.m4v", "*.gif"}});
    s_pickTask->spawn(
        file::pick(file::PickMode::OpenFile, opts),
        [](file::PickResult result) {
            if (!result.isOk()) {
                log::error("Could not open video picker: {}", result.unwrapErr());
                lang::alert(lang::tr("Error"), lang::tr("Could not open the video picker."));
                return;
            }
            auto selected = result.unwrap();
            if (!selected || selected->empty()) return;

            auto mgr = ImageOverlay::get();
            auto& layer = mgr->cur();
            int id = layer.id;
            int token = ++layer.importJob;
            auto extension = selected->extension().value_or("");
            std::string ext(extension);
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) {
                return (char)std::tolower(ch);
            });
            if (ext.empty()) ext = "mp4";
            if (ext.front() != '.') ext.insert(ext.begin(), '.');

            auto nativeSource = fileutil::toStdPath(*selected);
            auto directory = Mod::get()->getSaveDir();
            auto name = fmt::format("overlay{}-video-{}{}", id, token, ext);
            auto tempName = fmt::format("overlay{}-video-{}.tmp", id, token);
            auto nativeDestination = fileutil::toStdPath(directory / name);
            auto nativeTemporary = fileutil::toStdPath(directory / tempName);
            if (!nativeSource || !nativeDestination || !nativeTemporary) {
                lang::alert(lang::tr("Error"), lang::tr("Could not copy the video."));
                return;
            }

            mgr->m_videoJobs++;
            mgr->showVideoNote();
            auto sourceString = selected->string();
            auto sourcePath = *nativeSource;
            auto destinationPath = *nativeDestination;
            auto temporaryPath = *nativeTemporary;
            std::thread([id, token, name, tempName, sourceString, sourcePath, destinationPath, temporaryPath]() {
                std::string error;
                if (video::Player::validate(sourceString, error)) {
                    std::error_code ec;
                    std::filesystem::copy_file(sourcePath, temporaryPath, std::filesystem::copy_options::none, ec);
                    if (!ec) std::filesystem::rename(temporaryPath, destinationPath, ec);
                    if (ec) {
                        log::error("Could not copy video '{}': {}", sourceString, ec.message());
                        error = "Could not copy the video.";
                    }
                }
                geode::queueInMainThread([id, token, name, tempName, error = std::move(error)]() mutable {
                    ImageOverlay::get()->onVideoImportDone(id, token, std::move(name), std::move(tempName), std::move(error));
                });
            }).detach();
        }
    );
}

void ImageOverlay::importImage(asp::fs::Path const& src) {
    auto& L = cur();
    ++L.importJob;
    auto dir = Mod::get()->getSaveDir();
    auto ext = sniffImageExt(src);
    if (ext.empty()) ext = src.extension().value_or("");
    auto name = fmt::format("overlay{}{}", L.id, ext);
    auto dst = dir / name;
    auto previous = L.s.file;
    CCTextureCache::get()->removeTextureForKey(dst.string().c_str());
    auto nativeSrc = fileutil::toStdPath(src);
    auto nativeDst = fileutil::toStdPath(dst);
    if (!nativeSrc || !nativeDst) {
        lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
        return;
    }
    std::error_code ec;
    std::filesystem::copy_file(*nativeSrc, *nativeDst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        log::error("Could not copy image '{}': {}", src.string(), ec.message());
        lang::alert(lang::tr("Error"), lang::tr("Could not copy the image."));
        return;
    }
    destroySprite(L);
    L.s.file = name;
    removeFile(fileOf(L, ".cut"));
    removeFile(fileOf(L, ".brush"));
    for (auto& c : L.s.crop) c = 0.f;
    L.s.ratioMode = 0;
    if (!previous.empty() && previous != name) removeFile(dir / previous);
    if (L.s.enabled) createSprite(L);
    save();
}

void ImageOverlay::onVideoImportDone(int id, int token, std::string name, std::string tempName, std::string error) {
    if (m_videoJobs > 0) m_videoJobs--;
    auto L = byId(id);
    auto directory = Mod::get()->getSaveDir();
    if (!tempName.empty()) removeFile(directory / tempName);
    if (!L || L->importJob != token) {
        removeFile(directory / name);
        hideVideoNoteIfIdle();
        return;
    }
    if (!error.empty()) {
        removeFile(directory / name);
        lang::alert(lang::tr(error == "Video must be at least one second long." ? "Unsupported video" : "Error"), lang::tr(error));
        hideVideoNoteIfIdle();
        return;
    }

    auto previous = L->s.file;
    destroySprite(*L);
    L->s.file = std::move(name);
    L->s.bgRemove = false;
    L->s.ratioMode = 0;
    for (auto& crop : L->s.crop) crop = 0.f;
    removeFile(fileOf(*L, ".cut"));
    removeFile(fileOf(*L, ".brush"));
    if (!previous.empty() && previous != L->s.file) removeFile(directory / previous);
    if (L->s.enabled) createSprite(*L);
    save();
    notifyChange();
    hideVideoNoteIfIdle();
}

void ImageOverlay::showVideoNote() {
    if (m_videoNote) return;
    m_videoNote = ui::Toast::create(lang::tr("Preparing video..."), 0.f, true);
    m_videoNote->show();
    m_videoNote->setZOrder(100800);
}

void ImageOverlay::hideVideoNoteIfIdle() {
    if (m_videoJobs <= 0 && m_videoNote) {
        m_videoNote->hide();
        m_videoNote = nullptr;
    }
}

void ImageOverlay::reloadAllImages() {
    if (!m_loaded) return;
    for (auto& L : m_layers) {
        if (L->s.enabled && !L->s.file.empty()) {
            createSprite(*L);
        }
    }
    updateZ();
}

void ImageOverlay::setEnabled(bool on) {
    auto& L = cur();
    L.s.enabled = on;
    if (on) {
        if (L.s.file.empty()) {
            L.s.enabled = false;
            lang::alert(lang::tr("No image yet"), lang::tr("Pick an image first."));
            return;
        }
        if (!L.sprite) createSprite(L);
        if (!L.sprite) {
            L.s.enabled = false;
            destroySprite(L);
            save();
            return;
        }
        updateZ();
    } else {
        if (m_editMode) setEditMode(false);
        if (m_brushing) endBrush();
        destroySprite(L);
    }
    save();
}

void ImageOverlay::toggleOverlay() {
    setEnabled(!cur().s.enabled);
    if (onChange) onChange();
}

// ---------- sprite & tekstur ----------

bool ImageOverlay::ensureLoaded(Layer& L) {
    if (!L.px.empty()) return true;
    auto dir = Mod::get()->getSaveDir();
    auto path = dir / L.s.file;
    auto pathString = path.string();
    if (isVideoFile(L.s.file)) {
        auto player = std::make_shared<video::Player>();
        video::Frame firstFrame;
        std::string error;
        if (!player->start(pathString, maxSide(), firstFrame, error)) {
            log::error("Could not start video '{}': {}", pathString, error);
            lang::alert(lang::tr("Error"), lang::tr(error.empty() ? "This video could not be decoded." : error));
            return false;
        }
        L.w = firstFrame.width;
        L.h = firstFrame.height;
        L.px = std::move(firstFrame.rgba);
        L.videoPlayer = std::move(player);
        int64_t duration = L.videoPlayer->durationUs();
        if (duration > 0) {
            L.videoPlayer->setTrim(
                (int64_t)std::llround(duration * L.s.videoTrimStart),
                (int64_t)std::llround(duration * L.s.videoTrimEnd));
        }
        L.videoPlayer->setPaused(L.s.videoPaused);
        L.videoPlayer->setMuted(L.s.videoMuted);
        return true;
    }
    bool resized = false;
    int lim = maxSide();
    if (!decodeFile(pathString, lim, L.px, L.w, L.h, resized)) {
        L.px.clear();
        log::error("Image Overlay: cannot decode {}", pathString);
        lang::alert(lang::tr("Error"), lang::tr("Image could not be read"));
        return false;
    }
    if (resized)
        ui::Toast::create(lang::trf("Image resized to {}px to save memory", lim), 3.f)->show();
    std::vector<uint8_t> b;
    if (readBlob(fileOf(L, ".brush"), kBrushMagic, L.w, L.h, 0, b)) L.brush = std::move(b);
    if (L.s.bgRemove) {
        std::vector<uint8_t> c;
        if (readBlob(fileOf(L, ".cut"), kCutMagic, L.w, L.h, cutCacheKey(L), c)) L.cut = std::move(c);
    }
    return true;
}

Ref<CCTexture2D> ImageOverlay::compose(Layer& L) {
    size_t n = (size_t)L.w * L.h;
    std::vector<uint8_t> out = L.px;
    bool useCut = L.s.bgRemove && L.cut.size() == n;
    bool hasBrush = L.brush.size() == n;
    int keep = (int)std::lround((100 - L.s.bgTransp) * 2.56f);   // 0..256
    if (useCut || hasBrush) {
        for (size_t i = 0; i < n; i++) {
            int a = 255;
            if (useCut) {
                int c = L.cut[i];
                a = std::min(255, c + (((255 - c) * keep) >> 8));
            }
            if (hasBrush) {
                uint8_t b = L.brush[i];
                if (b == 1) a = 0; else if (b == 2) a = 255;
            }
            out[i * 4 + 3] = (uint8_t)((out[i * 4 + 3] * a + 127) / 255);
        }
        if (useCut && L.s.bgTransp >= 95) {
            seg::decontaminateEdges(out.data(), L.w, L.h);
        }
    }
    auto tex = new CCTexture2D();
    if (!tex->initWithData(out.data(), kCCTexture2DPixelFormat_RGBA8888, L.w, L.h, CCSize((float)L.w, (float)L.h))) {
        delete tex;
        return nullptr;
    }
    tex->autorelease();
    return tex;
}

void ImageOverlay::createSprite(Layer& L) {
    destroySprite(L);
    if (L.s.file.empty()) return;
    if (!ensureLoaded(L)) return;
    L.tex = compose(L);
    if (!L.tex) return;
    L.sprite = CCSprite::createWithTexture(L.tex);
    if (!L.sprite) return;
    geode::OverlayManager::get()->addChild(L.sprite);
    L.outline = CCDrawNode::create();
    L.sprite->addChild(L.outline);
    updateZ();
    refreshLayer(L);
    if (L.s.bgRemove && L.cut.empty()) startCutJob(L);
}

void ImageOverlay::destroySprite(Layer& L) {
    if (L.videoPlayer) {
        L.videoPlayer->stop();
        L.videoPlayer.reset();
    }
    if (L.sprite) {
        L.sprite->removeFromParent();
        L.sprite = nullptr;
    }
    L.outline = nullptr;
    L.tex = nullptr;
    L.job++;           // batalkan hasil proses yang masih berjalan
    L.busy = false;
    std::vector<uint8_t>().swap(L.px);
    std::vector<uint8_t>().swap(L.cut);
    std::vector<uint8_t>().swap(L.brush);
}

void ImageOverlay::applyTexture(Layer& L) {
    if (L.px.empty()) return;
    auto t = compose(L);
    if (!t) return;
    L.tex = t;
    if (L.sprite) L.sprite->setTexture(L.tex);
    refreshLayer(L);
}

void ImageOverlay::refresh() {
    refreshLayer(cur());
    if (m_edit) static_cast<EditOverlay*>(m_edit.data())->updateHint();
}

void ImageOverlay::refreshLayer(Layer& L) {
    if (!L.sprite || !L.tex) return;
    auto win = CCDirector::get()->getWinSize();
    auto ts = L.tex->getContentSize();
    float tw = ts.width, th = ts.height;
    bool ce = m_cropEditing && &L == &cur();

    int ratio = ce ? 0 : L.s.ratioMode;
    float cl = ce ? 0.f : L.s.crop[0], cr = ce ? 0.f : L.s.crop[1];
    float ct = ce ? 0.f : L.s.crop[2], cb = ce ? 0.f : L.s.crop[3];

    float rx = cl * tw, ry = ct * th;
    float rw = (1.f - cl - cr) * tw, rh = (1.f - ct - cb) * th;
    if (rw < 1.f) rw = 1.f;
    if (rh < 1.f) rh = 1.f;

    if (ratio == 2) {
        float target = rh / rw;
        float nw = rw, nh = rh;
        if (rw >= rh) nw = rh * target; else nh = rw / target;
        rx += (rw - nw) / 2.f;
        ry += (rh - nh) / 2.f;
        rw = nw; rh = nh;
    }
    L.region = CCRect(rx, ry, rw, rh);
    L.sprite->setTextureRect(L.region);

    float dispW = rw, dispH = rh;
    if (ratio == 1) { dispW = rh; dispH = rw; }
    float k = (win.height * 0.3f) / dispH;
    float sx = k * dispW / rw;
    float sy = k * dispH / rh;
    L.sprite->setScaleX(sx * L.s.scale);
    L.sprite->setScaleY(sy * L.s.scale);
    L.sprite->setRotation(L.s.rotation);
    L.sprite->setPosition({win.width * L.s.x, win.height * L.s.y});
    L.sprite->setOpacity(static_cast<GLubyte>(L.s.opacity * 255.f));
    L.sprite->setFlipX(ce ? false : L.s.flipX);
    L.sprite->setFlipY(ce ? false : L.s.flipY);

    if (L.outline) {
        L.outline->clear();
        if (ce) {
            float xl = m_pc[0] * rw, xr = (1.f - m_pc[1]) * rw;
            float yt = (1.f - m_pc[2]) * rh, yb = m_pc[3] * rh;
            float rad = 2.f / std::max(0.01f, sx * L.s.scale);
            ccColor4F col = {1.f, 0.9f, 0.1f, 1.f};
            L.outline->drawSegment({xl, yb}, {xr, yb}, rad, col);
            L.outline->drawSegment({xr, yb}, {xr, yt}, rad, col);
            L.outline->drawSegment({xr, yt}, {xl, yt}, rad, col);
            L.outline->drawSegment({xl, yt}, {xl, yb}, rad, col);
        }
    }
}

void ImageOverlay::resetTransform() {
    auto& s = cur().s;
    s.scale = 1.f; s.rotation = 0.f; s.x = 0.5f; s.y = 0.5f;
    s.opacity = 1.f; s.flipX = false; s.flipY = false;
    changed();
}

// ---------- hapus background (thread terpisah) ----------

void ImageOverlay::showNote() {
    if (m_note) return;
    m_note = ui::Toast::create(lang::tr("Processing background..."), 0.f, true);
    m_note->show();
    m_note->setZOrder(100800);
}

void ImageOverlay::hideNoteIfIdle() {
    if (m_jobs <= 0 && m_note) {
        m_note->hide();
        m_note = nullptr;
    }
}

void ImageOverlay::startCutJob(Layer& L) {
    if (L.busy || L.px.empty()) return;
    auto imgPath = fileOf(L, ".png");
    if (!imgPath.exists()) {
        // Fallback check for jpg/webp saved file
        for (char const* ext : {".jpg", ".jpeg", ".webp"}) {
            auto alt = fileOf(L, ext);
            if (alt.exists()) { imgPath = alt; break; }
        }
    }
    if (!imgPath.exists()) {
        lang::alert(lang::tr("Error"), lang::tr("Image file not found for background removal."));
        return;
    }

    L.busy = true;
    int token = ++L.job;
    m_jobs++;
    showNote();

    int id = L.id, targetW = L.w, targetH = L.h;
    std::string q = "balanced";
    if (L.s.bgQuality == BackgroundQuality::Fast) q = "fast";
    else if (L.s.bgQuality == BackgroundQuality::Precise) q = "precise";

    community::removeBackground(imgPath.string(), q,
        [id, token, targetW, targetH](bool success, std::string const& message, std::vector<uint8_t> const& pngBytes) {
            std::vector<uint8_t> cut;
            if (success && !pngBytes.empty() && targetW > 0 && targetH > 0) {
                auto* img = new CCImage();
                if (img->initWithImageData(const_cast<uint8_t*>(pngBytes.data()), static_cast<int>(pngBytes.size()))) {
                    int sw = img->getWidth(), sh = img->getHeight();
                    auto* data = img->getData();
                    if (sw > 0 && sh > 0 && data && img->hasAlpha()) {
                        cut.resize(static_cast<size_t>(targetW) * targetH);
                        for (int y = 0; y < targetH; ++y) {
                            int sy = std::clamp((y * sh) / targetH, 0, sh - 1);
                            for (int x = 0; x < targetW; ++x) {
                                int sx = std::clamp((x * sw) / targetW, 0, sw - 1);
                                cut[static_cast<size_t>(y) * targetW + x] =
                                    data[(static_cast<size_t>(sy) * sw + sx) * 4 + 3];
                            }
                        }
                    }
                }
                img->release();
            }
            if (!success && !message.empty()) {
                ui::Toast::create(message, 3.5f)->show();
            }
            ImageOverlay::get()->onCutDone(id, token, std::move(cut));
        });
}

void ImageOverlay::onCutDone(int id, int token, std::vector<uint8_t> cut) {
    if (m_jobs > 0) m_jobs--;
    auto L = byId(id);
    if (L && L->job == token) {
        L->busy = false;
        if (L->s.bgRemove && !L->px.empty()) {
            if (cut.empty()) {
                L->s.bgRemove = false;
                save();
                lang::alert(lang::tr("Subject not detected"), lang::tr("The mod could not find a subject in this image. Try an image with a clear subject in the center, or remove the background with another tool and import a transparent PNG."));
            } else {
                L->cut = std::move(cut);
                writeBlob(fileOf(*L, ".cut"), kCutMagic, L->w, L->h, cutCacheKey(*L), L->cut);
            }
            if (L->sprite) applyTexture(*L);
            if (onChange) onChange();
        }
    }
    hideNoteIfIdle();
}

void ImageOverlay::setBgRemove(bool on) {
    auto& L = cur();
    L.s.bgRemove = on;
    if (on) {
        if (L.sprite && L.cut.empty()) {
            std::vector<uint8_t> c;
            if (readBlob(fileOf(L, ".cut"), kCutMagic, L.w, L.h, cutCacheKey(L), c)) L.cut = std::move(c);
            else startCutJob(L);
        }
    } else {
        L.job++;
        L.busy = false;
        std::vector<uint8_t>().swap(L.cut);
    }
    if (L.sprite) applyTexture(L);
    save();
    if (onChange) onChange();
}

void ImageOverlay::cycleBgQuality() {
    auto& L = cur();
    int quality = (static_cast<int>(L.s.bgQuality) + 1) % 3;
    L.s.bgQuality = static_cast<BackgroundQuality>(quality);
    L.job++;
    L.busy = false;
    std::vector<uint8_t>().swap(L.cut);
    removeFile(fileOf(L, ".cut"));
    if (L.s.bgRemove && L.sprite) startCutJob(L);
    if (L.sprite) applyTexture(L);
    save();
    if (onChange) onChange();
}

char const* ImageOverlay::bgQualityName() {
    switch (cur().s.bgQuality) {
        case BackgroundQuality::Fast: return "Fast (birefnet-general-lite)";
        case BackgroundQuality::Precise: return "Precise (birefnet-general)";
        case BackgroundQuality::Balanced: return "Balanced (birefnet-massive)";
    }
    return "Balanced (birefnet-massive)";
}

void ImageOverlay::setBgTransparency(int pct) {
    auto& L = cur();
    pct = std::clamp(pct, 0, 100);
    if (pct == L.s.bgTransp) return;
    L.s.bgTransp = pct;
    if (L.sprite && L.s.bgRemove) applyTexture(L);
    save();
}

void ImageOverlay::toggleBg() { setBgRemove(!cur().s.bgRemove); }

void ImageOverlay::transpBy(int d) {
    setBgTransparency(cur().s.bgTransp + d);
    if (onChange) onChange();
}

void ImageOverlay::toggleVideoPaused() {
    auto& L = cur();
    if (!L.videoPlayer) return;
    L.videoPlayer->togglePaused();
    L.s.videoPaused = L.videoPlayer->isPaused();
    save();
}

void ImageOverlay::toggleVideoMuted() {
    auto& L = cur();
    if (!L.videoPlayer) return;
    L.videoPlayer->toggleMuted();
    L.s.videoMuted = L.videoPlayer->isMuted();
    save();
}

bool ImageOverlay::videoPaused() const {
    auto const& L = const_cast<ImageOverlay*>(this)->cur();
    return L.videoPlayer ? L.videoPlayer->isPaused() : L.s.videoPaused;
}

bool ImageOverlay::videoMuted() const {
    auto const& L = const_cast<ImageOverlay*>(this)->cur();
    return L.videoPlayer ? L.videoPlayer->isMuted() : L.s.videoMuted;
}

void ImageOverlay::setVideoTrimStartToPosition() {
    auto& L = cur();
    if (!L.videoPlayer) return;
    int64_t duration = L.videoPlayer->durationUs();
    if (duration <= 0) return;
    int64_t pos = std::clamp(L.videoPlayer->positionUs(), int64_t{0}, duration);
    L.s.videoTrimStart = (float)pos / (float)duration;
    if (L.s.videoTrimEnd < L.s.videoTrimStart) L.s.videoTrimEnd = L.s.videoTrimStart;
    L.videoPlayer->setTrim(pos, (int64_t)std::llround(duration * L.s.videoTrimEnd));
    save();
}

void ImageOverlay::setVideoTrimEndToPosition() {
    auto& L = cur();
    if (!L.videoPlayer) return;
    int64_t duration = L.videoPlayer->durationUs();
    if (duration <= 0) return;
    int64_t pos = std::clamp(L.videoPlayer->positionUs(), int64_t{0}, duration);
    L.s.videoTrimEnd = (float)pos / (float)duration;
    if (L.s.videoTrimEnd < L.s.videoTrimStart) L.s.videoTrimStart = L.s.videoTrimEnd;
    L.videoPlayer->setTrim((int64_t)std::llround(duration * L.s.videoTrimStart), pos);
    save();
}

void ImageOverlay::resetVideoTrim() {
    auto& L = cur();
    L.s.videoTrimStart = 0.f;
    L.s.videoTrimEnd = 1.f;
    if (L.videoPlayer) L.videoPlayer->setTrim(0, L.videoPlayer->durationUs());
    save();
}

// ---------- layer ----------

void ImageOverlay::addLayer() {
    cur();
    auto L = std::make_unique<Layer>();
    L->id = m_nextId++;
    m_layers.push_back(std::move(L));
    selectLayer((int)m_layers.size() - 1);
}

void ImageOverlay::removeLayer() {
    auto& L = cur();
    if (m_brushing) endBrush();
    if (m_cropEditing) endCropEdit();
    destroySprite(L);
    if (!L.s.file.empty()) removeFile(Mod::get()->getSaveDir() / L.s.file);
    removeFile(fileOf(L, ".cut"));
    removeFile(fileOf(L, ".brush"));
    if (m_layers.size() <= 1) {
        int id = L.id;
        int nextJob = L.job + 1;
        int nextImportJob = L.importJob + 1;
        *m_layers[0] = Layer();
        m_layers[0]->id = id;
        m_layers[0]->job = nextJob;
        m_layers[0]->importJob = nextImportJob;
        m_sel = 0;
    } else {
        m_layers.erase(m_layers.begin() + m_sel);
        m_sel = std::min(m_sel, (int)m_layers.size() - 1);
    }
    updateZ();
    save();
    if (m_edit) static_cast<EditOverlay*>(m_edit.data())->updateHint();
    if (onChange) onChange();
}

void ImageOverlay::selectLayer(int i) {
    cur();
    if (m_cropEditing) endCropEdit();
    m_sel = std::clamp(i, 0, (int)m_layers.size() - 1);
    save();
    if (m_edit) static_cast<EditOverlay*>(m_edit.data())->updateHint();
    if (onChange) onChange();
}

void ImageOverlay::moveLayer(int dir) {
    cur();
    int j = m_sel + dir;
    if (j < 0 || j >= (int)m_layers.size()) return;
    std::swap(m_layers[m_sel], m_layers[j]);
    m_sel = j;
    updateZ();
    save();
    if (onChange) onChange();
}

int ImageOverlay::hitLayer(CCPoint world) {
    for (int i = (int)m_layers.size() - 1; i >= 0; i--) {
        auto& L = *m_layers[i];
        if (!L.sprite) continue;
        auto lp = L.sprite->convertToNodeSpace(world);
        auto cs = L.sprite->getContentSize();
        if (lp.x >= 0 && lp.y >= 0 && lp.x <= cs.width && lp.y <= cs.height) return i;
    }
    return -1;
}

// ---------- rasio ----------

void ImageOverlay::cycleRatio() {
    auto& s = cur().s;
    s.ratioMode = (s.ratioMode + 1) % 3;
    changed();
}

char const* ImageOverlay::ratioName() {
    switch (cur().s.ratioMode) {
        case 1: return "Swap (stretch)";
        case 2: return "Swap (center crop)";
        default: return "Original";
    }
}

// ---------- crop ----------

bool ImageOverlay::hasCrop() {
    for (auto c : cur().s.crop) if (c > 0.001f) return true;
    return false;
}

void ImageOverlay::beginCropEdit() {
    m_cropEditing = true;
    cropSel = 0;
    for (int i = 0; i < 4; i++) m_pc[i] = cur().s.crop[i];
    refresh();
}

void ImageOverlay::endCropEdit() {
    if (!m_cropEditing) return;
    m_cropEditing = false;
    refresh();
}

void ImageOverlay::cropPreviewChanged() { refresh(); }

void ImageOverlay::applyCrop() {
    for (int i = 0; i < 4; i++) cur().s.crop[i] = m_pc[i];
    m_cropEditing = false;
    refresh();
    save();
}

void ImageOverlay::resetCrop() {
    for (int i = 0; i < 4; i++) { cur().s.crop[i] = 0.f; m_pc[i] = 0.f; }
    refresh();
    save();
}

void ImageOverlay::cropAdjust(float d) {
    int s = cropSel, other = s ^ 1;
    m_pc[s] = std::clamp(m_pc[s] + d, 0.f, 0.9f);
    if (m_pc[s] + m_pc[other] > 0.95f) m_pc[s] = 0.95f - m_pc[other];
    refresh();
    if (onCropChange) onCropChange();
}

void ImageOverlay::cropCycleSide(int dir) {
    cropSel = (cropSel + dir + 4) % 4;
    if (onCropChange) onCropChange();
}

// ---------- kuas ----------

bool ImageOverlay::beginBrush() {
    auto& L = cur();
    if (!L.sprite || L.px.empty()) return false;
    OverlayPopup::closeIfOpen();
    CropPopup::closeIfOpen();
    if (m_cropEditing) endCropEdit();
    setEditMode(false);
    if (m_brushing) return true;
    auto b = BrushLayer::create();
    if (!b) return false;
    b->setZOrder(100600);
    geode::OverlayManager::get()->addChild(b);
    m_brushLayer = b;
    m_brushing = true;
    return true;
}

void ImageOverlay::endBrush() {
    if (!m_brushing) return;
    brushFlush(true);
    saveBrush();
    if (m_brushLayer) { m_brushLayer->removeFromParent(); m_brushLayer = nullptr; }
    m_brushing = false;
}

void ImageOverlay::brushResize(float delta) {
    if (m_brushing && m_brushLayer) {
        static_cast<BrushLayer*>(m_brushLayer.data())->adjustSize(delta);
    }
}

void ImageOverlay::brushToggleMode() {
    if (m_brushing && m_brushLayer) {
        static_cast<BrushLayer*>(m_brushLayer.data())->toggleMode();
    }
}

void ImageOverlay::paint(CCPoint world, float rWorld, uint8_t mode) {
    auto& L = cur();
    if (!L.sprite || !L.tex || L.px.empty()) return;
    auto localOrig = L.sprite->convertToNodeSpace(world);
    auto wx = L.sprite->convertToWorldSpace({localOrig.x + 1.f, localOrig.y}) - world;
    auto wy = L.sprite->convertToWorldSpace({localOrig.x, localOrig.y + 1.f}) - world;
    auto d1 = L.sprite->convertToNodeSpace({world.x + rWorld, world.y}) - localOrig;
    auto d2 = L.sprite->convertToNodeSpace({world.x, world.y + rWorld}) - localOrig;
    float rxLocal = std::abs(d1.x) + std::abs(d2.x);
    float ryLocal = std::abs(d1.y) + std::abs(d2.y);

    auto cs = L.sprite->getContentSize();
    bool fx = L.sprite->isFlipX();
    bool fy = L.sprite->isFlipY();
    float lx0 = fx ? (cs.width - localOrig.x) : localOrig.x;
    float ly0 = fy ? (cs.height - localOrig.y) : localOrig.y;

    auto ts = L.tex->getContentSize();
    float kx = L.w / ts.width, ky = L.h / ts.height;
    float cyTex = L.region.origin.y + (cs.height - ly0);
    if (L.brush.size() != (size_t)L.w * L.h) L.brush.assign((size_t)L.w * L.h, 0);

    int x0 = std::max(0, (int)std::floor((L.region.origin.x + lx0 - rxLocal) * kx));
    int x1 = std::min(L.w - 1, (int)std::ceil((L.region.origin.x + lx0 + rxLocal) * kx));
    int y0 = std::max(0, (int)std::floor((cyTex - ryLocal) * ky));
    int y1 = std::min(L.h - 1, (int)std::ceil((cyTex + ryLocal) * ky));
    float r2 = rWorld * rWorld;
    float invKx = 1.f / kx, invKy = 1.f / ky;
    float signX = fx ? -1.f : 1.f;
    float signY = fy ? -1.f : 1.f;
    uint8_t* brushData = L.brush.data();

    for (int y = y0; y <= y1; y++) {
        float dly = signY * ((cs.height - (y * invKy - L.region.origin.y)) - ly0);
        uint8_t* row = brushData + (size_t)y * L.w;
        for (int x = x0; x <= x1; x++) {
            float dlx = signX * ((x * invKx - L.region.origin.x) - lx0);
            float dxw = wx.x * dlx + wy.x * dly;
            float dyw = wx.y * dlx + wy.y * dly;
            if (dxw * dxw + dyw * dyw <= r2) row[x] = mode;
        }
    }
    m_brushDirty = true;
}

void ImageOverlay::brushFlush(bool force) {
    if (!m_brushDirty) return;
    double t = nowSec();
    if (!force && t - m_brushClock < 0.07) return;
    m_brushClock = t;
    m_brushDirty = false;
    applyTexture(cur());
}

void ImageOverlay::saveBrush() {
    auto& L = cur();
    bool any = std::any_of(L.brush.begin(), L.brush.end(), [](uint8_t b) { return b != 0; });
    if (any) writeBlob(fileOf(L, ".brush"), kBrushMagic, L.w, L.h, 0, L.brush);
    else removeFile(fileOf(L, ".brush"));
}

void ImageOverlay::clearBrush() {
    auto& L = cur();
    std::vector<uint8_t>().swap(L.brush);
    removeFile(fileOf(L, ".brush"));
    applyTexture(L);
}

// ---------- mode edit, gesture, keybind ----------

bool ImageOverlay::setEditMode(bool on) {
    if (on) {
        if (m_editMode) return true;
        if (!cur().sprite) return false;
        OverlayPopup::closeIfOpen();
        CropPopup::closeIfOpen();
        if (m_brushing) endBrush();
        auto e = EditOverlay::create();
        if (!e) return false;
        e->setZOrder(100500);
        geode::OverlayManager::get()->addChild(e);
        m_edit = e;
        m_editMode = true;
        return true;
    }
    if (m_edit) { m_edit->removeFromParent(); m_edit = nullptr; }
    m_editMode = false;
    return true;
}

void ImageOverlay::dragBy(CCPoint d) {
    auto win = CCDirector::get()->getWinSize();
    auto& s = cur().s;
    s.x = std::clamp(s.x + d.x / win.width, 0.f, 1.f);
    s.y = std::clamp(s.y + d.y / win.height, 0.f, 1.f);
    changed();
}

void ImageOverlay::pinch(float ratio, float rotateDeg) {
    auto& s = cur().s;
    s.scale = std::clamp(s.scale * ratio, 0.1f, 5.f);
    s.rotation += rotateDeg;
    while (s.rotation > 180.f) s.rotation -= 360.f;
    while (s.rotation < -180.f) s.rotation += 360.f;
    changed();
}

void ImageOverlay::scaleBy(float f) {
    if (m_cropEditing) return;
    auto& s = cur().s;
    s.scale = std::clamp(s.scale * f, 0.1f, 5.f);
    changed();
}

void ImageOverlay::nudge(float dx, float dy, bool shift) {
    if (m_cropEditing) {
        cropAdjust((dx + dy) * (shift ? 0.002f : 0.01f));
        return;
    }
    float st = shift ? 0.002f : 0.01f;
    auto& s = cur().s;
    s.x = std::clamp(s.x + dx * st, 0.f, 1.f);
    s.y = std::clamp(s.y + dy * st, 0.f, 1.f);
    changed();
}

void ImageOverlay::rotateBy(float deg) {
    if (m_cropEditing) { cropCycleSide(deg > 0 ? 1 : -1); return; }
    pinch(1.f, deg);
}

void ImageOverlay::opacityBy(float d) {
    auto& s = cur().s;
    s.opacity = std::clamp(s.opacity + d, 0.05f, 1.f);
    changed();
}

void ImageOverlay::toggleFlipX() { auto& s = cur().s; s.flipX = !s.flipX; changed(); }
void ImageOverlay::toggleFlipY() { auto& s = cur().s; s.flipY = !s.flipY; changed(); }
