#include "Segment.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <numeric>
#include <filesystem>
#include <mutex>
#include <thread>
#include "U2Net.hpp"

namespace seg {
namespace {

constexpr int K = 5;

struct Gmm {
    float pi[K] = {};
    float mean[K][3] = {};
    float inv[K][9] = {};
    float logc[K] = {};

    float cost(float r, float g, float b) const {
        float sum = 0.f;
        for (int k = 0; k < K; k++) {
            if (pi[k] <= 0.f) continue;
            float d0 = r - mean[k][0], d1 = g - mean[k][1], d2 = b - mean[k][2];
            float const* I = inv[k];
            float m = d0 * (I[0] * d0 + I[1] * d1 + I[2] * d2) +
                      d1 * (I[3] * d0 + I[4] * d1 + I[5] * d2) +
                      d2 * (I[6] * d0 + I[7] * d1 + I[8] * d2);
            sum += std::exp(logc[k] - 0.5f * m);
        }
        return -std::log(sum + 1e-20f);
    }
};

using Col = std::array<float, 3>;

void fitGmm(Gmm& g, std::vector<Col> const& s, float reg = 8.f) {
    g = Gmm{};
    int n = (int)s.size();
    int k = std::clamp(n / 20, 1, K);
    if (n < 4) {
        g.pi[0] = 1.f;
        g.mean[0][0] = g.mean[0][1] = g.mean[0][2] = 127.f;
        for (int i = 0; i < 9; i++) g.inv[0][i] = (i % 4 == 0) ? 1.f / 6000.f : 0.f;
        g.logc[0] = -0.5f * std::log(6000.f * 6000.f * 6000.f);
        return;
    }
    // inisialisasi pusat: kuantil berdasarkan kecerahan
    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return s[a][0] + s[a][1] + s[a][2] < s[b][0] + s[b][1] + s[b][2];
    });
    std::vector<Col> centers(k);
    for (int i = 0; i < k; i++) centers[i] = s[order[(size_t)((i + 0.5f) / k * n)]];

    std::vector<int> assign(n, 0);
    for (int it = 0; it < 8; it++) {
        for (int i = 0; i < n; i++) {
            float best = 1e30f; int bk = 0;
            for (int c = 0; c < k; c++) {
                float d0 = s[i][0] - centers[c][0], d1 = s[i][1] - centers[c][1], d2 = s[i][2] - centers[c][2];
                float d = d0 * d0 + d1 * d1 + d2 * d2;
                if (d < best) { best = d; bk = c; }
            }
            assign[i] = bk;
        }
        std::vector<Col> sum(k, Col{0, 0, 0});
        std::vector<int> cnt(k, 0);
        for (int i = 0; i < n; i++) {
            for (int c = 0; c < 3; c++) sum[assign[i]][c] += s[i][c];
            cnt[assign[i]]++;
        }
        for (int c = 0; c < k; c++)
            if (cnt[c] > 0) for (int d = 0; d < 3; d++) centers[c][d] = sum[c][d] / cnt[c];
    }

    for (int c = 0; c < k; c++) {
        double mu[3] = {0, 0, 0}, cov[9] = {0};
        int cnt = 0;
        for (int i = 0; i < n; i++) if (assign[i] == c) {
            cnt++;
            for (int d = 0; d < 3; d++) mu[d] += s[i][d];
        }
        if (cnt < 4) continue;
        for (int d = 0; d < 3; d++) mu[d] /= cnt;
        for (int i = 0; i < n; i++) if (assign[i] == c) {
            double v[3] = {s[i][0] - mu[0], s[i][1] - mu[1], s[i][2] - mu[2]};
            for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) cov[a * 3 + b] += v[a] * v[b];
        }
        for (int i = 0; i < 9; i++) cov[i] /= cnt;
        cov[0] += reg; cov[4] += reg; cov[8] += reg; // regularisasi
        double det = cov[0] * (cov[4] * cov[8] - cov[5] * cov[7]) -
                     cov[1] * (cov[3] * cov[8] - cov[5] * cov[6]) +
                     cov[2] * (cov[3] * cov[7] - cov[4] * cov[6]);
        if (det < 1e-6) continue;
        double iv[9];
        iv[0] = (cov[4] * cov[8] - cov[5] * cov[7]) / det;
        iv[1] = (cov[2] * cov[7] - cov[1] * cov[8]) / det;
        iv[2] = (cov[1] * cov[5] - cov[2] * cov[4]) / det;
        iv[3] = (cov[5] * cov[6] - cov[3] * cov[8]) / det;
        iv[4] = (cov[0] * cov[8] - cov[2] * cov[6]) / det;
        iv[5] = (cov[2] * cov[3] - cov[0] * cov[5]) / det;
        iv[6] = (cov[3] * cov[7] - cov[4] * cov[6]) / det;
        iv[7] = (cov[1] * cov[6] - cov[0] * cov[7]) / det;
        iv[8] = (cov[0] * cov[4] - cov[1] * cov[3]) / det;
        float pi = (float)cnt / n;
        g.pi[c] = pi;
        for (int d = 0; d < 3; d++) g.mean[c][d] = (float)mu[d];
        for (int d = 0; d < 9; d++) g.inv[c][d] = (float)iv[d];
        g.logc[c] = std::log(pi) - 0.5f * (float)std::log(det);
    }
}

