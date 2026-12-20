#pragma once
#include <string>

class GJBaseGameLayer;
class MenuLayer;

namespace custombg {
    bool hasMenuBackground();
    bool hasLevelBackground();
    int menuBackgroundCount();
    int levelBackgroundCount();
    void pickMenuBackground();
    void pickLevelBackground();
    void addBackgroundFromPath(std::string const& path, bool menu);
    void clearMenuBackground();
    void clearLevelBackground();
    void applyMenuBackground(MenuLayer* layer);
    void applyLevelBackground(GJBaseGameLayer* layer);
    void refreshCurrentBackgrounds();
}
