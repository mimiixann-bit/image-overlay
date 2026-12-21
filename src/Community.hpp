#pragma once

#include <Geode/Geode.hpp>
#include <functional>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace community {
struct ImageItem {
    std::string id;
    std::string ownerId;
    std::string title;
    std::string caption;
    std::string objectPath;
    std::vector<std::string> tags;
    bool nsfw = false;
    int downloads = 0;
    std::string createdAt;
};

using ResultCallback = std::function<void(bool success, std::string const& message)>;
using ChatCallback = std::function<void(bool success, std::string const& content)>;
using BrowseCallback = std::function<void(bool success, std::string const& message,
                                         std::vector<ImageItem> const& items)>;
using PreviewCallback = std::function<void(bool success, std::string const& message,
                                           std::string const& localPath)>;

bool configured();
std::string baseUrl();
std::string anonKey();
void configure(std::string const& url, std::string const& publicKey);
bool signedIn();
std::string userId();
std::string userDisplay();

void login(std::string const& email, std::string const& password, ResultCallback callback);
void registerAccount(std::string const& email, std::string const& password, ResultCallback callback);
void loginWithDiscord();
void completeOAuthToken(std::string const& token, ResultCallback callback);
void signOut();
void chat(std::vector<std::pair<std::string, std::string>> const& messages,
          std::string const& agent, ChatCallback callback);
void generateMedia(std::string const& prompt, std::string const& kind, ResultCallback callback);
void removeBackground(std::string const& filePath, std::string const& quality,
                      std::function<void(bool success, std::string const& message,
                                         std::vector<uint8_t> const& pngBytes)> callback);
void browse(BrowseCallback callback);
void preview(std::string const& id, std::string const& objectPath, bool nsfw,
             PreviewCallback callback);
void upload(std::string const& path, std::string const& title, std::string const& caption,
            std::vector<std::string> const& tags, bool nsfw, ResultCallback callback);
void updateImage(std::string const& id, std::string const& title, std::string const& caption,
                 std::vector<std::string> const& tags, bool nsfw, ResultCallback callback);
void deleteImage(std::string const& id, std::string const& objectPath, ResultCallback callback);
void download(std::string const& id, std::string const& objectPath,
              std::function<void(bool success, std::string const& message, int newDownloads)> callback);
}
