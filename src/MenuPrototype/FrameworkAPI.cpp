#include "FrameworkAPI.h"
#include <memory>

namespace NPCB::Framework
{
    bool Available(HMODULE module, Resolve resolve) noexcept
    {
        if (!module || !resolve) {
            return false;
        }
        // Upstream ImGui wrappers assume an export exists before calling it.
        // Check presence only; all types/binding/calls come from upstream.
        // 0.7.79: the emergency page uses no tables and no text box any more.
        for (const char* name : {"AddSectionItem", "igTextUnformatted", "igButton",
                 "igSeparator", "RegisterEventPriority", "UnregisterEvent"}) {
            if (!resolve(module, name)) {
                return false;
            }
        }
        return true;
    }

    bool Subscribe(SKSEMenuFramework::Model::EventCallback callback)
    {
        if (!callback || !Available(GetMenuFrameworkModule(), GetProcAddress)) {
            return false;
        }
        static std::unique_ptr<SKSEMenuFramework::Model::Event> subscription;
        if (!subscription) {
            subscription = std::make_unique<SKSEMenuFramework::Model::Event>(callback, 0.0F);
        }
        return true;
    }
}