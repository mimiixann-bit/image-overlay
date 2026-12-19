#pragma once
#include <Geode/Geode.hpp>
#include "Ui.hpp"
#include "VideoPlayer.hpp"
#include <Geode/ui/Notification.hpp>
#include <algorithm>
#include <functional>
#include <memory>
#include <vector>
using namespace geode::prelude;

class EditOverlay;
class BrushLayer;

enum class BackgroundQuality : int {
    Fast = 0,
    Balanced = 1,
    Precise = 2,
};

struct OverlayState {
    bool enabled = false;
    float scale = 1.f;      // 0.1 - 5
    float rotation = 0.f;   // -180 - 180
    float x = 0.5f;         // 0-1
    float y = 0.5f;         // 0-1
    float opacity = 1.f;    // 0.05 - 1
    bool flipX = false;
    bool flipY = false;
    std::string file;
    bool bgRemove = false;  // hapus background otomatis (deteksi subjek)
    BackgroundQuality bgQuality = BackgroundQuality::Balanced;
    int bgTransp = 100;     // transparansi background 0-100 (100 = hilang total)
    bool videoPaused = false;
    bool videoMuted = false;
    float videoTrimStart = 0.f;
    float videoTrimEnd = 1.f;
    int ratioMode = 0;      // 0 asli, 1 tukar (regang), 2 tukar (potong tengah)
    float crop[4] = {0, 0, 0, 0}; // kiri, kanan, atas, bawah
};

struct Layer {
    int id = 0;
    OverlayState s;
    Ref<CCSprite> sprite;
    Ref<CCTexture2D> tex;
    Ref<CCDrawNode> outline;
    std::vector<uint8_t> px;     // RGBA (sudah dibatasi ukurannya)
    std::vector<uint8_t> cut;    // alpha hasil deteksi subjek (kosong = belum ada)
    std::vector<uint8_t> brush;  // 0 normal, 1 dihapus kuas, 2 dipulihkan kuas
    std::shared_ptr<video::Player> videoPlayer;
    int w = 0, h = 0;
    bool busy = false;
    int job = 0;
    int importJob = 0;
    int videoCutInterval = 0;
    CCRect region;               // area tekstur yang tampil (poin)
};

class ImageOverlay {
public:
    static ImageOverlay* get();

    Layer& cur();
    OverlayState& state() { return cur().s; }
    int layerCount() const { return (int)m_layers.size(); }
    int layerIndex() const { return m_sel; }
    bool hasImage() { return !cur().s.file.empty(); }
    bool hasSprite() { return cur().sprite != nullptr; }

    void load();
    void save();
    void restoreIfNeeded();
    void pickImage();
    void pickVideo();
    void importImage(asp::fs::Path const& src);
    void reloadAllImages();
    void setEnabled(bool on);
    void refresh();
    void resetTransform();

    // layer
    void addLayer();
    void removeLayer();
    void selectLayer(int i);
    void moveLayer(int dir);
    int hitLayer(CCPoint world);   // indeks layer yang tersentuh, -1 kalau tidak ada

    // hapus background
    void setBgRemove(bool on);
    void cycleBgQuality();
    char const* bgQualityName();
    void setBgTransparency(int pct);

    // rasio
    void cycleRatio();
    char const* ratioName();

    // crop
    void beginCropEdit();
    void endCropEdit();
    bool cropEditing() const { return m_cropEditing; }
    float* pendingCrop() { return m_pc; }
    int cropSel = 0;
    void cropPreviewChanged();
    void applyCrop();
    void resetCrop();
    bool hasCrop();
    void cropAdjust(float d);
    void cropCycleSide(int dir);

    // kuas
    bool beginBrush();
    void endBrush();
    bool brushing() const { return m_brushing; }
    void brushResize(float delta);
    void brushToggleMode();
    void paint(CCPoint world, float radiusWorld, uint8_t mode);
    void brushFlush(bool force);
    void saveBrush();
    void clearBrush();

    // edit (keyboard, sentuhan, scroll)
    bool setEditMode(bool on);
    bool editMode() const { return m_editMode; }
    bool editContext() const { return m_editMode || m_keyUsers > 0 || m_cropEditing; }
    void addKeyUser(int d) {
        int previous = m_keyUsers;
        m_keyUsers = std::max(0, m_keyUsers + d);
        if (previous != m_keyUsers) updateZ();
    }
    void dragBy(CCPoint delta);
    void pinch(float ratio, float rotateDeg);
    void scaleBy(float factor);
    void nudge(float dx, float dy, bool shift);
    void rotateBy(float deg);
    void opacityBy(float d);
    void toggleFlipX();
    void toggleFlipY();
    void toggleBg();
    void toggleOverlay();
    void transpBy(int d);
    void toggleVideoPaused();
    void toggleVideoMuted();
    bool videoPaused() const;
    bool videoMuted() const;
    void setVideoTrimStartToPosition();
    void setVideoTrimEndToPosition();
    void resetVideoTrim();

    // tampil/sembunyi menurut tempat (level / creator) dan pemeriksaan tiap frame
    bool hideInLevel() const { return m_hideLevel; }
    bool hideInEditor() const { return m_hideEditor; }
    void setHideInLevel(bool on);
    void setHideInEditor(bool on);
    void tick();
    void onCutDone(int id, int token, std::vector<uint8_t> cut);
    void notifyChange() { if (onChange) onChange(); }

    std::function<void()> onChange;
    std::function<void()> onCropChange;

private:
    std::vector<std::unique_ptr<Layer>> m_layers;
    int m_sel = 0;
    int m_nextId = 1;
    bool m_loaded = false;
    bool m_hideLevel = false;
    bool m_hideEditor = false;
    Ref<CCNode> m_ticker;
    bool m_editMode = false;
    bool m_cropEditing = false;
    bool m_brushing = false;
    bool m_brushDirty = false;
    double m_brushClock = 0.0;
    int m_keyUsers = 0;
    int m_jobs = 0;
    float m_pc[4] = {0, 0, 0, 0};
    Ref<ui::Toast> m_note;
    Ref<ui::Toast> m_videoNote;
    int m_videoJobs = 0;
    Ref<CCNode> m_edit;        // EditOverlay
    Ref<CCNode> m_brushLayer;  // BrushLayer

    Layer* byId(int id);
    void readState(OverlayState& s, std::string const& prefix);
    void writeState(OverlayState const& s, std::string const& prefix);
    bool ensureLoaded(Layer& L);
    void createSprite(Layer& L);
    void destroySprite(Layer& L);
    void refreshLayer(Layer& L);
    void applyTexture(Layer& L);
    Ref<CCTexture2D> compose(Layer& L);
    void startCutJob(Layer& L);
    void onVideoImportDone(int id, int token, std::string name, std::string tempName, std::string error);
    void showVideoNote();
    void hideVideoNoteIfIdle();
    void showNote();
    void hideNoteIfIdle();
    void updateZ();
    void changed();
    asp::fs::Path fileOf(Layer& L, char const* ext);
};
