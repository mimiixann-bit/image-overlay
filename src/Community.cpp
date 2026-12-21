#include "Community.hpp"
#include "Lang.hpp"
#include "ImageOverlay.hpp"
#include "VideoPlayer.hpp"
#include "FilePath.hpp"
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <matjson.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <unordered_map>

namespace community {
namespace {
constexpr char const* kDefaultSupabaseUrl = "https://awpbirjvqknyfoqdmpxt.supabase.co";
constexpr char const* kDefaultAnonKey =
    "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9."
    "eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6ImF3cGJpcmp2cWtueWZvcWRtcHh0Iiwicm9sZSI6ImFub24iLCJpYXQiOjE3OTc3MTA3NzMsImV4cCI6MjExMzI4Njc3M30."
    "dmB_aI_onjcJFHy_3KisUzTth4TjLnCHiMiemSQOC0A";
constexpr char const* kWebsiteUrl = "https://image-overlay-site.mimiixann.workers.dev/";

static async::TaskHolder<web::WebResponse>* s_loginTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_chatTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_mediaTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_removeBgTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_browseTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_uploadTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_downloadTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_metadataTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_editTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_deleteTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_dlCountTask =
    new async::TaskHolder<web::WebResponse>();
static std::unordered_map<
    std::string,
    std::unique_ptr<async::TaskHolder<web::WebResponse>>
> s_previewTasks;

std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    return value;
}

std::string authErrorMessage(web::WebResponse& response, char const* fallback) {
    auto body = response.json();
    if (body) {
        auto const& value = body.unwrap();
        for (auto const* key : {"message", "msg", "error_description", "error"}) {
            auto message = value[key].asString().unwrapOr("");
            if (!message.empty()) return message;
        }
    }
    return fallback;
}

std::string urlEncode(std::string const& value) {
    static char const hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::string encodeStoragePath(std::string const& path) {
    std::string out;
    size_t start = 0;
    while (start < path.size()) {
        auto end = path.find('/', start);
        if (!out.empty()) out.push_back('/');
        out += urlEncode(path.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return out;
}

std::string extensionForPath(std::string const& path) {
    auto extension = asp::fs::Path(path).extension();
    std::string ext = extension ? std::string(*extension) : std::string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
    if (ext == "jpeg") return "jpg";
    if (ext == "jpg" || ext == "png" || ext == "webp" || ext == "gif") return ext;
    return "";
}

std::string mimeForPath(std::string const& path) {
    auto ext = extensionForPath(path);
    if (ext == "png") return "image/png";
    if (ext == "webp") return "image/webp";
    if (ext == "gif") return "image/gif";
    if (ext == "jpg") return "image/jpeg";
    return "";
}

matjson::Value arrayOfStrings(std::vector<std::string> const& values) {
    matjson::Value array = matjson::Value::array();
    for (auto const& value : values) array.push(matjson::Value(value));
    return array;
}
}

bool configured() {
    auto url = trim(baseUrl());
    auto key = trim(anonKey());
    return !url.empty() && !key.empty();
}

std::string baseUrl() {
    auto configuredUrl = trim(Mod::get()->getSavedValue<std::string>("community_url", ""));
    if (!configuredUrl.empty()) return configuredUrl;
    auto settingUrl = trim(Mod::get()->getSettingValue<std::string>("community-project-url"));
    return settingUrl.empty() ? std::string(kDefaultSupabaseUrl) : settingUrl;
}

std::string anonKey() {
    auto saved = trim(Mod::get()->getSavedValue<std::string>("community_anon_key", ""));
    return saved.empty() ? std::string(kDefaultAnonKey) : saved;
}

void configure(std::string const& url, std::string const& publicKey) {
    auto normalized = trim(url);
    while (!normalized.empty() && normalized.back() == '/') normalized.pop_back();
    Mod::get()->setSavedValue<std::string>("community_url", normalized);
    Mod::get()->setSavedValue<std::string>("community_anon_key", trim(publicKey));
}

bool signedIn() {
    return !trim(Mod::get()->getSavedValue<std::string>("community_token", "")).empty();
}

std::string userId() {
    return trim(Mod::get()->getSavedValue<std::string>("community_user_id", ""));
}

std::string userDisplay() {
    auto display = trim(Mod::get()->getSavedValue<std::string>("community_user_display", ""));
    if (!display.empty()) return display;
    auto id = userId();
    if (id.size() > 12) return id.substr(0, 8) + "...";
    return id.empty() ? "Signed-in user" : id;
}

void signOut() {
    Mod::get()->setSavedValue<std::string>("community_token", "");
    Mod::get()->setSavedValue<std::string>("community_user_id", "");
    Mod::get()->setSavedValue<std::string>("community_user_display", "");
}

namespace {
std::string clientUuid() {
    auto saved = trim(Mod::get()->getSavedValue<std::string>("community_client_id", ""));
    if (!saved.empty()) return saved;
    auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    auto sys = std::chrono::system_clock::now().time_since_epoch().count();
    saved = fmt::format("io-{:x}-{:x}", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(sys));
    Mod::get()->setSavedValue<std::string>("community_client_id", saved);
    return saved;
}

// Writes a compact, valid animated GIF89a (zoom/pulse loop) from decoded RGBA pixels.
bool writeAnimatedGifFromRgba(asp::fs::Path const& outPath, uint8_t const* rgba,
                              int srcW, int srcH, int framesCount, int delayCs) {
    if (!rgba || srcW <= 0 || srcH <= 0 || framesCount < 2) return false;
    int dstW = 240;
    int dstH = std::max(64, std::min(240, (srcH * dstW) / std::max(1, srcW)));

    std::vector<uint8_t> out;
    out.reserve(dstW * dstH * framesCount + 2048);
    auto push16 = [&](uint16_t v) {
        out.push_back(static_cast<uint8_t>(v & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    };

    // Header + Logical Screen Descriptor (256-color global palette: 6x6x6 = 216 + 40 grayscale)
    out.insert(out.end(), {'G', 'I', 'F', '8', '9', 'a'});
    push16(static_cast<uint16_t>(dstW));
    push16(static_cast<uint16_t>(dstH));
    out.push_back(0xF7); // Global Color Table flag (1), color res 8, sort 0, size 7 (256 entries)
    out.push_back(0x00); // Background color index
    out.push_back(0x00); // Pixel aspect ratio

    for (int r = 0; r < 6; ++r) {
        for (int g = 0; g < 6; ++g) {
            for (int b = 0; b < 6; ++b) {
                out.push_back(static_cast<uint8_t>(r * 51));
                out.push_back(static_cast<uint8_t>(g * 51));
                out.push_back(static_cast<uint8_t>(b * 51));
            }
        }
    }
    for (int i = 216; i < 256; ++i) {
        uint8_t v = static_cast<uint8_t>(((i - 216) * 255) / 39);
        out.push_back(v);
        out.push_back(v);
        out.push_back(v);
    }

    // Netscape 2.0 looping extension (infinite loop)
    out.insert(out.end(), {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01, 0x00, 0x00, 0x00});

    std::vector<uint8_t> indices(static_cast<size_t>(dstW * dstH));
    for (int f = 0; f < framesCount; ++f) {
        float phase = (static_cast<float>(f) / static_cast<float>(framesCount)) * 6.2831853f;
        float zoom = 1.0f + 0.08f * (0.5f - 0.5f * std::cos(phase));
        float panX = 0.03f * std::sin(phase);
        float panY = 0.02f * std::cos(phase);

        for (int y = 0; y < dstH; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(dstH);
            float sv = (v - 0.5f) / zoom + 0.5f + panY;
            int sy = std::clamp(static_cast<int>(sv * srcH), 0, srcH - 1);
            for (int x = 0; x < dstW; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(dstW);
                float su = (u - 0.5f) / zoom + 0.5f + panX;
                int sx = std::clamp(static_cast<int>(su * srcW), 0, srcW - 1);
                size_t p = (static_cast<size_t>(sy) * srcW + sx) * 4;
                int r = (rgba[p + 0] * 5 + 127) / 255;
                int g = (rgba[p + 1] * 5 + 127) / 255;
                int b = (rgba[p + 2] * 5 + 127) / 255;
                indices[static_cast<size_t>(y) * dstW + x] = static_cast<uint8_t>(r * 36 + g * 6 + b);
            }
        }

        // Graphic Control Extension
        out.insert(out.end(), {0x21, 0xF9, 0x04, 0x04});
        push16(static_cast<uint16_t>(delayCs));
        out.push_back(0x00);
        out.push_back(0x00);

        // Image Descriptor
        out.push_back(0x2C);
        push16(0);
        push16(0);
        push16(static_cast<uint16_t>(dstW));
        push16(static_cast<uint16_t>(dstH));
        out.push_back(0x00);

        // Uncompressed LZW blocks (clear code = 256, max 126 data bytes per block with 9-bit codes)
        out.push_back(0x08); // LZW minimum code size = 8
        // Emit 9-bit codes packed LSB-first: clear(256), pixels..., EOI(257)
        // Keeping clear codes every 120 pixels avoids dictionary overflow while staying 100% compliant.
        std::vector<uint8_t> bitStream;
        bitStream.reserve(indices.size() * 2);
        uint32_t bitBuf = 0;
        int bitCount = 0;
        auto pushCode9 = [&](uint16_t code) {
            bitBuf |= (static_cast<uint32_t>(code) << bitCount);
            bitCount += 9;
            while (bitCount >= 8) {
                bitStream.push_back(static_cast<uint8_t>(bitBuf & 0xFF));
                bitBuf >>= 8;
                bitCount -= 8;
            }
        };
        pushCode9(256);
        int sinceClear = 0;
        for (uint8_t idx : indices) {
            pushCode9(idx);
            if (++sinceClear >= 120) {
                pushCode9(256);
                sinceClear = 0;
            }
        }
        pushCode9(257);
        if (bitCount > 0) bitStream.push_back(static_cast<uint8_t>(bitBuf & 0xFF));

        for (size_t pos = 0; pos < bitStream.size(); pos += 254) {
            size_t chunk = std::min<size_t>(254, bitStream.size() - pos);
            out.push_back(static_cast<uint8_t>(chunk));
            out.insert(out.end(), bitStream.begin() + pos, bitStream.begin() + pos + chunk);
        }
        out.push_back(0x00); // Block Terminator
    }
    out.push_back(0x3B); // GIF Trailer

    return file::writeBinary(outPath, ByteSpan(out)).isOk();
}
}

void login(std::string const& email, std::string const& password, ResultCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
        return;
    }
    matjson::Value body = matjson::Value::object();
    body["email"] = matjson::Value(trim(email));
    body["password"] = matjson::Value(password);

    auto url = trim(baseUrl()) + "/auth/v1/token?grant_type=password";
    s_loginTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .bodyJSON(body)
            .post(url),
        [callback, email](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(
                    response,
                    "Sign-in failed. Check your email, password, and email-confirmation status."
                ));
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The login response was invalid.");
                return;
            }
            auto token = json.unwrap()["access_token"].asString().unwrapOr("");
            auto id = json.unwrap()["user"]["id"].asString().unwrapOr("");
            auto userEmail = json.unwrap()["user"]["email"].asString().unwrapOr(trim(email));
            if (token.empty() || id.empty()) {
                callback(false, "The login response was incomplete.");
                return;
            }
            Mod::get()->setSavedValue<std::string>("community_token", token);
            Mod::get()->setSavedValue<std::string>("community_user_id", id);
            Mod::get()->setSavedValue<std::string>("community_user_display", userEmail);
            callback(true, "Signed in.");
        }
    );
}

void registerAccount(std::string const& email, std::string const& password, ResultCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
        return;
    }
    if (password.size() < 8) {
        callback(false, "Password must contain at least 8 characters.");
        return;
    }
    matjson::Value body = matjson::Value::object();
    body["email"] = matjson::Value(trim(email));
    body["password"] = matjson::Value(password);