// ---- max-flow (Dinic, iteratif) ----
struct Flow {
    std::vector<int> head, nxt, to, cap, level, it;
    int n;
    explicit Flow(int nodes, int edgeHint) : head(nodes, -1), level(nodes), it(nodes), n(nodes) {
        nxt.reserve(edgeHint * 2); to.reserve(edgeHint * 2); cap.reserve(edgeHint * 2);
    }
    void add(int u, int v, int c1, int c2) {
        to.push_back(v); cap.push_back(c1); nxt.push_back(head[u]); head[u] = (int)to.size() - 1;
        to.push_back(u); cap.push_back(c2); nxt.push_back(head[v]); head[v] = (int)to.size() - 1;
    }
    bool bfs(int s, int t) {
        std::fill(level.begin(), level.end(), -1);
        std::vector<int> q; q.reserve(n);
        q.push_back(s); level[s] = 0;
        for (size_t qi = 0; qi < q.size(); qi++) {
            int u = q[qi];
            for (int e = head[u]; e != -1; e = nxt[e])
                if (cap[e] > 0 && level[to[e]] < 0) { level[to[e]] = level[u] + 1; q.push_back(to[e]); }
        }
        return level[t] >= 0;
    }
    void run(int s, int t) {
        std::vector<int> path;
        while (bfs(s, t)) {
            it = head;
            path.clear();
            int u = s;
            while (true) {
                if (u == t) {
                    int f = INT_MAX;
                    for (int e : path) f = std::min(f, cap[e]);
                    size_t cut = path.size();
                    for (size_t i = 0; i < path.size(); i++) {
                        cap[path[i]] -= f; cap[path[i] ^ 1] += f;
                        if (cap[path[i]] == 0 && cut == path.size()) cut = i;
                    }
                    u = to[path[cut] ^ 1];
                    path.resize(cut);
                    continue;
                }
                bool adv = false;
                for (int& e = it[u]; e != -1; e = nxt[e]) {
                    int v = to[e];
                    if (cap[e] > 0 && level[v] == level[u] + 1) { path.push_back(e); u = v; adv = true; break; }
                }
                if (!adv) {
                    if (u == s) break;
                    level[u] = -1;
                    int e = path.back(); path.pop_back();
                    u = to[e ^ 1];
                }
            }
        }
    }
    std::vector<uint8_t> reachable(int s) {
        std::vector<uint8_t> seen(n, 0);
        std::vector<int> q{s}; seen[s] = 1;
        for (size_t qi = 0; qi < q.size(); qi++) {
            int u = q[qi];
            for (int e = head[u]; e != -1; e = nxt[e])
                if (cap[e] > 0 && !seen[to[e]]) { seen[to[e]] = 1; q.push_back(to[e]); }
        }
        return seen;
    }
};

float smoothstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

} // namespace

static std::vector<uint8_t> legacyCut(uint8_t const* rgba, int w, int h) {
    if (w < 8 || h < 8) return {};

    // 1) perkecil
    float sc = std::max(1.f, std::max(w, h) / 192.f);
    int ws = std::max(8, (int)std::lround(w / sc));
    int hs = std::max(8, (int)std::lround(h / sc));
    int N = ws * hs;
    std::vector<Col> img(N);
    std::vector<uint8_t> hardBg(N, 0);
    for (int sy = 0; sy < hs; sy++) {
        int y0 = sy * h / hs, y1 = std::max(y0 + 1, (sy + 1) * h / hs);
        for (int sx = 0; sx < ws; sx++) {
            int x0 = sx * w / ws, x1 = std::max(x0 + 1, (sx + 1) * w / ws);
            double r = 0, g = 0, b = 0; int cnt = 0, total = 0;
            for (int y = y0; y < y1 && y < h; y++)
                for (int x = x0; x < x1 && x < w; x++) {
                    auto p = rgba + ((size_t)y * w + x) * 4;
                    total++;
                    if (p[3] < 10) continue;
                    r += p[0]; g += p[1]; b += p[2]; cnt++;
                }
            int i = sy * ws + sx;
            if (cnt * 2 < total || cnt == 0) { hardBg[i] = 1; img[i] = {0, 0, 0}; }
            else img[i] = {(float)(r / cnt), (float)(g / cnt), (float)(b / cnt)};
        }
    }

    // 2) tepi gambar dianggap latar pasti
    int mx = std::max(1, ws / 50), my = std::max(1, hs / 50);
    std::vector<uint8_t> hard(N, 0);
    for (int y = 0; y < hs; y++)
        for (int x = 0; x < ws; x++) {
            int i = y * ws + x;
            if (hardBg[i] || x < mx || y < my || x >= ws - mx || y >= hs - my) hard[i] = 1;
        }
    std::vector<uint8_t> label(N, 1);
    for (int i = 0; i < N; i++) if (hard[i]) label[i] = 0;

    // 3) bobot antar-piksel
    auto dist2 = [&](int a, int b) {
        float d0 = img[a][0] - img[b][0], d1 = img[a][1] - img[b][1], d2 = img[a][2] - img[b][2];
        return d0 * d0 + d1 * d1 + d2 * d2;
    };
    static const int dx[4] = {1, 0, 1, -1};
    static const int dy[4] = {0, 1, 1, 1};
    double acc = 0; long cntn = 0;
    for (int y = 0; y < hs; y++) for (int x = 0; x < ws; x++)
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= ws || ny >= hs) continue;
            acc += dist2(y * ws + x, ny * ws + nx); cntn++;
        }
    float beta = 1.f / (2.f * std::max(1.f, (float)(acc / std::max(1L, cntn))));
    const float gamma = 70.f;
    const int SCALE = 8;

    Gmm gF, gB;
    for (int iter = 0; iter < 5; iter++) {
        std::vector<Col> sf, sb;
        for (int i = 0; i < N; i++) {
            if (hardBg[i]) continue;
            (label[i] ? sf : sb).push_back(img[i]);
        }
        if (sf.size() < 20 || sb.size() < 20) return {};
        fitGmm(gF, sf);
        fitGmm(gB, sb);

        int S = N, T = N + 1;
        Flow fl(N + 2, N * 5);
        const int INF = 1000000000;
        for (int i = 0; i < N; i++) {
            if (hard[i]) { fl.add(i, T, INF, 0); continue; }
            float dF = gF.cost(img[i][0], img[i][1], img[i][2]);
            float dB = gB.cost(img[i][0], img[i][1], img[i][2]);
            float diff = dB - dF; // > 0: lebih mirip subjek
            // cap(S->i) = biaya jadi latar, cap(i->T) = biaya jadi subjek
            int cs = (int)std::lround(std::max(diff, 0.f) * SCALE);
            int ct = (int)std::lround(std::max(-diff, 0.f) * SCALE);
            if (cs) fl.add(S, i, cs, 0);
            if (ct) fl.add(i, T, ct, 0);
        }
        for (int y = 0; y < hs; y++) for (int x = 0; x < ws; x++)
            for (int d = 0; d < 4; d++) {
                int nx = x + dx[d], ny = y + dy[d];
                if (nx < 0 || ny < 0 || nx >= ws || ny >= hs) continue;
                int a = y * ws + x, b = ny * ws + nx;
                float wgt = gamma * std::exp(-beta * dist2(a, b)) / (d >= 2 ? 1.4142f : 1.f);
                int c = (int)std::lround(wgt * SCALE);
                if (c > 0) fl.add(a, b, c, c);
            }
        fl.run(S, T);
        auto src = fl.reachable(S);
        int changed = 0;
        for (int i = 0; i < N; i++) {
            uint8_t nl = (!hard[i] && src[i]) ? 1 : 0;
            if (nl != label[i]) { label[i] = nl; changed++; }
        }
        if (changed < N / 400) break;
    }

    // 4) bersihkan: komponen terbesar + lubang kecil
    std::vector<int> comp(N, -1);
    std::vector<int> sizes;
    std::vector<int> q;
    auto flood = [&](int start, uint8_t val, int id) {
        q.clear(); q.push_back(start); comp[start] = id; int cnt = 0;
        for (size_t qi = 0; qi < q.size(); qi++) {
            int u = q[qi]; cnt++;
            int x = u % ws, y = u / ws;
            int nb[4] = {x > 0 ? u - 1 : -1, x < ws - 1 ? u + 1 : -1, y > 0 ? u - ws : -1, y < hs - 1 ? u + ws : -1};
            for (int v : nb) if (v >= 0 && comp[v] < 0 && label[v] == val) { comp[v] = id; q.push_back(v); }
        }
        return cnt;
    };
    for (int i = 0; i < N; i++) if (label[i] == 1 && comp[i] < 0) sizes.push_back(flood(i, 1, (int)sizes.size()));
    if (sizes.empty()) return {};
    int biggest = *std::max_element(sizes.begin(), sizes.end());
    for (int i = 0; i < N; i++)
        if (label[i] == 1 && sizes[comp[i]] < biggest / 10) label[i] = 0;
    std::fill(comp.begin(), comp.end(), -1);
    int holeLimit = std::max(4, N / 250);
    for (int i = 0; i < N; i++) if (label[i] == 0 && comp[i] < 0) {
        int id = 1000000 + i;
        // flood latar, cek menyentuh tepi
        q.clear(); q.push_back(i); comp[i] = id; bool border = false;
        for (size_t qi = 0; qi < q.size(); qi++) {
            int u = q[qi]; int x = u % ws, y = u / ws;
            if (x == 0 || y == 0 || x == ws - 1 || y == hs - 1 || hardBg[u]) border = true;
            int nb[4] = {x > 0 ? u - 1 : -1, x < ws - 1 ? u + 1 : -1, y > 0 ? u - ws : -1, y < hs - 1 ? u + ws : -1};
            for (int v : nb) if (v >= 0 && comp[v] < 0 && label[v] == 0) { comp[v] = id; q.push_back(v); }
        }
        if (!border && (int)q.size() < holeLimit) for (int u : q) label[u] = 1;
    }
    long fg = 0; for (int i = 0; i < N; i++) fg += label[i];
    if (fg < N / 30 || fg > N - N / 30) return {};

    // 5) haluskan mask lalu perbesar, perhalus tepi dengan warna asli
    std::vector<float> m(N), tmp(N);
    for (int i = 0; i < N; i++) m[i] = label[i] ? 1.f : 0.f;
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < hs; y++) for (int x = 0; x < ws; x++) {
            float s = 0; int c = 0;
            for (int yy = std::max(0, y - 1); yy <= std::min(hs - 1, y + 1); yy++)
                for (int xx = std::max(0, x - 1); xx <= std::min(ws - 1, x + 1); xx++) { s += m[yy * ws + xx]; c++; }
            tmp[y * ws + x] = s / c;
        }
        m.swap(tmp);
    }
    std::vector<uint8_t> out((size_t)w * h, 0);
    for (int y = 0; y < h; y++) {
        float fy = (y + 0.5f) * hs / h - 0.5f;
        int y0 = std::clamp((int)std::floor(fy), 0, hs - 1), y1 = std::min(hs - 1, y0 + 1);
        float ty = std::clamp(fy - y0, 0.f, 1.f);
        for (int x = 0; x < w; x++) {
            auto p = rgba + ((size_t)y * w + x) * 4;
            if (p[3] < 10) continue;
            float fx = (x + 0.5f) * ws / w - 0.5f;
            int x0 = std::clamp((int)std::floor(fx), 0, ws - 1), x1 = std::min(ws - 1, x0 + 1);
            float tx = std::clamp(fx - x0, 0.f, 1.f);
            float f = (m[y0 * ws + x0] * (1 - tx) + m[y0 * ws + x1] * tx) * (1 - ty) +
                      (m[y1 * ws + x0] * (1 - tx) + m[y1 * ws + x1] * tx) * ty;
            float a;
            if (f <= 0.02f) a = 0.f;
            else if (f >= 0.98f) a = 1.f;
            else {
                float dF = gF.cost(p[0], p[1], p[2]);
                float dB = gB.cost(p[0], p[1], p[2]);
                float score = (dB - dF) * 0.5f + (f - 0.5f) * 8.f;
                float pf = 1.f / (1.f + std::exp(-score));
                a = smoothstep(0.3f, 0.7f, pf);
            }
            out[(size_t)y * w + x] = (uint8_t)std::lround(a * 255.f);
        }
    }
    return out;
}


