#pragma once

// The upstream header expects these standard declarations from its consumer.
#include <atomic>
#include <cstdarg>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
namespace RE { class InputEvent; }

// Keep upstream code unmodified. Project warnings remain errors.
#pragma warning(push, 0)
#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include <SKSEMenuFramework.h>
#pragma warning(pop)

namespace NPCB::Framework
{
    using Resolve = FARPROC (*)(HMODULE, const char*);
    [[nodiscard]] bool Available(HMODULE module, Resolve resolve) noexcept;
    [[nodiscard]] bool Subscribe(SKSEMenuFramework::Model::EventCallback callback);
}