    auto confirmationPage = std::string(kWebsiteUrl) + "#confirm";
    s_loginTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .bodyJSON(body)
            .post(trim(baseUrl()) + "/auth/v1/signup?redirect_to=" + urlEncode(confirmationPage)),
        [callback, email](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(
                    response,
                    "Sign-up failed. Check the email, password length, and Supabase email-signup settings."
                ));
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The sign-up response was invalid.");
                return;
            }
            auto token = json.unwrap()["access_token"].asString().unwrapOr("");
            auto id = json.unwrap()["user"]["id"].asString().unwrapOr("");
            auto userEmail = json.unwrap()["user"]["email"].asString().unwrapOr(trim(email));
            if (!token.empty() && !id.empty()) {
                Mod::get()->setSavedValue<std::string>("community_token", token);
                Mod::get()->setSavedValue<std::string>("community_user_id", id);
                Mod::get()->setSavedValue<std::string>("community_user_display", userEmail);
                callback(true, "Account created and signed in.");
            } else {
                callback(true, "Account created. Check your email, then sign in.");
            }
        }
    );
}

void loginWithDiscord() {
    auto redirect = std::string(kWebsiteUrl) + "#auth-callback";
    auto url = trim(baseUrl()) + "/auth/v1/authorize?provider=discord&redirect_to=" + urlEncode(redirect);
    web::openLinkInBrowser(url);
}