// =====================================================================
//  Pemisah latar versi AI: U2-Netp + graph-cut + guided filter + jalur latar polos
// =====================================================================
namespace {

std::mutex g_netMutex;
U2Net g_net;
asp::fs::Path g_modelPath;
bool g_modelTried = false;

bool ensureNet() {
    std::lock_guard<std::mutex> lk(g_netMutex);
    if (!g_modelTried) {
        g_modelTried = true;
        if (!g_modelPath.empty()) g_net.load(g_modelPath);
    }
    return g_net.loaded();
}

int threadCount() {
    unsigned n = std::thread::hardware_concurrency();
    return (int)std::clamp<unsigned>(n == 0 ? 2 : n, 1, 4);
}

// Peta peluang "benda utama": peta penuh 320x320, plus (kalau subjek kecil) peta zoom di sekitar subjek.
struct ProbMap {
    std::vector<float> full, zoom, detail;
    float zx0 = 0, zy0 = 0, zx1 = 1, zy1 = 1;   // kotak zoom (0..1 seluruh gambar)
    bool hasZoom = false;
    float dx0 = 0, dy0 = 0, dx1 = 1, dy1 = 1;
    bool hasDetail = false;
};

float bilin(std::vector<float> const& P, float u, float v) {
    const int S = U2Net::kSize;
    float fx = u * S - 0.5f, fy = v * S - 0.5f;
    int x0 = std::clamp((int)std::floor(fx), 0, S - 1), y0 = std::clamp((int)std::floor(fy), 0, S - 1);
    int x1 = std::min(S - 1, x0 + 1), y1 = std::min(S - 1, y0 + 1);
    float tx = std::clamp(fx - x0, 0.f, 1.f), ty = std::clamp(fy - y0, 0.f, 1.f);
    return (P[(size_t)y0 * S + x0] * (1 - tx) + P[(size_t)y0 * S + x1] * tx) * (1 - ty) +
           (P[(size_t)y1 * S + x0] * (1 - tx) + P[(size_t)y1 * S + x1] * tx) * ty;
}

// u,v dalam 0..1 (seluruh gambar)
float sampleP(ProbMap const& pm, float u, float v) {
    float a = bilin(pm.full, u, v);
    if (pm.hasZoom && u >= pm.zx0 && u < pm.zx1 && v >= pm.zy0 && v < pm.zy1) {
        float b = bilin(pm.zoom, (u - pm.zx0) / (pm.zx1 - pm.zx0), (v - pm.zy0) / (pm.zy1 - pm.zy0));
        a = std::max(a, b);
    }
    if (pm.hasDetail && u >= pm.dx0 && u < pm.dx1 && v >= pm.dy0 && v < pm.dy1)
        a = std::max(a, bilin(pm.detail, (u - pm.dx0) / (pm.dx1 - pm.dx0), (v - pm.dy0) / (pm.dy1 - pm.dy0)));
    return a;
}

// Satu kali jalan jaringan pada kotak [x0,x1)x[y0,y1) piksel gambar -> peta 320x320 (0..1).
bool runNet(uint8_t const* rgba, int w, int h, int cx0, int cy0, int cx1, int cy1, std::vector<float>& P) {
    const int S = U2Net::kSize;
    int cw = cx1 - cx0, ch = cy1 - cy0;
    std::vector<float> in((size_t)3 * S * S, 0.f);
    std::vector<uint8_t> have((size_t)S * S, 0);
    double gr = 0, gg = 0, gb = 0; long gc = 0;
    for (int ty = 0; ty < S; ty++) {
        int y0 = cy0 + (int)((long long)ty * ch / S), y1 = std::max(y0 + 1, cy0 + (int)((long long)(ty + 1) * ch / S));
        for (int tx = 0; tx < S; tx++) {
            int x0 = cx0 + (int)((long long)tx * cw / S), x1 = std::max(x0 + 1, cx0 + (int)((long long)(tx + 1) * cw / S));
            double r = 0, g = 0, b = 0; int c = 0;
            for (int y = y0; y < y1 && y < h; y++)
                for (int x = x0; x < x1 && x < w; x++) {
                    auto p = rgba + ((size_t)y * w + x) * 4;
                    if (p[3] < 10) continue;
                    r += p[0]; g += p[1]; b += p[2]; c++;
                }
            size_t i = (size_t)ty * S + tx;
            if (c > 0) {
                in[i] = (float)(r / c); in[S * S + i] = (float)(g / c); in[2 * S * S + i] = (float)(b / c);
                have[i] = 1; gr += r / c; gg += g / c; gb += b / c; gc++;
            }
        }
    }
    if (gc == 0) return false;
    float mr = (float)(gr / gc), mg = (float)(gg / gc), mb = (float)(gb / gc);
    float mx = 1.f;
    for (size_t i = 0; i < (size_t)S * S; i++) {
        if (!have[i]) { in[i] = mr; in[S * S + i] = mg; in[2 * S * S + i] = mb; }
        mx = std::max({mx, in[i], in[S * S + i], in[2 * S * S + i]});
    }
    static const float mean[3] = {0.485f, 0.456f, 0.406f}, sd[3] = {0.229f, 0.224f, 0.225f};
    for (int c = 0; c < 3; c++)
        for (size_t i = 0; i < (size_t)S * S; i++)
            in[(size_t)c * S * S + i] = (in[(size_t)c * S * S + i] / mx - mean[c]) / sd[c];
    std::vector<float> out;
    if (!g_net.run(in, out, threadCount())) return false;
    float lo = 1e30f, hi = -1e30f;
    for (float v : out) { lo = std::min(lo, v); hi = std::max(hi, v); }
    if (!(hi - lo > 1e-6f)) return false;
    P.resize(out.size());
    for (size_t i = 0; i < out.size(); i++) P[i] = (out[i] - lo) / (hi - lo);
    return true;
}

bool computeProb(uint8_t const* rgba, int w, int h, Quality quality, ProbMap& pm) {
    if (!ensureNet()) return false;
    const int S = U2Net::kSize;
    if (!runNet(rgba, w, h, 0, 0, w, h, pm.full)) return false;
    // subjek kecil di dalam gambar: zoom ke sekitarnya supaya bagian tipis (lengan, jari, rambut) terbaca lebih baik
    int minx = S, miny = S, maxx = -1, maxy = -1;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++)
            if (pm.full[(size_t)y * S + x] > 0.12f) {
                minx = std::min(minx, x); maxx = std::max(maxx, x);
                miny = std::min(miny, y); maxy = std::max(maxy, y);
            }
    if (maxx < 0) return true;
    float bx0 = (float)minx / S, bx1 = (float)(maxx + 1) / S, by0 = (float)miny / S, by1 = (float)(maxy + 1) / S;
    float mxg = 0.12f * (bx1 - bx0) + 0.02f, myg = 0.12f * (by1 - by0) + 0.02f;
    bx0 = std::max(0.f, bx0 - mxg); bx1 = std::min(1.f, bx1 + mxg);
    by0 = std::max(0.f, by0 - myg); by1 = std::min(1.f, by1 + myg);
    float area = (bx1 - bx0) * (by1 - by0);
    int cx0 = (int)std::floor(bx0 * w), cx1 = (int)std::ceil(bx1 * w), cy0 = (int)std::floor(by0 * h), cy1 = (int)std::ceil(by1 * h);
    if (area > 0.62f || cx1 - cx0 < 48 || cy1 - cy0 < 48) return true;
    if (runNet(rgba, w, h, cx0, cy0, cx1, cy1, pm.zoom)) {
        pm.hasZoom = true;
        pm.zx0 = (float)cx0 / w; pm.zx1 = (float)cx1 / w; pm.zy0 = (float)cy0 / h; pm.zy1 = (float)cy1 / h;
    }

