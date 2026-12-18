#include "Ui.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace ui {

namespace {
    ccColor4F pm(ccColor4B c) {   // CCDrawNode memakai alpha ter-premultiply
        float a = c.a / 255.f;
        return {c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a};
    }

    std::string fontKey() {
        std::error_code ec;
        auto custom = Mod::get()->getSaveDir() / "font.ttf";
        if (std::filesystem::exists(custom, ec)) return custom.string();
        auto choice = Mod::get()->getSettingValue<std::string>("ui-font");
        return choice.find("Narrow") != std::string::npos ? "LiberationSansNarrow-Regular.ttf" : "Carlito-Regular.ttf";
    }

    Font const* activeFont() {
        static Font font;
        static std::string key;
        static bool tried = false;
        auto k = fontKey();
        if (!tried || k != key) {
            tried = true;
            key = k;
            font = Font();
            std::error_code ec;
            std::filesystem::path p(k);
            if (p.is_absolute() && std::filesystem::exists(p, ec)) {
                font.load(p);
            } else {
                auto dir = Mod::get()->getResourcesDir();
                for (auto const& cand : {dir / k, dir / "fonts" / k}) {
                    if (std::filesystem::exists(cand, ec) && font.load(cand)) break;
                }
            }
        }
        return font.ok() ? &font : nullptr;
    }

    int nextPow2(int v) { int p = 8; while (p < v) p <<= 1; return p; }

    CCSprite* spriteFromBitmap(Bitmap const& bm) {
        if (bm.w <= 0 || bm.h <= 0) return nullptr;
        int pw = nextPow2(bm.w), ph = nextPow2(bm.h);
        std::vector<uint8_t> data((size_t)pw * ph * 4, 0);
        for (int y = 0; y < bm.h; y++)
            for (int x = 0; x < bm.w; x++) {
                size_t o = ((size_t)y * pw + x) * 4;
                data[o] = data[o + 1] = data[o + 2] = 255;
                data[o + 3] = bm.a[(size_t)y * bm.w + x];
            }
        auto tex = new CCTexture2D();
        if (!tex->initWithData(data.data(), kCCTexture2DPixelFormat_RGBA8888, pw, ph, CCSize((float)bm.w, (float)bm.h))) {
            tex->release();
            return nullptr;
        }
        tex->setAntiAliasTexParameters();
        auto spr = CCSprite::createWithTexture(tex);
        tex->release();
        return spr;
    }

    void roundPoints(std::vector<CCPoint>& pts, float x, float y, float w, float h, float r) {
        r = std::clamp(r, 0.f, std::min(w, h) * 0.5f);
        int steps = r < 3.f ? 1 : 7;
        auto arc = [&](float cx, float cy, float a0) {
            for (int i = 0; i <= steps; i++) {
                float a = (a0 + 90.f * i / steps) * 3.14159265f / 180.f;
                pts.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
            }
        };
        arc(x + w - r, y + r, -90.f);       // kanan-bawah
        arc(x + w - r, y + h - r, 0.f);     // kanan-atas
        arc(x + r, y + h - r, 90.f);        // kiri-atas
        arc(x + r, y + r, 180.f);           // kiri-bawah
    }

    void drawRound(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor4B fill, float bw = 0.f, ccColor4B border = {0, 0, 0, 0}) {
        std::vector<CCPoint> pts;
        roundPoints(pts, x, y, w, h, r);
        d->drawPolygon(pts.data(), (unsigned)pts.size(), pm(fill), bw, pm(border));
    }
}

float scaleFactor() {
    return std::clamp(CCDirector::get()->getContentScaleFactor(), 1.f, 4.f);
}

