#pragma once

#include "FrameworkAPI.h"
#include <cstdint>

namespace NPCB::Menu
{
    // Application-level test seam; exported ABI types live in the official SDK.
    using Render = SKSEMenuFramework::Model::RenderFunction;
    using RegisterPage = void (*)(const char*, Render);
    using Text = decltype(&ImGuiMCP::TextUnformatted);
    using Button = decltype(&ImGuiMCP::Button);
    using Separator = decltype(&ImGuiMCP::Separator);

    struct API
    {
        RegisterPage registerPage{};
        Text text{};
        Button button{};
        Separator separator{};
        [[nodiscard]] bool Complete() const noexcept;
    };

    [[nodiscard]] API OfficialAPI() noexcept;
    [[nodiscard]] bool Register(const API& api) noexcept;
    void __stdcall RenderOverview();
}