    if (quality == Quality::Precise && pm.hasZoom) {
        minx = S; miny = S; maxx = -1; maxy = -1;
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++)
                if (pm.zoom[(size_t)y * S + x] > 0.12f) {
                    minx = std::min(minx, x); maxx = std::max(maxx, x);
                    miny = std::min(miny, y); maxy = std::max(maxy, y);
                }
        if (maxx >= 0) {
            float zx = (float)(maxx - minx + 1) / S, zy = (float)(maxy - miny + 1) / S;
            float mx = 0.08f * zx + 0.02f, my = 0.08f * zy + 0.02f;
            float x0 = std::max(0.f, (float)minx / S - mx);
            float x1 = std::min(1.f, (float)(maxx + 1) / S + mx);
            float y0 = std::max(0.f, (float)miny / S - my);
            float y1 = std::min(1.f, (float)(maxy + 1) / S + my);
            float gx0 = pm.zx0 + x0 * (pm.zx1 - pm.zx0);
            float gx1 = pm.zx0 + x1 * (pm.zx1 - pm.zx0);
            float gy0 = pm.zy0 + y0 * (pm.zy1 - pm.zy0);
            float gy1 = pm.zy0 + y1 * (pm.zy1 - pm.zy0);
            int dx0 = std::clamp((int)std::floor(gx0 * w), 0, w);
            int dx1 = std::clamp((int)std::ceil(gx1 * w), 0, w);
            int dy0 = std::clamp((int)std::floor(gy0 * h), 0, h);
            int dy1 = std::clamp((int)std::ceil(gy1 * h), 0, h);
            float detailArea = (float)(dx1 - dx0) * (dy1 - dy0) / ((float)w * h);
            if (detailArea > 0.f && detailArea < 0.62f && dx1 - dx0 >= 48 && dy1 - dy0 >= 48 &&
                runNet(rgba, w, h, dx0, dy0, dx1, dy1, pm.detail)) {
                pm.hasDetail = true;
                pm.dx0 = (float)dx0 / w; pm.dx1 = (float)dx1 / w;
                pm.dy0 = (float)dy0 / h; pm.dy1 = (float)dy1 / h;
            }
        }
    }
    return true;
}

