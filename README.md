# SolCitrin Actor Builder

## Description
Actor Builder adds 20 Actors (Actor M1-M10 and F1-F10) who wait in their own backstage room, and one in-game menu to make each of them who you want: race, name, voice, class, combat style, spells, behaviour, follower status, and relationship. Since 1.1.0 they can be children too, and since 1.2.0 they can use the spells and powers of Skyrim's own NPCs rather than just the tome spells.

Send them out into the world, take them along as followers, bring them back when you are done, blow them up and revive them, set them loose in a frenzied state in town if you'd like. Change your mind later? Open the menu and change them, in the middle of your game: no Creation Kit and no restart.

Works on Skyrim 1.6.1170 and 1.7.104 with one download. Open source under the GPL-3.0.

See Install Instructions below for how to enable the mod.

**Download:** the zip on this repository's Releases page.

## Who is this for?
I wanted to create my own followers to be used in SkyrimNet, so I learned to use the CreationKit. I hated having to shut my game down and go back into the CK every time I wanted to change something about the follower, so instead I made this tool. You can create new actors and followers on the fly. I've given up even using my CK followers and swapped them all to Actor Builder.

If you're a user of SkyrimNet (other AI mods as well perhaps, I haven't tested them), this allows you to create new characters in your roleplay adventures on the fly. Want a big bad to appear? Someone from a follower's past? Want to see a character you wrote brought to life in Skyrim by AI? Spawn them, write their bio, get on with the show.

## Main features
- **One menu for all 20 Actors:** a roster, then one page per Actor. Open it from the SKSE Menu Framework window, or set a hotkey (Settings > Keys).
   - The SKSE Menu is bare bones; use for changing hotkey or bug reporting if the main menu doesn't work. An Emergency menu.
- **Race:** change an Actor's race. Vampires available, with option to remove the ugly Dawnguard vampire face.
- **Child Actors:** turn an Actor into a Nord, Imperial, Redguard or Breton child, with a child's size, face, hair and clothes. Make it an adult again and it gets its own race and face back. Children can follow you, and you choose whether they fight or run away.
   - **Children's clothes:** children wear Child's Clothes and shoes. Dress them like adopted children: trade them an outfit such as "Girl's Outfit, Green" (merchants sell these with Hearthfire, and Prince and The Pauper SE adds more). No adoption needed. "Reset Clothes" on the Follower tab puts the standard clothes back and returns the outfit they wore. Outfit mods such as Simple Outfit System work on them too.
- **Presets:** save an Actor as a preset, or capture another NPC you are looking at (Copy NPC), and load it onto an Actor. Loading copies the name, race, voice, class, combat style, spells and settings; not the face and not the outfit.
- **Name, voice, class, combat style and spells:** each voice has a short sample to listen to. An Actor's level follows yours; its health, magicka, stamina and skills grow with that level by its class.
- **NPC spells and powers:** next to the spell tomes there are two more lists, with the spells and powers that NPCs in your load order use. Teach a spell for the left hand, the right hand or both, and filter the lists by hand. Spells and powers from other mods show up too, even ones made for NPCs only.
- **Active effects:** see which spells and powers are running on an Actor, which mod each one comes from and how long it still lasts. Remove one, or clear them all when something goes wrong. Perks, racial abilities and other always-on effects stay.
- **Child voices:** the game's two child voices are in the voice list, for children and adults.
- **Behaviour and relationship:** aggression, confidence and more, and how the Actor feels about you. Actors can be recruitable and marriageable. Children cannot be married for obvious reasons.
- **Follower orders** from the menu or in dialogue: Recruit, Wait here, Follow me, Dismiss.
- **Group edit:** change several Actors at once.
- **Backstage room:** A hidden space where you can view the actors on pedestals. The Backstage Access power takes you there and back. Send Actors out, recall them, move one to you. Actors are mostly disabled when they're backstage.
- **Reset and Revive,** a Notification log, and text size and colour settings.
- **Bug report:** one button packs the logs into one .zip for you to send.
- **Prepare to uninstall:** makes a save ready for removing the mod (see Safe uninstall).
- **Built and played with in the LoreRim Modpack:** Every mod I make is currently being used in LoreRim. That means these NPCs also receive all the perks and effects that Requiem hands out.

