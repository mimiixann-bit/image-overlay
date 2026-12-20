#pragma once
#include <cstdint>
#include <asp/fs/Path.hpp>
#include <vector>

// Pemisah latar: jaringan saraf U2-Netp (rambut/bagian tipis ikut terjaga) + graph-cut warna
// + guided filter, ditambah jalur khusus untuk gambar berlatar polos. Murni C++ standar.
namespace seg {
    enum class Quality : int {
        Fast = 0,
        Balanced = 1,
        Precise = 2,
    };

    // File bobot jaringan (u2netp.bin). Tanpa file ini, dipakai algoritma lama (GrabCut-mirip).
    void setModelPath(asp::fs::Path const& file);
    bool modelReady();

    // rgba: w*h*4 byte. Hasil: alpha w*h (255 = subjek, 0 = latar).
    // Hasil kosong berarti subjek tidak terdeteksi.
    std::vector<uint8_t> cutSubject(uint8_t const* rgba, int w, int h, Quality quality);

    // Removes background color spill/halo on semi-transparent boundary pixels (in-place).
    void decontaminateEdges(uint8_t* rgba, int w, int h);
}