// ---- guided filter berwarna (He et al.) ----
void boxMean(float const* src, int W, int H, int r, float* dst, std::vector<float>& tmp) {
    tmp.resize((size_t)W * H);
    for (int y = 0; y < H; y++) {
        double s = 0; int lo = 0, hi = -1;
        float const* row = src + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            int want = std::min(W - 1, x + r);
            while (hi < want) s += row[++hi];
            while (lo < x - r) s -= row[lo++];
            tmp[(size_t)y * W + x] = (float)(s / (hi - lo + 1));
        }
    }
    std::vector<double> cs(W, 0.0);
    int lo = 0, hi = -1;
    for (int y = 0; y < H; y++) {
        int want = std::min(H - 1, y + r);
        while (hi < want) { hi++; for (int x = 0; x < W; x++) cs[x] += tmp[(size_t)hi * W + x]; }
        while (lo < y - r) { for (int x = 0; x < W; x++) cs[x] -= tmp[(size_t)lo * W + x]; lo++; }
        double inv = 1.0 / (hi - lo + 1);
        for (int x = 0; x < W; x++) dst[(size_t)y * W + x] = (float)(cs[x] * inv);
    }
}

// I: 3 kanal (planar, 0..1), p: 1 kanal. Hasil q ditulis ke p.
void guidedFilterColor(std::vector<float> I[3], std::vector<float>& p, int W, int H, int r, float eps) {
    size_t N = (size_t)W * H;
    std::vector<float> tmp, mI[3], mp(N);
    for (int c = 0; c < 3; c++) { mI[c].resize(N); boxMean(I[c].data(), W, H, r, mI[c].data(), tmp); }
    boxMean(p.data(), W, H, r, mp.data(), tmp);
    std::vector<float> cIp[3], var[6], buf(N);
    for (int c = 0; c < 3; c++) {
        cIp[c].resize(N);
        for (size_t i = 0; i < N; i++) buf[i] = I[c][i] * p[i];
        boxMean(buf.data(), W, H, r, cIp[c].data(), tmp);
        for (size_t i = 0; i < N; i++) cIp[c][i] -= mI[c][i] * mp[i];
    }
    static const int pa[6] = {0, 0, 0, 1, 1, 2}, pb[6] = {0, 1, 2, 1, 2, 2};
    for (int k = 0; k < 6; k++) {
        var[k].resize(N);
        for (size_t i = 0; i < N; i++) buf[i] = I[pa[k]][i] * I[pb[k]][i];
        boxMean(buf.data(), W, H, r, var[k].data(), tmp);
        for (size_t i = 0; i < N; i++) var[k][i] -= mI[pa[k]][i] * mI[pb[k]][i];
    }
    std::vector<float> a[3] = {std::vector<float>(N), std::vector<float>(N), std::vector<float>(N)}, b(N);
    for (size_t i = 0; i < N; i++) {
        float s00 = var[0][i] + eps, s01 = var[1][i], s02 = var[2][i];
        float s11 = var[3][i] + eps, s12 = var[4][i], s22 = var[5][i] + eps;
        float c00 = s11 * s22 - s12 * s12, c01 = s02 * s12 - s01 * s22, c02 = s01 * s12 - s02 * s11;
        float c11 = s00 * s22 - s02 * s02, c12 = s01 * s02 - s00 * s12, c22 = s00 * s11 - s01 * s01;
        float det = s00 * c00 + s01 * c01 + s02 * c02;
        float invd = std::fabs(det) > 1e-20f ? 1.f / det : 0.f;
        float g0 = cIp[0][i], g1 = cIp[1][i], g2 = cIp[2][i];
        float a0 = (c00 * g0 + c01 * g1 + c02 * g2) * invd;
        float a1 = (c01 * g0 + c11 * g1 + c12 * g2) * invd;
        float a2 = (c02 * g0 + c12 * g1 + c22 * g2) * invd;
        a[0][i] = a0; a[1][i] = a1; a[2][i] = a2;
        b[i] = mp[i] - a0 * mI[0][i] - a1 * mI[1][i] - a2 * mI[2][i];
    }
    std::vector<float> ma[3] = {std::vector<float>(N), std::vector<float>(N), std::vector<float>(N)};
    for (int c = 0; c < 3; c++) boxMean(a[c].data(), W, H, r, ma[c].data(), tmp);
    boxMean(b.data(), W, H, r, buf.data(), tmp);
    for (size_t i = 0; i < N; i++)
        p[i] = std::clamp(ma[0][i] * I[0][i] + ma[1][i] * I[1][i] + ma[2][i] * I[2][i] + buf[i], 0.f, 1.f);
}

