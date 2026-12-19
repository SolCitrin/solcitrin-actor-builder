#pragma once
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace NPCB::Prisma::Protocol
{
    struct Command
    {
        std::uint64_t generation{}, session{};
        std::string verb;
        int slot{-1};
        std::string text;
    };

    template <class T> bool Number(std::string_view field, T& output)
    {
        const auto [end, error] = std::from_chars(field.data(), field.data() + field.size(), output);
        return !field.empty() && error == std::errc{} && end == field.data() + field.size();
    }

    // Fixed envelope, bounded input. The final field is raw UTF-8, not executable
    // JS and not split again; actor names may contain pipes and quotes.
    inline std::optional<Command> Parse(std::string_view input)
    {
        if (input.size() > 512) { return {}; } // 256 until 1.1.0-test30: a preset folder of 60 Chinese characters plus a new name
        std::string_view fields[5];
        for (int i = 0; i < 4; ++i) {
            const auto split = input.find('|');
            if (split == std::string_view::npos) { return {}; }
            fields[i] = input.substr(0, split);
            input.remove_prefix(split + 1);
        }
        fields[4] = input;
        Command command;
        if (!Number(fields[0], command.generation) || !Number(fields[1], command.session) ||
            !Number(fields[3], command.slot)) { return {}; }
        command.verb = fields[2];
        command.text = fields[4];
        if (command.verb != "poll" && command.verb != "close" && command.verb != "refresh" &&
            command.verb != "enable" && command.verb != "uninstall" && command.verb != "deploy" && command.verb != "recall" &&
            command.verb != "rename" && command.verb != "race" && command.verb != "reset" &&
            command.verb != "voice" && command.verb != "social" && command.verb != "combatstyle" && command.verb != "class" &&
            command.verb != "teachspell" && command.verb != "removespell" && command.verb != "spellcosts" &&
            command.verb != "personality" && command.verb != "survival" && command.verb != "revive" && command.verb != "resetclothes" && command.verb != "classinfo" && command.verb != "styleinfo" && command.verb != "groupaction" &&
            command.verb != "notifications" && command.verb != "presets" && command.verb != "savepreset" &&
            command.verb != "deletepreset" && command.verb != "loadpreset" &&
            command.verb != "copyinfo" && command.verb != "capturenpc" && command.verb != "renamepreset" &&
            // 0.7.56 Options page: settings, bug report, open a folder (files only, menu stays open).
            command.verb != "raceinfo" && command.verb != "perksinfo" && command.verb != "voiceinfo" && command.verb != "voiceplay" && command.verb != "voicestop" && command.verb != "voicestate" && command.verb != "hotkeycapture" && command.verb != "hotkeyclear" && command.verb != "options" && command.verb != "setoption" && command.verb != "bugreport" && command.verb != "openfolder" && command.verb != "follower" && command.verb != "vampireface" && command.verb != "childfight" &&
            command.verb != "cleareffect") { return {}; } // 1.1.0-test29: a spell's form ID, or "all"
        if (command.verb == "deploy" || command.verb == "recall" || command.verb == "rename" || command.verb == "race" ||
            command.verb == "reset" || command.verb == "voice" || command.verb == "social" || command.verb == "combatstyle" || command.verb == "class" ||
            command.verb == "teachspell" || command.verb == "removespell" || command.verb == "spellcosts" ||
            command.verb == "personality" || command.verb == "survival" || command.verb == "revive" || command.verb == "resetclothes" || command.verb == "classinfo" || command.verb == "styleinfo" || command.verb == "raceinfo" || command.verb == "perksinfo" || command.verb == "voiceinfo" || command.verb == "voiceplay" ||
            command.verb == "savepreset" || command.verb == "loadpreset" || command.verb == "follower" || command.verb == "vampireface" || command.verb == "childfight" ||
            command.verb == "cleareffect") {
            if (command.slot < 0 || command.slot >= 20) { return {}; }
        } else if (command.slot != -1 || (!command.text.empty() && command.verb != "groupaction" && command.verb != "deletepreset" &&
                       command.verb != "copyinfo" && command.verb != "capturenpc" && command.verb != "renamepreset" &&
                       command.verb != "setoption" && command.verb != "openfolder")) { return {}; }
        if ((command.verb == "groupaction" || command.verb == "savepreset" || command.verb == "loadpreset" || command.verb == "deletepreset" ||
                command.verb == "copyinfo" || command.verb == "capturenpc" || command.verb == "renamepreset" ||
                command.verb == "setoption" || command.verb == "openfolder") && command.text.empty()) { return {}; }
        if ((command.verb == "voiceplay" || command.verb == "follower" || command.verb == "vampireface" || command.verb == "childfight" ||
                command.verb == "cleareffect") && command.text.empty()) { return {}; }
        if (command.verb != "rename" && command.verb != "race" && command.verb != "voice" && command.verb != "voiceplay" && command.verb != "social" &&
            command.verb != "combatstyle" && command.verb != "class" && command.verb != "teachspell" && command.verb != "removespell" &&
            command.verb != "personality" && command.verb != "survival" && command.verb != "groupaction" &&
            command.verb != "savepreset" && command.verb != "loadpreset" && command.verb != "deletepreset" &&
            command.verb != "copyinfo" && command.verb != "capturenpc" && command.verb != "renamepreset" &&
            command.verb != "setoption" && command.verb != "openfolder" && command.verb != "follower" && command.verb != "vampireface" &&
            command.verb != "childfight" && command.verb != "cleareffect" && !command.text.empty()) { return {}; }
        return command;
    }

    inline bool Matches(const Command& command, std::uint64_t generation, std::uint64_t session)
    {
        return command.generation == generation && command.session == session;
    }

    inline std::string Quote(std::string_view value)
    {
        constexpr char hex[] = "0123456789abcdef";
        std::string result = "\"";
        for (const unsigned char c : value) {
            if (c == '"' || c == '\\') { result += '\\'; result += static_cast<char>(c); }
            else if (c < 32) { result += "\\u00"; result += hex[c >> 4]; result += hex[c & 15]; }
            else { result += static_cast<char>(c); }
        }
        result += '"';
        return result;
    }

    inline bool CanMove(std::string state, bool recall)
    {
        for (auto& c : state) { if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c + ('a' - 'A')); } }
        // Recall also re-seats a backstage NPC on its station (0.7.10); retired stay put.
        return state == "deployed" || state == "backstage" || (!recall && state == "retired");
    }
}