void completeOAuthToken(std::string const& rawToken, ResultCallback callback) {
    auto token = trim(rawToken);
    if (token.empty()) {
        callback(false, "Paste the login token from the browser first.");
        return;
    }
    s_loginTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + token)
            .get(trim(baseUrl()) + "/auth/v1/user"),
        [callback, token](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(response, "Invalid or expired Discord login token."));
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "Could not read user info.");
                return;
            }
            auto const& user = json.unwrap();
            auto id = user["id"].asString().unwrapOr("");
            if (id.empty()) {
                callback(false, "User ID missing from token.");
                return;
            }
            auto display = user["user_metadata"]["full_name"].asString().unwrapOr("");
            if (display.empty()) display = user["user_metadata"]["name"].asString().unwrapOr("");
            if (display.empty()) display = user["email"].asString().unwrapOr(id);
            Mod::get()->setSavedValue<std::string>("community_token", token);
            Mod::get()->setSavedValue<std::string>("community_user_id", id);
            Mod::get()->setSavedValue<std::string>("community_user_display", display);
            callback(true, "Signed in with Discord.");
        }
    );
}

void chat(std::vector<std::pair<std::string, std::string>> const& messages,
          std::string const& agent, ChatCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
        return;
    }
    matjson::Value messageArray = matjson::Value::array();
    for (auto const& [role, content] : messages) {
        matjson::Value message = matjson::Value::object();
        message["role"] = matjson::Value(role);
        message["content"] = matjson::Value(content);
        messageArray.push(message);
    }
    matjson::Value body = matjson::Value::object();
    body["messages"] = messageArray;
    if (!agent.empty()) body["agent"] = matjson::Value(agent);

    auto request = web::WebRequest()
        .header("apikey", anonKey())
        .header("Content-Type", "application/json")
        .header("x-client-id", clientUuid())
        .bodyJSON(body);
    if (signedIn()) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }

    s_chatTask->spawn(
        request.timeout(asp::Duration::fromSecs(60)).post(trim(baseUrl()) + "/functions/v1/ai-chat"),
        [callback](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(response, "AI is unavailable. Try again later."));
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The AI response was invalid.");
                return;
            }
            auto content = json.unwrap()["content"].asString().unwrapOr("");
            if (content.empty()) {
                callback(false, "The AI returned an empty response.");
                return;
            }
            callback(true, content);
        }
    );
}

