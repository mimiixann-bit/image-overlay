#include "TextRaster.hpp"
#include "FilePath.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace ui {

struct Font::Impl {
    std::vector<unsigned char> bytes;
    stbtt_fontinfo info;
};

namespace {
    std::vector<uint32_t> decodeUtf8(std::string const& s) {
        std::vector<uint32_t> out;
        size_t i = 0, n = s.size();
        while (i < n) {
            unsigned char c = (unsigned char)s[i];
            uint32_t cp = 0xFFFD; int len = 1;
            if (c < 0x80) { cp = c; }
            else if ((c >> 5) == 0x6 && i + 1 < n) { cp = ((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F); len = 2; }
            else if ((c >> 4) == 0xE && i + 2 < n) { cp = ((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F); len = 3; }
            else if ((c >> 3) == 0x1E && i + 3 < n) { cp = ((c & 0x07) << 18) | (((unsigned char)s[i + 1] & 0x3F) << 12) | (((unsigned char)s[i + 2] & 0x3F) << 6) | ((unsigned char)s[i + 3] & 0x3F); len = 4; }
            out.push_back(cp);
            i += len;
        }
        return out;
    }

    struct Line {
        std::vector<uint32_t> cps;
        float w = 0.f;
    };

    struct Lut {
        uint8_t t[256];
        Lut() { for (int i = 0; i < 256; i++) t[i] = (uint8_t)std::lround(255.0 * std::pow(i / 255.0, 0.82)); }
    };
    Lut const& lut() { static Lut l; return l; }
}

bool Font::load(asp::fs::Path const& file) {
    auto impl = std::make_shared<Impl>();
    auto nativePath = fileutil::toStdPath(file);
    if (!nativePath) return false;
    std::ifstream f(*nativePath, std::ios::binary);
    if (!f) return false;
    impl->bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (impl->bytes.size() < 1024) return false;
    int off = stbtt_GetFontOffsetForIndex(impl->bytes.data(), 0);
    if (off < 0) return false;
    if (!stbtt_InitFont(&impl->info, impl->bytes.data(), off)) return false;
    m_impl = std::move(impl);
    return true;
}

Bitmap Font::render(std::string const& utf8, float px, float maxWpx, Align align, bool bold) const {
    Bitmap bm;
    if (!m_impl || px < 2.f) return bm;
    auto const& info = m_impl->info;
    float sc = stbtt_ScaleForMappingEmToPixels(&info, px);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    float ascent = asc * sc, lineH = (asc - desc + gap) * sc;
    float boldDx = bold ? std::max(0.6f, px * 0.045f) : 0.f;

    auto advance = [&](uint32_t cp) {
        int a, lsb;
        stbtt_GetCodepointHMetrics(&info, (int)cp, &a, &lsb);
        return a * sc + boldDx;
    };
    auto kern = [&](uint32_t a, uint32_t b) { return stbtt_GetCodepointKernAdvance(&info, (int)a, (int)b) * sc; };

    // pecah per baris, bungkus kata kalau maxWpx diberikan
    std::vector<Line> lines(1);
    auto cps = decodeUtf8(utf8);
    for (size_t i = 0; i < cps.size(); i++) {
        uint32_t cp = cps[i];
        if (cp == '\r') continue;
        if (cp == '\n') { lines.emplace_back(); continue; }
        auto& L = lines.back();
        float adv = advance(cp) + (L.cps.empty() ? 0.f : kern(L.cps.back(), cp));
        if (maxWpx > 0.f && L.w + adv > maxWpx && !L.cps.empty() && cp != ' ') {
            // cari spasi terakhir untuk memutus di batas kata
            int sp = -1;
            for (int k = (int)L.cps.size() - 1; k >= 0; k--) if (L.cps[k] == ' ') { sp = k; break; }
            Line next;
            if (sp > 0) {
                next.cps.assign(L.cps.begin() + sp + 1, L.cps.end());
                L.cps.resize(sp);
            }
            auto width = [&](Line& l) {
                float w = 0; uint32_t prev = 0;
                for (uint32_t c : l.cps) { w += advance(c) + (prev ? kern(prev, c) : 0.f); prev = c; }
                l.w = w;
            };
            width(L);
            width(next);
            lines.push_back(std::move(next));
        }
        auto& L2 = lines.back();
        if (L2.cps.empty() && cp == ' ') continue;   // spasi di awal baris baru dibuang
        L2.w += advance(cp) + (L2.cps.empty() ? 0.f : kern(L2.cps.back(), cp));
        L2.cps.push_back(cp);
    }
    float maxW = 0.f;
    for (auto& l : lines) maxW = std::max(maxW, l.w);
    if (maxWpx > 0.f && align != Align::Left) maxW = std::max(maxW, std::min(maxWpx, maxW));

    const int pad = 2;
    bm.w = (int)std::ceil(maxW) + pad * 2 + 1;
    bm.h = (int)std::ceil(lineH * lines.size()) + pad * 2 + 1;
    if (bm.w > 4096 || bm.h > 4096 || bm.w < 1 || bm.h < 1) { bm = {}; return bm; }
    bm.a.assign((size_t)bm.w * bm.h, 0);

    auto& lt = lut();
    for (size_t li = 0; li < lines.size(); li++) {
        auto& L = lines[li];
        float x = (float)pad;
        if (align == Align::Center) x += (maxW - L.w) * 0.5f;
        else if (align == Align::Right) x += (maxW - L.w);
        float base = pad + ascent + lineH * li;
        uint32_t prev = 0;
        for (uint32_t cp : L.cps) {
            if (prev) x += kern(prev, cp);
            prev = cp;
            int passes = bold ? 2 : 1;
            for (int ps = 0; ps < passes; ps++) {
                float gx = x + ps * boldDx;
                int ix = (int)std::floor(gx);
                float fx = gx - ix;
                int x0, y0, x1, y1;
                stbtt_GetCodepointBitmapBoxSubpixel(&info, (int)cp, sc, sc, fx, 0.f, &x0, &y0, &x1, &y1);
                int gw = x1 - x0, gh = y1 - y0;
                if (gw <= 0 || gh <= 0) continue;
                std::vector<unsigned char> g((size_t)gw * gh);
                stbtt_MakeCodepointBitmapSubpixel(&info, g.data(), gw, gh, gw, sc, sc, fx, 0.f, (int)cp);
                int ox = ix + x0, oy = (int)std::lround(base) + y0;
                for (int yy = 0; yy < gh; yy++) {
                    int dy = oy + yy;
                    if (dy < 0 || dy >= bm.h) continue;
                    for (int xx = 0; xx < gw; xx++) {
                        int dx = ox + xx;
                        if (dx < 0 || dx >= bm.w) continue;
                        uint8_t v = lt.t[g[(size_t)yy * gw + xx]];
                        uint8_t& d = bm.a[(size_t)dy * bm.w + dx];
                        d = std::max(d, v);
                    }
                }
            }
            x += advance(cp);
        }
    }
    return bm;
}

} // namespace ui
