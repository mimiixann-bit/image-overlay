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
#include <memory>
#include <unordered_map>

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
    auto configuredUrl = Mod::get()->getSavedValue<std::string>("community_url", "");
    if (!configuredUrl.empty()) return configuredUrl;
    return Mod::get()->getSettingValue<std::string>("community-project-url");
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
            .bodyJSON(body)
            .post(url),
        [callback](web::WebResponse response) mutable {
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

    auto confirmationPage = "https://mimiixann-bit.github.io/image-overlay/confirmed.html";
    s_loginTask->spawn(
        web::WebRequest()
            .header("apikey", anonKey())
            .bodyJSON(body)
            .post(trim(baseUrl()) + "/auth/v1/signup?redirect_to=" + urlEncode(confirmationPage)),
        [callback](web::WebResponse response) mutable {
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

void download(std::string const& id, std::string const& objectPath, ResultCallback callback) {
    if (!configured()) {
        callback(false, "Supabase is not configured.");
        return;
    }
    auto extension = extensionForPath(objectPath);
    if (extension.empty()) {
        callback(false, "The image format is not supported.");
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
                callback(false, "The image could not be downloaded.");
                return;
            }
            auto dir = Mod::get()->getSaveDir();
            auto path = dir / fmt::format("community-{}.{}", id, extension);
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
