// 1.2.2 (roadmap 175): which spells are removable, which powers are shown (SpellRemoval.h).
#include "SpellRemoval.h"

#include <iostream>
#include <string>

namespace
{
    namespace S = NPCB::SpellRemoval;
    int failures = 0;
    void Check(bool ok, const std::string& what)
    {
        std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
        failures += ok ? 0 : 1;
    }
}

int main()
{
    // Taught by Actor Builder (1.2.2 or any earlier version): added at runtime and in a catalog.
    Check(S::Removable(true, true, false), "a catalog spell added at runtime (taught) is removable");
    Check(S::Removable(true, false, true), "a catalog cloak's part added at runtime is removable");
    // Another mod's AddSpell: added at runtime, in no catalog. The bug of roadmap 175.
    Check(!S::Removable(true, false, false), "another mod's runtime spell (in no catalog) is NOT removable");
    // From the Actor's record or race: never added at runtime.
    Check(!S::Removable(false, true, false), "a catalog spell on the NPC's own record is NOT removable");
    Check(!S::Removable(false, false, false), "a record or race spell in no catalog is NOT removable");
    Check(!S::Removable(false, false, true), "a cloak part on the record is NOT removable");
    // Powers: hidden ones never listed, whoever gave them.
    Check(S::ShowPower(true, true), "a named power with a visible effect is shown");
    Check(!S::ShowPower(false, true), "an unnamed power is hidden");
    Check(!S::ShowPower(true, false), "a power with only hidden effects is hidden");
    Check(!S::ShowPower(false, false), "an unnamed power with only hidden effects is hidden");
    static_assert(S::Removable(true, true, false) && !S::Removable(true, false, false), "rule usable at compile time");
    std::cout << (failures ? "FAILED: " : "all passed: ") << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
