#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

// 1.1.0-test18 (item 131): moves one preset folder by copying its files, reading the copies back, and only then removing
// the old ones. Never by renaming the folder: Mod Organizer's virtual file system (usvfs) loses track of a folder that
// was renamed. Measured with its own usvfs_x64.dll (reports/usvfs-preset-folders-test18.txt): after one folder rename the
// file in it can still be read by name, but the folder can no longer be listed, moved ("The system cannot find the path
// specified", the failed delete of test17) or made again. Copying has none of that, in the same session too.
// Two rules: the files are never in fewer than one complete place, and ok is only true when the old preset.txt is gone.
// Pure standard C++ (no game headers), so the native tests cover it, also under the failing cases.
namespace NPCB::PresetMove
{
    namespace fs = std::filesystem;

    struct Result
    {
        bool ok = false;
        std::string detail;   // why it failed, or what was left behind (for the log)
    };

    // The two file operations a test can make fail.
    struct Ops
    {
        std::function<bool(const fs::path&, std::error_code&)> remove =
            [](const fs::path& file, std::error_code& error) { return fs::remove(file, error); };
        std::function<bool(const fs::path&, const std::string&)> write = [](const fs::path& file, const std::string& bytes) {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.close();
            return !out.fail();
        };
    };

    inline constexpr std::uintmax_t kMaxFile = 64ull * 1024 * 1024; // the same limit as everywhere else for preset files

    inline bool ReadAll(const fs::path& file, std::string& bytes)
    {
        std::error_code error;
        const auto size = fs::file_size(file, error);
        if (error || size > kMaxFile) { return false; }
        std::ifstream in(file, std::ios::binary);
        if (!in) { return false; }
        bytes.assign(std::istreambuf_iterator<char>(in), {});
        return !in.bad() && bytes.size() == size;
    }

    // Every file below the folder (paths relative to it), and its sub-folders, deepest last. False = not all of it could
    // be listed, and then nothing may be removed.
    inline bool ListAll(const fs::path& folder, std::vector<fs::path>& files, std::vector<fs::path>& folders)
    {
        std::error_code error;
        fs::recursive_directory_iterator it(folder, error);
        for (const fs::recursive_directory_iterator end; !error && it != end; it.increment(error)) {
            std::error_code entry;
            const auto relative = it->path().lexically_relative(folder);
            if (it->is_directory(entry)) { folders.push_back(relative); } else { files.push_back(relative); }
            if (entry) { return false; }
        }
        return !error && !files.empty();
    }

    // `edit` (optional): the new text of preset.txt, for a rename. The old text stays in the old folder until the new
    // folder is complete.
    inline Result MoveFolder(const fs::path& from, const fs::path& to, const std::string* edit = nullptr, const Ops& ops = {})
    {
        Result result;
        std::error_code error;
        if (fs::exists(to, error) || error) {
            result.detail = error ? "the new folder cannot be checked: " + error.message() : std::string("the new folder already exists");
            return result;
        }
        const auto gone = [](const fs::path& folder) {
            std::error_code check;
            return !fs::exists(folder / "preset.txt", check) && !std::ifstream(folder / "preset.txt", std::ios::binary);
        };

        std::vector<fs::path> files, folders;
        if (!ListAll(from, files, folders)) { result.detail = "the preset's files could not be listed"; return result; }
        if (std::find(files.begin(), files.end(), fs::path("preset.txt")) == files.end()) { result.detail = "no preset.txt"; return result; }
        std::vector<fs::path> made;
        const auto undo = [&] { // only our own copies; the preset itself is still complete in the old folder
            std::error_code ignored;
            for (auto i = made.rbegin(); i != made.rend(); ++i) { fs::remove(*i, ignored); }
            for (auto i = folders.rbegin(); i != folders.rend(); ++i) { fs::remove(to / *i, ignored); }
            fs::remove(to, ignored); // (does nothing when something else is in it)
        };
        error.clear();
        fs::create_directories(to, error);
        for (const auto& folder : folders) { if (!error) { fs::create_directories(to / folder, error); } }
        if (error) { const auto text = error.message(); undo(); result.detail = "the new folder could not be made: " + text; return result; }
        for (const auto& file : files) {
            std::string bytes, back;
            if (!ReadAll(from / file, bytes)) { undo(); result.detail = "a file could not be read"; return result; }
            if (edit && file == fs::path("preset.txt")) { bytes = *edit; }
            made.push_back(to / file);
            if (!ops.write(to / file, bytes) || !ReadAll(to / file, back) || back != bytes) {
                undo();
                result.detail = "a file could not be copied";
                return result;
            }
        }
        // preset.txt goes first: while it is there the old preset is still in the list. If it cannot go, nothing else does.
        error.clear();
        ops.remove(from / "preset.txt", error);
        if (!gone(from)) {
            const auto text = error ? error.message() : std::string("it is still there");
            std::string still;
            if (ReadAll(from / "preset.txt", still)) { undo(); } // still complete here, so the copies can go
            result.detail = "the old preset.txt could not be removed: " + text;
            return result;
        }
        for (const auto& file : files) {
            if (file == fs::path("preset.txt")) { continue; }
            error.clear();
            ops.remove(from / file, error);
            if (error) { result.detail = "left behind in the old folder: " + error.message(); }
        }
        for (auto i = folders.rbegin(); i != folders.rend(); ++i) { ops.remove(from / *i, error); }
        error.clear();
        ops.remove(from, error);
        if (error && result.detail.empty()) { result.detail = "the old, empty folder stayed: " + error.message(); }
        result.ok = true;
        return result;
    }
}
