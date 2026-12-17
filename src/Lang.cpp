#include "Lang.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <unordered_map>

using namespace geode::prelude;

namespace lang {

static char const* kNames[5] = {"English", "Bahasa Indonesia", "Español", "Português", "Русский"};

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
    static std::string name = Mod::get()->getID() + "/overlay-font.fnt";
    static int state = 0;   // 0 belum dicek, 1 ada, 2 tidak ada
    if (state == 0) {
        std::string full = CCFileUtils::sharedFileUtils()->fullPathForFilename(name.c_str(), true).c_str();
        state = (full.empty() || full == name) ? 2 : 1;
    }
    return state == 1 ? name.c_str() : "chatFont.fnt";
}

float overlayK() {
    static float k = 0.f;
    if (k > 0.f) return k;
    k = 1.f;
    if (std::strcmp(overlayFont(), "chatFont.fnt") == 0) return k;
    static char const* ref = "abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789";
    auto a = CCLabelBMFont::create(ref, "chatFont.fnt");
    auto b = CCLabelBMFont::create(ref, overlayFont());
    if (a && b) {
        float wa = a->getContentSize().width, wb = b->getContentSize().width;
        if (wa > 1e-3f && wb > 1e-3f) k = std::clamp(wa / wb, 0.3f, 30.f);
    }
    return k;
}

char const* font(char const* latinFont) {
    if (index() >= 2) return overlayFont();
    return latinFont;
}

float fs(char const* latinFont, float base) {
    if (index() >= 2) {
        float f = base * overlayK();
        if (std::strcmp(latinFont, "chatFont.fnt") != 0) f *= 2.2f;
        return f;
    }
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
            this->setTitle(title.c_str(), overlayFont(), 1.5f * overlayK(), 18.f);

            auto size = m_mainLayer->getContentSize();
            std::string clean = body;
            for (char const* tag : {"<cy>", "</c>"}) {
                size_t pos;
                while ((pos = clean.find(tag)) != std::string::npos) clean.erase(pos, std::strlen(tag));
            }
            float sc = 1.3f * overlayK();
            auto label = CCLabelBMFont::create(clean.c_str(), overlayFont());
            label->setScale(sc);
            label->setWidth(270.f / sc);
            label->setAlignment(kCCTextAlignmentCenter);
            label->setPosition({size.width / 2.f, size.height / 2.f + 8.f});
            m_mainLayer->addChild(label);

            auto mk = [&](std::string const& text, char const* bg, SEL_MenuHandler cb, float x) {
                auto spr = ButtonSprite::create(text.c_str(), overlayFont(), bg, 1.2f * overlayK());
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
            l->setScale(l->getScale() * 2.2f * overlayK());
            n->setString(text);
        }
    }
    return n;
}