## What the mod does not do (yet)
A lot more is planned, and you can make requests.
- No item selection for Actors: no gear, no outfits.
- No new looks: I highly recommend the NPC Preset Applier mod for giving custom looks to NPCs, it's an awesome mod.
- No new voice lines: only the game's own voices. Some voices need Missing Follower Dialogue Edit (or a similar mod) for follower lines; the voice list in the menu says which.
   - With SkyrimNet you can give a follower a unique voice that normally can't be used (like Azura, or Sheogorath), and SkyrimNet will handle the voice cloning. Yes, you can build a Sheogorath follower if you'd like.
- No level setting: Actors follow your level.
- No follower system of its own: it uses Skyrim's own follower system, and is tested with Simple Follower Framework. If you test this mod with other follower frameworks and have issues let me know. I'll look into adding support.
- 20 Actors. More can be added if players really need them.
- An Actor's inventory is not kept through Revive or Reset.
- No werewolf or Vampire Lord forms for Actors.
- Child Actors: no elf, orc, beast or vampire children, and presets can't be loaded onto a child yet.
- Adult clothes and armour are invisible on a child (the game has no child version of them). Group edit has no "Reset Clothes" or fight switch yet.
- No shouts yet.
- The NPC spells and Powers lists only hold what an NPC or a race in your load order already has. Spells and powers made just for the player are not in there.
   - An Actor needs the skill and the magicka for a spell. Some NPC spells belong to a boss and cost more than an ordinary Actor has; the menu shows what a spell needs and costs.
   - The game decides when an Actor uses something. In testing, Actors cast their new spells in fights, but left the power they were given alone.
- No controller support in the menu yet: mouse and keyboard only.
- No rebalance of Requiem's NPC stats.
- No dialogue or personality of its own: I recommend SkyrimNet for that. Not tested with other AI chat mods.
   - This is one of the only things I likely won't look into adding extra support for. I hope it works with others, but I'm not swapping to CHIM or Mantella, I apologize. They're great mods though.
   - Thank you to user tuurnbuckle for confirming that it seems to be working fine with CHIM. :)

## Known issues
- A script from another mod can put an effect back after you remove it.
- A face that turns black is repaired only if Actor Builder made that look. A look from another mod, such as NPC Preset Applier, is left alone.
- Two player reports I couldn't reproduce so far: a visible gap at the neck on dressed adult Actors, and a child Actor with a tiny head after loading a save from before that Actor was made. If you see one of these, please send me a bug report.

## One question for you
Which spell or power did you want to give an Actor, but couldn't find in the lists?

## Requirements
- Skyrim 1.6.1170 or 1.7.104 (the newest Steam version). Not tested on Skyrim SE 1.5.97 or Skyrim VR.
- SKSE64 for your game version. Tested with 2.2.6 on 1.6.1170 and 2.3.1 on 1.7.104.
- Address Library for SKSE Plugins (All in One). Tested with version 11 on 1.6.1170 and version 13 on 1.7.104.
- Prisma UI: 1.4.1 or newer on 1.6.1170; 1.5.0 or newer on 1.7.104. Tested with 1.4.1 and 1.5.1.
- SKSE Menu Framework. Tested with 3.18.
- RaceMenu. Tested with 0.4.20 on 1.6.1170 and RaceMenu Anniversary Edition 0.5.0.0 beta on 1.7.104.

