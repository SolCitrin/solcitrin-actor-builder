#include "FrameworkAPI.h"

namespace
{
    std::string page;
    SKSEMenuFramework::Model::RenderFunction renderer = nullptr;
    SKSEMenuFramework::Model::EventCallback listener = nullptr;
    int textCalls = 0;
    int buttonCalls = 0;
    int separators = 0;
    int rows = 0;
    int columns = 0;
    int deployButtons = 0;
    int moveButtons = 0;
    int recallButtons = 0;
    int renameButtons = 0;
    int inputCalls = 0;
    int enableButtons = 0;
}

// Test-only DLL. Never included in an install package or game mod directory.
extern "C"
{
    __declspec(dllexport) void AddSectionItem(const char* path,
        SKSEMenuFramework::Model::RenderFunction callback)
    {
        page = path;
        renderer = callback;
    }
    __declspec(dllexport) void igTextUnformatted(const char*, const char*) { ++textCalls; }
    __declspec(dllexport) bool igButton(const char* label, ImGuiMCP::ImVec2)
    {
        ++buttonCalls;
        const std::string name(label);
        if (name.starts_with("Deploy##")) { ++deployButtons; }
        if (name.starts_with("Move to Player##")) { ++moveButtons; }
        if (name.starts_with("Recall##")) { ++recallButtons; }
        if (name.starts_with("Rename##")) { ++renameButtons; }
        if (name == "Enable Actor Builder") { ++enableButtons; } // 0.7.84 (A1): must never be drawn
        return false;
    }
    __declspec(dllexport) void igSeparator() { ++separators; }
    __declspec(dllexport) bool igInputText(const char*, char*, std::size_t,
        ImGuiMCP::ImGuiInputTextFlags, ImGuiMCP::ImGuiInputTextCallback, void*)
    {
        ++inputCalls;
        return false;
    }
    __declspec(dllexport) bool igBeginTable(const char*, int count, ImGuiMCP::ImGuiTableFlags,
        ImGuiMCP::ImVec2, float) { return count == 4; }
    __declspec(dllexport) void igEndTable() {}
    __declspec(dllexport) void igTableSetupColumn(const char*, ImGuiMCP::ImGuiTableColumnFlags,
        float, ImGuiMCP::ImGuiID) {}
    __declspec(dllexport) void igTableHeadersRow() {}
    __declspec(dllexport) void igTableNextRow(ImGuiMCP::ImGuiTableRowFlags, float) { ++rows; }
    __declspec(dllexport) bool igTableNextColumn() { ++columns; return true; }
    __declspec(dllexport) std::int64_t RegisterEventPriority(
        SKSEMenuFramework::Model::EventCallback callback, float)
    {
        listener = callback;
        return 1;
    }
    __declspec(dllexport) void UnregisterEvent(std::int64_t) { listener = nullptr; }
    __declspec(dllexport) int CheckOfficialCalls()
    {
        if (page != "SolCitrin Actor Builder/Overview" || !renderer || !listener) {
            return 1;
        }
        listener(SKSEMenuFramework::Model::kOpenMenu);
        renderer();
        // 0.7.79 emergency page: a few lines, one separator, no roster table. 0.7.84 (A1): no Enable button; a page
        // opened before Actor Builder knows the status says it sets itself up on close (the test build has no other button).
        return textCalls >= 3 && enableButtons == 0 && separators == 1 && rows == 0 && columns == 0 ? 0 : 2;
    }
    // 0.7.79: the old prototype roster is gone: no Deploy / Move / Recall / Rename buttons and no name text box.
    __declspec(dllexport) int CheckNoRosterControls()
    {
        deployButtons = moveButtons = recallButtons = renameButtons = inputCalls = 0;
        renderer();
        return deployButtons == 0 && moveButtons == 0 && recallButtons == 0 && renameButtons == 0 && inputCalls == 0 && rows == 0 ? 0 : 3;
    }
}