void generateMedia(std::string const& prompt, std::string const& kind, ResultCallback callback) {
    auto cleanPrompt = trim(prompt);
    if (cleanPrompt.empty()) {
        callback(false, "Enter a prompt first.");
        return;
    }
    bool isAnim = (kind == "gif" || kind == "video");
    matjson::Value body = matjson::Value::object();
    body["prompt"] = matjson::Value(cleanPrompt);
    body["style"] = matjson::Value("2d");

    auto url = trim(baseUrl()) + "/functions/v1/ai-image";
    s_mediaTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Content-Type", "application/json")
            .timeout(asp::Duration::fromSecs(120))
            .bodyJSON(body)
            .post(url),
        [callback, kind, isAnim](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(response, fmt::format("Free {} generator failed (HTTP {}).", kind, response.code()).c_str()));
                return;
            }
            auto data = response.data();
            if (data.empty()) {
                callback(false, "Generator returned empty image data.");
                return;
            }
            auto dir = Mod::get()->getSaveDir();
            auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            auto ext = "webp";
            if (data.size() >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') ext = "png";
            else if (data.size() >= 2 && data[0] == 0xFF && data[1] == 0xD8) ext = "jpg";

            auto rawPath = dir / fmt::format("ai-image-{}.{}", stamp, ext);
            if (!file::writeBinary(rawPath, ByteSpan(data))) {
                callback(false, "Could not save generated image.");
                return;
            }

            if (!isAnim) {
                ImageOverlay::get()->importImage(rawPath);
                callback(true, "2D Cartoon AI image generated and loaded!");
                return;
            }

            // Decode WebP/PNG/JPG via FFmpeg video::Player to RGBA8888 and build animated GIF loop
            video::Player player;
            video::Frame frame;
            std::string decodeErr;
            if (!player.start(rawPath.string(), 512, frame, decodeErr) || frame.rgba.empty()) {
                ImageOverlay::get()->importImage(rawPath);
                callback(true, "Generated 2D image loaded.");
                return;
            }
            player.stop();

            auto gifPath = dir / fmt::format("ai-{}-{}.gif", kind, stamp);
            int frames = (kind == "video") ? 18 : 12;
            int delayCs = (kind == "video") ? 6 : 8;
            bool ok = writeAnimatedGifFromRgba(
                gifPath, frame.rgba.data(), frame.width, frame.height, frames, delayCs);
            if (!ok) {
                ImageOverlay::get()->importImage(rawPath);
                callback(true, "Generated 2D image loaded.");
                return;
            }
            ImageOverlay::get()->importImage(gifPath);
            callback(true, kind == "video"
                ? "AI 2D animated video loop loaded!"
                : "AI 2D animated GIF loaded!");
        }
    );
}

