#include "Lang.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <unordered_map>

using namespace geode::prelude;

namespace lang {
static char const* kNames[5] = {"English", "Bahasa Indonesia", "Espa\xC3\xB1" "ol", "Portugu\xC3\xAA" "s", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9"};

int index() {
    auto cur = Mod::get()->getSettingValue<std::string>("language");
    for (int i = 0; i < 5; i++) if (cur == kNames[i]) return i;
    return 0;
}

std::string currentName() { return kNames[index()]; }

void setIndex(int i) {
    int n = std::clamp(i, 0, 4);
    Mod::get()->setSettingValue<std::string>("language", kNames[n]);
}

void cycle() {
    setIndex((index() + 1) % 5);
}

char const* overlayFont() {
    static std::string name = Mod::get()->getID() + "/overlay-font-v2.fnt";
    static int state = 0;   // 0 belum dicek, 1 ada, 2 tidak ada
    if (state == 0) {
        std::string full = CCFileUtils::sharedFileUtils()->fullPathForFilename(name.c_str(), true).c_str();
        state = (full.empty() || full == name) ? 2 : 1;
    }
    return state == 1 ? name.c_str() : "chatFont.fnt";
}

char const* font(char const* latinFont) {
    if (index() >= 2) return overlayFont();
    return latinFont;
}

float fs(char const* latinFont, float base) {
    if (index() >= 2 && std::strcmp(latinFont, "chatFont.fnt") != 0) return base * 2.2f;
    return base;
}

namespace {
    class TextPopup : public Popup {
    protected:
        std::function<void()> m_onOk;

        bool init(std::string const& title, std::string const& body, std::string const& cancel,
                  std::string const& ok, std::function<void()> onOk) {
            if (!Popup::init(320.f, 200.f)) return false;
            m_onOk = std::move(onOk);
            this->setTitle(title.c_str(), overlayFont(), 1.5f, 18.f);

            auto size = m_mainLayer->getContentSize();
            std::string clean = body;
            for (char const* tag : {"<cy>", "</c>"}) {
                size_t pos;
                while ((pos = clean.find(tag)) != std::string::npos) clean.erase(pos, std::strlen(tag));
            }
            float sc = 1.3f;
            auto label = CCLabelBMFont::create(clean.c_str(), overlayFont());
            label->setScale(sc);
            label->setWidth(270.f / sc);
            label->setAlignment(kCCTextAlignmentCenter);
            label->setPosition({size.width / 2.f, size.height / 2.f + 8.f});
            m_mainLayer->addChild(label);

            auto mk = [&](std::string const& text, char const* bg, SEL_MenuHandler cb, float x) {
                auto spr = ButtonSprite::create(text.c_str(), overlayFont(), bg, 1.2f);
                auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
                btn->setPosition({x, 28.f});
                m_buttonMenu->addChild(btn);
            };
            if (cancel.empty()) {
                mk(ok, "GJ_button_01.png", menu_selector(TextPopup::onOkBtn), size.width / 2.f);
            } else {
                mk(cancel, "GJ_button_04.png", menu_selector(TextPopup::onCancelBtn), size.width / 2.f - 70.f);
                mk(ok, "GJ_button_01.png", menu_selector(TextPopup::onOkBtn), size.width / 2.f + 70.f);
            }
            return true;
        }

        void onOkBtn(CCObject*) {
            auto f = std::move(m_onOk);
            this->onClose(nullptr);
            if (f) f();
        }
        void onCancelBtn(CCObject*) { this->onClose(nullptr); }

    public:
        static TextPopup* create(std::string const& title, std::string const& body, std::string const& cancel,
                                 std::string const& ok, std::function<void()> onOk) {
            auto ret = new TextPopup();
            if (ret->init(title, body, cancel, ok, std::move(onOk))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

    CCLabelBMFont* findLabel(CCNode* n) {
        if (!n) return nullptr;
        if (auto l = typeinfo_cast<CCLabelBMFont*>(n)) return l;
        if (auto ch = n->getChildren()) {
            for (auto c : CCArrayExt<CCNode*>(ch)) {
                if (auto r = findLabel(c)) return r;
            }
        }
        return nullptr;
    }
}

void alert(std::string const& title, std::string const& body) {
    if (index() < 2) {
        FLAlertLayer::create(title.c_str(), body.c_str(), "OK")->show();
        return;
    }
    if (auto p = TextPopup::create(title, body, "", "OK", nullptr)) p->show();
}

void confirm(std::string const& title, std::string const& body, std::string const& cancel,
             std::string const& ok, std::function<void()> onOk) {
    if (index() < 2) {
        createQuickPopup(title.c_str(), body, cancel.c_str(), ok.c_str(),
            [onOk](FLAlertLayer*, bool yes) { if (yes && onOk) onOk(); });
        return;
    }
    if (auto p = TextPopup::create(title, body, cancel, ok, std::move(onOk))) p->show();
}

Notification* notice(std::string const& text, NotificationIcon icon, float time) {
    auto n = Notification::create(text, icon, time);
    if (n && index() >= 2) {
        // label notifikasi bawaan memakai bigFont (tanpa Sirilik/aksen): ganti font-nya
        if (auto l = findLabel(n)) {
            l->setFntFile(overlayFont());
            l->setScale(1.32f);
            n->setString(text);
        }
    }
    return n;
}

// urutan: en, id, es, pt, ru
using Row = std::array<char const*, 5>;
static std::unordered_map<std::string, Row> const& table() {
    static std::unordered_map<std::string, Row> t = {
        {"Image", {"Image", "Gambar", "Imagen", "Imagem", "ÐšÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐ°"}},
        {"Display", {"Display", "Tampilan", "Pantalla", "ExibiÃ§Ã£o", "ÐŸÐ¾ÐºÐ°Ð·"}},
        {"Hide in level", {"Hide in level", "Sembunyikan di level", "Ocultar en nivel", "Ocultar no nÃ­vel", "Ð¡ÐºÑ€Ñ‹Ñ‚ÑŒ Ð² ÑƒÑ€Ð¾Ð²Ð½Ðµ"}},
        {"Hide in creator", {"Hide in creator", "Sembunyikan di creator", "Ocultar en el editor", "Ocultar no editor", "Ð¡ÐºÑ€Ñ‹Ñ‚ÑŒ Ð² Ñ€ÐµÐ´Ð°ÐºÑ‚Ð¾Ñ€Ðµ"}},
        {"Adjust", {"Adjust", "Atur", "Ajustes", "Ajustes", "ÐÐ°ÑÑ‚Ñ€Ð¾Ð¹ÐºÐ°"}},
        {"Info", {"Info", "Info", "Info", "Info", "Ð˜Ð½Ñ„Ð¾"}},
        {"Layer {}/{}", {"Layer {}/{}", "Layer {}/{}", "Capa {}/{}", "Camada {}/{}", "Ð¡Ð»Ð¾Ð¹ {}/{}"}},
        {"New", {"New", "Baru", "Nueva", "Nova", "ÐÐ¾Ð²Ñ‹Ð¹"}},
        {"Delete", {"Delete", "Hapus", "Borrar", "Excluir", "Ð£Ð´Ð°Ð»Ð¸Ñ‚ÑŒ"}},
        {"No image", {"No image", "Belum ada gambar", "Sin imagen", "Sem imagem", "ÐÐµÑ‚ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐ¸"}},
        {"File: {}", {"File: {}", "File: {}", "Archivo: {}", "Arquivo: {}", "Ð¤Ð°Ð¹Ð»: {}"}},
        {"Pick Image", {"Pick Image", "Pilih Gambar", "Elegir imagen", "Escolher imagem", "Ð’Ñ‹Ð±Ñ€Ð°Ñ‚ÑŒ"}},
        {"Enable", {"Enable", "Aktifkan", "Activar", "Ativar", "Ð’ÐºÐ»ÑŽÑ‡Ð¸Ñ‚ÑŒ"}},
        {"Remove BG", {"Remove BG", "Hapus BG", "Quitar fondo", "Remover fundo", "Ð£Ð±Ñ€Ð°Ñ‚ÑŒ Ñ„Ð¾Ð½"}},
        {"BG transp.", {"BG transp.", "Transparan BG", "Transp. fondo", "Transp. fundo", "ÐŸÑ€Ð¾Ð·Ñ€. Ñ„Ð¾Ð½Ð°"}},
        {"Ratio", {"Ratio", "Rasio", "RelaciÃ³n", "ProporÃ§Ã£o", "Ð¤Ð¾Ñ€Ð¼Ð°Ñ‚"}},
        {"Crop", {"Crop", "Crop", "Recortar", "Cortar", "ÐžÐ±Ñ€ÐµÐ·ÐºÐ°"}},
        {"Brush", {"Brush", "Kuas", "Pincel", "Pincel", "ÐšÐ¸ÑÑ‚ÑŒ"}},
        {"Ratio: {}  |  Crop: {}", {"Ratio: {}  |  Crop: {}", "Rasio: {}  |  Crop: {}", "RelaciÃ³n: {}  |  Recorte: {}", "ProporÃ§Ã£o: {}  |  Corte: {}", "Ð¤Ð¾Ñ€Ð¼Ð°Ñ‚: {}  |  ÐžÐ±Ñ€ÐµÐ·ÐºÐ°: {}"}},
        {"Original", {"Original", "Asli", "Original", "Original", "Ð˜ÑÑ…Ð¾Ð´Ð½Ñ‹Ð¹"}},
        {"Swap (stretch)", {"Swap (stretch)", "Tukar (regang)", "Invertir (estirar)", "Inverter (esticar)", "ÐŸÐ¾Ð¼ÐµÐ½ÑÑ‚ÑŒ (Ñ€Ð°ÑÑ‚ÑÐ½ÑƒÑ‚ÑŒ)"}},
        {"Swap (center crop)", {"Swap (center crop)", "Tukar (potong tengah)", "Invertir (recorte central)", "Inverter (corte central)", "ÐŸÐ¾Ð¼ÐµÐ½ÑÑ‚ÑŒ (Ð¾Ð±Ñ€ÐµÐ·Ð°Ñ‚ÑŒ)"}},
        {"on", {"on", "aktif", "activo", "ativo", "ÐµÑÑ‚ÑŒ"}},
        {"none", {"none", "tidak ada", "ninguno", "nenhum", "Ð½ÐµÑ‚"}},
        {"Size", {"Size", "Ukuran", "TamaÃ±o", "Tamanho", "Ð Ð°Ð·Ð¼ÐµÑ€"}},
        {"Tilt", {"Tilt", "Miring", "Giro", "Giro", "ÐÐ°ÐºÐ»Ð¾Ð½"}},
        {"Pos X", {"Pos X", "Posisi X", "Pos X", "Pos X", "ÐŸÐ¾Ð·. X"}},
        {"Pos Y", {"Pos Y", "Posisi Y", "Pos Y", "Pos Y", "ÐŸÐ¾Ð·. Y"}},
        {"Opacity", {"Opacity", "Transparan", "Opacidad", "Opacidade", "ÐÐµÐ¿Ñ€Ð¾Ð·Ñ€."}},
        {"Flip H", {"Flip H", "Flip H", "Voltear H", "Virar H", "ÐžÑ‚Ñ€Ð°Ð·. Ð“"}},
        {"Flip V", {"Flip V", "Flip V", "Voltear V", "Virar V", "ÐžÑ‚Ñ€Ð°Ð·. Ð’"}},
        {"Edit Mode", {"Edit Mode", "Mode Edit", "Modo ediciÃ³n", "Modo ediÃ§Ã£o", "Ð ÐµÐ´Ð°ÐºÑ‚Ð¾Ñ€"}},
        {"Reset", {"Reset", "Reset", "Restablecer", "Redefinir", "Ð¡Ð±Ñ€Ð¾Ñ"}},
        {"All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default.",
         {"All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default.",
          "Semua pintasan bisa diganti di pengaturan mod.\nBuka menu: tombol K (PC) atau bola melayang (HP).\nMode Edit: F8, lalu geser dengan jari atau mouse,\ncubit atau scroll mouse untuk ukuran.\nTombol [ ] mengubah ukuran secara default.",
          "Todos los atajos se pueden cambiar en los ajustes del mod.\nAbrir menÃº: tecla K (PC) o la bola flotante (mÃ³vil).\nModo ediciÃ³n: F8, arrastra con el dedo o el ratÃ³n,\npellizca o usa la rueda para cambiar el tamaÃ±o.\nLos corchetes [ ] cambian el tamaÃ±o por defecto.",
          "Todos os atalhos podem ser alterados nas configuraÃ§Ãµes do mod.\nAbrir menu: tecla K (PC) ou a bolinha flutuante (celular).\nModo ediÃ§Ã£o: F8, arraste com o dedo ou o mouse,\npinÃ§a ou use a roda para mudar o tamanho.\nOs colchetes [ ] mudam o tamanho por padrÃ£o.",
          "Ð’ÑÐµ Ð³Ð¾Ñ€ÑÑ‡Ð¸Ðµ ÐºÐ»Ð°Ð²Ð¸ÑˆÐ¸ Ð¼ÐµÐ½ÑÑŽÑ‚ÑÑ Ð² Ð½Ð°ÑÑ‚Ñ€Ð¾Ð¹ÐºÐ°Ñ… Ð¼Ð¾Ð´Ð°.\nÐœÐµÐ½ÑŽ: ÐºÐ»Ð°Ð²Ð¸ÑˆÐ° K (ÐŸÐš) Ð¸Ð»Ð¸ Ð¿Ð»Ð°Ð²Ð°ÑŽÑ‰Ð¸Ð¹ ÑˆÐ°Ñ€ (Ñ‚ÐµÐ»ÐµÑ„Ð¾Ð½).\nÐ ÐµÐ´Ð°ÐºÑ‚Ð¾Ñ€: F8, Ð¿ÐµÑ€ÐµÑ‚Ð°ÑÐºÐ¸Ð²Ð°Ð¹Ñ‚Ðµ Ð¿Ð°Ð»ÑŒÑ†ÐµÐ¼ Ð¸Ð»Ð¸ Ð¼Ñ‹ÑˆÑŒÑŽ,\nÑ‰Ð¸Ð¿Ð¾Ðº Ð¸Ð»Ð¸ ÐºÐ¾Ð»ÐµÑÐ¾ Ð¼Ñ‹ÑˆÐ¸ Ð¼ÐµÐ½ÑÑŽÑ‚ Ñ€Ð°Ð·Ð¼ÐµÑ€.\nÐ¡ÐºÐ¾Ð±ÐºÐ¸ [ ] Ð¼ÐµÐ½ÑÑŽÑ‚ Ñ€Ð°Ð·Ð¼ÐµÑ€ Ð¿Ð¾ ÑƒÐ¼Ð¾Ð»Ñ‡Ð°Ð½Ð¸ÑŽ."}},
        {"Floating ball", {"Floating ball", "Bola melayang", "Bola flotante", "Bolinha flutuante", "ÐŸÐ»Ð°Ð²Ð°ÑŽÑ‰Ð¸Ð¹ ÑˆÐ°Ñ€"}},
        {"Language:", {"Language:", "Bahasa:", "Idioma:", "Idioma:", "Ð¯Ð·Ñ‹Ðº:"}},
        {"Language: {}", {"Language: {}", "Bahasa: {}", "Idioma: {}", "Idioma: {}", "Ð¯Ð·Ñ‹Ðº: {}"}},
        {"Layer up", {"Layer up", "Layer naik", "Subir capa", "Subir camada", "Ð¡Ð»Ð¾Ð¹ Ð²Ñ‹ÑˆÐµ"}},
        {"Layer down", {"Layer down", "Layer turun", "Bajar capa", "Descer camada", "Ð¡Ð»Ð¾Ð¹ Ð½Ð¸Ð¶Ðµ"}},
        {"Crop Image", {"Crop Image", "Crop Gambar", "Recortar imagen", "Cortar imagem", "ÐžÐ±Ñ€ÐµÐ·ÐºÐ°"}},
        {"Yellow line = area that is kept", {"Yellow line = area that is kept", "Garis kuning = area yang dipertahankan", "LÃ­nea amarilla = Ã¡rea que se conserva", "Linha amarela = Ã¡rea mantida", "Ð–Ñ‘Ð»Ñ‚Ð°Ñ Ð»Ð¸Ð½Ð¸Ñ = Ð¾ÑÑ‚Ð°Ð²ÑˆÐ°ÑÑÑ Ð¾Ð±Ð»Ð°ÑÑ‚ÑŒ"}},
        {"Left", {"Left", "Kiri", "Izquierda", "Esquerda", "Ð¡Ð»ÐµÐ²Ð°"}},
        {"Right", {"Right", "Kanan", "Derecha", "Direita", "Ð¡Ð¿Ñ€Ð°Ð²Ð°"}},
        {"Top", {"Top", "Atas", "Arriba", "Cima", "Ð¡Ð²ÐµÑ€Ñ…Ñƒ"}},
        {"Bottom", {"Bottom", "Bawah", "Abajo", "Baixo", "Ð¡Ð½Ð¸Ð·Ñƒ"}},
        {"Apply", {"Apply", "Terapkan", "Aplicar", "Aplicar", "ÐŸÑ€Ð¸Ð¼ÐµÐ½Ð¸Ñ‚ÑŒ"}},
        {"Reset Crop", {"Reset Crop", "Reset Crop", "Quitar recorte", "Limpar corte", "Ð¡Ð±Ñ€Ð¾ÑÐ¸Ñ‚ÑŒ"}},
        {"Cancel", {"Cancel", "Batal", "Cancelar", "Cancelar", "ÐžÑ‚Ð¼ÐµÐ½Ð°"}},
        {"Move keys adjust, rotate keys switch side (Shift = fine)", {"Move keys adjust, rotate keys switch side (Shift = fine)", "Tombol geser mengatur, tombol putar ganti sisi (Shift = halus)", "Teclas de mover ajustan, las de girar cambian de lado (Shift = fino)", "Teclas de mover ajustam, as de girar trocam o lado (Shift = fino)", "Ð¡Ñ‚Ñ€ÐµÐ»ÐºÐ¸ Ð¼ÐµÐ½ÑÑŽÑ‚, ÐºÐ»Ð°Ð²Ð¸ÑˆÐ¸ Ð¿Ð¾Ð²Ð¾Ñ€Ð¾Ñ‚Ð° â€” ÑÑ‚Ð¾Ñ€Ð¾Ð½Ð° (Shift = Ñ‚Ð¾Ñ‡Ð½Ð¾)"}},
        {"Selected side: {}", {"Selected side: {}", "Sisi dipilih: {}", "Lado elegido: {}", "Lado escolhido: {}", "Ð¡Ñ‚Ð¾Ñ€Ð¾Ð½Ð°: {}"}},
        {"Crop Warning", {"Crop Warning", "Peringatan Crop", "Aviso de recorte", "Aviso de corte", "ÐŸÑ€ÐµÐ´ÑƒÐ¿Ñ€ÐµÐ¶Ð´ÐµÐ½Ð¸Ðµ"}},
        {"After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?",
         {"After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?",
          "Setelah di-crop, <cy>hanya bagian di dalam garis kuning</c> yang ditampilkan.\nFile asli tidak diubah dan bisa dikembalikan lewat <cy>Reset Crop</c>.\n\nLanjutkan?",
          "Tras recortar, <cy>solo se muestra el Ã¡rea dentro de la lÃ­nea amarilla</c>.\nEl archivo original no cambia y puedes restaurarlo con <cy>Quitar recorte</c>.\n\nÂ¿Continuar?",
          "ApÃ³s cortar, <cy>sÃ³ a Ã¡rea dentro da linha amarela</c> Ã© mostrada.\nO arquivo original nÃ£o muda e vocÃª pode restaurar com <cy>Limpar corte</c>.\n\nContinuar?",
          "ÐŸÐ¾ÑÐ»Ðµ Ð¾Ð±Ñ€ÐµÐ·ÐºÐ¸ <cy>Ð¿Ð¾ÐºÐ°Ð·Ñ‹Ð²Ð°ÐµÑ‚ÑÑ Ñ‚Ð¾Ð»ÑŒÐºÐ¾ Ð¾Ð±Ð»Ð°ÑÑ‚ÑŒ Ð²Ð½ÑƒÑ‚Ñ€Ð¸ Ð¶Ñ‘Ð»Ñ‚Ð¾Ð¹ Ð»Ð¸Ð½Ð¸Ð¸</c>.\nÐ˜ÑÑ…Ð¾Ð´Ð½Ñ‹Ð¹ Ñ„Ð°Ð¹Ð» Ð½Ðµ Ð¼ÐµÐ½ÑÐµÑ‚ÑÑ, Ð²ÐµÑ€Ð½ÑƒÑ‚ÑŒ Ð¼Ð¾Ð¶Ð½Ð¾ ÐºÐ½Ð¾Ð¿ÐºÐ¾Ð¹ <cy>Ð¡Ð±Ñ€Ð¾ÑÐ¸Ñ‚ÑŒ</c>.\n\nÐŸÑ€Ð¾Ð´Ð¾Ð»Ð¶Ð¸Ñ‚ÑŒ?"}},
        {"No image yet", {"No image yet", "Belum ada gambar", "AÃºn sin imagen", "Ainda sem imagem", "ÐÐµÑ‚ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐ¸"}},
        {"Pick an image first.", {"Pick an image first.", "Pilih gambar dulu.", "Elige una imagen primero.", "Escolha uma imagem primeiro.", "Ð¡Ð½Ð°Ñ‡Ð°Ð»Ð° Ð²Ñ‹Ð±ÐµÑ€Ð¸Ñ‚Ðµ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ."}},
        {"Not active", {"Not active", "Belum aktif", "No activo", "NÃ£o ativo", "ÐÐµ Ð°ÐºÑ‚Ð¸Ð²Ð½Ð¾"}},
        {"Pick an image and enable it first.", {"Pick an image and enable it first.", "Pilih gambar dan aktifkan dulu.", "Elige una imagen y actÃ­vala primero.", "Escolha uma imagem e ative primeiro.", "Ð’Ñ‹Ð±ÐµÑ€Ð¸Ñ‚Ðµ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ Ð¸ Ð²ÐºÐ»ÑŽÑ‡Ð¸Ñ‚Ðµ ÐµÑ‘."}},
        {"Remove BG failed", {"Remove BG failed", "Hapus BG gagal", "Error al quitar fondo", "Falha ao remover fundo", "ÐžÑˆÐ¸Ð±ÐºÐ° ÑƒÐ´Ð°Ð»ÐµÐ½Ð¸Ñ Ñ„Ð¾Ð½Ð°"}},
        {"The image could not be processed ({}). Remove BG was turned off.", {"The image could not be processed ({}). Remove BG was turned off.", "Gambar tidak bisa diproses ({}). Hapus BG dinonaktifkan.", "No se pudo procesar la imagen ({}). Se desactivÃ³ Quitar fondo.", "NÃ£o foi possÃ­vel processar a imagem ({}). Remover fundo foi desativado.", "ÐÐµ ÑƒÐ´Ð°Ð»Ð¾ÑÑŒ Ð¾Ð±Ñ€Ð°Ð±Ð¾Ñ‚Ð°Ñ‚ÑŒ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ ({}). Ð£Ð´Ð°Ð»ÐµÐ½Ð¸Ðµ Ñ„Ð¾Ð½Ð° Ð²Ñ‹ÐºÐ»ÑŽÑ‡ÐµÐ½Ð¾."}},
        {"Subject not detected", {"Subject not detected", "Subjek tidak terdeteksi", "Sujeto no detectado", "Assunto nÃ£o detectado", "ÐžÐ±ÑŠÐµÐºÑ‚ Ð½Ðµ Ð½Ð°Ð¹Ð´ÐµÐ½"}},
        {"The mod could not find a subject in this image. Try an image with a clear subject in the center, or remove the background with another tool and import a transparent PNG.",
         {"The mod could not find a subject in this image. Try an image with a clear subject in the center, or remove the background with another tool and import a transparent PNG.",
          "Mod tidak menemukan subjek di gambar ini. Coba gambar dengan subjek jelas di tengah, atau hapus background dengan alat lain lalu impor PNG transparan.",
          "El mod no encontrÃ³ un sujeto en esta imagen. Prueba con una imagen con un sujeto claro en el centro, o quita el fondo con otra herramienta e importa un PNG transparente.",
          "O mod nÃ£o encontrou um assunto nesta imagem. Tente uma imagem com um assunto claro no centro, ou remova o fundo com outra ferramenta e importe um PNG transparente.",
          "ÐœÐ¾Ð´ Ð½Ðµ Ð½Ð°ÑˆÑ‘Ð» Ð¾Ð±ÑŠÐµÐºÑ‚ Ð½Ð° ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐµ. ÐŸÐ¾Ð¿Ñ€Ð¾Ð±ÑƒÐ¹Ñ‚Ðµ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ Ñ Ñ‡Ñ‘Ñ‚ÐºÐ¸Ð¼ Ð¾Ð±ÑŠÐµÐºÑ‚Ð¾Ð¼ Ð² Ñ†ÐµÐ½Ñ‚Ñ€Ðµ Ð¸Ð»Ð¸ ÑƒÐ±ÐµÑ€Ð¸Ñ‚Ðµ Ñ„Ð¾Ð½ Ð´Ñ€ÑƒÐ³Ð¸Ð¼ Ð¸Ð½ÑÑ‚Ñ€ÑƒÐ¼ÐµÐ½Ñ‚Ð¾Ð¼ Ð¸ Ð·Ð°Ð³Ñ€ÑƒÐ·Ð¸Ñ‚Ðµ Ð¿Ñ€Ð¾Ð·Ñ€Ð°Ñ‡Ð½Ñ‹Ð¹ PNG."}},
        {"Image could not be read", {"Image could not be read", "Gambar tidak bisa dibaca", "No se pudo leer la imagen", "NÃ£o foi possÃ­vel ler a imagem", "ÐÐµ ÑƒÐ´Ð°Ð»Ð¾ÑÑŒ Ð¿Ñ€Ð¾Ñ‡Ð¸Ñ‚Ð°Ñ‚ÑŒ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ"}},
        {"Error", {"Error", "Kesalahan", "Error", "Erro", "ÐžÑˆÐ¸Ð±ÐºÐ°"}},
        {"Could not copy the image.", {"Could not copy the image.", "Gagal menyalin gambar.", "No se pudo copiar la imagen.", "NÃ£o foi possÃ­vel copiar a imagem.", "ÐÐµ ÑƒÐ´Ð°Ð»Ð¾ÑÑŒ ÑÐºÐ¾Ð¿Ð¸Ñ€Ð¾Ð²Ð°Ñ‚ÑŒ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÑƒ."}},
        {"Brush size: {}px", {"Brush size: {}px", "Ukuran kuas: {}px", "TamaÃ±o del pincel: {}px", "Tamanho do pincel: {}px", "Ð Ð°Ð·Ð¼ÐµÑ€ ÐºÐ¸ÑÑ‚Ð¸: {}px"}},
        {"Processing background...", {"Processing background...", "Memproses background...", "Procesando fondo...", "Processando fundo...", "ÐžÐ±Ñ€Ð°Ð±Ð¾Ñ‚ÐºÐ° Ñ„Ð¾Ð½Ð°..."}},
        {"Image resized to {}px to save memory", {"Image resized to {}px to save memory", "Gambar diperkecil ke {}px agar hemat memori", "Imagen reducida a {}px para ahorrar memoria", "Imagem reduzida para {}px para economizar memÃ³ria", "ÐšÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐ° ÑƒÐ¼ÐµÐ½ÑŒÑˆÐµÐ½Ð° Ð´Ð¾ {}px Ð´Ð»Ñ ÑÐºÐ¾Ð½Ð¾Ð¼Ð¸Ð¸ Ð¿Ð°Ð¼ÑÑ‚Ð¸"}},
        {"EDIT MODE", {"EDIT MODE", "MODE EDIT", "MODO EDICIÃ“N", "MODO EDIÃ‡ÃƒO", "Ð Ð•Ð”ÐÐšÐ¢ÐžÐ "}},
        {"Drag = move  |  Wheel / pinch = size  |  Two fingers = rotate", {"Drag = move  |  Wheel / pinch = size  |  Two fingers = rotate", "Geser = pindah  |  Scroll / cubit = ukuran  |  Dua jari = putar", "Arrastrar = mover  |  Rueda / pellizco = tamaÃ±o  |  Dos dedos = girar", "Arrastar = mover  |  Roda / pinÃ§a = tamanho  |  Dois dedos = girar", "Ð¢ÑÐ½ÑƒÑ‚ÑŒ = Ð´Ð²Ð¸Ð³Ð°Ñ‚ÑŒ  |  ÐšÐ¾Ð»ÐµÑÐ¾ / Ñ‰Ð¸Ð¿Ð¾Ðº = Ñ€Ð°Ð·Ð¼ÐµÑ€  |  Ð”Ð²Ð° Ð¿Ð°Ð»ÑŒÑ†Ð° = Ð¿Ð¾Ð²Ð¾Ñ€Ð¾Ñ‚"}},
        {"Size {:.2f}x | Rotation {:.0f} | Pos {:.0f}%,{:.0f}% | Opacity {:.0f}% | BG {}% | Ratio {}",
         {"Size {:.2f}x | Rotation {:.0f} | Pos {:.0f}%,{:.0f}% | Opacity {:.0f}% | BG {}% | Ratio {}",
          "Ukuran {:.2f}x | Putar {:.0f} | Posisi {:.0f}%,{:.0f}% | Transparan {:.0f}% | BG {}% | Rasio {}",
          "TamaÃ±o {:.2f}x | Giro {:.0f} | Pos {:.0f}%,{:.0f}% | Opacidad {:.0f}% | Fondo {}% | RelaciÃ³n {}",
          "Tamanho {:.2f}x | Giro {:.0f} | Pos {:.0f}%,{:.0f}% | Opacidade {:.0f}% | Fundo {}% | ProporÃ§Ã£o {}",
          "Ð Ð°Ð·Ð¼ÐµÑ€ {:.2f}x | ÐŸÐ¾Ð²Ð¾Ñ€Ð¾Ñ‚ {:.0f} | ÐŸÐ¾Ð· {:.0f}%,{:.0f}% | ÐÐµÐ¿Ñ€Ð¾Ð·Ñ€. {:.0f}% | Ð¤Ð¾Ð½ {}% | Ð¤Ð¾Ñ€Ð¼Ð°Ñ‚ {}"}},
        {"Done", {"Done", "Selesai", "Listo", "Pronto", "Ð“Ð¾Ñ‚Ð¾Ð²Ð¾"}},
        {"Menu", {"Menu", "Menu", "MenÃº", "Menu", "ÐœÐµÐ½ÑŽ"}},
        {"Erase", {"Erase", "Hapus", "Borrar", "Apagar", "Ð¡Ñ‚ÐµÑ€ÐµÑ‚ÑŒ"}},
        {"Restore", {"Restore", "Pulihkan", "Restaurar", "Restaurar", "Ð’ÐµÑ€Ð½ÑƒÑ‚ÑŒ"}},
        {"Smaller", {"Smaller", "Kecil", "Menos", "Menor", "ÐœÐµÐ½ÑŒÑˆÐµ"}},
        {"Bigger", {"Bigger", "Besar", "MÃ¡s", "Maior", "Ð‘Ð¾Ð»ÑŒÑˆÐµ"}},
        {"Clear", {"Clear", "Bersihkan", "Limpiar", "Limpar", "ÐžÑ‡Ð¸ÑÑ‚Ð¸Ñ‚ÑŒ"}},
        {"Paint over the image: Erase hides, Restore brings it back.", {"Paint over the image: Erase hides, Restore brings it back.", "Gosok di atas gambar: Hapus menyembunyikan, Pulihkan mengembalikan.", "Pinta sobre la imagen: Borrar oculta, Restaurar recupera.", "Pinte sobre a imagem: Apagar esconde, Restaurar traz de volta.", "Ð Ð¸ÑÑƒÐ¹Ñ‚Ðµ Ð¿Ð¾ ÐºÐ°Ñ€Ñ‚Ð¸Ð½ÐºÐµ: Ð¡Ñ‚ÐµÑ€ÐµÑ‚ÑŒ ÑÐºÑ€Ñ‹Ð²Ð°ÐµÑ‚, Ð’ÐµÑ€Ð½ÑƒÑ‚ÑŒ Ð²Ð¾Ð·Ð²Ñ€Ð°Ñ‰Ð°ÐµÑ‚."}},
    };
    return t;
}

std::string tr(std::string const& en) {
    int i = index();
    if (i == 0) return en;
    auto& t = table();
    auto it = t.find(en);
    if (it == t.end()) return en;
    return it->second[i];
}

} // namespace lang