// ===================== Label =====================
Label* Label::create(std::string const& text, float pt, ccColor3B color, float maxW, Align align, bool bold) {
    auto ret = new Label();
    if (ret->initLabel(text, pt, color, maxW, align, bold)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool Label::initLabel(std::string const& text, float pt, ccColor3B color, float maxW, Align align, bool bold) {
    if (!CCNodeRGBA::init()) return false;
    m_text = text; m_pt = pt; m_maxW = maxW; m_align = align; m_bold = bold;
    this->setAnchorPoint({0.5f, 0.5f});
    this->ignoreAnchorPointForPosition(false);
    CCNodeRGBA::setColor(color);
    this->rebuild();
    return true;
}

void Label::rebuild() {
    if (m_child) { m_child->removeFromParent(); m_child = nullptr; m_rgba = nullptr; }
    float sf = scaleFactor();
    CCNode* child = nullptr;
    CCRGBAProtocol* rgba = nullptr;
    if (auto font = activeFont()) {
        auto bm = font->render(m_text, m_pt * sf, m_maxW * sf, m_align, m_bold);
        if (auto spr = spriteFromBitmap(bm)) { child = spr; rgba = spr; }
    }
    if (!child) {
        // cadangan kalau file font tidak ditemukan: font bitmap bawaan supaya teks tetap tampil
        auto l = CCLabelBMFont::create(m_text.c_str(), "chatFont.fnt");
        l->setScale(m_pt / 20.f);
        if (m_maxW > 0.f) l->setWidth(m_maxW / (m_pt / 20.f));
        child = l;
        rgba = l;
    }
    auto size = child->getContentSize();
    float sc = child->getScale();
    this->setContentSize({size.width * sc, size.height * sc});
    child->setAnchorPoint({0.5f, 0.5f});
    child->setPosition({size.width * sc / 2.f, size.height * sc / 2.f});
    rgba->setColor(this->getColor());
    rgba->setOpacity(this->getOpacity());
    this->addChild(child);
    m_child = child;
    m_rgba = rgba;
    if (m_fitW > 0.f) this->applyFit();
}

void Label::setText(std::string const& text) {
    if (text == m_text) return;
    m_text = text;
    this->rebuild();
}

void Label::applyFit() {
    float w = this->getContentSize().width;
    this->setScale(m_fitW > 0.f && w > m_fitW ? m_fitW / w : 1.f);
}

void Label::fitWidth(float maxW) {
    m_fitW = maxW;
    this->applyFit();
}

void Label::setColor(ccColor3B const& c) {
    CCNodeRGBA::setColor(c);
    if (m_rgba) m_rgba->setColor(c);
}

void Label::setOpacity(GLubyte o) {
    CCNodeRGBA::setOpacity(o);
    if (m_rgba) m_rgba->setOpacity(o);
}

// ===================== bentuk =====================
CCDrawNode* roundRect(CCSize size, float radius, ccColor4B fill, float borderWidth, ccColor4B border) {
    auto d = CCDrawNode::create();
    d->setContentSize(size);
    drawRound(d, 0.f, 0.f, size.width, size.height, radius, fill, borderWidth, border);
    return d;
}

CCNode* panel(CCSize size, float radius) {
    auto root = CCNode::create();
    root->setContentSize(size);
    root->setAnchorPoint({0.f, 0.f});
    auto shadow = CCDrawNode::create();
    drawRound(shadow, -4.f, -8.f, size.width + 8.f, size.height + 8.f, radius + 6.f, {0, 0, 0, 70});
    root->addChild(shadow);
    root->addChild(roundRect(size, radius, kPanel(), 1.f, kLine()));
    return root;
}

CCNode* buttonNode(std::string const& text, float w, float h, Style st, float pt) {
    auto root = CCNode::create();
    root->setContentSize({w, h});
    root->setAnchorPoint({0.5f, 0.5f});
    ccColor4B fill = kSurface2();
    ccColor3B txt = kText();
    ccColor4B border = {255, 255, 255, 20};
    switch (st) {
        case Style::Primary: fill = kAccent(); border = {255, 255, 255, 40}; txt = {255, 255, 255}; break;
        case Style::Danger: fill = kDanger(); border = {255, 255, 255, 40}; txt = {255, 255, 255}; break;
        case Style::Ghost: fill = {255, 255, 255, 14}; break;
        default: break;
    }
    root->addChild(roundRect({w, h}, h * 0.32f, fill, 1.f, border));
    auto l = Label::create(text, pt, txt, 0.f, Align::Center, true);
    l->fitWidth(w - 12.f);
    l->setPosition({w / 2.f, h / 2.f});
    root->addChild(l);
    return root;
}

CCNode* tabNode(std::string const& text, float w, float h, bool on, float pt) {
    auto root = CCNode::create();
    root->setContentSize({w, h});
    root->setAnchorPoint({0.5f, 0.5f});
    root->addChild(roundRect({w, h}, h * 0.5f, on ? kAccent() : ccColor4B{255, 255, 255, 14}));
    auto l = Label::create(text, pt, on ? ccColor3B{255, 255, 255} : kSubtext(), 0.f, Align::Center, true);
    l->fitWidth(w - 12.f);
    l->setPosition({w / 2.f, h / 2.f});
    root->addChild(l);
    return root;
}

CCNode* switchNode(bool on) {
    const float w = 40.f, h = 22.f, px = 6.f, py = 7.f;   // px/py = area tekan tambahan
    auto root = CCNode::create();
    root->setContentSize({w + px * 2.f, h + py * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto inner = CCNode::create();
    inner->setPosition({px, py});
    root->addChild(inner);
    inner->addChild(roundRect({w, h}, h / 2.f, on ? kAccent() : ccColor4B{70, 76, 98, 255}));
    auto knob = CCDrawNode::create();
    float x = on ? w - h / 2.f : h / 2.f;
    knob->drawDot({x, h / 2.f}, h / 2.f - 3.f, pm({255, 255, 255, 255}));
    inner->addChild(knob);
    return root;
}

CCNode* closeIcon(float size) {
    const float p = 6.f;
    auto root = CCNode::create();
    root->setContentSize({size + p * 2.f, size + p * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto d = CCDrawNode::create();
    float c = size / 2.f + p;
    d->drawDot({c, c}, size / 2.f, pm({255, 255, 255, 22}));
    float a = size * 0.30f;
    d->drawSegment({c - a, c - a}, {c + a, c + a}, 1.3f, pm({238, 241, 248, 255}));
    d->drawSegment({c - a, c + a}, {c + a, c - a}, 1.3f, pm({238, 241, 248, 255}));
    root->addChild(d);
    return root;
}

CCNode* arrowIcon(bool left, float size) {
    const float p = 6.f;
    auto root = CCNode::create();
    root->setContentSize({size + p * 2.f, size + p * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto d = CCDrawNode::create();
    float c = size / 2.f + p, a = size * 0.14f, b = size * 0.24f;
    float s = left ? 1.f : -1.f;
    d->drawDot({c, c}, size / 2.f, pm({255, 255, 255, 22}));
    d->drawSegment({c - s * a, c}, {c + s * a, c + b}, 1.3f, pm({238, 241, 248, 255}));
    d->drawSegment({c - s * a, c}, {c + s * a, c - b}, 1.3f, pm({238, 241, 248, 255}));
    root->addChild(d);
    return root;
}

CCNode* ballIcon(float r) {
    auto root = CCNode::create();
    root->setContentSize({r * 2.f, r * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto d = CCDrawNode::create();
    d->drawDot({r, r - 2.f}, r + 1.f, pm({0, 0, 0, 80}));
    d->drawDot({r, r}, r, pm(kAccent()));
    d->drawDot({r, r}, r - 1.5f, pm({120, 140, 255, 255}));
    // ikon gambar: bingkai, gunung, matahari
    float w = r * 1.0f, h = r * 0.78f, x = r - w / 2.f, y = r - h / 2.f;
    drawRound(d, x, y, w, h, 3.f, {255, 255, 255, 0}, 1.4f, {255, 255, 255, 255});
    CCPoint mt[3] = {{x + w * 0.14f, y + h * 0.18f}, {x + w * 0.42f, y + h * 0.62f}, {x + w * 0.62f, y + h * 0.18f}};
    d->drawPolygon(mt, 3, pm({255, 255, 255, 255}), 0.f, pm({0, 0, 0, 0}));
    CCPoint mt2[3] = {{x + w * 0.5f, y + h * 0.18f}, {x + w * 0.72f, y + h * 0.48f}, {x + w * 0.88f, y + h * 0.18f}};
    d->drawPolygon(mt2, 3, pm({255, 255, 255, 255}), 0.f, pm({0, 0, 0, 0}));
    d->drawDot({x + w * 0.74f, y + h * 0.76f}, 2.2f, pm({255, 255, 255, 255}));
    root->addChild(d);
    return root;
}

CCMenuItemSpriteExtra* makeItem(CCNode* spr, CCObject* target, SEL_MenuHandler cb, float bounce) {
    auto item = CCMenuItemSpriteExtra::create(spr, target, cb);
    if (item) item->m_scaleMultiplier = bounce;
    return item;
}

// ===================== HudText =====================
HudText* HudText::create(float pt, float maxW, Align align) {
    auto ret = new HudText();
    if (ret->initHud(pt, maxW, align)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool HudText::initHud(float pt, float maxW, Align align) {
    if (!CCNode::init()) return false;
    this->ignoreAnchorPointForPosition(false);
    this->setAnchorPoint({0.5f, 0.5f});
    m_bg = CCDrawNode::create();
    this->addChild(m_bg);
    m_label = Label::create("", pt, kText(), maxW, align, false);
    this->addChild(m_label);
    this->setText("");
    return true;
}

void HudText::setText(std::string const& text) {
    m_label->setText(text);
    this->setVisible(!text.empty());
    auto ls = m_label->getContentSize();
    CCSize size = {ls.width + 22.f, std::max(24.f, ls.height + 12.f)};
    this->setContentSize(size);
    m_bg->clear();
    drawRound(m_bg, 0.f, 0.f, size.width, size.height, std::min(12.f, size.height / 2.f), {14, 16, 24, 215}, 1.f, kLine());
    m_label->setPosition({size.width / 2.f, size.height / 2.f});
}

// ===================== Slider =====================
Slider* Slider::create(float width, int touchPriority) {
    auto ret = new Slider();
    if (ret->initSlider(width, touchPriority)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool Slider::initSlider(float width, int touchPriority) {
    if (!CCMenu::init()) return false;
    this->setTouchPriority(touchPriority);
    m_width = width;
    this->setContentSize({m_width, m_height});
    this->ignoreAnchorPointForPosition(false);
    this->setAnchorPoint({0.5f, 0.5f});
    m_draw = CCDrawNode::create();
    this->CCNode::addChild(m_draw);   // CCMenu::addChild hanya menerima menu item
    this->redraw();
    return true;
}

void Slider::redraw() {
    m_draw->clear();
    const float pad = 10.f, th = 6.f, cy = m_height / 2.f;
    float x0 = pad, x1 = m_width - pad, kx = x0 + (x1 - x0) * m_value;
    drawRound(m_draw, x0 - 3.f, cy - th / 2.f, (x1 - x0) + 6.f, th, th / 2.f, {70, 76, 98, 255});
    if (kx > x0) drawRound(m_draw, x0 - 3.f, cy - th / 2.f, (kx - x0) + 3.f, th, th / 2.f, kAccent());
    m_draw->drawDot({kx, cy}, 9.f, pm({0, 0, 0, 60}));
    m_draw->drawDot({kx, cy}, 8.f, pm({255, 255, 255, 255}));
    m_draw->drawDot({kx, cy}, 3.2f, pm(kAccent()));
}

void Slider::setValue(float v) {
    m_value = std::clamp(v, 0.f, 1.f);
    this->redraw();
}

void Slider::apply(float localX) {
    const float pad = 10.f;
    float t = (localX - pad) / std::max(1.f, m_width - pad * 2.f);
    m_value = std::clamp(t, 0.f, 1.f);
    this->redraw();
    if (onChange) onChange(m_value);
}

bool Slider::ccTouchBegan(CCTouch* t, CCEvent*) {
    for (CCNode* n = this; n; n = n->getParent()) {
        if (!n->isVisible()) return false;
    }
    auto p = this->convertToNodeSpace(t->getLocation());
    if (p.x < -8.f || p.x > m_width + 8.f || p.y < -6.f || p.y > m_height + 6.f) return false;
    m_drag = true;
    this->apply(p.x);
    return true;
}

void Slider::ccTouchMoved(CCTouch* t, CCEvent*) {
    if (!m_drag) return;
    this->apply(this->convertToNodeSpace(t->getLocation()).x);
}

void Slider::ccTouchEnded(CCTouch*, CCEvent*) { m_drag = false; }
void Slider::ccTouchCancelled(CCTouch*, CCEvent*) { m_drag = false; }

// ===================== Toast =====================
Toast* Toast::create(std::string const& text, float seconds, bool spinner) {
    auto ret = new Toast();
    if (ret->initToast(text, seconds, spinner)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool Toast::initToast(std::string const& text, float seconds, bool spinner) {
    if (!CCNode::init()) return false;
    m_seconds = seconds;
    auto label = Label::create(text, 12.f, kText(), 330.f, Align::Center, false);
    auto ls = label->getContentSize();
    float pad = 14.f, sp = spinner ? 22.f : 0.f;
    CCSize size = {ls.width + pad * 2.f + sp, std::max(30.f, ls.height + 14.f)};
    this->setContentSize(size);
    this->ignoreAnchorPointForPosition(false);
    this->setAnchorPoint({0.5f, 0.5f});
    this->addChild(panel(size, size.height * 0.5f));
    label->setPosition({pad + sp + ls.width / 2.f, size.height / 2.f});
    this->addChild(label);
    if (spinner) {
        auto d = CCDrawNode::create();
        for (int i = 0; i < 8; i++) {
            float a = i * 3.14159265f / 4.f;
            float al = 0.15f + 0.85f * (i / 7.f);
            d->drawDot({std::cos(a) * 6.5f, std::sin(a) * 6.5f}, 1.7f, pm({238, 241, 248, (GLubyte)(255 * al)}));
        }
        d->setPosition({pad + 6.f, size.height / 2.f});
        d->runAction(CCRepeatForever::create(CCRotateBy::create(0.9f, -360.f)));
        this->addChild(d);
    }
    return true;
}

void Toast::show() {
    auto win = CCDirector::get()->getWinSize();
    float y = win.height - this->getContentSize().height / 2.f - 12.f;
    this->setPosition({win.width / 2.f, win.height + 40.f});
    this->setZOrder(100700);
    if (!this->getParent()) OverlayManager::get()->addChild(this);
    this->runAction(CCEaseOut::create(CCMoveTo::create(0.25f, {win.width / 2.f, y}), 2.f));
    if (m_seconds > 0.f) this->scheduleOnce(schedule_selector(Toast::onTimeout), m_seconds);
}

void Toast::onTimeout(float) { this->hide(); }

void Toast::hide() {
    if (m_closing) return;
    m_closing = true;
    this->unschedule(schedule_selector(Toast::onTimeout));
    auto win = CCDirector::get()->getWinSize();
    this->stopAllActions();
    this->runAction(CCEaseIn::create(CCMoveTo::create(0.2f, {win.width / 2.f, win.height + 40.f}), 2.f));
    this->scheduleOnce(schedule_selector(Toast::finish), 0.22f);
}

void Toast::finish(float) {
    this->retain();
    this->removeFromParent();
    this->autorelease();
}

} // namespace ui
