#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

// Penjalan jaringan U2-Netp (deteksi benda utama) dalam C++ murni, tanpa dependensi.
// Bobot dibaca dari u2netp.bin (diekspor dari model ONNX u2netp, lisensi Apache-2.0).
namespace seg {
    class U2Net {
    public:
        static constexpr int kSize = 320;

        bool load(std::filesystem::path const& file);
        bool loaded() const { return m_loaded; }

        // in: 3*kSize*kSize float (CHW, sudah dinormalisasi). out: kSize*kSize peluang 0..1.
        bool run(std::vector<float> const& in, std::vector<float>& out, int threads) const;

    private:
        struct Op {
            char type = 0;          // C R M Z A K S
            int a = -1, b = -1, out = -1;
            int ci = 0, co = 0, k = 0, dil = 1, pad = 0;
            size_t wOff = 0, bOff = 0;
            int outH = 0, outW = 0;
            std::vector<int> ins;   // Concat
        };
        struct Dim { int c = 0, h = 0, w = 0; };

        bool m_loaded = false;
        int m_inId = 0, m_outId = 0;
        std::vector<Dim> m_dims;
        std::vector<Op> m_ops;
        std::vector<float> m_weights;
        std::vector<int> m_lastUse;
    };
}
