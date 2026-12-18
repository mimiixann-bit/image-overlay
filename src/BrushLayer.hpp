#pragma once
#include <Geode/Geode.hpp>
#include "Ui.hpp"
using namespace geode::prelude;

// Kuas: gosok di atas gambar untuk menghapus atau memulihkan bagian background.
class BrushLayer : public CCLayer {
public:
    static BrushLayer* create();
    void adjustSize(float delta);
    void toggleMode();
protected:
    CCDrawNode* m_cursor = nullptr;
    ui::HudText* m_sizeLabel = nullptr;
    CCMenuItemToggler* m_modeBtn[2] = {};
    float m_radius = 26.f;
    float m_previewTimer = 0.f;
    uint8_t m_mode = 1;     // 1 hapus, 2 pulihkan
    bool m_down = false;
    CCPoint m_last;

    bool init() override;
    void update(float dt) override;
    bool ccTouchBegan(CCTouch* touch, CCEvent* ev) override;
    void ccTouchMoved(CCTouch* touch, CCEvent* ev) override;
    void ccTouchEnded(CCTouch* touch, CCEvent* ev) override;
    void ccTouchCancelled(CCTouch* touch, CCEvent* ev) override;
    void drawCursor(CCPoint p, bool show);
    void syncModes();
    void onMode(CCObject*);
    void onSize(CCObject*);
    void onClear(CCObject*);
    void onDone(CCObject*);
};
