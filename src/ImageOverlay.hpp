#pragma once
#include <Geode/Geode.hpp>
using namespace geode::prelude;

struct OverlayState {
    bool enabled = false;
    float scale = 1.f;      // 0.1 - 5
    float rotation = 0.f;   // -180 - 180
    float x = 0.5f;         // 0-1 (persen lebar layar)
    float y = 0.5f;         // 0-1 (persen tinggi layar)
    float opacity = 1.f;    // 0.05 - 1
    bool flipX = false;
    bool flipY = false;
    std::string file;       // nama file di save dir
};

class ImageOverlay {
public:
    static ImageOverlay* get();
    OverlayState& state() { return m_state; }

    void load();                       // baca setting tersimpan
    void save();
    void restoreIfNeeded();            // dipanggil saat menu pertama muncul
    void importImage(std::filesystem::path const& src);
    void setEnabled(bool on);
    void refresh();                    // terapkan semua properti ke sprite

private:
    OverlayState m_state;
    Ref<CCSprite> m_sprite;
    bool m_loaded = false;

    void createSprite();
    void destroySprite();
};