// Keputusan warna pada piksel yang diragukan jaringan: area yang pasti subjek / pasti latar dipakai
// untuk mempelajari warna keduanya, lalu piksel di antaranya (celah rambut, ikan kecil di tepi, bayangan)
// ditentukan oleh warnanya. P (di-edit di tempat) = peluang subjek 0..1.
void colorRefine(std::vector<float> I[3], std::vector<float>& P, int W, int H, size_t maxSamples) {
    size_t N = (size_t)W * H;
    size_t nf = 0, nb = 0;
    for (size_t i = 0; i < N; i++) { if (P[i] > 0.95f) nf++; else if (P[i] < 0.03f) nb++; }
    if (nf < 80 || nb < 80) return;
    std::vector<Col> sf, sb;
    size_t stepF = std::max<size_t>(1, (nf + maxSamples - 1) / maxSamples);
    size_t stepB = std::max<size_t>(1, (nb + maxSamples - 1) / maxSamples);
    size_t cf = 0, cb = 0;
    for (size_t i = 0; i < N; i++) {
        if (P[i] > 0.95f) { if (cf++ % stepF == 0) sf.push_back({I[0][i] * 255.f, I[1][i] * 255.f, I[2][i] * 255.f}); }
        else if (P[i] < 0.03f) { if (cb++ % stepB == 0) sb.push_back({I[0][i] * 255.f, I[1][i] * 255.f, I[2][i] * 255.f}); }
    }
    Gmm gF, gB;
    fitGmm(gF, sf, 40.f);
    fitGmm(gB, sb, 40.f);
    // seberapa "wajar" warna ini di tiap model: bandingkan dengan sebaran biaya piksel bibitnya sendiri
    auto quant = [](Gmm const& g, std::vector<Col> const& samples, float qlo, float qhi, float& lo, float& hi) {
        std::vector<float> c;
        c.reserve(samples.size());
        for (auto const& p : samples) c.push_back(g.cost(p[0], p[1], p[2]));
        std::sort(c.begin(), c.end());
        lo = c[(size_t)(c.size() * qlo)];
        hi = c[std::min(c.size() - 1, (size_t)(c.size() * qhi))];
    };
    float fLo, fHi, bLo, bHi;
    quant(gF, sf, 0.70f, 0.97f, fLo, fHi);
    quant(gB, sb, 0.70f, 0.97f, bLo, bHi);
    auto explained = [](float cost, float lo, float hi) { return 1.f - smoothstep(lo, std::max(hi, lo + 1.f), cost); };
    for (size_t i = 0; i < N; i++) {
        float p = P[i];
        if (p > 0.95f || p < 0.03f) continue;
        float r = I[0][i] * 255.f, g = I[1][i] * 255.f, b = I[2][i] * 255.f;
        float ef = explained(gF.cost(r, g, b), fLo, fHi);   // 1 = warna lazim untuk subjek
        float eb = explained(gB.cost(r, g, b), bLo, bHi);   // 1 = warna lazim untuk latar
        float pc = std::clamp(p, 0.02f, 0.98f);
        // warna hanya memutuskan kalau SATU model menjelaskan piksel dan yang lain tidak
        float score = std::log(pc / (1.f - pc)) + 3.4f * (ef - eb);
        P[i] = 1.f / (1.f + std::exp(-score));
    }
}

// Dari peta peluang jaringan ke alpha resolusi penuh, tepi menempel ke gambar asli.
std::vector<uint8_t> refineToFullRes(uint8_t const* rgba, int w, int h, ProbMap const& pm, Quality quality) {
    bool precise = quality == Quality::Precise;
    float maxSide = precise ? 2400.f : 1600.f;
    float s = std::min(1.f, maxSide / (float)std::max(w, h));
    int mw = std::max(8, (int)std::lround(w * s)), mh = std::max(8, (int)std::lround(h * s));
    size_t N = (size_t)mw * mh;
    std::vector<float> I[3] = {std::vector<float>(N), std::vector<float>(N), std::vector<float>(N)}, p(N), prior(N);
    for (int y = 0; y < mh; y++) {
        int y0 = (int)((long long)y * h / mh), y1 = std::max(y0 + 1, (int)((long long)(y + 1) * h / mh));
        for (int x = 0; x < mw; x++) {
            int x0 = (int)((long long)x * w / mw), x1 = std::max(x0 + 1, (int)((long long)(x + 1) * w / mw));
            double r = 0, g = 0, b = 0; int c = 0, tot = 0;
            for (int yy = y0; yy < y1 && yy < h; yy++)
                for (int xx = x0; xx < x1 && xx < w; xx++) {
                    auto q = rgba + ((size_t)yy * w + xx) * 4;
                    tot++;
                    if (q[3] < 10) continue;
                    r += q[0]; g += q[1]; b += q[2]; c++;
                }
            size_t i = (size_t)y * mw + x;
            if (c) { I[0][i] = (float)(r / c / 255.0); I[1][i] = (float)(g / c / 255.0); I[2][i] = (float)(b / c / 255.0); }
            bool transparent = c * 2 < tot || c == 0;
            p[i] = transparent ? 0.f : sampleP(pm, (x + 0.5f) / mw, (y + 0.5f) / mh);
        }
    }
    prior = p;
    colorRefine(I, p, mw, mh, precise ? 16000 : 10000);
    int r = std::max(3, std::max(mw, mh) / (precise ? 110 : 90));
    guidedFilterColor(I, p, mw, mh, r, precise ? 4e-5f : 1e-4f);
    guidedFilterColor(I, p, mw, mh, std::max(2, r / 2), 1e-5f);

    // Local Trimap Color Matting on uncertain boundary pixels (recovers fine hair & crisp lineart)
    {
        std::vector<float> pMatted = p;
        const int rad = precise ? 7 : 5;
        for (int y = 0; y < mh; y++) {
            for (int x = 0; x < mw; x++) {
                size_t i = (size_t)y * mw + x;
                if (p[i] <= 0.06f || p[i] >= 0.94f) continue;

                float fr = 0.f, fg = 0.f, fb = 0.f; int fc = 0;
                float br = 0.f, bg = 0.f, bb = 0.f; int bc = 0;
                int y0 = std::max(0, y - rad), y1 = std::min(mh - 1, y + rad);
                int x0 = std::max(0, x - rad), x1 = std::min(mw - 1, x + rad);
                for (int yy = y0; yy <= y1; yy += 2) {
                    for (int xx = x0; xx <= x1; xx += 2) {
                        size_t j = (size_t)yy * mw + xx;
                        if (p[j] >= 0.92f) {
                            fr += I[0][j]; fg += I[1][j]; fb += I[2][j]; fc++;
                        } else if (p[j] <= 0.08f) {
                            br += I[0][j]; bg += I[1][j]; bb += I[2][j]; bc++;
                        }
                    }
                }
                if (fc >= 2 && bc >= 2) {
                    fr /= fc; fg /= fc; fb /= fc;
                    br /= bc; bg /= bc; bb /= bc;
                    float dr = fr - br, dg = fg - bg, db = fb - bb;
                    float denom = dr * dr + dg * dg + db * db;
                    if (denom > 0.008f) {
                        float num = (I[0][i] - br) * dr + (I[1][i] - bg) * dg + (I[2][i] - bb) * db;
                        float alphaMat = std::clamp(num / denom, 0.f, 1.f);
                        pMatted[i] = std::clamp(0.42f * p[i] + 0.58f * alphaMat, 0.f, 1.f);
                    }
                }
            }
        }
        p.swap(pMatted);
    }

    for (auto& v : I) std::vector<float>().swap(v);

    // buang bintik kecil yang tidak yakin (sisa latar yang lolos)
    {
        std::vector<int> comp(N, -1), q;
        size_t minSize = std::max<size_t>(6, N / (precise ? 30000 : 3000));
        for (size_t i = 0; i < N; i++) if (p[i] > 0.5f && comp[i] < 0) {
            q.clear(); q.push_back((int)i); comp[i] = (int)i; double sp = 0;
            for (size_t qi = 0; qi < q.size(); qi++) {
                int u = q[qi]; sp += prior[u];
                int x = u % mw, y = u / mw;
                int nb[4] = {x > 0 ? u - 1 : -1, x < mw - 1 ? u + 1 : -1, y > 0 ? u - mw : -1, y < mh - 1 ? u + mw : -1};
                for (int v : nb) if (v >= 0 && comp[v] < 0 && p[v] > 0.5f) { comp[v] = (int)i; q.push_back(v); }
            }
            if (!precise && q.size() < minSize && sp / q.size() < 0.7) for (int u : q) p[u] = 0.f;
        }
    }
    size_t fg = 0;
    for (size_t i = 0; i < N; i++) fg += p[i] > 0.5f;
    size_t fgMin = precise ? N / 1000 : N / 200;
    if (fg < fgMin || fg > N - N / 200) return {};

    std::vector<uint8_t> out((size_t)w * h, 0);
    for (int y = 0; y < h; y++) {
        float fy = (y + 0.5f) * mh / h - 0.5f;
        int y0 = std::clamp((int)std::floor(fy), 0, mh - 1), y1 = std::min(mh - 1, y0 + 1);
        float ty = std::clamp(fy - y0, 0.f, 1.f);
        for (int x = 0; x < w; x++) {
            auto q = rgba + ((size_t)y * w + x) * 4;
            if (q[3] < 10) continue;
            float fx = (x + 0.5f) * mw / w - 0.5f;
            int x0 = std::clamp((int)std::floor(fx), 0, mw - 1), x1 = std::min(mw - 1, x0 + 1);
            float tx = std::clamp(fx - x0, 0.f, 1.f);
            float f = (p[(size_t)y0 * mw + x0] * (1 - tx) + p[(size_t)y0 * mw + x1] * tx) * (1 - ty) +
                      (p[(size_t)y1 * mw + x0] * (1 - tx) + p[(size_t)y1 * mw + x1] * tx) * ty;
            out[(size_t)y * w + x] = (uint8_t)std::lround(smoothstep(0.28f, 0.72f, f) * 255.f);
        }
    }
    return out;
}

