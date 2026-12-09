#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// 0.7.73 voice preview (user 2026-11-17): helpers for the index of recorded voice lines, pure standard C++ (native tests).
// Voice lines live at Sound\Voice\<plugin>\<voice type editor ID>\<topic>_<info form ID>_<response>.fuz, loose or in a
// BSA. The spike (docs/VOICE-PREVIEW-SPIKE-0772.md) showed the game plays the packed .fuz straight from that path.
namespace NPCB::VoiceFiles
{
    inline std::string Lower(std::string_view text)
    {
        std::string out(text);
        for (auto& c : out) { if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); } }
        return out;
    }

    // "sound\voice\skyrim.esm\femaleuniquedelphine" -> plugin "skyrim.esm", voice "femaleuniquedelphine" (either slash).
    inline bool SplitFolder(std::string_view folder, std::string& plugin, std::string& voice)
    {
        auto f = Lower(folder);
        for (auto& c : f) { if (c == '/') { c = '\\'; } }
        constexpr std::string_view prefix = "sound\\voice\\";
        if (f.rfind(prefix, 0) != 0) { return false; }
        const auto rest = f.substr(prefix.size());
        const auto slash = rest.find('\\');
        if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size() || rest.find('\\', slash + 1) != std::string::npos) { return false; }
        plugin = rest.substr(0, slash);
        voice = rest.substr(slash + 1);
        return true;
    }

    // 0.7.75: "Data/Sound/Voice/x.esp/v" -> "Sound/Voice/x.esp/v" (text only, either slash, any case; a leading "./" too).
    inline std::string BelowData(std::string_view path)
    {
        std::string p(path);
        for (auto& c : p) { if (c == '\\') { c = '/'; } }
        while (p.rfind("./", 0) == 0) { p.erase(0, 2); }
        if (p.size() > 5 && Lower(p.substr(0, 5)) == "data/") { p.erase(0, 5); }
        return p;
    }

    inline bool IsAudio(std::string_view file)
    {
        const auto f = Lower(file);
        return f.size() > 4 && (f.ends_with(".fuz") || f.ends_with(".xwm") || f.ends_with(".wav"));
    }

    // Lines worth previewing: everyday ones first ("dialoguegeneric", "hello"), then any other.
    inline bool Everyday(std::string_view file)
    {
        const auto f = Lower(file);
        return f.rfind("dialoguege", 0) == 0 || f.find("hello") != std::string::npos || f.rfind("dialoguefollower", 0) == 0;
    }

    // Size window for a short spoken line (.fuz holds lip data + xWMA): skips breaths and grunts, and long speeches.
    inline bool PreviewSize(std::uint32_t bytes) { return bytes >= 6000 && bytes <= 60000; }

    // "<topic>_<8 hex info form ID>_<response number>.fuz" -> form ID and response number (1-based).
    inline bool ParseLine(std::string_view file, std::uint32_t& formID, int& response)
    {
        const auto dot = file.rfind('.');
        if (dot == std::string_view::npos) { return false; }
        const auto stem = file.substr(0, dot);
        const auto last = stem.rfind('_');
        if (last == std::string_view::npos || last < 9) { return false; }
        const auto number = stem.substr(last + 1);
        const auto id = stem.substr(last - 8, 8);
        if (stem[last - 9] != '_' || number.empty() || number.size() > 2) { return false; }
        int n = 0;
        for (const char c : number) { if (c < '0' || c > '9') { return false; } n = n * 10 + (c - '0'); }
        std::uint32_t value = 0;
        for (const char c : id) {
            value <<= 4;
            if (c >= '0' && c <= '9') { value |= static_cast<std::uint32_t>(c - '0'); }
            else if (c >= 'a' && c <= 'f') { value |= static_cast<std::uint32_t>(c - 'a' + 10); }
            else if (c >= 'A' && c <= 'F') { value |= static_cast<std::uint32_t>(c - 'A' + 10); }
            else { return false; }
        }
        if (n < 1 || value == 0) { return false; }
        formID = value;
        response = n;
        return true;
    }
}
