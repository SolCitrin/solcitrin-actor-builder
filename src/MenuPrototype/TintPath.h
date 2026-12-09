#pragma once
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>

namespace NPCB::Appearance
{
    // Material paths may be Data-prefixed or relative to Data. Return one
    // canonical Data-relative texture path; reject arbitrary filesystem paths.
    inline std::optional<std::string> NormalizeTintPath(std::string_view input)
    {
        if (input.empty() || input.size() > 1024) { return {}; }
        std::string path(input);
        std::replace(path.begin(), path.end(), '/', '\\');
        for (const unsigned char c : path) { if (c < 32 || c == 127 || c == ':') { return {}; } }
        if (path.front() == '\\') { return {}; }
        std::string lower = path;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower.starts_with("data\\")) { path.erase(0, 5); lower.erase(0, 5); }
        if (!lower.starts_with("textures\\") || !lower.ends_with(".dds")) { return {}; }
        std::size_t start = 0;
        while (start < path.size()) {
            const auto end = path.find('\\', start);
            const auto part = path.substr(start, end == std::string::npos ? end : end - start);
            if (part.empty() || part == "." || part == "..") { return {}; }
            if (end == std::string::npos) { break; }
            start = end + 1;
        }
        return path;
    }
}