void removeBackground(std::string const& filePath, std::string const& quality,
                      std::function<void(bool success, std::string const& message,
                                         std::vector<uint8_t> const& pngBytes)> callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.", {});
        return;
    }
    auto binary = file::readBinary(asp::fs::Path(filePath));
    if (!binary) {
        callback(false, "Could not read image file for background removal.", {});
        return;
    }
    auto mime = mimeForPath(filePath);
    if (mime.empty()) mime = "image/png";
    auto url = trim(baseUrl()) + "/functions/v1/remove-bg?quality=" + urlEncode(quality);

    s_removeBgTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Content-Type", mime)
            .timeout(asp::Duration::fromSecs(90))
            .body(std::move(binary.unwrap()))
            .post(url),
        [callback](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(response, "BiRefNet background removal failed."), {});
                return;
            }
            auto data = response.data();
            if (data.empty()) {
                callback(false, "BiRefNet returned empty image data.", {});
                return;
            }
            callback(true, "Background removed with BiRefNet.", data);
        }
    );
}

void browse(BrowseCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.", {});
        return;
    }
    auto url = trim(baseUrl()) +
        "/rest/v1/community_images"
        "?select=id,owner_id,title,caption,object_path,tags,is_nsfw,downloads,created_at"
        "&is_published=eq.true"
        "&order=created_at.desc"
        "&limit=30";
    auto request = web::WebRequest()
        .header("apikey", anonKey())
        .header("Accept", "application/json");
    bool hadToken = signedIn();
    if (hadToken) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }

    s_browseTask->spawn(
        request.get(url),
        [callback, url, hadToken](web::WebResponse response) mutable {
            if (!response.ok() && hadToken && response.code() == 401) {
                // Saved token expired: fall back to anonymous SFW browse so gallery is never empty.
                s_browseTask->spawn(
                    web::WebRequest()
                        .header("apikey", anonKey())
                        .header("Accept", "application/json")
                        .get(url),
                    [callback](web::WebResponse retryRes) mutable {
                        if (!retryRes.ok()) {
                            callback(false, "Could not load the gallery.", {});
                            return;
                        }
                        auto json = retryRes.json();
                        if (!json) {
                            callback(false, "The gallery response was invalid.", {});
                            return;
                        }
                        auto array = json.unwrap().asArray();
                        if (!array) {
                            callback(false, "The gallery response was invalid.", {});
                            return;
                        }
                        std::vector<ImageItem> items;
                        for (auto const& row : array.unwrap()) {
                            ImageItem item;
                            item.id = row["id"].asString().unwrapOr("");
                            item.ownerId = row["owner_id"].asString().unwrapOr("");
                            item.title = row["title"].asString().unwrapOr("Untitled");
                            item.caption = row["caption"].asString().unwrapOr("");
                            item.objectPath = row["object_path"].asString().unwrapOr("");
                            item.nsfw = row["is_nsfw"].asBool().unwrapOr(false);
                            item.downloads = static_cast<int>(row["downloads"].asInt().unwrapOr(0));
                            item.createdAt = row["created_at"].asString().unwrapOr("");
                            if (auto tags = row["tags"].asArray()) {
                                for (auto const& tag : tags.unwrap()) {
                                    auto value = tag.asString().unwrapOr("");
                                    if (!value.empty()) item.tags.push_back(value);
                                }
                            }
                            if (!item.id.empty()) items.push_back(std::move(item));
                        }
                        callback(true, "Session expired (showing SFW). Sign in again for NSFW/upload.", items);
                    }
                );
                return;
            }
            if (!response.ok()) {
                callback(false, "Could not load the gallery.", {});
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The gallery response was invalid.", {});
                return;
            }
            auto array = json.unwrap().asArray();
            if (!array) {
                callback(false, "The gallery response was invalid.", {});
                return;
            }
            std::vector<ImageItem> items;
            for (auto const& row : array.unwrap()) {
                ImageItem item;
                item.id = row["id"].asString().unwrapOr("");
                item.ownerId = row["owner_id"].asString().unwrapOr("");
                item.title = row["title"].asString().unwrapOr("Untitled");
                item.caption = row["caption"].asString().unwrapOr("");
                item.objectPath = row["object_path"].asString().unwrapOr("");
                item.nsfw = row["is_nsfw"].asBool().unwrapOr(false);
                item.downloads = static_cast<int>(row["downloads"].asInt().unwrapOr(0));
                item.createdAt = row["created_at"].asString().unwrapOr("");
                if (auto tags = row["tags"].asArray()) {
                    for (auto const& tag : tags.unwrap()) {
                        auto value = tag.asString().unwrapOr("");
                        if (!value.empty()) item.tags.push_back(value);
                    }
                }
                if (!item.id.empty()) items.push_back(std::move(item));
            }
            callback(true, "Gallery loaded.", items);
        }
    );
}

