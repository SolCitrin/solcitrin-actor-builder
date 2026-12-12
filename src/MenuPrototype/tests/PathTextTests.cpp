// 1.0.2: file names in another alphabet must never end the game. The bug only shows on a PC whose Windows code page
// cannot hold the name, so this test makes its own process behave like English Windows (code page 1252) first: the
// "ANSI code page" the C++ library asks Windows for is replaced in this program's import table.
#include "PathText.h"

#include <Windows.h>

#include <cstring>
#include <iostream>
#include <string>
#include <system_error>

namespace
{
    int failures = 0;
    void Check(bool ok, const char* what)
    {
        std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
        failures += ok ? 0 : 1;
    }

    UINT Western(UINT page) { return page == CP_ACP || page == CP_OEMCP || page == CP_THREAD_ACP ? 1252u : page; }

    decltype(&::WideCharToMultiByte) realNarrow = nullptr;
    int WINAPI Narrow(UINT page, DWORD flags, LPCWCH in, int inSize, LPSTR out, int outSize, LPCCH fallback, LPBOOL used)
    {
        return realNarrow(Western(page), flags, in, inSize, out, outSize, fallback, used);
    }

    bool Redirect(const char* function, void* replacement, void** previous)
    {
        auto* base = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(nullptr));
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (auto* import = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); import->Name; ++import) {
            auto* name = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + import->OriginalFirstThunk);
            auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->FirstThunk);
            for (; name->u1.AddressOfData; ++name, ++slot) {
                if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) { continue; }
                const auto* entry = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData);
                if (std::strcmp(entry->Name, function) != 0) { continue; }
                DWORD old = 0;
                if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) { return false; }
                *previous = reinterpret_cast<void*>(slot->u1.Function);
                slot->u1.Function = reinterpret_cast<ULONGLONG>(replacement);
                VirtualProtect(slot, sizeof(*slot), old, &old);
                return true;
            }
        }
        return false;
    }

    bool OldWayThrows(const std::filesystem::path& path)
    {
        try {
            const auto text = path.string();
            return text.empty();
        } catch (const std::system_error&) {
            return true;
        }
    }
}

int main()
{
    Check(Redirect("WideCharToMultiByte", reinterpret_cast<void*>(&Narrow), reinterpret_cast<void**>(&realNarrow)),
        "this process now converts names like English Windows");

    const std::filesystem::path plain(L"Lydia.jslot"), umlaut(L"Zoë.jslot"), chinese(L"莱迪亚.jslot"),
        cyrillic(L"Лидия.jslot"), korean(L"리디아.jslot"), star(L"Lydia ★.jslot"),
        emoji(L"Lydia \U0001F409.jslot"), half(std::wstring(L"a\xD83D") + L"b");

    Check(!OldWayThrows(plain) && !OldWayThrows(umlaut), "the old way holds Western names");
    Check(OldWayThrows(chinese) && OldWayThrows(cyrillic) && OldWayThrows(korean) && OldWayThrows(star) && OldWayThrows(emoji),
        "the old way throws on the other names (the 1.0.1 crash)");

    Check(NPCB::PathText(plain) == "Lydia.jslot", "plain name unchanged");
    Check(NPCB::PathText(umlaut) == "Zo\xC3\xAB.jslot", "umlaut as UTF-8");
    Check(NPCB::PathText(chinese) == "\xE8\x8E\xB1\xE8\xBF\xAA\xE4\xBA\x9A.jslot", "Chinese as UTF-8");
    Check(NPCB::PathText(cyrillic) == "\xD0\x9B\xD0\xB8\xD0\xB4\xD0\xB8\xD1\x8F.jslot", "Cyrillic as UTF-8");
    Check(NPCB::PathText(korean) == "\xEB\xA6\xAC\xEB\x94\x94\xEC\x95\x84.jslot", "Korean as UTF-8");
    Check(NPCB::PathText(star) == "Lydia \xE2\x98\x85.jslot", "star as UTF-8");
    Check(NPCB::PathText(emoji) == "Lydia \xF0\x9F\x90\x89.jslot", "emoji as UTF-8");
    Check(NPCB::PathText(half) == "a\xEF\xBF\xBD" "b", "half a surrogate pair becomes the replacement mark");
    Check(NPCB::PathText({}).empty(), "empty path");

    std::cout << (failures ? "FAILED" : "PASS") << '\n';
    return failures ? 1 : 0;
}