// urutan: en, id, es, pt, ru
using Row = std::array<char const*, 5>;
static std::unordered_map<std::string, Row> const& table() {
    static std::unordered_map<std::string, Row> t = {
        {"Image", {"Image", "Gambar", "Imagen", "Imagem", "Картинка"}},
        {"Display", {"Display", "Tampilan", "Pantalla", "Exibição", "Показ"}},
        {"Hide in level", {"Hide in level", "Sembunyikan di level", "Ocultar en nivel", "Ocultar no nível", "Скрыть в уровне"}},
        {"Hide in creator", {"Hide in creator", "Sembunyikan di creator", "Ocultar en el editor", "Ocultar no editor", "Скрыть в редакторе"}},
        {"Adjust", {"Adjust", "Atur", "Ajustes", "Ajustes", "Настройка"}},
        {"Info", {"Info", "Info", "Info", "Info", "Инфо"}},
        {"Layer {}/{}", {"Layer {}/{}", "Layer {}/{}", "Capa {}/{}", "Camada {}/{}", "Слой {}/{}"}},
        {"New", {"New", "Baru", "Nueva", "Nova", "Новый"}},
        {"Delete", {"Delete", "Hapus", "Borrar", "Excluir", "Удалить"}},
        {"No image", {"No image", "Belum ada gambar", "Sin imagen", "Sem imagem", "Нет картинки"}},
        {"File: {}", {"File: {}", "File: {}", "Archivo: {}", "Arquivo: {}", "Файл: {}"}},
        {"Pick Image", {"Pick Image", "Pilih Gambar", "Elegir imagen", "Escolher imagem", "Выбрать"}},
        {"Enable", {"Enable", "Aktifkan", "Activar", "Ativar", "Включить"}},
        {"Remove BG", {"Remove BG", "Hapus BG", "Quitar fondo", "Remover fundo", "Убрать фон"}},
        {"BG transp.", {"BG transp.", "Transparan BG", "Transp. fondo", "Transp. fundo", "Прозр. фона"}},
        {"Ratio", {"Ratio", "Rasio", "Relación", "Proporção", "Формат"}},
        {"Crop", {"Crop", "Crop", "Recortar", "Cortar", "Обрезка"}},
        {"Brush", {"Brush", "Kuas", "Pincel", "Pincel", "Кисть"}},
        {"Ratio: {}  |  Crop: {}", {"Ratio: {}  |  Crop: {}", "Rasio: {}  |  Crop: {}", "Relación: {}  |  Recorte: {}", "Proporção: {}  |  Corte: {}", "Формат: {}  |  Обрезка: {}"}},
        {"Original", {"Original", "Asli", "Original", "Original", "Исходный"}},
        {"Swap (stretch)", {"Swap (stretch)", "Tukar (regang)", "Invertir (estirar)", "Inverter (esticar)", "Поменять (растянуть)"}},
        {"Swap (center crop)", {"Swap (center crop)", "Tukar (potong tengah)", "Invertir (recorte central)", "Inverter (corte central)", "Поменять (обрезать)"}},
        {"on", {"on", "aktif", "activo", "ativo", "есть"}},
        {"none", {"none", "tidak ada", "ninguno", "nenhum", "нет"}},
        {"Size", {"Size", "Ukuran", "Tamaño", "Tamanho", "Размер"}},
        {"Tilt", {"Tilt", "Miring", "Giro", "Giro", "Наклон"}},
        {"Pos X", {"Pos X", "Posisi X", "Pos X", "Pos X", "Поз. X"}},
        {"Pos Y", {"Pos Y", "Posisi Y", "Pos Y", "Pos Y", "Поз. Y"}},
        {"Opacity", {"Opacity", "Transparan", "Opacidad", "Opacidade", "Непрозр."}},
        {"Flip H", {"Flip H", "Flip H", "Voltear H", "Virar H", "Отраз. Г"}},
        {"Flip V", {"Flip V", "Flip V", "Voltear V", "Virar V", "Отраз. В"}},
        {"Edit Mode", {"Edit Mode", "Mode Edit", "Modo edición", "Modo edição", "Редактор"}},
        {"Reset", {"Reset", "Reset", "Restablecer", "Redefinir", "Сброс"}},
        {"All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default.",
         {"All shortcuts can be changed in the mod settings.\nOpen menu: K key (PC) or the floating ball (phone).\nEdit Mode: F8, then drag with finger or mouse,\npinch or mouse wheel to resize.\nBrackets [ ] change the size by default.",
          "Semua pintasan bisa diganti di pengaturan mod.\nBuka menu: tombol K (PC) atau bola melayang (HP).\nMode Edit: F8, lalu geser dengan jari atau mouse,\ncubit atau scroll mouse untuk ukuran.\nTombol [ ] mengubah ukuran secara default.",
          "Todos los atajos se pueden cambiar en los ajustes del mod.\nAbrir menú: tecla K (PC) o la bola flotante (móvil).\nModo edición: F8, arrastra con el dedo o el ratón,\npellizca o usa la rueda para cambiar el tamaño.\nLos corchetes [ ] cambian el tamaño por defecto.",
          "Todos os atalhos podem ser alterados nas configurações do mod.\nAbrir menu: tecla K (PC) ou a bolinha flutuante (celular).\nModo edição: F8, arraste com o dedo ou o mouse,\npinça ou use a roda para mudar o tamanho.\nOs colchetes [ ] mudam o tamanho por padrão.",
          "Все горячие клавиши меняются в настройках мода.\nМеню: клавиша K (ПК) или плавающий шар (телефон).\nРедактор: F8, перетаскивайте пальцем или мышью,\nщипок или колесо мыши меняют размер.\nСкобки [ ] меняют размер по умолчанию."}},
        {"Floating ball", {"Floating ball", "Bola melayang", "Bola flotante", "Bolinha flutuante", "Плавающий шар"}},
        {"Language:", {"Language:", "Bahasa:", "Idioma:", "Idioma:", "Язык:"}},
        {"Language: {}", {"Language: {}", "Bahasa: {}", "Idioma: {}", "Idioma: {}", "Язык: {}"}},
        {"Layer up", {"Layer up", "Layer naik", "Subir capa", "Subir camada", "Слой выше"}},
        {"Layer down", {"Layer down", "Layer turun", "Bajar capa", "Descer camada", "Слой ниже"}},
        {"Crop Image", {"Crop Image", "Crop Gambar", "Recortar imagen", "Cortar imagem", "Обрезка"}},
        {"Yellow line = area that is kept", {"Yellow line = area that is kept", "Garis kuning = area yang dipertahankan", "Línea amarilla = área que se conserva", "Linha amarela = área mantida", "Жёлтая линия = оставшаяся область"}},
        {"Left", {"Left", "Kiri", "Izquierda", "Esquerda", "Слева"}},
        {"Right", {"Right", "Kanan", "Derecha", "Direita", "Справа"}},
        {"Top", {"Top", "Atas", "Arriba", "Cima", "Сверху"}},
        {"Bottom", {"Bottom", "Bawah", "Abajo", "Baixo", "Снизу"}},
        {"Apply", {"Apply", "Terapkan", "Aplicar", "Aplicar", "Применить"}},
        {"Reset Crop", {"Reset Crop", "Reset Crop", "Quitar recorte", "Limpar corte", "Сбросить"}},
        {"Cancel", {"Cancel", "Batal", "Cancelar", "Cancelar", "Отмена"}},
        {"Move keys adjust, rotate keys switch side (Shift = fine)", {"Move keys adjust, rotate keys switch side (Shift = fine)", "Tombol geser mengatur, tombol putar ganti sisi (Shift = halus)", "Teclas de mover ajustan, las de girar cambian de lado (Shift = fino)", "Teclas de mover ajustam, as de girar trocam o lado (Shift = fino)", "Стрелки меняют, клавиши поворота — сторона (Shift = точно)"}},
        {"Selected side: {}", {"Selected side: {}", "Sisi dipilih: {}", "Lado elegido: {}", "Lado escolhido: {}", "Сторона: {}"}},
        {"Crop Warning", {"Crop Warning", "Peringatan Crop", "Aviso de recorte", "Aviso de corte", "Предупреждение"}},
        {"After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?",
         {"After cropping, <cy>only the area inside the yellow line</c> is shown.\nThe original file is not changed and you can restore it with <cy>Reset Crop</c>.\n\nContinue?",
          "Setelah di-crop, <cy>hanya bagian di dalam garis kuning</c> yang ditampilkan.\nFile asli tidak diubah dan bisa dikembalikan lewat <cy>Reset Crop</c>.\n\nLanjutkan?",
          "Tras recortar, <cy>solo se muestra el área dentro de la línea amarilla</c>.\nEl archivo original no cambia y puedes restaurarlo con <cy>Quitar recorte</c>.\n\n¿Continuar?",
          "Após cortar, <cy>só a área dentro da linha amarela</c> é mostrada.\nO arquivo original não muda e você pode restaurar com <cy>Limpar corte</c>.\n\nContinuar?",
          "После обрезки <cy>показывается только область внутри жёлтой линии</c>.\nИсходный файл не меняется, вернуть можно кнопкой <cy>Сбросить</c>.\n\nПродолжить?"}},
        {"No image yet", {"No image yet", "Belum ada gambar", "Aún sin imagen", "Ainda sem imagem", "Нет картинки"}},
        {"Pick an image first.", {"Pick an image first.", "Pilih gambar dulu.", "Elige una imagen primero.", "Escolha uma imagem primeiro.", "Сначала выберите картинку."}},
        {"Not active", {"Not active", "Belum aktif", "No activo", "Não ativo", "Не активно"}},
        {"Pick an image and enable it first.", {"Pick an image and enable it first.", "Pilih gambar dan aktifkan dulu.", "Elige una imagen y actívala primero.", "Escolha uma imagem e ative primeiro.", "Выберите картинку и включите её."}},
        {"Remove BG failed", {"Remove BG failed", "Hapus BG gagal", "Error al quitar fondo", "Falha ao remover fundo", "Ошибка удаления фона"}},
        {"The image could not be processed ({}). Remove BG was turned off.", {"The image could not be processed ({}). Remove BG was turned off.", "Gambar tidak bisa diproses ({}). Hapus BG dinonaktifkan.", "No se pudo procesar la imagen ({}). Se desactivó Quitar fondo.", "Não foi possível processar a imagem ({}). Remover fundo foi desativado.", "Не удалось обработать картинку ({}). Удаление фона выключено."}},
        {"Subject not detected", {"Subject not detected", "Subjek tidak terdeteksi", "Sujeto no detectado", "Assunto não detectado", "Объект не найден"}},
        {"The mod could not find a subject in this image. Try an image with a clear subject in the center, or remove the background with another tool and import a transparent PNG.",
         {"The mod could not find a subject in this image. Try an image with a clear subject in the center, or remove the background with another tool and import a transparent PNG.",
          "Mod tidak menemukan subjek di gambar ini. Coba gambar dengan subjek jelas di tengah, atau hapus background dengan alat lain lalu impor PNG transparan.",
          "El mod no encontró un sujeto en esta imagen. Prueba con una imagen con un sujeto claro en el centro, o quita el fondo con otra herramienta e importa un PNG transparente.",
          "O mod não encontrou um assunto nesta imagem. Tente uma imagem com um assunto claro no centro, ou remova o fundo com outra ferramenta e importe um PNG transparente.",
          "Мод не нашёл объект на картинке. Попробуйте картинку с чётким объектом в центре или уберите фон другим инструментом и загрузите прозрачный PNG."}},
        {"Image could not be read", {"Image could not be read", "Gambar tidak bisa dibaca", "No se pudo leer la imagen", "Não foi possível ler a imagem", "Не удалось прочитать картинку"}},
        {"Error", {"Error", "Kesalahan", "Error", "Erro", "Ошибка"}},
        {"Could not copy the image.", {"Could not copy the image.", "Gagal menyalin gambar.", "No se pudo copiar la imagen.", "Não foi possível copiar a imagem.", "Не удалось скопировать картинку."}},
        {"Brush size: {}px", {"Brush size: {}px", "Ukuran kuas: {}px", "Tamaño del pincel: {}px", "Tamanho do pincel: {}px", "Размер кисти: {}px"}},
        {"Processing background...", {"Processing background...", "Memproses background...", "Procesando fondo...", "Processando fundo...", "Обработка фона..."}},
        {"Image resized to {}px to save memory", {"Image resized to {}px to save memory", "Gambar diperkecil ke {}px agar hemat memori", "Imagen reducida a {}px para ahorrar memoria", "Imagem reduzida para {}px para economizar memória", "Картинка уменьшена до {}px для экономии памяти"}},
        {"EDIT MODE", {"EDIT MODE", "MODE EDIT", "MODO EDICIÓN", "MODO EDIÇÃO", "РЕДАКТОР"}},
        {"Drag = move  |  Wheel / pinch = size  |  Two fingers = rotate", {"Drag = move  |  Wheel / pinch = size  |  Two fingers = rotate", "Geser = pindah  |  Scroll / cubit = ukuran  |  Dua jari = putar", "Arrastrar = mover  |  Rueda / pellizco = tamaño  |  Dos dedos = girar", "Arrastar = mover  |  Roda / pinça = tamanho  |  Dois dedos = girar", "Тянуть = двигать  |  Колесо / щипок = размер  |  Два пальца = поворот"}},
        {"Size {:.2f}x | Rotation {:.0f} | Pos {:.0f}%,{:.0f}% | Opacity {:.0f}% | BG {}% | Ratio {}",
         {"Size {:.2f}x | Rotation {:.0f} | Pos {:.0f}%,{:.0f}% | Opacity {:.0f}% | BG {}% | Ratio {}",
          "Ukuran {:.2f}x | Putar {:.0f} | Posisi {:.0f}%,{:.0f}% | Transparan {:.0f}% | BG {}% | Rasio {}",
          "Tamaño {:.2f}x | Giro {:.0f} | Pos {:.0f}%,{:.0f}% | Opacidad {:.0f}% | Fondo {}% | Relación {}",
          "Tamanho {:.2f}x | Giro {:.0f} | Pos {:.0f}%,{:.0f}% | Opacidade {:.0f}% | Fundo {}% | Proporção {}",
          "Размер {:.2f}x | Поворот {:.0f} | Поз {:.0f}%,{:.0f}% | Непрозр. {:.0f}% | Фон {}% | Формат {}"}},
        {"Done", {"Done", "Selesai", "Listo", "Pronto", "Готово"}},
        {"Menu", {"Menu", "Menu", "Menú", "Menu", "Меню"}},
        {"Erase", {"Erase", "Hapus", "Borrar", "Apagar", "Стереть"}},
        {"Restore", {"Restore", "Pulihkan", "Restaurar", "Restaurar", "Вернуть"}},
        {"Smaller", {"Smaller", "Kecil", "Menos", "Menor", "Меньше"}},
        {"Bigger", {"Bigger", "Besar", "Más", "Maior", "Больше"}},
        {"Clear", {"Clear", "Bersihkan", "Limpiar", "Limpar", "Очистить"}},
        {"Paint over the image: Erase hides, Restore brings it back.", {"Paint over the image: Erase hides, Restore brings it back.", "Gosok di atas gambar: Hapus menyembunyikan, Pulihkan mengembalikan.", "Pinta sobre la imagen: Borrar oculta, Restaurar recupera.", "Pinte sobre a imagem: Apagar esconde, Restaurar traz de volta.", "Рисуйте по картинке: Стереть скрывает, Вернуть возвращает."}},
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