void upload(std::string const& path, std::string const& title, std::string const& caption,
            std::vector<std::string> const& tags, bool nsfw, ResultCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
        return;
    }
    if (!signedIn()) {
        callback(false, "Sign in before uploading.");
        return;
    }
    auto binary = file::readBinary(asp::fs::Path(path));
    if (!binary) {
        callback(false, "Could not read the selected image.");
        return;
    }
    auto extension = extensionForPath(path);
    auto mime = mimeForPath(path);
    if (extension.empty() || mime.empty()) {
        callback(false, "Choose a PNG, JPEG, WebP, or GIF image.");
        return;
    }
    auto data = binary.unwrap();
    if (data.size() > 10 * 1024 * 1024) {
        callback(false, "Images and GIFs must be 10 MiB or smaller.");
        return;
    }
    auto id = userId();
    if (id.empty()) {
        callback(false, "Your account ID is unavailable.");
        return;
    }
    auto objectName = id + "/" + fmt::format("{}.{}", std::chrono::steady_clock::now().time_since_epoch().count(), extension);

    auto token = Mod::get()->getSavedValue<std::string>("community_token", "");
    s_uploadTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + token)
            .header("Content-Type", mime)
            .header("x-upsert", "false")
            .body(std::move(data))
            .post(trim(baseUrl()) + "/storage/v1/object/community-images/" + encodeStoragePath(objectName)),
        [callback, objectName, title, caption, tags, nsfw, token](web::WebResponse uploadResponse) mutable {
            if (!uploadResponse.ok()) {
                callback(false, "The image upload failed.");
                return;
            }
            matjson::Value row = matjson::Value::object();
            row["owner_id"] = matjson::Value(userId());
            row["title"] = matjson::Value(trim(title).empty() ? "Untitled" : trim(title));
            row["caption"] = matjson::Value(trim(caption));
            row["object_path"] = matjson::Value(objectName);
            row["tags"] = arrayOfStrings(tags);
            row["is_nsfw"] = matjson::Value(nsfw);
            row["is_published"] = matjson::Value(true);

            s_metadataTask->spawn(
                web::WebRequest()
                    .header("apikey", anonKey())
                    .header("Authorization", "Bearer " + token)
                    .header("Prefer", "return=minimal")
                    .bodyJSON(row)
                    .post(trim(baseUrl()) + "/rest/v1/community_images"),
                [callback](web::WebResponse metadataResponse) mutable {
                    if (metadataResponse.ok()) callback(true, "Image published to the gallery.");
                    else callback(false, "Image uploaded, but metadata could not be saved.");
                }
            );
        }
    );
}

