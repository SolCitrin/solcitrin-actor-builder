SolCitrin Actor Builder 1.2.2
=============================

Description
-----------
Twenty extra people for your Skyrim, built your way. Actor Builder adds 20 Actors (Actor M1-M10 and F1-F10) who wait
in their own backstage room, and one in-game menu to make each of them who you want: race, looks, name, voice, class,
combat style, spells, behaviour and relationship. Send them out into the world, take them along as followers, bring
them back when you are done.

Main features
-------------
- One menu for all 20 Actors: a roster, then one page per Actor.
- Race: change an Actor's race (keep the current face when only the vampire race changes).
- Child Actors: turn an Actor into a Nord, Imperial, Redguard or Breton child, with a child's size, face, hair and
  clothes, and back into the adult it was. Children can follow you; "Child can fight" on the Follower page decides
  whether they fight or run away.
- Children's clothes: children wear Child's Clothes and shoes. Dress them like adopted children: trade them an
  outfit such as "Girl's Outfit, Green" (merchants sell these with Hearthfire, and Prince and the Pauper adds more).
  No adoption needed. "Reset Clothes" on the Follower page puts the standard clothes back and returns the outfit
  they wore. Outfit mods such as Simple Outfit System work on them too. Adult clothes and armour are invisible on a
  child (the game has no child version of them).
- NPC spells and powers: two lists next to the spell tomes, with the spells and powers that NPCs in your load order
  use. Teach a spell for the left hand, the right hand or both, and filter the lists by hand.
- Active effects: see which spells and powers are running on an Actor, which mod each one comes from and how long it
  still lasts. Remove one, or clear them all. Perks, racial abilities and other always-on effects stay.
- Child voices: the game's two child voices, for children and adults.
- Presets: save an Actor as a preset, or capture another NPC you are looking at (Copy NPC), and load it onto an Actor.
  Loading copies the name, race, voice, class, combat style, spells and settings; not the face and not the outfit.
- Name, voice (with a short sample to listen to), class, combat style and spells. An Actor's level follows yours; its
  health, magicka, stamina and skills grow with that level by its class.
- Behaviour (aggression, confidence and more) and relationship with you; Actors can be recruitable and marriageable.
  Children cannot be married for obvious reasons.
- Follower orders from the menu or in dialogue: Recruit, Wait here, Follow me, Dismiss.
- Group edit: change several Actors at once.
- Backstage room: the Backstage Access power takes you there and back. Send Actors out, recall them, move one to you.
- Reset and Revive, a Notification log, text size and colour settings, a hotkey.
- Bug report: one button collects the logs into one .zip for you to send.
- Prepare to uninstall: makes a save ready for removing the mod (see below).

Requirements
------------
- Tested on: Skyrim 1.6.1170 or 1.7.104, the newest Steam version (not Skyrim SE 1.5.97, not Skyrim VR).
- SKSE64 for your game version (tested with 2.2.6 on 1.6.1170 and 2.3.1 on 1.7.104).
- Address Library for SKSE Plugins (All in One; tested with version 11 on 1.6.1170 and version 13 on 1.7.104).
- Prisma UI: 1.4.1 or newer on 1.6.1170; 1.5.0 or newer on 1.7.104 (tested with 1.4.1 and 1.5.1).
- SKSE Menu Framework (tested with 3.18).
- RaceMenu (tested with 0.4.20 on 1.6.1170 and RaceMenu Anniversary Edition 0.5.0.0 beta on 1.7.104).

Compatibility
-------------
- SkyrimNet - Built primarily to be used with it or other AI mods: give your Actors a name, race, voice and
  personality, and let the AI bring them to life. This download includes two SkyrimNet filters that keep Actors who
  are backstage out of SkyrimNet's conversations and new memories. Only tested with SkyrimNet.
- Requiem - With Requiem Auto NPC Patcher installed and its Synthesis patch generated, Actors can get the perks and
  abilities Requiem gives their class and race (Settings > Lists > Requiem perks for Actors). Without it, that option
  does nothing. Tested with Requiem 5.4.5. Current version support planned in future updates.
- Simple Follower Framework - Recruiting and dismissing Actors can go through it, its extra follower slots included;
  without it, Skyrim's own follower system is used. Tested with 1.4.1.1. Unknown how it interacts with other follower frameworks.
- SeverActions - Actor followers work with its follower tracking. Tested in LoreRim's setup.
- NPC Preset Applier - Reset's confirmation mentions its own Revert option.
  Before you turn an Actor with an NPA preset into a child, revert that preset in NPA, or the child gets the
  preset's size and body. No other link between the two. Tested
  with 3.1.1. Highly recommend this mod so you can give your actors new looks.
  If your actors ever look strange, wrong shape, wrong skin color, check to make sure you've removed an NPA preset
  then try changing them again.
- powerofthree's Tweaks - Works with "Cast Added Spells on Load" switched on or off (both tested). I disabled the setting because it caused crashes in my game. I found no significant reason to keep it turned on, but the Lorerim mod pack author says not to touch it.
- Mods that change Skyrim's children (RS Children Overhaul, Simple Children) - Actor Builder's child Actors take
  that mod's look: head, hair and skin. Without such a mod they have the game's own child look. Nothing from those
  mods is included.
- Prince and the Pauper - Recommended for more children's clothes. Its outfits work on Actor Builder's children
  without adopting them. Tested with 4.1.
