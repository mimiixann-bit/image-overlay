#pragma once
#include <Geode/Geode.hpp>
#include <functional>
#include <string>
#include "TextRaster.hpp"
using namespace geode::prelude;

// Komponen GUI milik mod ini (tidak memakai tampilan/gaya bawaan Geometry Dash):
// teks dari font TTF sendiri, panel, tombol, switch, slider, dan toast. Semua digambar
// dengan CCDrawNode + tekstur teks, jadi sama persis di Windows dan Android.
namespace ui {
    // ---- warna tema ----
    inline ccColor4B kPanel()     { return {22, 24, 32, 250}; }
    inline ccColor4B kSurface()   { return {40, 44, 58, 255}; }
    inline ccColor4B kSurface2()  { return {58, 63, 82, 255}; }
    inline ccColor4B kAccent()    { return {99, 120, 255, 255}; }
    inline ccColor4B kDanger()    { return {232, 84, 96, 255}; }
    inline ccColor4B kLine()      { return {255, 255, 255, 26}; }
    inline ccColor3B kText()      { return {238, 241, 248}; }
    inline ccColor3B kSubtext()   { return {152, 160, 182}; }

    enum class Style { Primary, Secondary, Danger, Ghost };

    float scaleFactor();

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
        std::string m_text;
        void applyFit();
        float m_pt = 12.f, m_maxW = 0.f, m_fitW = 0.f;
        Align m_align = Align::Left;
        bool m_bold = false;
        CCNode* m_child = nullptr;
        CCRGBAProtocol* m_rgba = nullptr;
    };

    // ---- bentuk ----
    CCDrawNode* roundRect(CCSize size, float radius, ccColor4B fill, float borderWidth = 0.f, ccColor4B border = {0, 0, 0, 0});
    CCNode* panel(CCSize size, float radius = 14.f);                 // bayangan + latar + garis tipis
    CCNode* buttonNode(std::string const& text, float w, float h, Style st, float pt = 12.f);
    CCNode* tabNode(std::string const& text, float w, float h, bool on, float pt = 12.f);
    CCNode* switchNode(bool on);
    CCNode* closeIcon(float size = 24.f);
    CCNode* arrowIcon(bool left, float size = 24.f);
    CCNode* ballIcon(float radius);                                   // ikon bola melayang
    CCMenuItemSpriteExtra* makeItem(CCNode* spr, CCObject* target, SEL_MenuHandler cb, float bounce = 1.08f);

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
        std::function<void(float)> onChange;
    protected:
        bool initSlider(float width, int touchPriority);
        void redraw();
        void apply(float localX);
        bool ccTouchBegan(CCTouch* t, CCEvent* e) override;
        void ccTouchMoved(CCTouch* t, CCEvent* e) override;
        void ccTouchEnded(CCTouch* t, CCEvent* e) override;
        void ccTouchCancelled(CCTouch* t, CCEvent* e) override;
        float m_width = 100.f, m_height = 24.f, m_value = 0.f;
        bool m_drag = false;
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
