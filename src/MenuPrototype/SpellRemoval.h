// SpellRemoval.h - which of an Actor's spells Actor Builder may list as removable, and which powers it shows.
#pragma once

// 1.2.2 (roadmap 175): before 1.2.2 every spell added to an Actor at runtime counted as removable, so "Unlearn all" and
// Remove could take away spells and hidden switch powers another mod had given it with AddSpell. Now a spell is
// removable only when Actor Builder can have taught it: added to the Actor at runtime AND in one of Actor Builder's
// spell lists (the tome catalog or the NPC spell / power catalog), or a cloak part that comes with such a spell. Teach,
// Copy NPC and presets only ever add spells from those lists, so everything taught by 1.2.1 or earlier stays
// removable in an old save without any new saved data; Reset already used this same rule (CatalogSpellsKnown).
namespace NPCB::SpellRemoval
{
    // added: in the Actor's runtime addedSpells. inCatalog: in Actor Builder's tome or NPC catalog. cloakPart: a part
    // of a catalog cloak spell.
    constexpr bool Removable(bool added, bool inCatalog, bool cloakPart) noexcept { return added && (inCatalog || cloakPart); }

    // A power is listed only with a name and at least one visible effect, whoever gave it; one without is another
    // mod's switch. (Before 1.2.2 this ran only for powers that were not removable.)
    constexpr bool ShowPower(bool hasName, bool anyVisibleEffect) noexcept { return hasName && anyVisibleEffect; }
}
