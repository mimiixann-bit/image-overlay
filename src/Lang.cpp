#include "Lang.hpp"
#include "Ui.hpp"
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

namespace {
    class DialogPopup : public Popup {
    protected:
        std::function<void()> m_onOk;

        bool init(std::string const& title, std::string const& body, std::string const& cancel,
                  std::string const& ok, std::function<void()> onOk) {
            const float W = 340.f;
            std::string clean = body;
            for (char const* tag : {"<cy>", "</c>"}) {
                size_t pos;
                while ((pos = clean.find(tag)) != std::string::npos) clean.erase(pos, std::strlen(tag));
            }
            auto text = ui::Label::create(clean, 12.5f, ui::kSubtext(), W - 44.f, ui::Align::Left, false);
            auto textSize = text->getContentSize();
            const float H = std::max(150.f, 92.f + textSize.height + 28.f);
            if (!Popup::init(W, H)) return false;
            m_noElasticity = true;
            m_onOk = std::move(onOk);
            m_bgSprite->setVisible(false);
            m_closeBtn->setVisible(false);
            m_closeBtn->setEnabled(false);
            auto size = m_mainLayer->getContentSize();

            m_mainLayer->addChild(ui::panel(size), -10);

            auto t = ui::Label::create(title, 15.f, ui::kText(), size.width - 44.f, ui::Align::Left, true);
            t->setAnchorPoint({0.f, 1.f});
            t->setPosition({22.f, size.height - 18.f});
            m_mainLayer->addChild(t);

            text->setAnchorPoint({0.f, 1.f});
            text->setPosition({22.f, size.height - 48.f});
            m_mainLayer->addChild(text);

            auto mk = [&](std::string const& label, ui::Style st, SEL_MenuHandler cb, float x) {
                auto btn = ui::makeItem(ui::buttonNode(label, 118.f, 32.f, st, 12.5f), this, cb);
                btn->setPosition({x, 30.f});
                m_buttonMenu->addChild(btn);
            };
            if (cancel.empty()) {
                mk(ok, ui::Style::Primary, menu_selector(DialogPopup::onOkBtn), size.width / 2.f);
            } else {
                mk(cancel, ui::Style::Secondary, menu_selector(DialogPopup::onCancelBtn), size.width / 2.f - 66.f);
                mk(ok, ui::Style::Primary, menu_selector(DialogPopup::onOkBtn), size.width / 2.f + 66.f);
            }
            ui::popIn(m_mainLayer);
            return true;
        }

        void onOkBtn(CCObject*) {
            auto f = std::move(m_onOk);
            this->onClose(nullptr);
            if (f) f();
        }
        void onCancelBtn(CCObject*) { this->onClose(nullptr); }