## Recommended Paired Mods
- **SkyrimNet:** gives your Actors their own dialogue, personality and memories through AI. Actor Builder was built around the usage of SkyrimNet. I'd like to add features that connect the mod directly to SkyrimNet in the future but am holding off on that until I have more basic features implemented.
- **NPC Preset Applier (NPA):** gives an Actor a new face from a RaceMenu preset. I highly recommend this mod or your NPCs will all have default faces and bodies. If your actors ever look strange, wrong shape, wrong skin color, check to make sure you've removed an NPA preset then try changing them again.

### My mods
- QSNO - Quest Search and Notification Overlay: notifications are easier to read. SCAB has a lot of notifications in it. The SCAB menu also changes to match the color presets that QSNO uses.

## Compatibility
- **SkyrimNet** - Built primarily to be used with it or other AI mods (only tested with SkyrimNet).
- **Requiem** - With Requiem Auto NPC Patcher installed and its Synthesis patch generated, Actors can get the perks and abilities Requiem gives their class and race (Settings > Lists > Requiem perks for Actors). Without it, that option does nothing. Tested with Requiem 5.4.5. Current version support planned in future updates.
- **Simple Follower Framework** - Recruiting and dismissing Actors can go through it, its extra follower slots included; without it, Skyrim's own follower system is used. Tested with 1.4.1.1.
- **SeverActions** - Actor followers work with its follower tracking. Tested in LoreRim's setup.
- **NPC Preset Applier** - Reset's confirmation mentions its own Revert option. Before you turn an Actor with an NPA preset into a child, revert that preset in NPA, or the child gets the preset's size and body. Tested with 3.1.1. If you reset a SCAB and their face or skin looks wrong, check NPA's presets have been stripped from that NPC.
- **powerofthree's Tweaks** - Works with "Cast Added Spells on Load" switched on or off (both tested).
   - I disabled the setting because it caused crashes in my game. I found no significant reason to keep it turned on, but the Lorerim mod pack author says not to touch it.
- **Mods that change Skyrim's children** (RS Children Overhaul, Simple Children) - Actor Builder's child Actors take that mod's look: head, hair and skin. Without such a mod they have the game's own child look. Nothing from those mods is included.
- **Prince and The Pauper SE** - Recommended for more children's clothes. Its outfits work on Actor Builder's children without adopting them. Tested with 4.1.
- **OStim and SexLab** - While either is installed, child voices can only be given to child Actors, not to adults. There is no setting to change that.
- **Two plugins:** NPCBuilder.esp and NPCBBackstageCell.esp. Both need only Skyrim.esm. They are full plugins (not ESL flagged) and use two load order slots.
- **Lorerim** - I primarily play in Lorerim, so this has been tested and made compatible with Lorerim for my own use.

## Installation instructions
1. Install the requirements above first.
2. Install this mod with your mod manager and enable both plugins (NPCBuilder.esp and NPCBBackstageCell.esp).
3. Load a save and play normally (not during the intro, combat or a scene). Open the SKSE Menu Framework window and choose Actor Builder. A message top left says it is setting up, and another when it is ready. The 20 Actors go to the backstage room and you get the Backstage Access power.
4. Set a hotkey in Settings > Keys, if you like.

Settings and presets are kept in SKSE/Plugins/NPCB/ (with Mod Organizer 2 that lands in the overwrite folder) and apply to every save.

Tested with Mod Organizer 2. Not tested with Vortex.
Installing by hand: copy everything in the archive except README.txt into your Skyrim "Data" folder, then enable both plugins.

Safe to add mid-playthrough. To remove it mid-playthrough, follow Safe uninstall below.

