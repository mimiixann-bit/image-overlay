#include "Segment.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <numeric>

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

void fitGmm(Gmm& g, std::vector<Col> const& s) {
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
        cov[0] += 8; cov[4] += 8; cov[8] += 8; // regularisasi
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

std::vector<uint8_t> cutSubject(uint8_t const* rgba, int w, int h) {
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

} // namespace seg
