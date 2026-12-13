// 1.1.0-test18 (item 131): moving a preset's folder (rename, delete) must never lose the preset, and must never say it
// worked while the old one is still there. The failing cases are made by hand: no game and no Mod Organizer needed
// (tools/usvfs-probe runs the same header under Mod Organizer's own virtual file system).
#include "PresetMove.h"

#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace Move = NPCB::PresetMove;

namespace
{
    int failures = 0, checks = 0;
    void Check(bool ok, const char* what)
    {
        std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
        ++checks;
        failures += ok ? 0 : 1;
    }
    std::string Read(const fs::path& file)
    {
        std::ifstream in(file, std::ios::binary);
        return in ? std::string(std::istreambuf_iterator<char>(in), {}) : std::string("<none>");
    }
    void Write(const fs::path& file, const std::string& text)
    {
        std::error_code error;
        fs::create_directories(file.parent_path(), error);
        std::ofstream(file, std::ios::binary) << text;
    }
    // A preset with everything an old one can have: text, two face files, and a sub-folder a player made.
    const std::string face(200000, '\x7F');
    void Make(const fs::path& folder)
    {
        Write(folder / "preset.txt", "name=Old\r\n\x1A\0x");
        Write(folder / "face.jslot", face);
        Write(folder / "face.dds", std::string("\0\r\n\x1A", 4));
        Write(folder / "my notes" / "a.txt", "note");
    }
    bool Complete(const fs::path& folder, const std::string& text)
    {
        return Read(folder / "preset.txt") == text && Read(folder / "face.jslot") == face &&
            Read(folder / "face.dds") == std::string("\0\r\n\x1A", 4) && Read(folder / "my notes" / "a.txt") == "note";
    }
}

int main()
{
    std::error_code error;
    const auto root = fs::temp_directory_path(error) / ("scab-preset-move-" + std::to_string(std::random_device{}()));
    const std::string old = "name=Old\r\n\x1A\0x";

    Make(root / "A");
    auto r = Move::MoveFolder(root / "A", root / ".deleted" / "A 2026-12-12");
    Check(r.ok && r.detail.empty(), "delete: the folder moves");
    Check(Complete(root / ".deleted" / "A 2026-12-12", old), "delete: every file is there, byte for byte");
    Check(!fs::exists(root / "A"), "delete: the old folder is gone");

    Make(root / "A");
    const std::string renamed = "name=New\n";
    r = Move::MoveFolder(root / "A", root / "New", &renamed);
    Check(r.ok && Complete(root / "New", renamed) && !fs::exists(root / "A"), "rename: new text, the other files unchanged, the old folder gone");

    Make(root / "A");
    r = Move::MoveFolder(root / "A", root / "New");
    Check(!r.ok && Complete(root / "A", old) && Complete(root / "New", renamed), "a folder that exists is never written over");

    // The second file cannot be written: nothing is removed, and no half copy stays.
    int writes = 0;
    Move::Ops fails;
    const auto realWrite = fails.write;
    fails.write = [&](const fs::path& file, const std::string& bytes) { return ++writes != 2 && realWrite(file, bytes); };
    r = Move::MoveFolder(root / "A", root / "B", nullptr, fails);
    Check(!r.ok && writes == 2 && Complete(root / "A", old) && !fs::exists(root / "B"), "a copy fails: the preset is untouched, no half copy");

    // The write says it worked but the file is not the same.
    Move::Ops wrong;
    wrong.write = [&](const fs::path& file, const std::string& bytes) { return realWrite(file, bytes.substr(0, bytes.size() / 2)); };
    r = Move::MoveFolder(root / "A", root / "B", nullptr, wrong);
    Check(!r.ok && Complete(root / "A", old) && !fs::exists(root / "B"), "a copy that is not the same counts as failed");

    // The old preset.txt cannot be removed: reported as failed, still complete, only once in the list.
    Move::Ops stuck;
    const auto realRemove = stuck.remove;
    stuck.remove = [&](const fs::path& file, std::error_code& e) {
        if (file.filename() == "preset.txt") { e = std::make_error_code(std::errc::permission_denied); return false; }
        return realRemove(file, e);
    };
    r = Move::MoveFolder(root / "A", root / "B", nullptr, stuck);
    Check(!r.ok && !r.detail.empty() && Complete(root / "A", old) && !fs::exists(root / "B"), "the old preset.txt stays: failed, and nothing is lost");
    stuck.remove = [&](const fs::path& file, std::error_code& e) { return file.filename() == "preset.txt" ? (e.clear(), true) : realRemove(file, e); };
    r = Move::MoveFolder(root / "A", root / "B", nullptr, stuck);
    Check(!r.ok && Complete(root / "A", old) && !fs::exists(root / "B"), "a remove that only says it worked: failed too");

    // Another file stays behind (open in another program): the preset itself did move.
    Move::Ops open;
    open.remove = [&](const fs::path& file, std::error_code& e) {
        if (file.filename() == "face.dds") { e = std::make_error_code(std::errc::permission_denied); return false; }
        return realRemove(file, e);
    };
    r = Move::MoveFolder(root / "A", root / "B", nullptr, open);
    Check(r.ok && !r.detail.empty() && Complete(root / "B", old) && !fs::exists(root / "A" / "preset.txt") && fs::exists(root / "A" / "face.dds"),
        "a face file stays behind: the preset moved, the log says what is left");

    fs::create_directories(root / "Empty", error);
    r = Move::MoveFolder(root / "Empty", root / "C");
    Check(!r.ok && !fs::exists(root / "C") && fs::exists(root / "Empty"), "a folder without preset.txt is left alone");
    r = Move::MoveFolder(root / "Nothing", root / "C");
    Check(!r.ok && !fs::exists(root / "C"), "a folder that is not there");

    fs::remove_all(root, error); // this test's own temp folder
    std::cout << checks << " checks, " << (failures ? "FAILED" : "PASS") << '\n';
    return failures ? 1 : 0;
}