// ---- jalur AI: peta peluang jaringan + keputusan warna + guided filter ----
std::vector<uint8_t> aiCut(uint8_t const* rgba, int w, int h, ProbMap const& pm, Quality quality) {
    const int S = U2Net::kSize;
    long conf = 0;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++)
            if (pm.full[(size_t)y * S + x] > 0.5f) conf++;
    if (conf < (long)S * S / 200) return {};
    return refineToFullRes(rgba, w, h, pm, quality);
}

// ---- jalur latar polos (anime, logo, pixel art, studio): penyiraman warna dari tepi ----
std::vector<uint8_t> flatCut(uint8_t const* rgba, int w, int h, bool analyzeSubject, Quality quality) {
    size_t N = (size_t)w * h;
    int bw = std::max(1, std::min(w, h) / 100);
    auto isBorder = [&](int x, int y) { return x < bw || y < bw || x >= w - bw || y >= h - bw; };
    // warna latar dominan di tepi (histogram 4 bit per kanal)
    std::vector<int> hist(4096, 0);
    long opaque = 0, total = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!isBorder(x, y)) { x = std::max(x, w - bw - 1); if (x < w - bw) continue; }
            auto p = rgba + ((size_t)y * w + x) * 4;
            total++;
            if (p[3] < 10) continue;
            opaque++;
            hist[(p[0] >> 4) * 256 + (p[1] >> 4) * 16 + (p[2] >> 4)]++;
        }
    if (opaque < total / 2 || opaque == 0) return {};
    int best = (int)(std::max_element(hist.begin(), hist.end()) - hist.begin());
    double sr = 0, sg = 0, sbb = 0; long sn = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!isBorder(x, y)) { x = std::max(x, w - bw - 1); if (x < w - bw) continue; }
            auto p = rgba + ((size_t)y * w + x) * 4;
            if (p[3] < 10) continue;
            if ((p[0] >> 4) * 256 + (p[1] >> 4) * 16 + (p[2] >> 4) != best) continue;
            sr += p[0]; sg += p[1]; sbb += p[2]; sn++;
        }
    if (sn == 0) return {};
    float bc[3] = {(float)(sr / sn), (float)(sg / sn), (float)(sbb / sn)};
    auto dist = [&](uint8_t const* p) {
        float d0 = p[0] - bc[0], d1 = p[1] - bc[1], d2 = p[2] - bc[2];
        return std::sqrt(d0 * d0 + d1 * d1 + d2 * d2);
    };
    std::vector<float> bd;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!isBorder(x, y)) { x = std::max(x, w - bw - 1); if (x < w - bw) continue; }
            auto p = rgba + ((size_t)y * w + x) * 4;
            if (p[3] < 10) continue;
            float d = dist(p);
            if (d < 60.f) bd.push_back(d);
        }
    if (bd.empty()) return {};
    std::sort(bd.begin(), bd.end());
    float p95 = bd[(size_t)(bd.size() * 0.95)];
    float T = std::clamp(p95 * 1.4f + 6.f, 14.f, 44.f);
    long nearCount = 0, borderOpaque = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!isBorder(x, y)) { x = std::max(x, w - bw - 1); if (x < w - bw) continue; }
            auto p = rgba + ((size_t)y * w + x) * 4;
            if (p[3] < 10) continue;
            borderOpaque++;
            if (dist(p) <= T) nearCount++;
        }
    if (nearCount < borderOpaque * 0.92) return {};   // bukan latar polos

    auto isBg = [&](size_t i) {
        auto p = rgba + i * 4;
        return p[3] < 10 || dist(p) <= T;
    };
    std::vector<uint8_t> B(N, 0);        // 1 = latar
    std::vector<int> q;
    auto seed = [&](int x, int y) {
        size_t i = (size_t)y * w + x;
        if (!B[i] && isBg(i)) { B[i] = 1; q.push_back((int)i); }
    };
    for (int x = 0; x < w; x++) { seed(x, 0); seed(x, h - 1); }
    for (int y = 0; y < h; y++) { seed(0, y); seed(w - 1, y); }
    for (size_t qi = 0; qi < q.size(); qi++) {
        int u = q[qi]; int x = u % w, y = u / w;
        int nb[4] = {x > 0 ? u - 1 : -1, x < w - 1 ? u + 1 : -1, y > 0 ? u - w : -1, y < h - 1 ? u + w : -1};
        for (int v : nb) if (v >= 0 && !B[v] && isBg((size_t)v)) { B[v] = 1; q.push_back(v); }
    }
    std::vector<int>().swap(q);

    // AI memutuskan: warna latar yang "bocor" masuk badan (baju putih di latar putih) dipertahankan,
    // dan area berwarna latar yang terkurung di antara badan (celah lengan) ikut dibuang
    ProbMap P;
    bool haveP = analyzeSubject && computeProb(rgba, w, h, quality, P);
    auto probAt = [&](int x, int y) { return sampleP(P, (x + 0.5f) / w, (y + 0.5f) / h); };
    if (haveP) {
        // lubang berwarna latar yang tidak terjangkau penyiraman
        std::vector<uint8_t> seen(N, 0);
        std::vector<int> cq;
        for (size_t s0 = 0; s0 < N; s0++) {
            if (B[s0] || seen[s0] || !isBg(s0)) continue;
            cq.clear(); cq.push_back((int)s0); seen[s0] = 1; double sp = 0;
            for (size_t qi = 0; qi < cq.size(); qi++) {
                int u = cq[qi]; int x = u % w, y = u / w;
                if ((qi & 15) == 0) sp += probAt(x, y);
                int nb[4] = {x > 0 ? u - 1 : -1, x < w - 1 ? u + 1 : -1, y > 0 ? u - w : -1, y < h - 1 ? u + w : -1};
                for (int v : nb) if (v >= 0 && !B[v] && !seen[v] && isBg((size_t)v)) { seen[v] = 1; cq.push_back(v); }
            }
            size_t samples = (cq.size() + 15) / 16;
            if (cq.size() >= 4 && sp / samples < 0.88) for (int u : cq) B[u] = 1;
        }
        // kebocoran: piksel latar dengan keyakinan subjek tinggi dikembalikan
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                size_t i = (size_t)y * w + x;
                if (B[i] && rgba[i * 4 + 3] >= 10 && probAt(x, y) > 0.93f) B[i] = 0;
            }
    }

    long removed = 0; for (size_t i = 0; i < N; i++) removed += B[i];
    if (removed < (long)(N * 0.02) || removed > (long)(N * 0.985)) return {};

    std::vector<uint8_t> out(N, 255);
    for (size_t i = 0; i < N; i++) if (B[i] || rgba[i * 4 + 3] < 10) out[i] = 0;
    // tepi halus: piksel dekat latar dinilai dari jaraknya ke warna latar
    std::vector<uint8_t> nearB = B, nb2;
    for (int pass = 0; pass < 2; pass++) {
        nb2 = nearB;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                size_t i = (size_t)y * w + x;
                if (nearB[i]) continue;
                bool hit = false;
                for (int yy = std::max(0, y - 1); yy <= std::min(h - 1, y + 1) && !hit; yy++)
                    for (int xx = std::max(0, x - 1); xx <= std::min(w - 1, x + 1); xx++)
                        if (nearB[(size_t)yy * w + xx]) { hit = true; break; }
                if (hit) nb2[i] = 2;
            }
        nearB.swap(nb2);
    }
    for (size_t i = 0; i < N; i++) {
        if (B[i] || nearB[i] != 2 || rgba[i * 4 + 3] < 10) continue;
        float d = dist(rgba + i * 4);
        float a = smoothstep(T * 0.5f, T * 2.2f, d);
        out[i] = (uint8_t)std::lround(a * 255.f);
    }
    return out;
}

} // namespace