void preview(std::string const& id, std::string const& objectPath, bool nsfw,
             PreviewCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.", "");
        return;
    }
    if (nsfw && !signedIn()) {
        callback(false, "Sign in to view this NSFW image.", "");
        return;
    }
    auto extension = extensionForPath(objectPath);
    if (extension.empty()) {
        callback(false, "The image format is not supported.", "");
        return;
    }
    auto path = Mod::get()->getSaveDir() / fmt::format("community-preview-{}.{}", id, extension);
    if (path.exists()) {
        callback(true, "", path.string());
        return;
    }

    auto url = trim(baseUrl()) +
        "/functions/v1/community-image?id=" + urlEncode(id);
    auto request = web::WebRequest().header("apikey", anonKey());
    if (signedIn()) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }
    auto& task = s_previewTasks[id];
    if (!task) task = std::make_unique<async::TaskHolder<web::WebResponse>>();
    task->spawn(
        request.get(url),
        [callback, path](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "Could not load the image preview.", "");
                return;
            }
            auto data = response.data();
            if (!file::writeBinary(path, ByteSpan(data))) {
                callback(false, "Could not cache the image preview.", "");
                return;
            }
            callback(true, "", path.string());
        }
    );
}

void updateImage(std::string const& id, std::string const& title, std::string const& caption,
                 std::vector<std::string> const& tags, bool nsfw, ResultCallback callback) {
    if (!signedIn()) {
        callback(false, "Sign in before editing.");
        return;
    }
    matjson::Value patch = matjson::Value::object();
    patch["title"] = matjson::Value(trim(title).empty() ? "Untitled" : trim(title));
    patch["caption"] = matjson::Value(trim(caption));
    patch["tags"] = arrayOfStrings(tags);
    patch["is_nsfw"] = matjson::Value(nsfw);

    auto token = Mod::get()->getSavedValue<std::string>("community_token", "");
    s_editTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + token)
            .header("Prefer", "return=minimal")
            .bodyJSON(patch)
            .patch(trim(baseUrl()) + "/rest/v1/community_images?id=eq." + urlEncode(id)),
        [callback](web::WebResponse response) mutable {
            if (response.ok()) callback(true, "Image updated.");
            else callback(false, authErrorMessage(response, "Could not update image."));
        }
    );
}

