#pragma once
#include <Geode/Geode.hpp>
#include <functional>
using namespace geode::prelude;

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
    bool bgRemove = false;  // hapus background
    int bgTransp = 100;     // transparansi background 0-100 (100 = latar hilang total)
    int ratioMode = 0;      // 0 asli, 1 tukar (regang), 2 tukar (potong tengah)
    float crop[4] = {0, 0, 0, 0}; // kiri, kanan, atas, bawah (pecahan yang dibuang)
};

class ImageOverlay {
public:
    static ImageOverlay* get();
    OverlayState& state() { return m_state; }
    bool hasImage() const { return !m_state.file.empty(); }

    void load();
    void save();
    void restoreIfNeeded();
    void importImage(std::filesystem::path const& src);
    void setEnabled(bool on);
    void refresh();
    void resetTransform();

    // hapus background
    void setBgRemove(bool on);
    void setBgTransparency(int pct);

    // rasio
    void cycleRatio();
    char const* ratioName() const;

    // crop (non-destruktif: file asli tidak diubah)
    void beginCropEdit();
    void endCropEdit();
    bool cropEditing() const { return m_cropEditing; }
    float* pendingCrop() { return m_pc; }
    int cropSel = 0;
    void cropPreviewChanged();
    void applyCrop();
    void resetCrop();
    bool hasCrop() const;

    // keyboard
    bool handleKey(enumKeyCodes key, bool shift);
    void setEditMode(bool on);
    bool editMode() const { return m_editMode; }
    void addKeyUser(int d) { m_keyUsers += d; if (m_keyUsers < 0) m_keyUsers = 0; }

    std::function<void()> onChange;      // sinkron popup utama
    std::function<void()> onCropChange;  // sinkron popup crop

private:
    OverlayState m_state;
    Ref<CCSprite> m_sprite;
    Ref<CCTexture2D> m_tex;
    Ref<CCDrawNode> m_outline;
    Ref<CCLabelBMFont> m_hint;
    bool m_loaded = false;
    std::vector<uint8_t> m_srcPx;   // piksel asli (RGBA) untuk hapus background
    std::vector<uint8_t> m_cut;     // alpha hasil pemisahan subjek
    std::string m_cutKey;
    int m_cw = 0, m_ch = 0;
    bool m_editMode = false;
    bool m_cropEditing = false;
    int m_keyUsers = 0;
    float m_pc[4] = {0, 0, 0, 0};

    Ref<CCTexture2D> buildTexture();
    void createSprite();
    void destroySprite();
    void rebuild();
    bool handleCropKey(enumKeyCodes key, bool shift);
    void updateHint();
};
