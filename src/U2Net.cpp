#include "U2Net.hpp"
#include "FilePath.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <thread>

namespace seg {
namespace {

template <class F>
void parallelFor(int n, int threads, F&& fn) {
    threads = std::max(1, std::min(threads, n));
    if (threads == 1) { for (int i = 0; i < n; i++) fn(i); return; }
    std::atomic<int> next{0};
    auto worker = [&] {
        for (;;) {
            int i = next.fetch_add(1);
            if (i >= n) break;
            fn(i);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; t++) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();
}

bool rd(std::istream& f, void* p, size_t n) {
    f.read(reinterpret_cast<char*>(p), (std::streamsize)n);
    return (bool)f;
}

// konvolusi: satu tugas = satu blok 4 kanal keluaran
void conv(float const* in, float* out, int ci, int co, int H, int W, int k, int dil, int pad,
          float const* w, float const* bias, int threads) {
    int groups = (co + 3) / 4;
    parallelFor(groups, threads, [&](int g) {
        int oc0 = g * 4;
        int n = std::min(4, co - oc0);
        const int RB = 8;   // blok baris supaya akumulator tetap di cache
        for (int y0 = 0; y0 < H; y0 += RB) {
            int y1 = std::min(H, y0 + RB);
            for (int j = 0; j < n; j++) {
                float* o = out + (size_t)(oc0 + j) * H * W;
                for (int y = y0; y < y1; y++) std::fill(o + (size_t)y * W, o + (size_t)y * W + W, bias[oc0 + j]);
            }
            for (int c = 0; c < ci; c++) {
                float const* ip = in + (size_t)c * H * W;
                for (int ky = 0; ky < k; ky++) {
                    int dy = ky * dil - pad;
                    for (int kx = 0; kx < k; kx++) {
                        int dx = kx * dil - pad;
                        int xs = std::max(0, -dx), xe = std::min(W, W - dx);
                        if (xe <= xs) continue;
                        float wv[4] = {0, 0, 0, 0};
                        for (int j = 0; j < n; j++)
                            wv[j] = w[(((size_t)(oc0 + j) * ci + c) * k + ky) * k + kx];
                        for (int y = y0; y < y1; y++) {
                            int sy = y + dy;
                            if (sy < 0 || sy >= H) continue;
                            float const* src = ip + (size_t)sy * W + dx;
                            if (n == 4) {
                                float* o0 = out + ((size_t)(oc0 + 0) * H + y) * W;
                                float* o1 = out + ((size_t)(oc0 + 1) * H + y) * W;
                                float* o2 = out + ((size_t)(oc0 + 2) * H + y) * W;
                                float* o3 = out + ((size_t)(oc0 + 3) * H + y) * W;
                                float w0 = wv[0], w1 = wv[1], w2 = wv[2], w3 = wv[3];
                                for (int x = xs; x < xe; x++) {
                                    float s = src[x];
                                    o0[x] += w0 * s; o1[x] += w1 * s; o2[x] += w2 * s; o3[x] += w3 * s;
                                }
                            } else {
                                for (int j = 0; j < n; j++) {
                                    float* oj = out + ((size_t)(oc0 + j) * H + y) * W;
                                    float wj = wv[j];
                                    for (int x = xs; x < xe; x++) oj[x] += wj * src[x];
                                }
                            }
                        }
                    }
                }
            }
        }
    });
}

} // namespace

bool U2Net::load(asp::fs::Path const& file) {
    m_loaded = false;
    auto nativePath = fileutil::toStdPath(file);
    if (!nativePath) return false;
    std::ifstream f(*nativePath, std::ios::binary);
    if (!f) return false;
    char magic[4];
    if (!rd(f, magic, 4) || std::memcmp(magic, "U2NP", 4) != 0) return false;
    uint32_t ver, nT, nO, inId, outId;
    if (!rd(f, &ver, 4) || !rd(f, &nT, 4) || !rd(f, &nO, 4) || !rd(f, &inId, 4) || !rd(f, &outId, 4)) return false;
    if (ver != 1 || nT == 0 || nT > 100000 || nO == 0 || nO > 100000 || inId >= nT || outId >= nT) return false;
    m_inId = (int)inId; m_outId = (int)outId;
    m_dims.assign(nT, {});
    for (auto& d : m_dims) {
        int32_t v[3];
        if (!rd(f, v, 12)) return false;
        d = {v[0], v[1], v[2]};
    }
    m_ops.assign(nO, {});
    for (auto& op : m_ops) {
        uint8_t t;
        if (!rd(f, &t, 1)) return false;
        op.type = (char)t;
        int32_t v[9];
        switch (op.type) {
            case 'C':
                if (!rd(f, v, 36)) return false;
                op.a = v[0]; op.out = v[1]; op.ci = v[2]; op.co = v[3]; op.k = v[4]; op.dil = v[5]; op.pad = v[6];
                op.wOff = (size_t)(uint32_t)v[7]; op.bOff = (size_t)(uint32_t)v[8];
                break;
            case 'R': case 'S': case 'M':
                if (!rd(f, v, 8)) return false;
                op.a = v[0]; op.out = v[1];
                break;
            case 'Z':
                if (!rd(f, v, 16)) return false;
                op.a = v[0]; op.out = v[1]; op.outH = v[2]; op.outW = v[3];
                break;
            case 'A':
                if (!rd(f, v, 12)) return false;
                op.a = v[0]; op.b = v[1]; op.out = v[2];
                break;
            case 'K': {
                int32_t n;
                if (!rd(f, &n, 4) || n <= 0 || n > 64) return false;
                op.ins.resize(n);
                if (!rd(f, op.ins.data(), 4 * (size_t)n)) return false;
                if (!rd(f, &op.out, 4)) return false;
                break;
            }
            default: return false;
        }
        auto ok = [&](int id) { return id >= 0 && id < (int)nT; };
        if (!ok(op.out) || (op.a != -1 && !ok(op.a)) || (op.b != -1 && !ok(op.b))) return false;
        for (int id : op.ins) if (!ok(id)) return false;
    }
    uint32_t nW;
    if (!rd(f, &nW, 4) || nW == 0 || nW > 50000000u) return false;
    m_weights.resize(nW);
    if (!rd(f, m_weights.data(), 4 * (size_t)nW)) return false;
    // validasi indeks bobot
    for (auto const& op : m_ops) if (op.type == 'C') {
        size_t wn = (size_t)op.co * op.ci * op.k * op.k;
        if (op.wOff + wn > nW || op.bOff + (size_t)op.co > nW) return false;
    }
    // pemakaian terakhir tiap tensor, supaya memori bisa dilepas lebih awal
    m_lastUse.assign(nT, -1);
    for (size_t i = 0; i < m_ops.size(); i++) {
        auto const& op = m_ops[i];
        if (op.a >= 0) m_lastUse[op.a] = (int)i;
        if (op.b >= 0) m_lastUse[op.b] = (int)i;
        for (int id : op.ins) m_lastUse[id] = (int)i;
    }
    m_lastUse[m_outId] = (int)m_ops.size() + 1;
    m_loaded = true;
    return true;
}

bool U2Net::run(std::vector<float> const& in, std::vector<float>& out, int threads) const {
    if (!m_loaded) return false;
    auto const& d0 = m_dims[m_inId];
    if (in.size() != (size_t)d0.c * d0.h * d0.w) return false;
    std::vector<std::vector<float>> t(m_dims.size());
    t[m_inId] = in;

    auto alloc = [&](int id) -> std::vector<float>& {
        auto const& d = m_dims[id];
        t[id].assign((size_t)d.c * d.h * d.w, 0.f);
        return t[id];
    };
    auto release = [&](int step, int id) {
        if (id >= 0 && m_lastUse[id] == step) std::vector<float>().swap(t[id]);
    };

    for (size_t i = 0; i < m_ops.size(); i++) {
        auto const& op = m_ops[i];
        int step = (int)i;
        auto const& di = op.a >= 0 ? m_dims[op.a] : Dim{};
        auto const& dout = m_dims[op.out];
        switch (op.type) {
            case 'C': {
                if (t[op.a].size() != (size_t)op.ci * di.h * di.w) return false;
                auto& o = alloc(op.out);
                conv(t[op.a].data(), o.data(), op.ci, op.co, di.h, di.w, op.k, op.dil, op.pad,
                     m_weights.data() + op.wOff, m_weights.data() + op.bOff, threads);
                break;
            }
            case 'R': case 'S': {
                bool sig = op.type == 'S';
                if (m_lastUse[op.a] == step && op.a != m_outId) t[op.out] = std::move(t[op.a]);
                else t[op.out] = t[op.a];
                for (auto& v : t[op.out]) v = sig ? 1.f / (1.f + std::exp(-v)) : (v > 0.f ? v : 0.f);
                release(step, op.a);
                continue;
            }
            case 'M': {
                auto& o = alloc(op.out);
                int H = di.h, W = di.w, oh = dout.h, ow = dout.w;
                for (int c = 0; c < di.c; c++) {
                    float const* ip = t[op.a].data() + (size_t)c * H * W;
                    float* op_ = o.data() + (size_t)c * oh * ow;
                    for (int y = 0; y < oh; y++)
                        for (int x = 0; x < ow; x++) {
                            float m = -1e30f;
                            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) {
                                int sy = y * 2 + dy, sx = x * 2 + dx;
                                if (sy < H && sx < W) m = std::max(m, ip[(size_t)sy * W + sx]);
                            }
                            op_[(size_t)y * ow + x] = m;
                        }
                }
                break;
            }
            case 'Z': {
                auto& o = alloc(op.out);
                int H = di.h, W = di.w, oh = dout.h, ow = dout.w;
                float sy = (float)H / oh, sx = (float)W / ow;
                std::vector<int> x0(ow), x1(ow); std::vector<float> fx(ow);
                for (int x = 0; x < ow; x++) {
                    float s = std::max(0.f, (x + 0.5f) * sx - 0.5f);
                    int a = std::min((int)s, W - 1);
                    x0[x] = a; x1[x] = std::min(a + 1, W - 1); fx[x] = s - a;
                }
                for (int c = 0; c < di.c; c++) {
                    float const* ip = t[op.a].data() + (size_t)c * H * W;
                    float* o_ = o.data() + (size_t)c * oh * ow;
                    for (int y = 0; y < oh; y++) {
                        float s = std::max(0.f, (y + 0.5f) * sy - 0.5f);
                        int ya = std::min((int)s, H - 1), yb = std::min(ya + 1, H - 1);
                        float fy = s - ya;
                        float const* r0 = ip + (size_t)ya * W; float const* r1 = ip + (size_t)yb * W;
                        for (int x = 0; x < ow; x++) {
                            float top = r0[x0[x]] * (1 - fx[x]) + r0[x1[x]] * fx[x];
                            float bot = r1[x0[x]] * (1 - fx[x]) + r1[x1[x]] * fx[x];
                            o_[(size_t)y * ow + x] = top * (1 - fy) + bot * fy;
                        }
                    }
                }
                break;
            }
            case 'A': {
                if (t[op.a].size() != t[op.b].size()) return false;
                if (m_lastUse[op.a] == step && op.a != m_outId) t[op.out] = std::move(t[op.a]);
                else t[op.out] = t[op.a];
                float const* b = t[op.b].data();
                for (size_t j = 0; j < t[op.out].size(); j++) t[op.out][j] += b[j];
                release(step, op.a); release(step, op.b);
                continue;
            }
            case 'K': {
                auto& o = alloc(op.out);
                size_t off = 0;
                for (int id : op.ins) {
                    if (off + t[id].size() > o.size()) return false;
                    std::memcpy(o.data() + off, t[id].data(), t[id].size() * sizeof(float));
                    off += t[id].size();
                }
                if (off != o.size()) return false;
                for (int id : op.ins) release(step, id);
                continue;
            }
        }
        release(step, op.a);
        release(step, op.b);
    }
    auto const& r = t[m_outId];
    if (r.size() != (size_t)kSize * kSize) return false;
    out = r;
    return true;
}

} // namespace seg
