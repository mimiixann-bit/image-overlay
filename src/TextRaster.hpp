#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Penggambar teks dari file TTF (stb_truetype). Tidak bergantung pada Geode/GD,
// jadi hasilnya sama di Windows dan Android dan tidak memakai font bitmap bawaan game.
namespace ui {
    enum class Align { Left, Center, Right };

    struct Bitmap {
        int w = 0, h = 0;
        std::vector<uint8_t> a;   // cakupan 0..255, w*h, baris dari atas ke bawah
    };

    class Font {
    public:
        bool load(std::filesystem::path const& file);
        bool ok() const { return (bool)m_impl; }
        // px = ukuran huruf (em) dalam piksel; maxWpx > 0 = bungkus baris di lebar itu
        Bitmap render(std::string const& utf8, float px, float maxWpx, Align align, bool bold) const;
    private:
        struct Impl;
        std::shared_ptr<Impl> m_impl;
    };
}
