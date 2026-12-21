#pragma once
#include <Geode/Geode.hpp>
using namespace geode::prelude;

// Bola melayang: bisa digeser ke mana saja, tap untuk buka menu.
class FloatingBall : public CCLayer {
protected:
    CCNode* m_icon = nullptr;
    float m_moved = 0.f;
    bool m_dragging = false;

    bool init() override;
    bool ccTouchBegan(CCTouch* touch, CCEvent* ev) override;
    void ccTouchMoved(CCTouch* touch, CCEvent* ev) override;
    void ccTouchEnded(CCTouch* touch, CCEvent* ev) override;
    void ccTouchCancelled(CCTouch* touch, CCEvent* ev) override;
    void savePos();
public:
    static FloatingBall* create();
    // buat/hapus bola sesuai pengaturan tersimpan
    static void refresh();
    // bangun ulang bola (dipakai saat tema berubah)
    static void restyle();
    static bool wanted();
    static void setWanted(bool on);
    static bool hasCustomImage();
    static void pickCustomImage();
    static void clearCustomImage();
};
