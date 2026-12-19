Scriptname NPCBAppearance Hidden

; 0.7.11 voices. ResolveVoice: catalog key (or "Original") -> VoiceType for this NPCB actor,
; None when unknown or the wrong sex. OriginalVoice: the voice NPCBuilder.esp gave it
; (recorded at game start). VoiceName: menu key of a voice (editor ID if not in the catalog).
VoiceType Function ResolveVoice(String key, Actor npc) Global Native
VoiceType Function OriginalVoice(Actor npc) Global Native
String Function VoiceName(VoiceType voice) Global Native
; 1.1.0-test19 child voices (menu ChildVoices.h). IsChildVoice: the game's MaleChild / FemaleChild, by record.
; ChildVoiceRefusal: why this NPCB actor cannot have that voice, in one sentence, or "" (OStim or SexLab installed and not
; on a child race; your spouse; a wedding being arranged). Every way to give a voice asks it.
Bool Function IsChildVoice(VoiceType voice) Global Native
String Function ChildVoiceRefusal(Actor npc, VoiceType voice) Global Native

; 0.7.14 combat styles, same pattern. ResolveCombatStyle: catalog key (or "Original") ->
; CombatStyle, None when unknown. OriginalCombatStyle: the style NPCBuilder.esp gave the NPC.
; CombatStyleName: menu key of a style (editor ID if not in the catalog).
CombatStyle Function ResolveCombatStyle(String key, Actor npc) Global Native
CombatStyle Function OriginalCombatStyle(Actor npc) Global Native
String Function CombatStyleName(CombatStyle style) Global Native

; 0.7.15 classes. ResolveClass / OriginalClass / ClassName as for combat styles. ClassStats: the
; 18 skills (CLAS order), health, magicka and stamina the vanilla auto-calc formula gives this
; NPC with that class at its current level and race; empty when unavailable.
Class Function ResolveClass(String key, Actor npc) Global Native
Class Function OriginalClass(Actor npc) Global Native
String Function ClassName(Class cls) Global Native
Float[] Function ClassStats(Actor npc, Class cls) Global Native

; 0.7.19 spells. CatalogSpellsKnown: spells added to this NPCB actor (in game, not its record) that a
; spell tome in the load order teaches: what Reset removes. Empty for any other actor.
Spell[] Function CatalogSpellsKnown(Actor npc) Global Native

; 0.7.22 behaviour. OriginalPersonality: [aggression, confidence, morality, assistance] as the plugin
; gave this NPCB actor (recorded at game start); empty for any other actor. OtherEssentialSources: every
; reason the actor is essential/protected apart from NPCB's own aliases, in words ("" = none).
Int[] Function OriginalPersonality(Actor npc) Global Native
String Function OtherEssentialSources(Actor npc) Global Native
; 0.7.36: -1 cannot tell, 0 no leftover, 1 this NPCB base keeps an essential base flag its plugin record does
; not have (an older NPCB plugin, kept by the save) and Simple Follower Framework is not holding it.
Int Function LeftoverBaseEssential(Actor npc) Global Native
; 0.7.37: adds a line to the menu's notification log (Actor Builder's top-left messages are copied there).
Function LogNotification(String text) Global Native
; 0.7.57: shows a top-left message with the names spelled right (the DLL corrects Papyrus string casing).
Function ShowNotification(String text) Global Native
; 0.7.60: makes this Actor's Requiem perks/abilities match its class and race now (queued to the game's
; main thread; nothing when Requiem Auto NPC Patcher's files are missing or the Options switch is off).
Function SyncRequiemPerks(Actor npc) Global Native

; 0.7.41 NPC presets (files under SKSE/Plugins/NPCB/Presets, shared by every save). SavePreset writes one (faceKey =
; the face snapshot NPCB_A... or the race starter NPCB_Start_...; personality = [aggression, confidence, morality,
; assistance]) and returns the result line. PresetFields: [name, npcName, sex, race, voice, class, style, face,
; protection, aggression, confidence, morality, assistance, follower, marriage, rank, spells missing] or empty.
; PresetSpells: the preset's spells found in this load order. PresetImportFace: a NEW snapshot key with the preset's
; face ("" if it has none).
String Function SavePreset(String presetName, Actor npc, String faceKey, Int protection, Int[] personality, Bool follower, Bool marriage, Int rank) Global Native
String[] Function PresetFields(String presetId) Global Native
Spell[] Function PresetSpells(String presetId) Global Native
String Function PresetImportFace(String presetId, Actor npc) Global Native

; Native adapter only handles NPCB-owned preset paths. RaceMenu owns appearance.
String Function NewPresetKey(Actor npc) Global Native
Bool Function StagePreset(String key, Actor npc) Global Native
Bool Function HasPreset(String key) Global Native
Bool Function HasFace(Actor npc) Global Native
; 0.3.52 (menu 0.7.81): right after Actor Builder's own RaceMenu apply; and whether another tool changed the look since.
Function MarkOwnLook(Actor npc) Global Native
Bool Function LookKeptByOtherTool(Actor npc) Global Native
; 0.3.53 (menu 0.7.84): the controller tells the DLL this NPC's saved look assignment (preset key and race; "" / None =
; none) and whether it is changing the look right now. The DLL restores Actor Builder's looks after a load from this.
Function NoteLookAssignment(Actor npc, String presetKey, Race assigned, Bool applying) Global Native
; 0.3.55 (menu 0.7.92, S2 W1): the NPC shows NPCBuilder.esp's own starting face (its record's head parts and face
; sliders as recorded at game start), i.e. no other tool's look and no Actor Builder look is on it right now.
Bool Function ShowsPluginFace(Actor npc) Global Native
; Disabled no-op since 0.7.8 (running NPA's console command crashed the game). Always 0.
Int Function RevertNPA(Actor npc) Global Native
; Puts the NPC's original body skin tone (recorded from NPCBuilder.esp at game start, before
; any save loads) back when presetKey carries no skin tone of its own. Empty key = always.
Bool Function RestoreSkinTone(Actor npc, String presetKey) Global Native
; 0.3.58 (menu 0.7.95, vampires): a vampire race's own eyes (and mouth, when it differs) onto the NPC's record, as the
; game shows them on a vampire; nothing on a normal race. True = changed (the DLL rebuilds the head itself).
Bool Function ApplyRaceEyes(Actor npc) Global Native
; 0.3.58: the NPC's own eyes back onto its record before a face snapshot or another look is loaded. True = changed.
Bool Function ShowOwnEyes(Actor npc) Global Native
; 1.2.1-test3 (NPCBMenu.dll, invisible child body after a clothes token): is the body slot drawn? 0 = no 3D loaded,
; 1 = drawn, 2 = an item is worn on the body but has no 3D, 3 = nothing on the body slot. The DLL logs what it saw.
Int Function ChildBodyDrawn(Actor npc, String label) Global Native
; 0.3.59 (menu 0.7.96, fix B): the preset RaceMenu should load for presetKey on the NPC's current race: on a human, elf
; or orc vampire race an immutable copy with the race's eyes (made once), else presetKey itself.
String Function RaceLookKey(String presetKey, Actor npc) Global Native
