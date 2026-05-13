#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace video_scanner {

namespace detail {
inline std::string lowered_extension(const std::filesystem::path& p) {
    std::string ext = p.extension().string();
    for (auto& c : ext) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return ext;
}
} // namespace detail

inline std::vector<std::string> collect(const std::string& dir) {
    static constexpr std::array<std::string_view, 7> EXTS = {
        ".mp4", ".mkv", ".avi", ".mov", ".webm", ".ts", ".m4v"
    };

    std::vector<std::string> files;

    if (!std::filesystem::exists(dir)) {
        fprintf(stderr, "[c_viewer] WARN: media directory '%s' not found\n", dir.c_str());
        return files;
    }

    try {
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (!entry.is_regular_file()) continue;
            const std::string ext = detail::lowered_extension(entry.path());
            if (std::any_of(EXTS.begin(), EXTS.end(), [&ext](auto e) { return ext == e; }))
                files.push_back(entry.path().string());
        }
    } catch (const std::filesystem::filesystem_error& e) {
        fprintf(stderr, "[c_viewer] WARN: Error scanning media directory: %s\n", e.what());
    }

    std::sort(files.begin(), files.end());
    return files;
}

} // namespace video_scanner