    public:
        static DialogPopup* create(std::string const& title, std::string const& body, std::string const& cancel,
                                   std::string const& ok, std::function<void()> onOk) {
            auto ret = new DialogPopup();
            if (ret->init(title, body, cancel, ok, std::move(onOk))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };
}

void alert(std::string const& title, std::string const& body) {
    if (auto p = DialogPopup::create(title, body, "", "OK", nullptr)) p->show();
}

void confirm(std::string const& title, std::string const& body, std::string const& cancel,
             std::string const& ok, std::function<void()> onOk) {
    if (auto p = DialogPopup::create(title, body, cancel, ok, std::move(onOk))) p->show();
}

// urutan: en, id, es, pt, ru
using Row = std::array<char const*, 5>;
static std::unordered_map<std::string, Row> const& table() {
    static std::unordered_map<std::string, Row> t = {
        {"Image", {"Image", "Gambar", "Imagen", "Imagem", "Картинка"}},
        {"Settings", {"Settings", "Pengaturan", "Configuración", "Configurações", "Настройки"}},
        {"Color", {"Color", "Warna", "Color", "Cor", "Цвет"}},
        {"Palette", {"Palette", "Palet", "Paleta", "Paleta", "Палитра"}},
        {"Choose a palette", {"Choose a palette", "Pilih palet warna", "Elige una paleta", "Escolha uma paleta", "Выберите палитру"}},
        {"Prism", {"Prism", "Prisma", "Prisma", "Prisma", "Призма"}},
        {"Cloudburst", {"Cloudburst", "Awan cerah", "Nube clara", "Nuvem clara", "Облачный свет"}},
        {"Daybreak", {"Daybreak", "Fajar", "Amanecer", "Amanhecer", "Рассвет"}},
        {"Neon garden", {"Neon garden", "Taman neon", "Jardín neón", "Jardim neon", "Неоновый сад"}},
        {"Coral reef", {"Coral reef", "Terumbu karang", "Arrecife coralino", "Recife de coral", "Коралловый риф"}},
        {"Moonlight", {"Moonlight", "Cahaya bulan", "Luz de luna", "Luar", "Лунный свет"}},
        {"Sakura", {"Sakura", "Sakura", "Sakura", "Sakura", "Сакура"}},
        {"Shape", {"Shape", "Bentuk", "Forma", "Forma", "Форма"}},
        {"Effects", {"Effects", "Efek", "Efectos", "Efeitos", "Эффекты"}},
        {"Accent", {"Accent", "Aksen", "Acento", "Destaque", "Акцент"}},
        {"Panel", {"Panel", "Panel", "Panel", "Painel", "Панель"}},
        {"Text", {"Text", "Teks", "Texto", "Texto", "Текст"}},
        {"Red", {"Red", "Merah", "Rojo", "Vermelho", "Красный"}},
        {"Green", {"Green", "Hijau", "Verde", "Verde", "Зелёный"}},
        {"Blue", {"Blue", "Biru", "Azul", "Azul", "Синий"}},
        {"Hex code", {"Hex code", "Kode hex", "Código hex", "Código hex", "Hex-код"}},
        {"Invalid color code", {"Invalid color code", "Kode warna tidak valid", "Código de color no válido", "Código de cor inválido", "Неверный код цвета"}},
        {"Roundness", {"Roundness", "Kebulatan", "Redondez", "Arredondamento", "Скругление"}},
        {"Panel opacity", {"Panel opacity", "Opasitas panel", "Opacidad del panel", "Opacidade do painel", "Непрозрачность панели"}},
        {"Preview", {"Preview", "Pratinjau", "Vista previa", "Pré-visualização", "Просмотр"}},
        {"Glow", {"Glow", "Cahaya", "Brillo", "Brilho", "Свечение"}},
        {"Glow strength", {"Glow strength", "Kekuatan cahaya", "Intensidad del brillo", "Intensidade do brilho", "Сила свечения"}},
        {"Animations", {"Animations", "Animasi", "Animaciones", "Animações", "Анимации"}},
        {"Bounciness", {"Bounciness", "Kekenyalan", "Rebote", "Elasticidade", "Упругость"}},
        {"Preview animation", {"Preview animation", "Coba animasi", "Probar animación", "Testar animação", "Показать анимацию"}},
        {"Reset theme", {"Reset theme", "Reset tema", "Restablecer tema", "Redefinir tema", "Сбросить тему"}},
        {"Display", {"Display", "Tampilan", "Pantalla", "Exibição", "Показ"}},
        {"Backdrop", {"Backdrop", "Latar", "Fondo", "Fundo", "Фон"}},
        {"Choose multiple images; one fills each background box.", {"Choose multiple images; one fills each background box.", "Pilih beberapa gambar; satu gambar mengisi setiap kotak latar.", "Elige varias imágenes; cada una llena un bloque del fondo.", "Escolha várias imagens; cada uma preenche um bloco do fundo.", "Выберите несколько изображений: каждое заполнит свой блок фона."}},
        {"Menu has its own set; gameplay and editor share a set.", {"Menu has its own set; gameplay and editor share a set.", "Menu punya koleksi sendiri; gameplay dan editor berbagi koleksi.", "El menú tiene su propia colección; niveles y editor comparten otra.", "O menu tem sua coleção; fases e editor compartilham outra.", "У меню своя подборка; уровень и редактор используют общую."}},
        {"{} images selected", {"{} images selected", "{} gambar dipilih", "{} imágenes seleccionadas", "{} imagens selecionadas", "Выбрано изображений: {}"}},
        {"No custom images", {"No custom images", "Belum ada gambar kustom", "No hay imágenes personalizadas", "Nenhuma imagem personalizada", "Нет пользовательских изображений"}},
        {"Image limit reached", {"Image limit reached", "Batas gambar tercapai", "Límite de imágenes alcanzado", "Limite de imagens atingido", "Достигнут лимит изображений"}},
        {"Only the first {} images are used.", {"Only the first {} images are used.", "Hanya {} gambar pertama yang digunakan.", "Solo se usan las primeras {} imágenes.", "Apenas as primeiras {} imagens serão usadas.", "Будут использованы только первые {} изображений."}},
        {"Main menu", {"Main menu", "Menu utama", "Menú principal", "Menu principal", "Главное меню"}},
        {"Gameplay and editor", {"Gameplay and editor", "Gameplay dan editor", "Partida y editor", "Fase e editor", "Уровень и редактор"}},
        {"Choose", {"Choose", "Pilih", "Elegir", "Escolher", "Выбрать"}},
        {"Clear", {"Clear", "Hapus", "Quitar", "Limpar", "Очистить"}},
        {"Images appear inside Geometry Dash's background boxes.", {"Images appear inside Geometry Dash's background boxes.", "Gambar tampil di dalam kotak latar Geometry Dash.", "Las imágenes aparecen dentro de los bloques del fondo de Geometry Dash.", "As imagens aparecem dentro dos blocos do fundo do Geometry Dash.", "Изображения появляются внутри блоков фона Geometry Dash."}},
        {"Custom image active", {"Custom image active", "Gambar kustom aktif", "Imagen personalizada activa", "Imagem personalizada ativa", "Пользовательское изображение активно"}},
        {"Using Geometry Dash background", {"Using Geometry Dash background", "Menggunakan latar Geometry Dash", "Usando el fondo de Geometry Dash", "Usando o fundo do Geometry Dash", "Используется фон Geometry Dash"}},
        {"Unsupported image", {"Unsupported image", "Gambar tidak didukung", "Imagen no compatible", "Imagem não compatível", "Формат изображения не поддерживается"}},
        {"Choose PNG or JPEG image files.", {"Choose PNG or JPEG image files.", "Pilih file gambar PNG atau JPEG.", "Elige archivos de imagen PNG o JPEG.", "Escolha arquivos de imagem PNG ou JPEG.", "Выберите файлы изображений PNG или JPEG."}},
        {"Could not open the image picker.", {"Could not open the image picker.", "Tidak dapat membuka pemilih gambar.", "No se pudo abrir el selector de imágenes.", "Não foi possível abrir o seletor de imagens.", "Не удалось открыть выбор изображения."}},
        {"Hide in level", {"Hide in level", "Sembunyikan di level", "Ocultar en nivel", "Ocultar no nível", "Скрыть в уровне"}},
        {"Hide in creator", {"Hide in creator", "Sembunyikan di creator", "Ocultar en el editor", "Ocultar no editor", "Скрыть в редакторе"}},
        {"Adjust", {"Adjust", "Atur", "Ajustes", "Ajustes", "Настройка"}},
        {"Info", {"Info", "Info", "Info", "Info", "Инфо"}},
        {"Account", {"Account", "Akun", "Cuenta", "Conta", "Аккаунт"}},
        {"Browse", {"Browse", "Jelajahi", "Explorar", "Navegar", "Просмотр"}},
        {"Upload", {"Upload", "Unggah", "Subir", "Enviar", "Загрузить"}},
        {"Choose tags", {"Choose tags", "Pilih tag", "Elegir etiquetas", "Escolher tags", "Выберите теги"}},
        {"SFW", {"SFW", "SFW", "SFW", "SFW", "SFW"}},
        {"NSFW", {"NSFW", "NSFW", "NSFW", "NSFW", "NSFW"}},
        {"No tags", {"No tags", "Tanpa tag", "Sin etiquetas", "Sem tags", "Без тегов"}},
        {"Page {}/{} - {} images", {"Page {}/{} - {} images", "Halaman {}/{} - {} gambar", "Página {}/{} - {} imágenes", "Página {}/{} - {} imagens", "Страница {}/{} — {} изображений"}},
        {"Backdrop is still being improved.", {"Backdrop is still being improved.", "Fitur Backdrop masih belum sempurna.", "Backdrop todavía está en desarrollo.", "O Backdrop ainda está sendo aprimorado.", "Функция фона ещё дорабатывается."}},
        {"Refresh", {"Refresh", "Muat ulang", "Actualizar", "Atualizar", "Обновить"}},
        {"Previous", {"Previous", "Sebelumnya", "Anterior", "Anterior", "Назад"}},
        {"Next", {"Next", "Berikutnya", "Siguiente", "Próximo", "Далее"}},
        {"Filter by title or tag...", {"Filter by title or tag...", "Cari judul atau tag...", "Filtrar por título o etiqueta...", "Filtrar por título ou tag...", "Фильтр по названию или тегу..."}},
        {"Other tags, comma-separated", {"Other tags, comma-separated", "Tag lain dipisahkan koma", "Otras etiquetas separadas por coma", "Outras tags separadas por vírgula", "Другие теги через запятую"}},
        {"Choose & Upload", {"Choose & Upload", "Pilih & Unggah", "Elegir y subir", "Escolher e enviar", "Выбрать и загрузить"}},
        {"Image title", {"Image title", "Judul gambar", "Título de imagen", "Título da imagem", "Название изображения"}},
        {"Art", {"Art", "Seni", "Arte", "Arte", "Искусство"}},
        {"Character", {"Character", "Karakter", "Personaje", "Personagem", "Персонаж"}},
        {"Anime", {"Anime", "Anime", "Anime", "Anime", "Аниме"}},
        {"Game", {"Game", "Game", "Juego", "Jogo", "Игра"}},
        {"Meme", {"Meme", "Meme", "Meme", "Meme", "Мем"}},
        {"Background", {"Background", "Latar belakang", "Fondo", "Fundo", "Фон"}},
        {"Overlay", {"Overlay", "Overlay", "Superposición", "Sobreposição", "Наложение"}},
        {"Other", {"Other", "Lainnya", "Otra", "Outro", "Другое"}},
        {"Layer {}/{}", {"Layer {}/{}", "Layer {}/{}", "Capa {}/{}", "Camada {}/{}", "Слой {}/{}"}},
        {"New", {"New", "Baru", "Nueva", "Nova", "Новый"}},
        {"Delete", {"Delete", "Hapus", "Borrar", "Excluir", "Удалить"}},
        {"No image", {"No image", "Belum ada gambar", "Sin imagen", "Sem imagem", "Нет картинки"}},
        {"No image or video", {"No image or video", "Belum ada gambar atau video", "Sin imagen ni video", "Sem imagem ou vídeo", "Нет изображения или видео"}},
        {"File: {}", {"File: {}", "File: {}", "Archivo: {}", "Arquivo: {}", "Файл: {}"}},
        {"Pick Image", {"Pick Image", "Pilih Gambar", "Elegir imagen", "Escolher imagem", "Выбрать"}},
        {"Pick Video", {"Pick Video", "Pilih Video", "Elegir video", "Escolher vídeo", "Выбрать видео"}},
        {"Play", {"Play", "Putar", "Reproducir", "Reproduzir", "Воспроизвести"}},
        {"Pause", {"Pause", "Jeda", "Pausar", "Pausar", "Пауза"}},
        {"Mute", {"Mute", "Bisu", "Silenciar", "Silenciar", "Без звука"}},
        {"Unmute", {"Unmute", "Nyalakan suara", "Activar sonido", "Ativar som", "Включить звук"}},
        {"Set Start", {"Set Start", "Set Awal", "Fijar inicio", "Definir início", "Задать начало"}},
        {"Set End", {"Set End", "Set Akhir", "Fijar final", "Definir fim", "Задать конец"}},
        {"Could not open the video picker.", {"Could not open the video picker.", "Tidak dapat membuka pemilih video.", "No se pudo abrir el selector de videos.", "Não foi possível abrir o seletor de vídeos.", "Не удалось открыть выбор видео."}},
        {"Unsupported video", {"Unsupported video", "Video tidak didukung", "Video no compatible", "Vídeo incompatível", "Неподдерживаемое видео"}},
        {"Choose an MP4, MOV, or M4V video.", {"Choose an MP4, MOV, or M4V video.", "Pilih video MP4, MOV, atau M4V.", "Elige un video MP4, MOV o M4V.", "Escolha um vídeo MP4, MOV ou M4V.", "Выберите видео MP4, MOV или M4V."}},
        {"Video must be at least one second long.", {"Video must be at least one second long.", "Durasi video minimal satu detik.", "El video debe durar al menos un segundo.", "O vídeo deve ter pelo menos um segundo.", "Видео должно длиться не менее одной секунды."}},
        {"Could not read the video.", {"Could not read the video.", "Video tidak dapat dibaca.", "No se pudo leer el video.", "Não foi possível ler o vídeo.", "Не удалось прочитать видео."}},
        {"This video has no supported video stream.", {"This video has no supported video stream.", "Video ini tidak memiliki stream video yang didukung.", "Este video no tiene una pista de video compatible.", "Este vídeo não tem uma faixa de vídeo compatível.", "В этом видео нет поддерживаемой видеодорожки."}},
        {"This video could not be decoded.", {"This video could not be decoded.", "Video ini tidak dapat didekode.", "No se pudo decodificar este video.", "Não foi possível decodificar este vídeo.", "Не удалось декодировать это видео."}},
        {"Could not allocate video decoder memory.", {"Could not allocate video decoder memory.", "Memori untuk decoder video tidak cukup.", "No se pudo reservar memoria para decodificar el video.", "Não foi possível alocar memória para decodificar o vídeo.", "Не удалось выделить память для декодирования видео."}},
        {"Could not copy the video.", {"Could not copy the video.", "Gagal menyalin video.", "No se pudo copiar el video.", "Não foi possível copiar o vídeo.", "Не удалось скопировать видео."}},
        {"Preparing video...", {"Preparing video...", "Menyiapkan video...", "Preparando video...", "Preparando vídeo...", "Подготовка видео..."}},
        {"Remove BG unavailable", {"Remove BG unavailable", "Hapus BG tidak tersedia", "Quitar fondo no disponible", "Remoção de fundo indisponível", "Удаление фона недоступно"}},
        {"Background removal is not available for videos yet.", {"Background removal is not available for videos yet.", "Penghapusan background belum tersedia untuk video.", "La eliminación del fondo aún no está disponible para videos.", "A remoção do fundo ainda não está disponível para vídeos.", "Удаление фона пока недоступно для видео."}},
        {"Enable", {"Enable", "Aktifkan", "Activar", "Ativar", "Включить"}},
        {"Remove BG", {"Remove BG", "Hapus BG", "Quitar fondo", "Remover fundo", "Убрать фон"}},
        {"Quality: {}", {"Quality: {}", "Kualitas: {}", "Calidad: {}", "Qualidade: {}", "Качество: {}"}},
        {"Fast", {"Fast", "Cepat", "Rápido", "Rápido", "Быстро"}},
        {"Balanced", {"Balanced", "Seimbang", "Equilibrado", "Equilibrado", "Сбалансированно"}},
        {"Very accurate", {"Very accurate", "Sangat teliti", "Muy preciso", "Muito preciso", "Очень точно"}},
        {"Very accurate mode can take much longer.", {"Very accurate mode can take much longer.", "Mode sangat teliti bisa memerlukan waktu lebih lama.", "El modo muy preciso puede tardar mucho más.", "O modo muito preciso pode demorar bem mais.", "Очень точный режим может занять намного больше времени."}},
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
        {"No image yet", {"No image or video yet", "Belum ada gambar atau video", "Aún no hay imagen ni video", "Ainda sem imagem ou vídeo", "Пока нет изображения или видео"}},
        {"Pick an image first.", {"Pick an image or video first.", "Pilih gambar atau video dulu.", "Elige una imagen o un video primero.", "Escolha uma imagem ou vídeo primeiro.", "Сначала выберите изображение или видео."}},
        {"Not active", {"Not active", "Belum aktif", "No activo", "Não ativo", "Не активно"}},
        {"Pick an image and enable it first.", {"Pick an image or video and enable it first.", "Pilih gambar atau video dan aktifkan dulu.", "Elige una imagen o un video y actívalo primero.", "Escolha uma imagem ou vídeo e ative primeiro.", "Сначала выберите изображение или видео и включите его."}},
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
