#include "Community.hpp"
#include "Lang.hpp"
#include "ImageOverlay.hpp"
#include "FilePath.hpp"
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <matjson.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>

namespace community {
namespace {
static async::TaskHolder<web::WebResponse>* s_loginTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_chatTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_browseTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_uploadTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_downloadTask =
    new async::TaskHolder<web::WebResponse>();
static async::TaskHolder<web::WebResponse>* s_metadataTask =
    new async::TaskHolder<web::WebResponse>();

std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    return value;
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

std::string mimeForPath(std::string const& path) {
    auto extension = asp::fs::Path(path).extension();
    std::string ext = extension ? std::string(*extension) : std::string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
    if (ext == "png") return "image/png";
    if (ext == "webp") return "image/webp";
    return "image/jpeg";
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
    return Mod::get()->getSavedValue<std::string>("community_url", "");
}

std::string anonKey() {
    return Mod::get()->getSavedValue<std::string>("community_anon_key", "");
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

void signOut() {
    Mod::get()->setSavedValue<std::string>("community_token", "");
    Mod::get()->setSavedValue<std::string>("community_user_id", "");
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
            .header("Authorization", "Bearer " + anonKey())
            .bodyJSON(body)
            .post(url),
        [callback](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "Email or password is invalid.");
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The login response was invalid.");
                return;
            }
            auto token = json.unwrap()["access_token"].asString().unwrapOr("");
            auto id = json.unwrap()["user"]["id"].asString().unwrapOr("");
            if (token.empty() || id.empty()) {
                callback(false, "The login response was incomplete.");
                return;
            }
            Mod::get()->setSavedValue<std::string>("community_token", token);
            Mod::get()->setSavedValue<std::string>("community_user_id", id);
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

    s_loginTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + anonKey())
            .bodyJSON(body)
            .post(trim(baseUrl()) + "/auth/v1/signup"),
        [callback](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "Account could not be created. Check your email and password.");
                return;
            }
            auto json = response.json();
            if (!json) {
                callback(false, "The sign-up response was invalid.");
                return;
            }
            auto token = json.unwrap()["access_token"].asString().unwrapOr("");
            auto id = json.unwrap()["user"]["id"].asString().unwrapOr("");
            if (!token.empty() && !id.empty()) {
                Mod::get()->setSavedValue<std::string>("community_token", token);
                Mod::get()->setSavedValue<std::string>("community_user_id", id);
                callback(true, "Account created and signed in.");
            } else {
                callback(true, "Account created. Confirm your email, then sign in.");
            }
        }
    );
}

void chat(std::vector<std::pair<std::string, std::string>> const& messages,
          ChatCallback callback) {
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

    auto request = web::WebRequest()
        .header("apikey", anonKey())
        .header("Content-Type", "application/json")
        .bodyJSON(body);
    if (signedIn()) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }

    s_chatTask->spawn(
        request.post(trim(baseUrl()) + "/functions/v1/ai-chat"),
        [callback](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "AI is unavailable. Try again later.");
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

void browse(BrowseCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.", {});
        return;
    }
    auto url = trim(baseUrl()) +
        "/rest/v1/community_images"
        "?select=id,title,object_path,tags,is_nsfw"
        "&is_published=eq.true"
        "&order=created_at.desc"
        "&limit=30";
    auto request = web::WebRequest()
        .header("apikey", anonKey())
        .header("Accept", "application/json");
    if (signedIn()) {
        request.header(
            "Authorization",
            "Bearer " + Mod::get()->getSavedValue<std::string>("community_token", ""));
    }

    s_browseTask->spawn(
        request.get(url),
        [callback](web::WebResponse response) mutable {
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
                item.title = row["title"].asString().unwrapOr("Untitled");
                item.objectPath = row["object_path"].asString().unwrapOr("");
                item.nsfw = row["is_nsfw"].asBool().unwrapOr(false);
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

void upload(std::string const& path, std::string const& title,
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
    auto id = userId();
    if (id.empty()) {
        callback(false, "Your account ID is unavailable.");
        return;
    }
    auto objectName = id + "/" + fmt::format("{}.png", std::chrono::steady_clock::now().time_since_epoch().count());
    auto mime = mimeForPath(path);

    auto token = Mod::get()->getSavedValue<std::string>("community_token", "");
    s_uploadTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .header("Authorization", "Bearer " + token)
            .header("Content-Type", mime)
            .header("x-upsert", "false")
            .body(binary.unwrap())
            .post(trim(baseUrl()) + "/storage/v1/object/community-images/" + encodeStoragePath(objectName)),
        [callback, objectName, title, tags, nsfw, token](web::WebResponse uploadResponse) mutable {
            if (!uploadResponse.ok()) {
                callback(false, "The image upload failed.");
                return;
            }
            matjson::Value row = matjson::Value::object();
            row["owner_id"] = matjson::Value(userId());
            row["title"] = matjson::Value(trim(title).empty() ? "Untitled" : trim(title));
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

void download(std::string const& id, ResultCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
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
        [callback, id](web::WebResponse response) mutable {
            if (!response.ok()) {
                callback(false, "The image could not be downloaded.");
                return;
            }
            auto dir = Mod::get()->getSaveDir();
            auto path = dir / fmt::format("community-{}.png", id);
            auto native = fileutil::toStdPath(path);
            if (!native) {
                callback(false, "Could not create the download path.");
                return;
            }
            auto data = response.data();
            if (!file::writeBinary(path, ByteSpan(data))) {
                callback(false, "Could not save the downloaded image.");
                return;
            }
            ImageOverlay::get()->importImage(path);
            callback(true, "Community image loaded.");
        }
    );
}
}
