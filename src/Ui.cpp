#include "Ui.hpp"
#include "FilePath.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>

namespace ui {

// ===================== tema =====================
namespace {
    bool g_themeLoaded = false;

    GLubyte clampByte(float v) { return (GLubyte)std::clamp((int)std::lround(v), 0, 255); }

    ccColor4B mixc(ccColor3B a, ccColor3B b, float t, GLubyte alpha = 255) {
        return {clampByte(a.r + (b.r - a.r) * t), clampByte(a.g + (b.g - a.g) * t), clampByte(a.b + (b.b - a.b) * t), alpha};
    }

    float luminance(ccColor3B c) { return (0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b) / 255.f; }
}

std::string toHex(ccColor3B c) {
    return fmt::format("#{:02X}{:02X}{:02X}", c.r, c.g, c.b);
}

bool parseHex(std::string s, ccColor3B& out) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char ch) { return std::isspace(ch) != 0; }), s.end());
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() == 3) s = std::string{s[0], s[0], s[1], s[1], s[2], s[2]};
    if (s.size() != 6) return false;
    int v[3];
    for (int i = 0; i < 3; i++) {
        int hi, lo;
        auto hex = [](char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; };
        hi = hex(s[i * 2]); lo = hex(s[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        v[i] = hi * 16 + lo;
    }
    out = {(GLubyte)v[0], (GLubyte)v[1], (GLubyte)v[2]};
    return true;
}

Theme& theme() {
    static Theme t;
    if (!g_themeLoaded) {
        g_themeLoaded = true;
        auto m = Mod::get();
        ccColor3B c;
        if (parseHex(m->getSavedValue<std::string>("ui-accent", "#6378FF"), c)) t.accent = c;
        if (parseHex(m->getSavedValue<std::string>("ui-panel", "#161820"), c)) t.panel = c;
        if (parseHex(m->getSavedValue<std::string>("ui-text", "#EEF1F8"), c)) t.text = c;
        t.round = std::clamp((int)m->getSavedValue<int64_t>("ui-round", 60), 1, 100);
        t.panelAlpha = std::clamp((int)m->getSavedValue<int64_t>("ui-panel-alpha", 96), 40, 100);
        t.glow = m->getSavedValue<bool>("ui-glow", true);
        t.glowAmt = std::clamp((int)m->getSavedValue<int64_t>("ui-glow-amt", 50), 0, 100);
        t.anim = m->getSavedValue<bool>("ui-anim", true);
        t.bounce = std::clamp((int)m->getSavedValue<int64_t>("ui-bounce", 60), 0, 100);
        t.sakura = m->getSavedValue<bool>("ui-sakura", false);
    }
    return t;
}

void saveTheme() {
    auto& t = theme();
    auto m = Mod::get();
    m->setSavedValue<std::string>("ui-accent", toHex(t.accent));
    m->setSavedValue<std::string>("ui-panel", toHex(t.panel));
    m->setSavedValue<std::string>("ui-text", toHex(t.text));
    m->setSavedValue<int64_t>("ui-round", t.round);
    m->setSavedValue<int64_t>("ui-panel-alpha", t.panelAlpha);
    m->setSavedValue<bool>("ui-glow", t.glow);
    m->setSavedValue<int64_t>("ui-glow-amt", t.glowAmt);
    m->setSavedValue<bool>("ui-anim", t.anim);
    m->setSavedValue<int64_t>("ui-bounce", t.bounce);
    m->setSavedValue<bool>("ui-sakura", t.sakura);
}

void resetTheme() {
    theme() = Theme();
    saveTheme();
}

ccColor4B kPanel() { auto& t = theme(); return {t.panel.r, t.panel.g, t.panel.b, clampByte(255.f * t.panelAlpha / 100.f)}; }
ccColor4B kSurface() { auto& t = theme(); return mixc(t.panel, luminance(t.panel) > 0.55f ? ccColor3B{0, 0, 0} : ccColor3B{255, 255, 255}, 0.07f); }
ccColor4B kSurface2() { auto& t = theme(); return mixc(t.panel, luminance(t.panel) > 0.55f ? ccColor3B{0, 0, 0} : ccColor3B{255, 255, 255}, 0.17f); }
ccColor4B kAccent() { auto& t = theme(); return {t.accent.r, t.accent.g, t.accent.b, 255}; }
ccColor4B kDanger() { return {232, 84, 96, 255}; }
ccColor4B kLine() { auto& t = theme(); return {t.text.r, t.text.g, t.text.b, 30}; }
ccColor3B kText() { return theme().text; }
ccColor3B kSubtext() { auto& t = theme(); auto c = mixc(t.text, t.panel, 0.42f); return {c.r, c.g, c.b}; }

float rad(float minSide, float cap) {
    float t = std::clamp(theme().round, 1, 100) / 100.f;
    return std::clamp(cap * t, 1.f, std::max(1.f, minSide * 0.5f));
}

// ===================== font & teks =====================
namespace {
    ccColor4F pm(ccColor4B c) {   // CCDrawNode memakai alpha ter-premultiply
        float a = c.a / 255.f;
        return {c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a};
    }

    std::string fontKey() {
        auto custom = Mod::get()->getSaveDir() / "font.ttf";
        if (custom.exists()) return custom.string();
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
            asp::fs::Path p(k);
            if (p.isAbsolute() && p.exists()) {
                font.load(p);
            } else {
                auto dir = Mod::get()->getResourcesDir();
                for (auto const& cand : {dir / k, dir / "fonts" / k}) {
                    if (cand.exists() && font.load(cand)) break;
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

    // ---- bentuk dasar: semuanya poligon (drawDot/drawSegment GD tidak merender bulat dengan benar) ----
    void dedupe(std::vector<CCPoint>& pts) {
        std::vector<CCPoint> out;
        for (auto const& p : pts) {
            if (!out.empty() && std::abs(out.back().x - p.x) < 0.05f && std::abs(out.back().y - p.y) < 0.05f) continue;
            out.push_back(p);
        }
        while (out.size() > 1 && std::abs(out.front().x - out.back().x) < 0.05f && std::abs(out.front().y - out.back().y) < 0.05f) out.pop_back();
        pts.swap(out);
    }

    void roundPoints(std::vector<CCPoint>& pts, float x, float y, float w, float h, float r) {
        r = std::clamp(r, 0.f, std::min(w, h) * 0.5f);
        int steps = r < 2.f ? 1 : r < 6.f ? 4 : 8;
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
        dedupe(pts);
    }

    void drawRound(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor4B fill, float bw = 0.f, ccColor4B border = {0, 0, 0, 0}) {
        std::vector<CCPoint> pts;
        roundPoints(pts, x, y, w, h, r);
        if (pts.size() < 3) return;
        d->drawPolygon(pts.data(), (unsigned)pts.size(), pm(fill), bw, pm(border));
    }

    void drawCircle(CCDrawNode* d, CCPoint c, float r, ccColor4B fill) {
        int n = r < 3.f ? 12 : r < 10.f ? 20 : 32;
        std::vector<CCPoint> pts;
        pts.reserve(n);
        for (int i = 0; i < n; i++) {
            float a = 6.28318531f * i / n;
            pts.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
        }
        d->drawPolygon(pts.data(), (unsigned)n, pm(fill), 0.f, pm({0, 0, 0, 0}));
    }

    void drawLine(CCDrawNode* d, CCPoint a, CCPoint b, float w, ccColor4B col) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.01f) return;
        float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
        CCPoint q[4] = {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
        d->drawPolygon(q, 4, pm(col), 0.f, pm({0, 0, 0, 0}));
        drawCircle(d, a, w * 0.5f, col);
        drawCircle(d, b, w * 0.5f, col);
    }

    void drawGlow(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor3B color, float strength) {
        auto& t = theme();
        if (!t.glow || t.glowAmt <= 0) return;
        float amt = t.glowAmt / 100.f * strength;
        const int layers = 8;
        for (int k = layers; k >= 1; k--) {
            float e = k * (1.1f + 1.7f * amt);
            float fall = 1.f - (k - 1.f) / layers;
            GLubyte a = clampByte(255.f * amt * 0.085f * fall * fall + 2.f);
            drawRound(d, x - e, y - e, w + 2.f * e, h + 2.f * e, r + e, {color.r, color.g, color.b, a});
        }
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

CCNode* glow(CCSize size, float radius, ccColor3B color, float strength) {
    auto d = CCDrawNode::create();
    drawGlow(d, 0.f, 0.f, size.width, size.height, radius, color, strength);
    return d;
}

CCNode* panel(CCSize size, float radius) {
    if (radius < 0.f) radius = rad(std::min(size.width, size.height), 30.f);
    auto root = CCNode::create();
    root->setContentSize(size);
    root->setAnchorPoint({0.f, 0.f});
    // Dual soft elevation shadow
    auto shadow = CCDrawNode::create();
    drawRound(shadow, -6.f, -10.f, size.width + 12.f, size.height + 12.f, radius + 8.f, {0, 0, 0, 58});
    drawRound(shadow, -3.f, -5.f, size.width + 6.f, size.height + 6.f, radius + 4.f, {0, 0, 0, 48});
    root->addChild(shadow);
    auto a = kAccent();
    root->addChild(glow(size, radius, {a.r, a.g, a.b}, 0.72f));
    root->addChild(roundRect(size, radius, kPanel(), 1.1f, {a.r, a.g, a.b, 55}));
    // Subtle inner glass highlight border & top sheen bar
    auto sheen = CCDrawNode::create();
    drawRound(sheen, 1.5f, 1.5f, size.width - 3.f, size.height - 3.f, std::max(1.f, radius - 1.5f),
        {255, 255, 255, 5}, 0.8f, {255, 255, 255, 22});
    float sheenW = std::max(24.f, size.width * 0.42f);
    drawRound(sheen, (size.width - sheenW) * 0.5f, size.height - 3.2f, sheenW, 2.2f, 1.1f, {a.r, a.g, a.b, 145});
    root->addChild(sheen);
    return root;
}

CCNode* buttonNode(std::string const& text, float w, float h, Style st, float pt) {
    auto root = CCNode::create();
    root->setContentSize({w, h});
    root->setAnchorPoint({0.5f, 0.5f});
    ccColor4B fill = kSurface2();
    ccColor3B txt = kText();
    ccColor4B border = kLine();
    float r = rad(h, h * 0.5f);
    switch (st) {
        case Style::Primary:
            fill = kAccent(); border = {255, 255, 255, 40}; txt = {255, 255, 255};
            root->addChild(glow({w, h}, r, {fill.r, fill.g, fill.b}, 0.8f));
            break;
        case Style::Danger:
            fill = kDanger(); border = {255, 255, 255, 40}; txt = {255, 255, 255};
            break;
        case Style::Ghost:
            fill = {kText().r, kText().g, kText().b, 14};
            break;
        default: break;
    }
    root->addChild(roundRect({w, h}, r, fill, 1.f, border));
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
    float r = rad(h, h * 0.5f);
    auto a = kAccent();
    if (on) root->addChild(glow({w, h}, r, {a.r, a.g, a.b}, 0.8f));
    root->addChild(roundRect({w, h}, r, on ? a : ccColor4B{kText().r, kText().g, kText().b, 14}));
    auto l = Label::create(text, pt, on ? ccColor3B{255, 255, 255} : kSubtext(), 0.f, Align::Center, true);
    l->fitWidth(w - 10.f);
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
    float r = rad(h, h * 0.5f);
    auto a = kAccent();
    if (on) inner->addChild(glow({w, h}, r, {a.r, a.g, a.b}, 0.6f));
    inner->addChild(roundRect({w, h}, r, on ? a : mixc(theme().text, theme().panel, 0.72f)));
    auto knob = CCDrawNode::create();
    float x = on ? w - h / 2.f : h / 2.f;
    drawCircle(knob, {x, h / 2.f + 0.5f}, h / 2.f - 2.5f, {0, 0, 0, 50});
    drawCircle(knob, {x, h / 2.f}, h / 2.f - 3.f, {255, 255, 255, 255});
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
    drawCircle(d, {c, c}, size / 2.f, {kText().r, kText().g, kText().b, 26});
    float a = size * 0.26f;
    ccColor4B col = {kText().r, kText().g, kText().b, 255};
    drawLine(d, {c - a, c - a}, {c + a, c + a}, 1.8f, col);
    drawLine(d, {c - a, c + a}, {c + a, c - a}, 1.8f, col);
    root->addChild(d);
    return root;
}

CCNode* arrowIcon(bool left, float size) {
    const float p = 6.f;
    auto root = CCNode::create();
    root->setContentSize({size + p * 2.f, size + p * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto d = CCDrawNode::create();
    float c = size / 2.f + p, a = size * 0.12f, b = size * 0.22f;
    float s = left ? 1.f : -1.f;
    drawCircle(d, {c, c}, size / 2.f, {kText().r, kText().g, kText().b, 26});
    ccColor4B col = {kText().r, kText().g, kText().b, 255};
    drawLine(d, {c - s * a, c}, {c + s * a, c + b}, 1.8f, col);
    drawLine(d, {c - s * a, c}, {c + s * a, c - b}, 1.8f, col);
    root->addChild(d);
    return root;
}

CCNode* ballIcon(float r) {
    auto root = CCNode::create();
    root->setContentSize({r * 2.f, r * 2.f});
    root->setAnchorPoint({0.5f, 0.5f});
    auto d = CCDrawNode::create();
    auto a = kAccent();
    // cahaya lembut (lingkaran berlapis)
    if (theme().glow && theme().glowAmt > 0) {
        float amt = theme().glowAmt / 100.f;
        for (int k = 8; k >= 1; k--) {
            float fall = 1.f - (k - 1.f) / 8.f;
            drawCircle(d, {r, r}, r + k * (1.2f + 1.6f * amt), {a.r, a.g, a.b, clampByte(255.f * amt * 0.085f * fall * fall + 2.f)});
        }
    }
    drawCircle(d, {r, r - 2.f}, r + 0.5f, {0, 0, 0, 90});
    drawCircle(d, {r, r}, r, {a.r, a.g, a.b, 255});
    auto hi = mixc({a.r, a.g, a.b}, {255, 255, 255}, 0.28f);
    drawCircle(d, {r, r + 1.5f}, r - 2.5f, hi);
    drawCircle(d, {r, r}, r - 4.5f, {a.r, a.g, a.b, 255});
    root->addChild(d, 0);

    // Custom circular floating ball image if user selected one
    auto customName = Mod::get()->getSavedValue<std::string>("ball_custom_image", "");
    if (!customName.empty()) {
        auto customPath = Mod::get()->getSaveDir() / customName;
        if (customPath.exists()) {
            if (auto spr = CCSprite::create(customPath.string().c_str())) {
                auto sz = spr->getContentSize();
                if (sz.width > 0.f && sz.height > 0.f) {
                    float innerR = r - 2.6f;
                    auto stencil = CCDrawNode::create();
                    drawCircle(stencil, {0.f, 0.f}, innerR, {255, 255, 255, 255});
                    auto clip = CCClippingNode::create(stencil);
                    if (clip) {
                        clip->setAlphaThreshold(0.05f);
                        clip->setPosition({r, r});
                        float diameter = innerR * 2.f;
                        spr->setScale(std::max(diameter / sz.width, diameter / sz.height));
                        spr->setPosition({0.f, 0.f});
                        clip->addChild(spr);
                        root->addChild(clip, 1);

                        auto ring = CCDrawNode::create();
                        std::vector<CCPoint> pts;
                        for (int i = 0; i < 32; i++) {
                            float ang = 6.28318531f * i / 32;
                            pts.push_back({r + innerR * std::cos(ang), r + innerR * std::sin(ang)});
                        }
                        ring->drawPolygon(pts.data(), (unsigned)pts.size(), {0, 0, 0, 0}, 1.4f, pm({255, 255, 255, 190}));
                        root->addChild(ring, 2);
                        return root;
                    }
                }
            }
        }
    }

    // ikon gambar bawaan: bingkai, gunung, matahari
    auto icon = CCDrawNode::create();
    float w = r * 1.05f, h = r * 0.8f, x = r - w / 2.f, y = r - h / 2.f;
    drawRound(icon, x, y, w, h, 3.5f, {255, 255, 255, 255});
    drawRound(icon, x + 2.f, y + 2.f, w - 4.f, h - 4.f, 2.f, {a.r, a.g, a.b, 255});
    CCPoint m1[3] = {{x + w * 0.12f, y + h * 0.2f}, {x + w * 0.42f, y + h * 0.66f}, {x + w * 0.66f, y + h * 0.2f}};
    icon->drawPolygon(m1, 3, pm({255, 255, 255, 255}), 0.f, pm({0, 0, 0, 0}));
    CCPoint m2[3] = {{x + w * 0.5f, y + h * 0.2f}, {x + w * 0.74f, y + h * 0.5f}, {x + w * 0.9f, y + h * 0.2f}};
    icon->drawPolygon(m2, 3, pm({255, 255, 255, 255}), 0.f, pm({0, 0, 0, 0}));
    drawCircle(icon, {x + w * 0.74f, y + h * 0.76f}, 2.4f, {255, 255, 255, 255});
    root->addChild(icon, 1);
    return root;
}

CCMenuItemSpriteExtra* makeItem(CCNode* spr, CCObject* target, SEL_MenuHandler cb) {
    auto item = CCMenuItemSpriteExtra::create(spr, target, cb);
    if (!item) return item;
    auto& t = theme();
    item->m_animationEnabled = t.anim;
    item->m_scaleMultiplier = 1.04f + 0.20f * (t.bounce / 100.f);
    return item;
}

void popIn(CCNode* node, float from, float target) {
    auto& t = theme();
    if (!node) return;
    if (!t.anim) { node->setScale(target); return; }
    float b = t.bounce / 100.f;
    node->stopAllActions();
    float startScale = from > 0.f ? from : target * (0.78f + 0.12f * (1.f - b));
    node->setScale(startScale);
    CCActionInterval* a = CCScaleTo::create(0.45f, target);
    if (b > 0.02f) a = CCEaseElasticOut::create(a, 0.65f - 0.30f * b);
    else a = CCEaseExponentialOut::create(a);
    node->runAction(a);
}

void smoothIn(CCNode* node) {
    auto& t = theme();
    if (!node) return;
    if (!t.anim) { node->setScale(1.f); return; }
    node->stopAllActions();
    node->setScale(0.97f);
    node->runAction(CCEaseExponentialOut::create(CCScaleTo::create(0.22f, 1.f)));
}

SakuraEffect* SakuraEffect::create(CCSize size) {
    auto ret = new SakuraEffect();
    if (ret->initEffect(size)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool SakuraEffect::initEffect(CCSize size) {
    if (!CCNode::init() || size.width <= 0.f || size.height <= 0.f) return false;
    m_bounds = size;
    this->setContentSize(size);
    this->setAnchorPoint({0.f, 0.f});

    ccColor4B colors[] = {
        {255, 190, 213, 205}, {255, 215, 225, 190},
        {244, 163, 195, 205}, {255, 232, 237, 205}
    };
    for (int i = 0; i < 18; i++) {
        auto shape = CCDrawNode::create();
        CCPoint points[] = {
            {-4.5f, -0.5f}, {-3.5f, 2.1f}, {-1.3f, 4.f}, {1.4f, 4.2f},
            {4.1f, 2.4f}, {4.7f, 0.3f}, {3.1f, -2.4f}, {0.1f, -4.f}, {-2.8f, -3.f}
        };
        shape->drawPolygon(points, 9, pm(colors[i % 4]), 0.5f, pm({255, 255, 255, 55}));
        drawLine(shape, {-2.5f, -1.5f}, {2.7f, 2.2f}, 0.6f, {255, 255, 255, 90});
        this->addChild(shape);

        Petal petal;
        petal.node = shape;
        petal.x = std::fmod(19.f + i * 79.f, size.width);
        petal.y = std::fmod(13.f + i * 47.f, size.height);
        petal.speed = 16.f + (i % 5) * 5.f;
        petal.sway = 5.f + (i % 4) * 3.f;
        petal.phase = i * 1.71f;
        petal.rotation = (i * 43) % 360;
        petal.spin = (i % 2 == 0 ? 1.f : -1.f) * (18.f + (i % 4) * 8.f);
        petal.node->setPosition({petal.x, petal.y});
        petal.node->setRotation(petal.rotation);
        m_petals.push_back(petal);
    }
    this->scheduleUpdate();
    return true;
}

void SakuraEffect::update(float dt) {
    m_time += dt;
    for (auto& petal : m_petals) {
        petal.x += std::sin(m_time * 1.2f + petal.phase) * petal.sway * dt;
        petal.y -= petal.speed * dt;
        petal.rotation += petal.spin * dt;
        if (petal.y < -6.f) {
            petal.y = m_bounds.height + 6.f;
            petal.x = std::fmod(petal.x + m_bounds.width * 0.37f, m_bounds.width);
        }
        if (petal.x < -6.f) petal.x = m_bounds.width + 6.f;
        if (petal.x > m_bounds.width + 6.f) petal.x = -6.f;
        petal.node->setPosition({petal.x, petal.y});
        petal.node->setRotation(petal.rotation);
    }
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
    auto p = kPanel();
    drawRound(m_bg, 0.f, 0.f, size.width, size.height, rad(size.height, size.height * 0.5f), {p.r, p.g, p.b, (GLubyte)std::min(235, (int)p.a)}, 1.f, kLine());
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

void Slider::setFill(ccColor4B c) {
    m_fill = c;
    m_customFill = true;
    this->redraw();
}

void Slider::redraw() {
    m_draw->clear();
    const float pad = 10.f, th = 6.f, cy = m_height / 2.f;
    float x0 = pad, x1 = m_width - pad, kx = x0 + (x1 - x0) * m_value;
    auto fill = m_customFill ? m_fill : kAccent();
    drawRound(m_draw, x0 - 3.f, cy - th / 2.f, (x1 - x0) + 6.f, th, th / 2.f, mixc(theme().text, theme().panel, 0.78f));
    if (kx > x0) drawRound(m_draw, x0 - 3.f, cy - th / 2.f, (kx - x0) + 3.f, th, th / 2.f, fill);
    drawCircle(m_draw, {kx, cy - 0.5f}, 9.f, {0, 0, 0, 70});
    drawCircle(m_draw, {kx, cy}, 8.f, {255, 255, 255, 255});
    drawCircle(m_draw, {kx, cy}, 3.4f, fill);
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

void Slider::ccTouchEnded(CCTouch*, CCEvent*) {
    bool was = m_drag;
    m_drag = false;
    if (was && onRelease) onRelease();
}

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
    this->addChild(panel(size, rad(size.height, size.height * 0.5f)));
    label->setPosition({pad + sp + ls.width / 2.f, size.height / 2.f});
    this->addChild(label);
    if (spinner) {
        auto d = CCDrawNode::create();
        for (int i = 0; i < 8; i++) {
            float a = i * 3.14159265f / 4.f;
            float al = 0.15f + 0.85f * (i / 7.f);
            drawCircle(d, {std::cos(a) * 6.5f, std::sin(a) * 6.5f}, 1.8f, {kText().r, kText().g, kText().b, clampByte(255 * al)});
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
    auto move = CCMoveTo::create(0.4f, {win.width / 2.f, y});
    if (theme().anim && theme().bounce > 0) this->runAction(CCEaseBackOut::create(move));
    else this->runAction(CCEaseOut::create(move, 2.f));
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