- OStim and SexLab - While either is installed, child voices can only be given to child Actors, not to adults.
- Two plugins: NPCBuilder.esp and NPCBBackstageCell.esp. Both need only Skyrim.esm. They are full plugins (not ESL
  flagged) and use two load order slots.
- Lorerim: I primarily play in Lorerim, so this has been tested and made compatible with Lorerim for my own use.

Installation
------------
With a mod manager (recommended): install this archive and enable both plugins (NPCBuilder.esp and
NPCBBackstageCell.esp). Tested with Mod Organizer 2. Not tested with Vortex.

Installing by hand: copy everything in this archive except README.txt into your Skyrim "Data" folder, then enable both
plugins.

First start: load a save and play normally (not during the intro, combat or a scene). Open the SKSE Menu Framework
window and choose Actor Builder, or open the Actor Builder menu. Actor Builder sets itself up: a message top left says
it is initializing, and another when it is ready. The 20 Actors go to the backstage room and you get the Backstage
Access power. Set a hotkey in Settings > Keys.

Settings are kept in SKSE/Plugins/NPCB/ (with Mod Organizer 2 that lands in the overwrite folder) and apply to every
save.

Updating: install over the older version; existing saves keep working.
Going back to an older version? First turn child Actors into adults and remove the NPC spells and powers you taught
(each Actor's Spells page), then save. Older versions can't remove them.

Removing Actor Builder from a playthrough
-----------------------------------------
Actor Builder can be removed mid-playthrough if you prepare the save first. Never remove it while an Actor is your
follower or your spouse.

1. Open the Actor Builder menu, go to Settings > Help, press "Prepare to uninstall...", then "Prepare & close menu".
   - If an Actor is following you, it names them and changes nothing. Dismiss them first (their page, Dismiss), then
     try again.
   - If an Actor is your spouse, it refuses. Skyrim can't undo a marriage, so either keep Actor Builder for this
     playthrough or accept that the marriage will be broken.
2. All Actors leave the world. Save in a NEW save slot, then quit to the desktop.
3. Turn Actor Builder off in your mod manager.
4. Start the game and load that save. Skyrim warns that the save relies on content that is no longer present: choose
   Yes. Then save again in a new slot.

Changed your mind before step 3? Just keep playing: nothing needs undoing, and you can send Actors out again from the
menu.

Your saved NPC looks (the presets) stay in SKSE/Plugins/NPCB/Presets (with Mod Organizer 2: the overwrite folder), so
they are still there if you install Actor Builder again. Some leftover script data stays in the save; it is harmless.

Changelog
---------
1.2.2: fix: "Unlearn all" and Remove no longer take away spells and powers that another mod
gave an Actor. Only what Actor Builder taught is removed.
1.2.1: children's clothes: outfits from Hearthfire and Prince and the Pauper work on child Actors without adoption,
a "Reset Clothes" button, and outfit mods no longer lose a child's clothes.
1.2.0: NPC spells and powers, an Active effects page and a filter by hand. Fixes: faces that turned black after a
change of place, the hotkey when Prisma UI is missing, "Create bug report" pressed twice, your character's name in
bug reports, interrupted group actions, an old Survival setting in the menu, and preset folders you renamed yourself.
1.1.0: child Actors (Nord, Imperial, Redguard, Breton), child voices, and a menu that works at the mouse. Deploy
and Move to player work during combat. Fixes: the SkyrimNet backstage filters load, no more floating Actors after a
load, deleting a preset right after renaming it, and the first action after closing the menu.
1.0.2: fixes a crash before the main menu. It happened when a RaceMenu preset, or a file directly in the Data
folder, had a name with letters from another alphabet or a symbol like a star.
1.0.1: fixes a rare crash at launch / on the main menu caused by how the menu's key hook was installed.
1.0.0: first release.

Bug reports
-----------
If you can, first turn on Settings > Help > Logging > Detailed log, then make the problem happen again: the log then
holds the extra detail needed to find it. Settings > Help > Create bug report packs everything needed into one .zip and shows it in Windows Explorer. Report on
GitHub opens a new issue on Actor Builder's GitHub page: drag the .zip into it. No GitHub account? Post on the bug /
issue tab of the site you downloaded Actor Builder from, with a link to the .zip.

Source and licence
------------------
GPL-3.0-or-later (SKSE/Plugins/SolCitrinActorBuilder-LICENSE.txt). Third-party notices:
SKSE/Plugins/SolCitrinActorBuilder-THIRD-PARTY.txt. The Papyrus script sources are in Source/Scripts.
Source: https://github.com/SolCitrin/solcitrin-actor-builder

Shout outs
----------
The Prisma UI team; alandtse and the CommonLibSSE-NG contributors; the SKSE team and meh321 (Address Library); expired6978
(RaceMenu); the SKSE Menu Framework authors; phenderix for PROTEUS, where this mod started (no PROTEUS file, record or
code ships in this download).
Thanks to Alex Beals for his write-up explaining how Skyrim calculates NPC skills and stats from their class (no code of his was used).
Child damage and combat patches adapted from powerofthree's Slayable Offspring SKSE and Savage Offspring SKSE
(GPL-3.0); they only touch Actor Builder's own children.

User appreciation
-----------------
Aetheriumdovakiin - suggested child Actors (1.1.0) and reported that children couldn't change clothes (1.2.1)
trebot - reported a crash before the main menu (1.0.2)
tuurnbuckle - confirmed it works with CHIM
