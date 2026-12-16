#pragma once
#include <Geode/Geode.hpp>
#include <string>

// Bahasa UI: 0 English (default), 1 Indonesia, 2 Espanol, 3 Portugues, 4 Russkiy
namespace lang {
    int index();
    std::string tr(std::string const& en);

    template <class... A>
    std::string trf(std::string const& en, A&&... a) {
        return fmt::format(fmt::runtime(tr(en)), std::forward<A>(a)...);
    }

    // es/pt/ru memakai chatFont (mendukung aksen dan Sirilik); en/id memakai font GD biasa
    char const* font(char const* latinFont);
    float fs(char const* latinFont, float base);

    std::string currentName();
    void setIndex(int i);
    void cycle();   // ganti ke bahasa berikutnya dan simpan
}