void deleteImage(std::string const& id, std::string const& objectPath, ResultCallback callback) {
    if (!signedIn()) {
        callback(false, "Sign in before deleting.");
        return;
    }
    auto token = Mod::get()->getSavedValue<std::string>("community_token", "");
    auto url = trim(baseUrl()) + "/rest/v1/community_images?id=eq." + urlEncode(id);
    s_deleteTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + token)
            .send("DELETE", url),
        [callback, objectPath, token](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, authErrorMessage(response, "Could not delete image."));
                return;
            }
            if (!objectPath.empty()) {
                auto storageUrl = trim(baseUrl()) + "/storage/v1/object/community-images/" + encodeStoragePath(objectPath);
                s_dlCountTask->spawn(
                    web::WebRequest()
                        .header("apikey", anonKey())
                        .header("Authorization", "Bearer " + token)
                        .send("DELETE", storageUrl),
                    [](web::WebResponse) {}
                );
            }
            callback(true, "Image deleted.");
        }
    );
}

void download(std::string const& id, std::string const& objectPath,
              std::function<void(bool success, std::string const& message, int newDownloads)> callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.", 0);
        return;
    }
    auto extension = extensionForPath(objectPath);
    if (extension.empty()) {
        callback(false, "The image format is not supported.", 0);
        return;
    }
    auto url = trim(baseUrl()) +
        "/functions/v1/community-image?id=" + urlEncode(id);
    auto request = web::WebRequest()
        .header("apikey", anonKey());
    if (signedIn()) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }

    s_downloadTask->spawn(
        request.get(url),
        [callback, id, extension](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "The image could not be downloaded.", 0);
                return;
            }
            auto dir = Mod::get()->getSaveDir();
            auto path = dir / fmt::format("community-{}.{}", id, extension);
            auto native = fileutil::toStdPath(path);
            if (!native) {
                callback(false, "Could not create the download path.", 0);
                return;
            }
            auto data = response.data();
            if (!file::writeBinary(path, ByteSpan(data))) {
                callback(false, "Could not save the downloaded image.", 0);
                return;
            }
            ImageOverlay::get()->importImage(path);

            matjson::Value rpcBody = matjson::Value::object();
            rpcBody["p_id"] = matjson::Value(id);
            s_dlCountTask->spawn(
                web::WebRequest()
                    .header("apikey", anonKey())
                    .header("Content-Type", "application/json")
                    .bodyJSON(rpcBody)
                    .post(trim(baseUrl()) + "/rest/v1/rpc/increment_community_download"),
                [callback](web::WebResponse rpcRes) mutable {
                    int count = 0;
                    if (rpcRes.ok()) {
                        if (auto j = rpcRes.json()) count = static_cast<int>(j.unwrap().asInt().unwrapOr(0));
                    }
                    callback(true, "Community image loaded.", count);
                }
            );
        }
    );
}
}
