#pragma once
#include <cstdint>
#include <vector>

// Pemisah subjek (mirip GrabCut): murni C++ standar, tanpa dependensi.
namespace seg {
    // rgba: w*h*4 byte. Hasil: alpha w*h (255 = subjek, 0 = latar).
    // Hasil kosong berarti subjek tidak terdeteksi.
    std::vector<uint8_t> cutSubject(uint8_t const* rgba, int w, int h);
}
