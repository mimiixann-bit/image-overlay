#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

// Pemisah latar: jaringan saraf U2-Netp (rambut/bagian tipis ikut terjaga) + graph-cut warna
// + guided filter, ditambah jalur khusus untuk gambar berlatar polos. Murni C++ standar.
namespace seg {
    // File bobot jaringan (u2netp.bin). Tanpa file ini, dipakai algoritma lama (GrabCut-mirip).
    void setModelPath(std::filesystem::path const& file);
    bool modelReady();

    // rgba: w*h*4 byte. Hasil: alpha w*h (255 = subjek, 0 = latar).
    // Hasil kosong berarti subjek tidak terdeteksi.
    std::vector<uint8_t> cutSubject(uint8_t const* rgba, int w, int h);
}
