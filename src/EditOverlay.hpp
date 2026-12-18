#pragma once
#include <Geode/Geode.hpp>
#include "Ui.hpp"
#include <map>
using namespace geode::prelude;

// Mode Edit: geser dengan jari/mouse, cubit atau scroll untuk ukuran, dua jari untuk memutar.
class EditOverlay : public CCLayer {
public:
    static EditOverlay* create();
    void updateHint();
protected:
    ui::HudText* m_hint = nullptr;
    ui::HudText* m_status = nullptr;
    std::map<int, CCPoint> m_pos;
    float m_lastDist = 0.f, m_lastAng = 0.f;

    bool init() override;
    bool ccTouchBegan(CCTouch* touch, CCEvent* ev) override;
    void ccTouchMoved(CCTouch* touch, CCEvent* ev) override;
    void ccTouchEnded(CCTouch* touch, CCEvent* ev) override;
    void ccTouchCancelled(CCTouch* touch, CCEvent* ev) override;
    void onDone(CCObject*);
    void onMenu(CCObject*);
    void onBrush(CCObject*);
    void resetPinch();
};