Going back to an older version? First turn child Actors into adults and remove the NPC spells and powers you taught (each Actor's Spells page), then save. Older versions can't remove them.

## Safe uninstall
Actor Builder can be removed mid-playthrough if you prepare the save first. Never remove it while an Actor is your follower or your spouse.
1. Open the Actor Builder menu, go to **Settings > Help**, press **Prepare to uninstall...**, then **Prepare & close menu**.
   - If an Actor is following you, it names them and changes nothing. Dismiss them first (their page, **Dismiss**), then try again.
   - If an Actor is your spouse, it refuses. Skyrim can't undo a marriage, so either keep Actor Builder for this playthrough or accept that the marriage will be broken.
2. All Actors are sent backstage and leave the world. Save in a **new** save slot, then quit to the desktop.
3. Turn Actor Builder off in your mod manager.
4. Start the game and load that save. Skyrim warns that the save relies on content that is no longer present: choose **Yes**. Then save again in a new slot.

Changed your mind before step 3? Just keep playing: nothing needs undoing, and you can send Actors out again from the menu.

Your presets stay in SKSE/Plugins/NPCB/Presets (with Mod Organizer 2: the overwrite folder), so they are still there if you install Actor Builder again. Some leftover script data stays in the save; it is harmless.

## Bug reports
1. If you can, first turn on **Settings > Help > Logging > Detailed log**, then make the problem happen again.
2. **Settings > Help > Create bug report** packs everything needed into one .zip and shows it in Windows Explorer.
3. **Report on GitHub** opens a new issue here: drag the .zip into it. No GitHub account? Post on the bug tab of the mod page you downloaded it from, with a link to the .zip.

Your Windows user name in the paths is replaced by `<user>`, and your character's name in the crash logs by `<player>`.

## Building
Windows, Visual Studio 2022 (C++ desktop workload), Python 3 and Microsoft Edge (for the browser tests).

**The DLL.** Put the dependencies in `deps\`:

| Folder | What |
|---|---|
| `deps\CommonLibSSE-NG-v16.12.0\` | [alandtse/CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), tag v16.12.0 |
| `deps\directxtk-install\` | [DirectXTK](https://github.com/microsoft/DirectXTK), built and installed (CommonLibSSE-NG needs it) |
| `deps\spdlog-install\` | [spdlog](https://github.com/gabime/spdlog) 1.14.1, built and installed |
| `deps\headers\rapidcsv-8.84\` | [rapidcsv](https://github.com/d99kris/rapidcsv) 8.84 |
| `deps\skse\PluginAPI.h` | from [ianpatt/skse64](https://github.com/ianpatt/skse64) (`skse64/PluginAPI.h`, commit 25b7235) |
| `deps\framework\SKSEMenuFramework.h` | from [QTR-Modding/SKSE-Menu-Framework-3-API](https://github.com/QTR-Modding/SKSE-Menu-Framework-3-API) (commit 1dcb701) |
| `deps\prisma\PrismaUI_API.h` | from [PrismaUI-SKSE/framework](https://github.com/PrismaUI-SKSE/framework) (`src/PrismaUI_API.h`, commit 8594d77) |
| `deps\starters\` | the 28 starter looks: `python -I tools/beast_starters/gen_starters.py deps/starters <Skyrim.esm> "<Skyrim - Textures0.bsa>"` |

Then run `powershell -ExecutionPolicy Bypass -File tools\Build.ps1`. It builds `NPCBMenu.dll`, runs the native tests
and stages the DLL, the menu (`src/PrismaMenu`) and the starter looks in `build\menu-package\`.
`powershell -ExecutionPolicy Bypass -File tools\Test-Browser.ps1` runs the menu's browser tests
(`tests/prisma-browser.html`).

**The scripts.** Compile `src/Scripts/*.psc` with the Creation Kit's Papyrus compiler and `TESV_Papyrus_Flags.flg`,
with the script sources of Skyrim, SKSE64 and RaceMenu on the import path. `python -I tools/scrub_pex_header.py <in.pex>
<out.pex>` replaces the user and computer name the compiler writes into each .pex; put the results in
`build\pex-scrubbed\`.

**The plugins.** `NPCBuilder.esp` (with `Seq/NPCBuilder.seq` and the Actors' FaceGen files) and `NPCBBackstageCell.esp`
are not kept here: take them from the release download (edit them in xEdit or the Creation Kit) and put them in
`build\plugin-inputs\` as `tools/package_release.py` lists. `python -I tools/package_release.py` then builds the
release zip from `build\`, `src/SkyrimNetIntegration` and `packaging/1.2.0/`.

## Repository layout
| Path | What |
|---|---|
| `src/MenuPrototype/` | the SKSE plugin `NPCBMenu.dll` (C++, CMake) and its native tests |
| `src/PrismaMenu/` | the Prisma UI menu (HTML, CSS, JavaScript) |
| `src/Scripts/` | the Papyrus scripts (controller, menu bridge, dialogue fragments) |
| `src/SkyrimNetIntegration/` | the two SkyrimNet backstage filters |
| `tests/prisma-browser.html` | the menu's browser tests |
| `tools/` | build, test, starter-look, .pex header and packaging scripts |
| `packaging/1.2.0/` | the download's README.txt, licence and third-party notices |

The source keeps its first working name in places (NPC Builder, `NPCB`), for example the DLL, the plugins and the
settings folder, so that saves and settings carry over.

## Changelog
- **1.2.2:** fix: "Unlearn all" and Remove no longer take away spells and powers that another mod gave an Actor.
- **1.2.1:** children's clothes: outfits from Hearthfire and Prince and the Pauper work on child Actors without adoption, a "Reset Clothes" button, and outfit mods no longer lose a child's clothes.
- **1.2.0:** NPC spells and powers, an Active effects page and a filter by hand. Fixes: faces that turned black after a change of place, the hotkey when Prisma UI is missing, "Create bug report" pressed twice, interrupted group actions, and preset folders you renamed yourself.
- **1.1.0:** child Actors (Nord, Imperial, Redguard, Breton), child voices, and a menu that works at the mouse. Deploy and Move to player work during combat. Fixes: the SkyrimNet backstage filters load, no more floating Actors after a load, deleting a preset right after renaming it, and the first action after closing the menu.
- **1.0.2:** fixes a crash before the main menu. It happened when a RaceMenu preset, or a file directly in the Data folder, had a name with letters from another alphabet or a symbol like a star.
- **1.0.1:** fixes a rare crash at launch / on the main menu caused by how the menu's key hook was installed.
- **1.0.0:** first release.

## Licence
Copyright (C) 2026 SolCitrin.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
version. It is distributed WITHOUT ANY WARRANTY; see [LICENSE](LICENSE).

It is built with CommonLibSSE-NG, which is GPL-3.0-or-later with a Modding Exception and a Linking Exception (see that
project's `EXCEPTIONS.md`). Other parts it uses keep their own licences: spdlog (MIT), rapidcsv (BSD-3-Clause),
DirectXTK (MIT), the Prisma UI API header (its own licence), the SKSE Menu Framework API header (LGPL-2.1) and SKSE's
`PluginAPI.h` (SKSE's licence). The notices are in [THIRD-PARTY.txt](THIRD-PARTY.txt).

## Shout outs
- The Prisma UI team, whose framework draws the whole menu.
- alandtse and the CommonLibSSE-NG contributors, for the library that lets one file run on both 1.6 and 1.7.
- The SKSE team, and meh321 for Address Library.
- expired6978, for RaceMenu.
- The SKSE Menu Framework authors.
- Thanks to Alex Beals for his write-up explaining how Skyrim calculates NPC skills and stats from their class (no code of his was used).
- powerofthree, for Slayable Offspring and Savage Offspring (both open source). The code that lets child Actors be hurt and fight is adapted from them, and only touches Actor Builder's own children.
- phenderix, for PROTEUS, where this mod started. No PROTEUS file, record or code ships in this download.
- The spdlog, rapidcsv and DirectXTK authors (full notices ship next to the DLL).

## User appreciation
- Aetheriumdovakiin - suggested child Actors (1.1.0) and reported that children couldn't change clothes (1.2.1)
- trebot - reported a crash before the main menu (1.0.2)
- tuurnbuckle - confirmed it works with CHIM
