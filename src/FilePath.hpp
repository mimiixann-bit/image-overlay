#pragma once

#include <Geode/Geode.hpp>
#include <asp/fs/std.hpp>
#include <filesystem>
#include <optional>

namespace fileutil {
    inline std::optional<std::filesystem::path> toStdPath(asp::fs::PathView path) {
        auto converted = asp::fs::Path(path).toStdPath();
        if (!converted) {
            geode::log::error("Failed to convert path '{}' to std::filesystem::path: {}", path.string(), converted.unwrapErr());
            return std::nullopt;
        }
        return std::move(converted).unwrap();
    }
}
