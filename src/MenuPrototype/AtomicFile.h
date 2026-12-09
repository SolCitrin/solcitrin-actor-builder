#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>

// 0.7.126 (review 0.7.125 row 6): Settings.json is written far more often since Stage L. A crash or a kill in the middle
// of an in-place write left a cut-off file, Parse then gave the defaults and the next save made that loss permanent.
// Now the text goes to "<file>.tmp" next to it (written and flushed to disk), which then replaces the old file in one
// step (MoveFileExW, replace + write through). If anything fails, the old file is left as it was. Under Mod Organizer
// the relative Data path goes through its virtual file system, which handles CreateFileW and MoveFileExW.
namespace NPCB::AtomicFile
{
    inline bool Write(const std::filesystem::path& file, const std::string& text)
    {
        auto temp = file;
        temp += L".tmp";
        const HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) { return false; }
        bool ok = true;
        std::size_t done = 0;
        while (ok && done < text.size()) {
            const auto chunk = static_cast<DWORD>(std::min<std::size_t>(text.size() - done, 1u << 20));
            DWORD written = 0;
            ok = WriteFile(handle, text.data() + done, chunk, &written, nullptr) != 0 && written == chunk;
            done += written;
        }
        ok = ok && FlushFileBuffers(handle) != 0;
        ok = CloseHandle(handle) != 0 && ok;
        if (ok) { ok = MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; }
        if (!ok) {
            std::error_code error;
            std::filesystem::remove(temp, error); // only our own half-written temp file; the old file is untouched
        }
        return ok;
    }
}
