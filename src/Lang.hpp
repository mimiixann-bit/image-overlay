#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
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

    // es/pt/ru memakai chatFont (mendukung aksen dan Sirilik); en/id memakai font GD biasa
    // font bitmap sendiri (Latin + aksen + Sirilik); jatuh ke chatFont kalau file font tidak ada
    char const* overlayFont();
    // pengali skala supaya font baru tampil sebesar chatFont (diukur saat jalan, tidak bergantung ukuran file font)
    float overlayK();
    char const* font(char const* latinFont);
    float fs(char const* latinFont, float base);

    // popup/notifikasi yang ikut memakai font lengkap saat bahasa es/pt/ru
    void alert(std::string const& title, std::string const& body);
    void confirm(std::string const& title, std::string const& body, std::string const& cancel,
                 std::string const& ok, std::function<void()> onOk);
    geode::Notification* notice(std::string const& text, geode::NotificationIcon icon, float time = 1.f);

    std::string currentName();
    void setIndex(int i);
    void cycle();   // ganti ke bahasa berikutnya dan simpan
}
