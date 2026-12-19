#pragma once

class GJBaseGameLayer;
class MenuLayer;

namespace custombg {
    bool hasMenuBackground();
    bool hasLevelBackground();
    void pickMenuBackground();
    void pickLevelBackground();
    void clearMenuBackground();
    void clearLevelBackground();
    void applyMenuBackground(MenuLayer* layer);
    void applyLevelBackground(GJBaseGameLayer* layer);
    void refreshCurrentBackgrounds();
}
