#pragma once
#include <Geode/Geode.hpp>
#include <functional>
#include <string>

// Bahasa UI: 0 English (default), 1 Indonesia, 2 Espanol, 3 Portugues, 4 Russkiy
namespace lang {
    int index();
    std::string tr(std::string const& en);

    template <class... A>
    std::string trf(std::string const& en, A&&... a) {
        return fmt::format(fmt::runtime(tr(en)), std::forward<A>(a)...);
    }

    // popup peringatan / konfirmasi dengan tampilan GUI sendiri (font TTF, mendukung semua bahasa)
    void alert(std::string const& title, std::string const& body);
    void confirm(std::string const& title, std::string const& body, std::string const& cancel,
                 std::string const& ok, std::function<void()> onOk);

    std::string currentName();
    void setIndex(int i);
    void cycle();   // ganti ke bahasa berikutnya dan simpan
}