void setModelPath(asp::fs::Path const& file) {
    std::lock_guard<std::mutex> lk(g_netMutex);
    if (g_modelPath == file) return;
    g_modelPath = file;
    g_modelTried = false;
}

bool modelReady() { return ensureNet(); }

std::vector<uint8_t> cutSubject(uint8_t const* rgba, int w, int h, Quality quality) {
    if (w < 8 || h < 8) return {};
    if (quality == Quality::Fast) {
        auto flat = flatCut(rgba, w, h, false, quality);
        return flat.empty() ? legacyCut(rgba, w, h) : flat;
    }
    auto flat = flatCut(rgba, w, h, true, quality);
    if (!flat.empty()) return flat;
    ProbMap P;
    if (computeProb(rgba, w, h, quality, P)) {
        auto r = aiCut(rgba, w, h, P, quality);
        if (!r.empty()) return r;
        return {};
    }
    return legacyCut(rgba, w, h);
}

void decontaminateEdges(uint8_t* rgba, int w, int h) {
    if (!rgba || w < 4 || h < 4) return;
    std::vector<uint8_t> orig(rgba, rgba + (size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = ((size_t)y * w + x) * 4;
            uint8_t a = orig[i + 3];
            if (a < 8 || a >= 246) continue;

            float sr = 0.f, sg = 0.f, sb = 0.f, sw = 0.f;
            int y0 = std::max(0, y - 3), y1 = std::min(h - 1, y + 3);
            int x0 = std::max(0, x - 3), x1 = std::min(w - 1, x + 3);
            for (int yy = y0; yy <= y1; yy++) {
                for (int xx = x0; xx <= x1; xx++) {
                    size_t j = ((size_t)yy * w + xx) * 4;
                    if (orig[j + 3] < 246) continue;
                    float d2 = (float)((xx - x) * (xx - x) + (yy - y) * (yy - y)) + 0.5f;
                    float weight = 1.f / d2;
                    sr += orig[j + 0] * weight;
                    sg += orig[j + 1] * weight;
                    sb += orig[j + 2] * weight;
                    sw += weight;
                }
            }
            if (sw > 0.f) {
                float fr = sr / sw, fg = sg / sw, fb = sb / sw;
                float blend = 1.f - (float)a / 255.f;
                rgba[i + 0] = (uint8_t)std::clamp((int)std::lround(orig[i + 0] * (1.f - blend) + fr * blend), 0, 255);
                rgba[i + 1] = (uint8_t)std::clamp((int)std::lround(orig[i + 1] * (1.f - blend) + fg * blend), 0, 255);
                rgba[i + 2] = (uint8_t)std::clamp((int)std::lround(orig[i + 2] * (1.f - blend) + fb * blend), 0, 255);
            }
        }
    }
}

} // namespace seg
