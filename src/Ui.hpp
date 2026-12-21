#pragma once
#include <Geode/Geode.hpp>
#include <functional>
#include <string>
#include <vector>
#include "TextRaster.hpp"
using namespace geode::prelude;

// Komponen GUI milik mod ini (tidak memakai tampilan/gaya bawaan Geometry Dash):
// teks dari font TTF sendiri, panel, tombol, switch, slider, dan toast. Semua digambar
// dengan CCDrawNode (poligon) + tekstur teks, jadi sama persis di Windows dan Android.
// Warna, kebulatan sudut, glow dan animasi bisa diatur lewat tema (tab Settings).
namespace ui {
    // ---- tema (disimpan otomatis) ----
    struct Theme {
        ccColor3B accent{99, 120, 255};
        ccColor3B panel{22, 24, 32};
        ccColor3B text{238, 241, 248};
        int round = 60;        // 1..100
        int panelAlpha = 96;   // 40..100 (%)
        bool glow = true;
        int glowAmt = 50;      // 0..100
        bool anim = true;
        int bounce = 60;       // 0..100
        bool sakura = false;
    };
    Theme& theme();
    void saveTheme();
    void resetTheme();
    std::string toHex(ccColor3B c);
    bool parseHex(std::string s, ccColor3B& out);

    ccColor4B kPanel();
    ccColor4B kSurface();
    ccColor4B kSurface2();
    ccColor4B kAccent();
    ccColor4B kDanger();
    ccColor4B kLine();
    ccColor3B kText();
    ccColor3B kSubtext();

    enum class Style { Primary, Secondary, Danger, Ghost };

    float scaleFactor();
    float rad(float minSide, float cap);   // radius sudut dari pengaturan "Roundness"

    // ---- teks ----
    class Label : public CCNodeRGBA {
    public:
        static Label* create(std::string const& text, float pt, ccColor3B color = {238, 241, 248},
                             float maxW = 0.f, Align align = Align::Left, bool bold = false);
        void setText(std::string const& text);
        void setString(char const* s) { this->setText(s ? s : ""); }
        void fitWidth(float maxW);   // kecilkan supaya tidak lebih lebar dari maxW (poin), tetap berlaku saat teks diganti
        void setColor(ccColor3B const& c) override;
        void setOpacity(GLubyte o) override;
    protected:
        bool initLabel(std::string const& text, float pt, ccColor3B color, float maxW, Align align, bool bold);
        void rebuild();
        void applyFit();
        std::string m_text;
        float m_pt = 12.f, m_maxW = 0.f, m_fitW = 0.f;
        Align m_align = Align::Left;
        bool m_bold = false;
        CCNode* m_child = nullptr;
        CCRGBAProtocol* m_rgba = nullptr;
    };

    // ---- bentuk ----
    CCDrawNode* roundRect(CCSize size, float radius, ccColor4B fill, float borderWidth = 0.f, ccColor4B border = {0, 0, 0, 0});
    CCNode* glow(CCSize size, float radius, ccColor3B color, float strength = 1.f);   // cahaya lembut di belakang bentuk
    CCNode* panel(CCSize size, float radius = -1.f);                                 // bayangan + glow + latar + garis tipis
    CCNode* buttonNode(std::string const& text, float w, float h, Style st, float pt = 12.f);
    CCNode* tabNode(std::string const& text, float w, float h, bool on, float pt = 12.f);
    CCNode* switchNode(bool on);
    CCNode* closeIcon(float size = 24.f);
    CCNode* arrowIcon(bool left, float size = 24.f);
    CCNode* ballIcon(float radius);                                   // ikon bola melayang
    CCMenuItemSpriteExtra* makeItem(CCNode* spr, CCObject* target, SEL_MenuHandler cb);
    void popIn(CCNode* node, float from = -1.f, float target = 1.f);    // animasi muncul/lepas (bouncy/halus sesuai tema)
    void smoothIn(CCNode* node);                                        // animasi transisi tab halus (scale + ease)

    class SakuraEffect : public CCNode {
    public:
        static SakuraEffect* create(CCSize size);
    protected:
        struct Petal {
            CCNode* node = nullptr;
            float x = 0.f, y = 0.f;
            float speed = 0.f, sway = 0.f, phase = 0.f;
            float rotation = 0.f, spin = 0.f;
        };
        bool initEffect(CCSize size);
        void update(float dt) override;
        CCSize m_bounds;
        float m_time = 0.f;
        std::vector<Petal> m_petals;
    };

    // teks dengan latar kapsul transparan (untuk HUD di atas level/editor), ukuran mengikuti isi
    class HudText : public CCNode {
    public:
        static HudText* create(float pt, float maxW = 0.f, Align align = Align::Center);
        void setText(std::string const& text);
        void setString(char const* s) { this->setText(s ? s : ""); }
    protected:
        bool initHud(float pt, float maxW, Align align);
        Label* m_label = nullptr;
        CCDrawNode* m_bg = nullptr;
    };

    // ---- slider ----
    class Slider : public CCMenu {
    public:
        static Slider* create(float width, int touchPriority);
        void setValue(float v);                    // 0..1, tidak memanggil onChange
        float value() const { return m_value; }
        void setFill(ccColor4B c);                 // warna bagian terisi (default: warna aksen tema)
        std::function<void(float)> onChange;
        std::function<void()> onRelease;
    protected:
        bool initSlider(float width, int touchPriority);
        void redraw();
        void apply(float localX);
        bool ccTouchBegan(CCTouch* t, CCEvent* e) override;
        void ccTouchMoved(CCTouch* t, CCEvent* e) override;
        void ccTouchEnded(CCTouch* t, CCEvent* e) override;
        void ccTouchCancelled(CCTouch* t, CCEvent* e) override;
        float m_width = 100.f, m_height = 24.f, m_value = 0.f;
        bool m_drag = false, m_customFill = false;
        ccColor4B m_fill = {99, 120, 255, 255};
        CCDrawNode* m_draw = nullptr;
    };

    // ---- notifikasi singkat di atas layar ----
    class Toast : public CCNode {
    public:
        static Toast* create(std::string const& text, float seconds = 2.5f, bool spinner = false);
        void show();
        void hide();
    protected:
        bool initToast(std::string const& text, float seconds, bool spinner);
        void onTimeout(float);
        void finish(float);
        float m_seconds = 2.5f;
        bool m_closing = false;
    };
}
