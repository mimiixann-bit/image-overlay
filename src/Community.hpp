#pragma once

#include <Geode/Geode.hpp>
#include <functional>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace community {
struct ImageItem {
    std::string id;
    std::string title;
    std::string objectPath;
    std::vector<std::string> tags;
    bool nsfw = false;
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

void login(std::string const& email, std::string const& password, ResultCallback callback);
void registerAccount(std::string const& email, std::string const& password, ResultCallback callback);
void signOut();
void chat(std::vector<std::pair<std::string, std::string>> const& messages,
          ChatCallback callback);
void browse(BrowseCallback callback);
void preview(std::string const& id, std::string const& objectPath, bool nsfw,
             PreviewCallback callback);
void upload(std::string const& path, std::string const& title,
            std::vector<std::string> const& tags, bool nsfw, ResultCallback callback);
void download(std::string const& id, std::string const& objectPath, ResultCallback callback);
}
