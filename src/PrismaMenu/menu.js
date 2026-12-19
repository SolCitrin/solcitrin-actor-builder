(function () {
  'use strict';
  var snapshot = null, selected = -1, proposal = null, pending = false, screen = 'roster';
  // 0.7.19 spells: catalog from every spell tome in the load order (sent once per opening).
  var spellTicks = {}; // 0.7.79: Teach spells tick boxes (spell id -> true)
  var spellCatalog = [], spellSlot = -1, spellView = 'known', spellPicked = '', spellListKey = '';
  // 1.1.0-test27 (design "NPC spells, powers and shouts", 2026-12-13): three lists to teach from. 'tome' is
  // spellCatalog; 'npc' and 'power' hold what an NPC or a race has in its own record (npcbNpcCatalog, once per opening).
  // spellList: the one open on an Actor's Spells tab; groupSpellList: the one on Group edit's.
  var npcCatalog = {npc: [], power: []}, spellIndex = {}, spellList = 'tome', groupSpellList = 'tome';
  // 0.7.20: NPC page tab and this NPC's spell costs ({slot, dual, costs: {id: magicka}}), fetched on demand.
  var npcTab = 'stats', spellCosts = null;
  var byId = function (id) { return document.getElementById(id); };
  // 0.7.11: [key, female, group] in the order of src/MenuPrototype/VoiceCatalog.h
  // (tools/test_voice_catalog.py keeps both equal). Group 0 = vanilla follower voices,
  // 1 = follower lines from Missing Follower Dialogue Edit, 2 = none confirmed, 3 = child voices.
  var VOICES = [
    ['MaleArgonian', 0, 0], ['MaleBrute', 0, 0], ['MaleDarkElf', 0, 0], ['MaleDrunk', 0, 0], ['MaleEvenToned', 0, 0],
    ['MaleEvenTonedAccented', 0, 0], ['MaleKhajiit', 0, 0], ['MaleNord', 0, 0], ['MaleOrc', 0, 0], ['MaleYoungEager', 0, 0],
    ['MaleBandit', 0, 1], ['MaleCommander', 0, 1], ['MaleCommoner', 0, 1], ['MaleCommonerAccented', 0, 1],
    ['MaleCondescending', 0, 1], ['MaleCoward', 0, 1], ['MaleElfHaughty', 0, 1], ['MaleForsworn', 0, 1], ['MaleGuard', 0, 1],
    ['MaleNordCommander', 0, 1], ['MaleOldGrumpy', 0, 1], ['MaleOldKindly', 0, 1], ['MaleSlyCynical', 0, 1], ['MaleSoldier', 0, 1],
    ['MaleWarlock', 0, 1], ['DLC1MaleVampire', 0, 1], ['DLC2MaleDarkElfCommoner', 0, 1], ['DLC2MaleDarkElfCynical', 0, 1],
    ['FemaleCommander', 1, 0], ['FemaleCondescending', 1, 0], ['FemaleDarkElf', 1, 0], ['FemaleEvenToned', 1, 0],
    ['FemaleOrc', 1, 0], ['FemaleSultry', 1, 0], ['FemaleYoungEager', 1, 0],
    ['FemaleArgonian', 1, 1], ['FemaleCommoner', 1, 1], ['FemaleCoward', 1, 1], ['FemaleElfHaughty', 1, 1], ['FemaleKhajiit', 1, 1],
    ['FemaleNord', 1, 1], ['FemaleOldGrumpy', 1, 1], ['FemaleOldKindly', 1, 1], ['FemaleShrill', 1, 1],
    ['DLC2FemaleDarkElfCommoner', 1, 1], ['FemaleSoldier', 1, 2], ['DLC1FemaleVampire', 1, 2],
    ['MaleChild', 0, 3], ['FemaleChild', 1, 3] // 1.1.0-test19 (item 130)
  ];
  var VOICE_GROUPS = ['Vanilla follower voices', 'Follower lines via Missing Follower Dialogue Edit or a similar mod', 'No follower lines confirmed', 'Child voices'];
  // Race (display name) -> voice suffix the menu suggests after a race change. Never applied automatically.
  var RACE_VOICES = {'Argonian': 'Argonian', 'Khajiit': 'Khajiit', 'Dark Elf': 'DarkElf', 'Orc': 'Orc', 'Nord': 'Nord', 'High Elf': 'ElfHaughty', 'Wood Elf': 'ElfHaughty'};
  // 0.7.12: voices with vanilla marriage lines (VoicesMarriage* sub-lists in Skyrim.esm)
  // plus Female Khajiit from Missing Follower Dialogue Edit 2.4.7.
  var MARRIAGE_VOICES = ['MaleEvenTonedAccented', 'MaleCommonerAccented', 'FemaleCommander', 'MaleBrute', 'MaleCoward', 'FemaleCoward',
    'FemaleShrill', 'FemaleOrc', 'MaleOrc', 'MaleDrunk', 'FemaleDarkElf', 'MaleDarkElf', 'MaleCommoner', 'FemaleCommoner', 'FemaleArgonian',
    'FemaleElfHaughty', 'FemaleEvenToned', 'FemaleNord', 'FemaleSultry', 'FemaleYoungEager', 'MaleArgonian', 'MaleCondescending',
    'MaleEvenToned', 'MaleNord', 'MaleSlyCynical', 'MaleYoungEager', 'FemaleCondescending', 'FemaleKhajiit'];
  // 0.7.14: [key, label, group, what it does] in the order of src/MenuPrototype/CombatStyleCatalog.h
  // (tools/test_combat_style_catalog.py keeps both equal). Group 0 = core list, 1 = more styles.
  var COMBAT_STYLES = [
    ['Mage', 'Mage', 0, 'Pure caster: keeps its distance and almost never melees. Needs attack spells and magicka.'],
    ['Battlemage', 'Battlemage', 0, 'Spells first, then steps in with a weapon.'],
    ['Spellsword', 'Spellsword', 0, 'Weapon and spells weighted equally high; also likes staves.'],
    ['Archer', 'Archer', 0, 'Bow first and backs off; draws a melee weapon when cornered. Needs a bow and arrows.'],
    ['Warrior', 'Warrior', 0, 'Trained, balanced melee fighter: attacks and defends.'],
    ['Champion', 'Champion (Housecarl)', 0, 'Lydia’s style: shield duelist that blocks, bashes and lands heavy power attacks.'],
    ['Tank', 'Tank', 0, 'Cautious and defensive; low aggression, shield bashes.'],
    ['Berserker', 'Berserker', 0, 'Reckless: power attacks constantly, barely defends.'],
    ['DualWielder', 'Dual wielder', 0, 'Warrior that may fight with two one-handed weapons (it needs two in its inventory).'],
    ['Rogue', 'Rogue', 0, 'Mercer Frey’s style: flanks and circles, dodges, dual wields.'],
    ['Brawler', 'Brawler', 0, 'Fists only: never draws a weapon or casts.'],
    ['Veteran', 'Veteran', 1, 'Elite, very aggressive melee (Galmar, Balgruuf, Nightingales).'],
    ['Champion2H', 'Two-handed champion', 1, 'Uthgerd’s and Stenvar’s style: heavy two-handed power attacks, holds its ground.'],
    ['Assassin', 'Assassin', 1, 'Aggressive melee assassin that dual wields.'],
    ['VampireCaster', 'Vampire caster', 1, 'Vampire mage: strongly prefers spells and staves.'],
    ['Pacifist', 'Pacifist', 1, 'Barely attacks; mostly defends itself.']
  ];
  // ---- 0.7.68 (user 2026-11-16): the load order's other classes, combat styles and voices, offered when the Options
  // switches are on. Keys "@Plugin.esp|0123AB"; labels from the DLL (editor IDs), sent once per opening. ----
  var extras = {on: {classes: false, styles: false, voices: false}, classes: {}, styles: {}, voices: [], voiceMap: {}};
  var EXTRA_VOICE_NOTE = 'Not on Actor Builder\u2019s checked list: recorded game lines (greetings, combat, follower talk) may be silent, and a unique voice can speak a few of its owner\u2019s lines.';
  function isExtraKey(key) { return typeof key === 'string' && key.charAt(0) === '@'; }
  // A full-width heading row above the first extra row of a class / style table.
  // 0.7.69 (user 2026-11-16): a yellow sentence after a row's description (records no person uses).
  function warnCell(td, text) { if (text) { var w = document.createElement('span'); w.className = 'warn-note'; w.textContent = ' ' + text; td.appendChild(w); } return td; }
  function extraHeading(body, columns, text) {
    var tr = document.createElement('tr'), td = document.createElement('td'); tr.className = 'extra-heading'; td.colSpan = columns; td.textContent = text;
    tr.appendChild(td); body.appendChild(tr);
  }
  function extraPlugin(key) { var m = /^@(.+)\|[0-9A-Fa-f]+$/.exec(key || ''); return m ? m[1] : ''; }
  function extraClassLabel(key) {
    var c = extras.classes[key];
    if (!c) return 'Class from ' + (extraPlugin(key) || 'another mod');
    return c.name && c.name !== c.label ? c.name + ' (' + c.label + ')' : c.label;
  }
  window.npcbExtras = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next !== 'object') return;
    extras = {on: next.on || {}, classes: {}, styles: {}, voices: [], voiceMap: {}};
    (Array.isArray(next.classes) ? next.classes : []).forEach(function (c) { if (Array.isArray(c) && isExtraKey(c[0])) extras.classes[c[0]] = {label: String(c[1] || c[0]), name: String(c[2] || '')}; });
    (Array.isArray(next.styles) ? next.styles : []).forEach(function (c) { if (Array.isArray(c) && isExtraKey(c[0])) extras.styles[c[0]] = {label: String(c[1] || c[0]), creature: !!c[2]}; });
    (Array.isArray(next.voices) ? next.voices : []).forEach(function (v) {
      if (!v || !isExtraKey(v.key)) return;
      var entry = {key: v.key, label: String(v.label || v.key), female: !!v.female, plugin: String(v.plugin || ''), users: String(v.users || '')};
      extras.voices.push(entry); extras.voiceMap[v.key] = entry;
    });
  };
  var COMBAT_STYLE_GROUPS = ['Combat styles', 'More combat styles'];
  function combatStyleLabel(key) {
    if (!key) return 'Unavailable';
    if (key === 'Original') return 'Original (timid commoner melee)';
    if (isExtraKey(key)) return extras.styles[key] ? extras.styles[key].label : 'Combat style from ' + (extraPlugin(key) || 'another mod');
    var entry = COMBAT_STYLES.filter(function (c) { return c[0] === key; })[0];
    return entry ? entry[1] : key;
  }
  // 0.7.15: [key, label, 18 skill weights, health/magicka/stamina weights] in the order of
  // src/MenuPrototype/ClassCatalog.h (tools/test_class_catalog.py checks both against Skyrim.esm).
  var CLASSES = [
    ['Barbarian', 'Barbarian', [1, 3, 2, 2, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0], [4, 0, 2]],
    ['Warrior', 'Warrior (one-handed)', [3, 1, 2, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0], [4, 0, 2]],
    ['Warrior2H', 'Warrior (two-handed)', [1, 3, 2, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0], [4, 0, 2]],
    ['Ranger', 'Ranger', [2, 0, 3, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0], [3, 0, 3]],
    ['Scout', 'Scout', [0, 0, 3, 0, 0, 0, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 2, 0], [2, 2, 2]],
    ['Rogue', 'Rogue', [3, 0, 1, 2, 0, 0, 2, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0], [3, 0, 3]],
    ['Thief', 'Thief', [2, 0, 2, 1, 0, 0, 3, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0], [2, 0, 4]],
    ['Assassin', 'Assassin', [3, 0, 2, 0, 0, 0, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 0, 0], [2, 1, 3]],
    ['Monk', 'Monk', [2, 0, 2, 0, 0, 0, 1, 0, 0, 2, 0, 0, 2, 0, 0, 0, 2, 0], [2, 2, 2]],
    ['Nightingale', 'Nightingale', [3, 0, 3, 0, 0, 0, 1, 0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0], [4, 0, 2]],
    ['Spellsword', 'Spellsword', [3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 2, 0], [2, 2, 2]],
    ['Witchblade', 'Witchblade', [3, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 1, 0], [3, 3, 0]],
    ['Nightblade', 'Nightblade', [2, 0, 0, 0, 0, 0, 1, 0, 0, 3, 0, 0, 2, 0, 3, 0, 0, 0], [2, 2, 2]],
    ['Sorcerer', 'Sorcerer', [2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 3, 3, 1, 0], [2, 3, 1]],
    ['Mystic', 'Mystic', [0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 3, 2, 0, 3, 1, 0], [2, 3, 1]],
    ['DestructionMage', 'Destruction mage', [0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 2, 1, 3, 0, 3, 0], [2, 4, 0]],
    ['ElementalMage', 'Elemental mage', [0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 2, 3, 0, 3, 0], [2, 4, 0]],
    ['Conjurer', 'Conjurer', [0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 3, 2, 0, 3, 0], [2, 4, 0]],
    ['Necromancer', 'Necromancer', [2, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 3, 0, 0, 3, 0], [2, 4, 0]]
  ];
  var SKILLS = ['One-handed', 'Two-handed', 'Archery', 'Block', 'Smithing', 'Heavy armor', 'Light armor', 'Pickpocket', 'Lockpicking',
    'Sneak', 'Alchemy', 'Speech', 'Alteration', 'Conjuration', 'Destruction', 'Illusion', 'Restoration', 'Enchanting'];
  function classEntry(key) { return CLASSES.filter(function (c) { return c[0] === key; })[0]; }
  function classLabel(key) {
    if (!key) return 'Unavailable';
    if (key === 'Original') return 'Original (Barbarian)';
    if (isExtraKey(key)) return extraClassLabel(key);
    var entry = classEntry(key);
    return entry ? entry[1] : key;
  }
  // Plain-words summary: the skills the class levels fastest and where its attribute points go.
  function classSummary(key) {
    var entry = classEntry(key === 'Original' ? 'Barbarian' : key);
    if (!entry) return '';
    var top = entry[2].map(function (w, i) { return [w, i]; }).filter(function (p) { return p[0] > 0; })
      .sort(function (a, b) { return b[0] - a[0] || a[1] - b[1]; }).slice(0, 4).map(function (p) { return SKILLS[p[1]]; });
    var a = entry[3], total = a[0] + a[1] + a[2];
    var share = function (w) { return Math.round(100 * w / total) + '%'; };
    return 'Best skills: ' + top.join(', ') + '. Level-up points: health ' + share(a[0]) + ', magicka ' + share(a[1]) + ', stamina ' + share(a[2]) + '.';
  }

  // ---- 0.7.29 class window (user 2026-11-08): a full page with one sortable row per class, live numbers ----
  // [what it does, suggested combat style key, extra note for the panel]; 'Original' is the Barbarian class.
  var CLASS_INFO = {
    Assassin: ['Sneaky killer: one-handed blades and a bow from the shadows, light armour.', 'Assassin'],
    Original: ['Brute in light armour: two-handed weapons first, some archery and blocking.', 'Berserker'],
    Barbarian: ['Brute in light armour: two-handed weapons first, some archery and blocking.', 'Berserker'],
    Conjurer: ['Summoner: raises atronachs and the dead, heals itself, some destruction.', 'Mage'],
    DestructionMage: ['Battle caster: fire, frost and shock, with healing to back it up.', 'Mage'],
    ElementalMage: ['Pure elemental caster; like Destruction mage with more conjuration.', 'Mage'],
    Monk: ['All-rounder: light weapons, bow, alteration and healing in equal measure.', 'Battlemage'],
    Mystic: ['Mind mage: illusion (calm, fear, invisibility) and alteration shields, no attack magic.', 'Mage',
      'The Mage style needs attack spells: teach some (Spells tab), or it fights with whatever it holds.'],
    Necromancer: ['Raises the dead and summons, heals, backs it up with a one-handed weapon.', 'Battlemage'],
    Nightblade: ['Stealthy caster: destruction magic and a blade from the shadows.', 'Spellsword'],
    Nightingale: ['Elite thief-warrior: one-handed blade and bow, light armour, a little destruction.', 'Rogue'],
    Ranger: ['Archer in light armour, with a one-handed weapon and shield up close.', 'Archer'],
    Rogue: ['Light-armoured skirmisher: one-handed blade, shield, sneaking.', 'Rogue'],
    Scout: ['Stealthy archer who patches itself up with restoration.', 'Archer'],
    Sorcerer: ['Armoured caster: destruction and illusion in heavy armour, a blade as backup.', 'Battlemage'],
    Spellsword: ['Heavy-armoured fighter mixing a one-handed weapon with destruction spells.', 'Spellsword'],
    Thief: ['Stealth first: light blades and a bow, light armour.', 'Rogue'],
    Warrior: ['Heavy-armoured soldier with sword and shield.', 'Champion'],
    Warrior2H: ['Heavy-armoured soldier with a greatsword or battleaxe.', 'Champion2H'],
    Witchblade: ['Blade and spell fighter: one-handed weapon and shield with destruction and illusion.', 'Spellsword']
  };
  var classSlot = -1, classData = null, classPicked = '', classSort = {col: 'name', dir: 1}, classAwaiting = false;
  // 0.7.79 Group Edit (user 2026-11-17: "not a fan of the dropdown menus"): the same window for the selected NPCs.
  var classGroup = null;
  function classPageLabel(key) { return key === 'Original' ? 'Barbarian (default)' : classLabel(key); }
  function bestSkills(weights) {
    return weights.map(function (w, i) { return [w, i]; }).filter(function (p) { return p[0] > 0; })
      .sort(function (a, b) { return b[0] - a[0] || a[1] - b[1]; }).slice(0, 4).map(function (p) { return SKILLS[p[1]]; });
  }
  function splitShares(a) {
    var total = a[0] + a[1] + a[2] || 1;
    return [0, 1, 2].map(function (i) { return Math.round(100 * a[i] / total); });
  }
  // Live data from the DLL when it has arrived (winning records, this NPC's numbers); the built-in catalog until then.
  function classRows() {
    var live = classData && classData.slot === classSlot && Array.isArray(classData.classes) && classData.classes.length ? classData.classes : null;
    var rows = live ? live.map(function (c) { return {key: c.key, weights: c.weights, attributes: c.attributes, stats: c.stats, record: c.name, extra: !!c.extra, users: c.users || '', creature: !!c.creature, plugin: c.plugin || ''}; }) :
      CLASSES.map(function (c) { return {key: c[0] === 'Barbarian' ? 'Original' : c[0], weights: c[2], attributes: c[3], stats: null, record: '', plugin: ''}; });
    rows.forEach(function (r) {
      var info = CLASS_INFO[r.key] || ['', ''];
      r.label = classPageLabel(r.key); r.desc = info[0]; r.pair = info[1] ? combatStyleLabel(info[1]) : ''; r.note = info[2] || '';
      r.warn = '';
      if (r.extra) {
        r.desc = r.users ? 'Used by ' + r.users + '.' : 'No NPC record uses it.';
        r.warn = r.creature ? 'Not used by any humanoid NPC: its skills may not suit a person.' : '';
        r.note = r.warn;
        r.record = '';
      }
      r.best = bestSkills(r.weights); r.split = splitShares(r.attributes);
    });
    var col = classSort.col, dir = classSort.dir;
    var value = function (r) {
      return col === 'plugin' ? String(r.plugin || '').toLowerCase() : col === 'split' ? r.split[1] : col === 'health' ? (r.stats ? r.stats[18] : 0) : col === 'magicka' ? (r.stats ? r.stats[19] : 0) :
        col === 'stamina' ? (r.stats ? r.stats[20] : 0) : col === 'pair' ? r.pair.toLowerCase() : r.label.toLowerCase();
    };
    return rows.sort(function (a, b) {
      if (a.extra !== b.extra) return a.extra ? 1 : -1; // 0.7.68: the load order's other classes below Actor Builder's own
      var x = value(a), y = value(b);
      return (x < y ? -1 : x > y ? 1 : 0) * dir || (a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1);
    });
  }
  // ---- 0.7.58 race window (user 2026-11-14: a table like the class window, with the races' base stats as the load
  // order has them). The DLL reads the race records live (raceinfo; 0.7.95: 20 rows, each vampire race right under its race); applying still asks first and closes the menu.
  var raceSlot = -1, raceData = null, racePicked = '', raceSort = {col: 'name', dir: 1};
  // 0.7.59 group edit (user 2026-11-14): the same window for the selected NPCs; Apply runs one race change after another.
  var raceGroup = null;
  var SPELL_KIND = {power: 'Power', lesser: 'Lesser power', ability: 'Ability', spell: 'Spell', other: 'Other'};
  function raceRows() {
    var live = raceData && raceData.slot === raceSlot && Array.isArray(raceData.races) ? raceData.races : [];
    var col = raceSort.col, dir = raceSort.dir;
    var value = function (r) { return col === 'name' ? String(r.name).toLowerCase() : Number(r[col]) || 0; };
    var part = function (r) { return r.child ? 2 : r.vampire ? 1 : 0; }; // 1.0.1-test7: playable, vampire, child sections
    return live.slice().sort(function (a, b) {
      if (part(a) !== part(b)) return part(a) - part(b);
      var x = value(a), y = value(b);
      return (x < y ? -1 : x > y ? 1 : 0) * dir || (String(a.name).toLowerCase() < String(b.name).toLowerCase() ? -1 : 1);
    });
  }
  function skillBonusText(r) {
    return (r.skills || []).slice().sort(function (a, b) { return b[1] - a[1] || a[0] - b[0]; })
      .map(function (s) { return '+' + s[1] + ' ' + (SKILLS[s[0] - 6] || 'skill ' + s[0]); }).join(', ');
  }
  function renderRacePage() {
    if (!snapshot || raceSlot < 0) return;
    var row = snapshot.slots[raceSlot], current = raceData && raceData.slot === raceSlot && !raceGroup ? raceData.current : '', rows = raceRows();
    byId('race-sub').textContent = raceGroup ? 'GROUP EDIT · ' + raceGroup.length + ' NPC' + (raceGroup.length === 1 ? '' : 'S') : 'SLOT ' + (raceSlot + 1) + ' · ' + (row.name || '') + ' · ' + (row.female ? 'FEMALE' : 'MALE');
    byId('race-title').textContent = raceGroup ? 'Race for the selected NPCs' : 'Race: ' + (row.name || 'NPC');
    byId('race-back').textContent = raceGroup ? '← Back to group edit' : '← Back to NPC';
    byId('race-closes').textContent = CAUTION_CLOSES;
    Array.prototype.forEach.call(byId('race-table').querySelectorAll('th button'), function (b) {
      b.className = b.getAttribute('data-sort') === raceSort.col ? 'sorted' : '';
    });
    var body = byId('race-rows'); body.textContent = '';
    if (!rows.length) { var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 7; td0.className = 'hint'; td0.textContent = raceData ? 'No race data (Actor Builder could not read the races).' : 'Loading…'; tr0.appendChild(td0); body.appendChild(tr0); }
    // 1.0.1-test7 (user 2026-12-09, suggested by Aetheriumdovakiin): three sections, each sorted on its own:
    // the playable races, then the vampire races, then Actor Builder's child races.
    var section = function (r) { return r.child ? 2 : r.vampire ? 1 : 0; }, shown = -1;
    rows.forEach(function (r) {
      if (section(r) !== shown) {
        shown = section(r);
        var hr = document.createElement('tr'), hd = document.createElement('td');
        hr.className = 'race-section'; hd.colSpan = 7; hd.textContent = ['PLAYABLE RACES', 'VAMPIRE RACES', 'CHILD RACES'][shown];
        hr.appendChild(hd); body.appendChild(hr);
      }
      var tr = document.createElement('tr'); tr.className = r.key === racePicked ? 'selected' : '';
      tr.setAttribute('data-race', r.key); pickRow(tr, 'race', r.key, r.key === racePicked); // AT-MOUSE
      setTip(tr, 'Click to see it above and get an Apply button at the mouse; double-click to go straight to the question.');
      var cell = function (text, cls) { var td = document.createElement('td'); if (cls) td.className = cls; td.textContent = text; tr.appendChild(td); return td; };
      var name = cell(raceFullName(r));
      if (r.key === current) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = 'current'; name.appendChild(t); }
      cell(skillBonusText(r)); cell(String(r.health), 'num'); cell(String(r.magicka), 'num'); cell(String(r.stamina), 'num'); cell(String(r.carry), 'num');
      cell((r.spells || []).filter(function (s) { return s.type !== 'other'; }).map(function (s) { return s.name; }).join(', '));
      body.appendChild(tr);
    });
    var picked = rows.filter(function (r) { return r.key === racePicked; })[0];
    var detail = byId('race-detail'); detail.textContent = '';
    if (!picked) return;
    // 0.7.59 (user 2026-11-14: "trim the fat"): only what the table does not show: what each power and ability does,
    // whether the NPC has it now (its current race), regeneration, unarmed damage, the record's plugin.
    var h = document.createElement('h3'); h.textContent = raceFullName(picked); detail.appendChild(h);
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; detail.appendChild(e); return e; };
    var mine = picked.key === current && !raceGroup;
    (picked.spells || []).forEach(function (s) {
      var effects = (s.effects || []).map(function (e) { return e[0] + (e[1] ? ' ' + e[1] : ''); }).join('; ');
      var now = mine && s.type === 'ability' ? (s.active ? ' \u2014 active on ' + (row.name || 'this NPC') + ' now' : ' \u2014 NOT active on ' + (row.name || 'this NPC') + ' now') : '';
      p((SPELL_KIND[s.type] || 'Other') + ': ' + s.name + (effects ? ': ' + effects : '') + now, mine && s.type === 'ability' && !s.active ? 'fail' : '');
    });
    p('Regeneration per second: health ' + picked.regen[0] + '%, magicka ' + picked.regen[1] + '%, stamina ' + picked.regen[2] + '%. Unarmed damage ' + picked.unarmed + '.' +
      (picked.plugin && picked.plugin !== 'Skyrim.esm' ? ' Record from ' + picked.plugin + '.' : ''), 'hint');
    if (isBeastKey(picked.key)) p('Beast race: armour and helmets made for men and elves may not fit.', 'hint');
    // 0.7.95 (vampires): what a vampire race adds, and that a normal race takes it away again.
    if (picked.vampire) p('Vampire race: weakness to sunlight and fire, resistance to frost, and Vampiric Drain, which grows stronger with ' + (raceGroup ? 'each NPC’s' : 'the NPC’s') + ' level. The eyes become the vampire eyes the game gives this race; the face and head stay ' + (raceGroup ? 'their' : 'its') + ' own. Picking a normal race again takes all of that away.', 'hint');
    if (!raceGroup && keepFaceOffered(raceSlot, picked.key)) p('Vampire swap: ' + (row.name || 'the NPC') + ' can keep its own face and skin: tick Keep current face when asked.', 'hint');
    if (picked.child) {
      // 1.0.1-test7: a child race keeps the voice; marriage goes off and Lover drops to Ally. 1.1.0-test16: with a child's face.
      p('Child race (Actor Builder\u2019s own): child-sized body. Marriage is turned off and Lover becomes Ally; ' + (raceGroup ? 'they' : 'it') + ' cannot be married while a child. Fights: see Child can fight on the Follower page; Reset Clothes is there too.', 'hint');
      p('Gets a plain child\u2019s face with that race\u2019s child hair, and keeps the voice (the Voice table then suggests a child voice). Picking an adult race later gives back the race and the face ' + (raceGroup ? 'each NPC' : 'the NPC') + ' had before. Not possible for your spouse or during a wedding. Save first; ' + (raceGroup ? 'each NPC' : 'the NPC') + ' must be alive and loaded nearby, outside combat or dialogue.', 'caution');
    } else p('Gets this race\u2019s plain starter face (skin, eyes, hair); class stats are recalculated for the new race. Save first; ' + (raceGroup ? 'each NPC' : 'the NPC') + ' must be alive and loaded nearby, outside combat or dialogue.', 'caution');
    warningsFirst(detail); // 0.7.88
  }
  // 0.7.95: the four beast races (Argonian, Khajiit and their vampire races) by menu key.
  function isBeastKey(key) { return /^(Argonian|Khajiit)(Vampire)?$/.test(String(key || '')); }
  // 0.7.101: a human, elf or orc vampire race (Remove the vampire face applies), and the race change's flag for it.
  function faceOptionalKey(key) { return /Vampire$/.test(String(key || '')) && !isBeastKey(key); }
  // 0.7.102: the box is in the race change question (single and Group Edit), not on the race page.
  function raceFaceFlag(key) { return faceOptionalKey(key) && !byId('noface-label').hidden && !byId('noface').disabled && byId('noface').checked ? '+noface' : ''; }
  // 0.7.103 (hub 2026-11-28): the DLL lists, per NPC, the vampire races whose normal race has no skin for that NPC in the
  // load order (vampireFaceNone); the box is not offered for them and the question says so in plain words.
  function faceMissing(slot, key) {
    var r = snapshot && snapshot.slots ? snapshot.slots[slot] : null;
    return !!r && String(r.vampireFaceNone || '').split(',').indexOf(String(key)) !== -1;
  }
  function showFaceBox(key, slots) {
    var shown = faceOptionalKey(key), missing = shown ? slots.filter(function (s) { return faceMissing(s, key); }) : [];
    var none = shown && missing.length > 0 && missing.length === slots.length;
    byId('noface-label').hidden = !shown; byId('noface').checked = false; byId('noface').disabled = none;
    var skin = raceNameOf(String(key).replace(/Vampire$/, ''));
    byId('noface-note').textContent = !missing.length ? '' : none ?
      'Remove the vampire face is not available here: the load order has no normal ' + skin + ' skin for ' + (slots.length === 1 ? 'this NPC' : 'these NPCs') + '.' :
      'Remove the vampire face is not available for ' + missing.map(slotName).join(', ') + ' (no normal ' + skin + ' skin for them in the load order); they keep the vampire face.';
    byId('noface-note').hidden = !missing.length;
  }
  // 0.7.95: Keep current face is offered only for a vampire swap: the picked race is the vampire (or normal) partner of
  // the NPC's current race, from the race window's data. 0.7.114 (user 2026-12-02): the beast pairs too (Khajiit <->
  // Khajiit vampire, Argonian <-> Argonian vampire; controller 0.3.61 snapshots the beast face). Khajiit <-> Argonian: no.
  function keepFaceOffered(slot, key) {
    var current = raceData && raceData.slot === slot ? String(raceData.current || '') : '';
    key = String(key || '');
    return !!current && current !== key && current.replace(/Vampire$/, '') === key.replace(/Vampire$/, '');
  }
  function raceNameOf(key) {
    var r = raceData && Array.isArray(raceData.races) ? raceData.races.filter(function (x) { return x.key === key; })[0] : null;
    return r ? raceFullName(r) : raceLabel(key);
  }
  // 1.1.0 (child race question): a child race's own name is just "Nord", so questions and buttons said "Nord child"; 1.1.0-test19 (item 134):
  // "Nord Child" everywhere, and the game sends that name itself (as does an Actor's own race).
  function childName(name) { return String(name).replace(/ child$/i, '') + ' Child'; }
  function raceFullName(r) { return r.child ? childName(r.name) : String(r.name); }
  function sameRace(row, picked) { return !!row.child === !!picked.child && (row.child ? childName(row.race) : String(row.race)).toLowerCase() === raceFullName(picked).toLowerCase(); }
  function raceLabelFull(key) { var r = pickedRace(key); return r ? raceFullName(r) : raceLabel(key); }
  // What the change really does, for the question (one Actor or Group Edit). A child race gives a plain child face
  // (1.1.0-test16; the own face stays stored); a child that picks an adult race gets its former race and look back first, and keeps that look when
  // the picked race IS the former one. Same facts as ChangeMenuSlotRace / ChangeMenuSlotChildRace in the controller.
  function raceQuestionText(picked, rows, group) {
    var one = !group, it = one ? 'It' : 'They', its = one ? 'its' : 'their', who = one ? (rows[0].name || 'This Actor') : 'Each of them';
    var children = rows.filter(function (r) { return r.child; }).length;
    var wait = one ? who + ' must be alive and loaded nearby, outside combat or dialogue.' :
      'They change one after another when the menu has closed. Each must be alive and loaded nearby, outside combat or dialogue; any that is not refuses and says why in the results.';
    if (picked.child) {
      return who + ' becomes a child: Actor Builder\u2019s own ' + raceFullName(picked) + ' race, with a child-sized body. ' +
        (one ? 'It gets a plain child\u2019s face' : 'Each gets a plain child\u2019s face') + ' with that race\u2019s child hair and keeps ' + its + ' voice. ' +
        (one ? 'Its own face is kept safe and comes back' : 'Their own faces are kept safe and come back') + ' when ' + (one ? 'it is an adult' : 'they are adults') + ' again. ' +
        it + ' ' + (one ? 'stays' : 'stay') + ' dressed: without children\u2019s clothes ' + (one ? 'it gets' : 'they get') + ' Child\u2019s Clothes. ' +
        'Marriage is turned off and Lover becomes Ally. Not possible for your spouse or while a wedding is being arranged. ' +
        'Picking an adult race later gives back ' + its + ' former race and own face first. Save first. ' + wait;
    }
    var text = one ? 'Changes this actor\u2019s actual race to ' + picked.name + '. Save first. ' : 'Changes their actual race to ' + picked.name + ' and recalculates their class stats. Save first. ';
    if (one && children) {
      text += who + ' is a child now and grows up: it first gets back the race and look it had before. If that race is ' + picked.name + ', it keeps that look; otherwise it then gets the ' + picked.name + ' plain starter face (skin, eyes, hair). ';
    } else {
      text += (one ? 'The NPC gets' : 'Each gets') + ' that race\u2019s plain starter face (skin, eyes, hair). ';
      if (children) text += 'A child among them first gets back the race and look it had before, and keeps that look if it already was ' + picked.name + '. ';
    }
    if (picked.vampire) {
      text += 'A vampire race also gives ' + (one ? 'the NPC' : 'them') + ' the vampire abilities: weakness to sunlight and fire, resistance to frost, and Vampiric Drain, which grows stronger with ' + its + ' level. The eyes become the vampire eyes the game gives that race. Picking a normal race again takes all of that away. ';
    } else if (rows.some(function (r) { return / vampire$/i.test(String(r.race || '')); })) text += (one ? 'Its' : 'Their') + ' vampire abilities and vampire eyes go away. ';
    return text + wait;
  }
  function openRacePage(slot, group) {
    if (pending || !snapshot) return;
    raceGroup = group || null;
    raceSlot = slot; racePicked = ''; raceSort = {col: 'name', dir: 1};
    byId('race-feedback').textContent = '';
    showScreen('race'); renderRacePage();
    send('raceinfo', slot);
  }
  function closeRacePage() {
    var group = raceGroup; raceSlot = -1; raceGroup = null;
    if (group) { if (groupMode) { showScreen('groupedit'); renderDetails(); renderGroupEdit(); } } else { showScreen('npc'); renderDetails(); }
  }
  // Group race change: NPCs already of that race are skipped (named in the results); the rest change one after another
  // after the menu closes. An NPC that is not loaded nearby refuses, and its line in the results says why.
  function applyGroupRace() {
    var picked = raceRows().filter(function (r) { return r.key === racePicked; })[0];
    if (!picked || !raceGroup) return;
    var rows = raceGroup.map(function (i) { return snapshot.slots[i]; });
    // 1.0.1-test12 (item 118, user test11 C3): a Nord child's race is also named "Nord", so the name alone said "already
    // Nord" for ten Nord children. A child race never counts as its adult race (the slot's live child flag must match too).
    var same = rows.filter(function (r) { return sameRace(r, picked); });
    var doable = rows.filter(function (r) { return same.indexOf(r) === -1 && r.canRace; });
    groupConfirm('Change ' + doable.length + ' NPC' + (doable.length === 1 ? '' : 's') + ' to ' + raceFullName(picked) + '?',
      raceQuestionText(picked, doable, true),
      '', function () {
        var face = raceFaceFlag(picked.key); // 0.7.102: the question's box, read when confirmed
        closeRacePage();
        same.forEach(function (r) { addResult(slotName(r.index) + ': already ' + raceFullName(picked) + '.'); });
        groupAction('3:' + picked.key + face, 'Change race to ' + raceFullName(picked), doable, rows.filter(function (r) { return same.indexOf(r) === -1; }));
      });
    showFaceBox(picked.key, doable.map(function (r) { return r.index; }));
    if (mousePop) placeQuestion(mousePop, mousePopBox()); // AT-MOUSE: the tick box made it taller
  }
  window.npcbRaceInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.races)) return;
    raceData = next;
    if (!racePicked && next.slot === raceSlot) racePicked = next.current || '';
    renderRacePage();
  };
  function currentClassKey(row) { return isExtraKey(row['class']) ? row['class'] : classEntry(row['class']) && row['class'] !== 'Barbarian' ? row['class'] : 'Original'; }
  // ---- 0.7.69 class window filters (user 2026-11-16: "so many classes"): search, best skills, people only. 0.7.125
  // (decision 13): kept in Settings.json as "sk:<18 skill bits>,p:<0|1>,o:<0|1>" (the search box is not kept). ----
  var SKILL_GROUPS = [['Warrior', [0, 1, 2, 3, 4, 5]], ['Thief', [6, 7, 8, 9, 10, 11]], ['Mage', [12, 13, 14, 15, 16, 17]]];
  var classFilter = {q: '', skills: {}, people: false, open: false};
  function encodeClassFilter(f) {
    var bits = 0;
    SKILLS.forEach(function (sk, i) { if (f.skills[sk]) bits |= 1 << i; });
    return 'sk:' + bits + ',p:' + (f.people ? 1 : 0) + ',o:' + (f.open ? 1 : 0);
  }
  function decodeClassFilter(text, f) {
    var o = pageFields(text), bits = Number(o.sk) || 0;
    f.skills = {}; SKILLS.forEach(function (sk, i) { if (bits & (1 << i)) f.skills[sk] = true; });
    f.people = o.p === '1'; f.open = o.o === '1';
    return f;
  }
  function saveClassFilter() { pageSend('classFilter=' + encodeClassFilter(classFilter)); }
  // 0.7.125 (decision 10): a glowing on/off chip (QSNO's .chip, lit like the Follower window's toggles) and a titled row of them.
  function chip(label, on, onClick, id) {
    var b = document.createElement('button'); b.type = 'button'; b.className = 'chip' + (on ? ' on' : ''); b.textContent = label;
    b.setAttribute('aria-pressed', on ? 'true' : 'false'); if (id) b.id = id; b.onclick = onClick;
    setTip(b, (on ? 'On: ' : 'Off: ') + 'click to ' + (on ? 'stop filtering by ' : 'filter by ') + label + '.');
    return b;
  }
  function chipRow(title, chips) {
    var line = document.createElement('div'); line.className = 'tick-row';
    var head = document.createElement('span'); head.className = 'tick-title'; head.textContent = title; line.appendChild(head);
    var box = document.createElement('div'); box.className = 'ticks chips'; line.appendChild(box);
    chips.forEach(function (c) { box.appendChild(c); });
    return line;
  }
  function classFiltersOn() { return Object.keys(classFilter.skills).filter(function (k) { return classFilter.skills[k]; }).length + (classFilter.people ? 1 : 0); }
  function classPasses(r) {
    var f = classFilter, q = String(f.q || '').trim().toLowerCase();
    if (q && (r.label + ' ' + r.desc + ' ' + (r.plugin || '')).toLowerCase().indexOf(q) === -1) return false;
    if (f.people && r.extra && r.creature) return false;
    return SKILLS.every(function (s) { return !f.skills[s] || r.best.indexOf(s) !== -1; });
  }
  function buildClassFilters() {
    var host = byId('class-filter-box'), f = classFilter; host.textContent = '';
    var rebuild = function () { saveClassFilter(); buildClassFilters(); renderClassPage(); };
    var line = document.createElement('div'); line.className = 'spell-filters';
    var search = document.createElement('input'); search.type = 'text'; search.id = 'class-search'; search.maxLength = 40; search.autocomplete = 'off'; search.spellcheck = false;
    search.value = f.q; search.oninput = function () { f.q = search.value; renderClassPage(); };
    line.appendChild(searchBox(search)); host.appendChild(line);
    var n = classFiltersOn();
    var bar = document.createElement('div'); bar.className = 'toolbar spell-filter-bar';
    var more = document.createElement('button'); more.id = 'class-more'; more.className = 'quiet' + (f.open ? ' active' : ''); // 0.7.78 lit while shown
    more.textContent = (f.open ? 'Hide filters' : 'Filters\u2026') + (n ? ' (' + n + ' on)' : '');
    more.onclick = function () { f.open = !f.open; rebuild(); };
    var clear = document.createElement('button'); clear.id = 'class-clear'; clear.className = 'quiet'; clear.textContent = 'Clear filters'; clear.disabled = !n;
    clear.onclick = function () { f.skills = {}; f.people = false; rebuild(); };
    setTip(more, f.open ? 'Hide the skill filters.' : 'Show only classes whose best skills include the skills you light up.'); // 0.7.129: item 78 gap
    setTip(clear, n ? 'Turn every filter off.' : 'No filter is on.');
    bar.appendChild(more); bar.appendChild(clear); host.appendChild(bar);
    // 0.7.129 (item 83): the count sits on the Filters row (one line less above the table).
    var count = document.createElement('span'); count.className = 'hint spell-count spell-count-inline'; count.id = 'class-count'; bar.appendChild(count);
    var panel = document.createElement('div'); panel.className = 'spell-filter-panel'; panel.id = 'class-panel'; panel.hidden = !f.open;
    var intro = document.createElement('p'); intro.className = 'hint'; intro.textContent = 'Light up skills to show only the classes whose best skills include every lit one.'; panel.appendChild(intro);
    // 0.7.125 (decision 10): glowing on/off chips instead of tick boxes.
    var tickLine = function (title, items) {
      panel.appendChild(chipRow(title, items.map(function (it) {
        var on = it[2]();
        return chip(it[1], on, function () { it[3](!on); rebuild(); }, 'class-f-' + it[0].replace(/[^A-Za-z]/g, ''));
      })));
    };
    SKILL_GROUPS.forEach(function (g) {
      tickLine(g[0], g[1].map(function (i) {
        var s = SKILLS[i];
        return [s, s, function () { return !!f.skills[s]; }, function (on) { if (on) f.skills[s] = true; else delete f.skills[s]; }];
      }));
    });
    tickLine('Only', [['people', 'Hide classes no person uses', function () { return f.people; }, function (on) { f.people = on; }]]);
    host.appendChild(panel);
  }
  // Class preview pages (0.7.128): [title, skill indexes]; SKILL_GROUPS order is Combat, Magic, Stealth.
  var PREVIEW_PAGES = [['Warrior stats', [0, 1, 2, 3, 4, 5]], ['Thief stats', [6, 7, 8, 9, 10, 11]], ['Mage stats', [12, 13, 14, 15, 16, 17]]];
  var classPreviewPage = 0;
  function classPreview(picked, now, page, paged) {
    var wrap = document.createElement('div'); wrap.className = 'cpreview-page';
    var head = document.createElement('div'); head.className = 'cpreview-head';
    var title = document.createElement('p'); title.className = paged ? 'cpreview-title' : 'eyebrow'; title.textContent = PREVIEW_PAGES[page][0] + ': now → ' + picked.label;
    if (paged) {
      var turn = function (step) { classPreviewPage = (classPreviewPage + step + 3) % 3; renderClassPage(); };
      var prev = button('‹', false, function () { turn(-1); }), next = button('›', false, function () { turn(1); });
      prev.className = next.className = 'quiet'; prev.id = 'class-preview-prev'; next.id = 'class-preview-next';
      setTip(prev, 'Previous page (' + PREVIEW_PAGES[(page + 2) % 3][0] + ')'); setTip(next, 'Next page (' + PREVIEW_PAGES[(page + 1) % 3][0] + ')');
      // 0.7.129 (item 83, pic 3): no page dots; the title takes the free width, so › stays at the table's right edge.
      head.appendChild(prev); head.appendChild(title); head.appendChild(next);
    } else head.appendChild(title);
    wrap.appendChild(head);
    var table = document.createElement('table'); table.className = 'cpreview'; table.setAttribute('data-page', String(page));
    var names = SKILLS.concat(['Health', 'Magicka', 'Stamina']);
    var line = function (indexes, cls) {
      var tr = document.createElement('tr'); if (cls) tr.className = cls;
      indexes.forEach(function (i) {
        var a = document.createElement('td'), b = document.createElement('td'); a.className = 'lab'; a.textContent = names[i];
        var with_ = picked.stats[i], was = now ? now[i] : null;
        b.textContent = (was === null ? '' : was + ' → ') + with_;
        if (was !== null && with_ !== was) b.className = with_ > was ? 'up' : 'down';
        tr.appendChild(a); tr.appendChild(b);
      });
      table.appendChild(tr);
    };
    var skills = PREVIEW_PAGES[page][1];
    line([18, 19, 20], 'hms'); line(skills.slice(0, 3)); line(skills.slice(3, 6));
    wrap.appendChild(table);
    return wrap;
  }
  function renderClassPage() {
    if (!snapshot || classSlot < 0) return;
    var row = snapshot.slots[classSlot], current = classGroup ? '' : currentClassKey(row), allRows = classRows();
    // 0.7.69 filters; the current and the picked class always stay listed.
    var rows = allRows.filter(function (r) { return r.key === current || r.key === classPicked || classPasses(r); });
    if (byId('class-count')) byId('class-count').textContent = 'Showing ' + rows.length + ' of ' + allRows.length + ' classes.';
    byId('class-sub').textContent = classGroup ? 'GROUP EDIT · ' + classGroup.length + ' NPC' + (classGroup.length === 1 ? '' : 'S') + ' · NUMBERS FOR ' + String(row.name || 'SLOT ' + (classSlot + 1)).toUpperCase() :
      'SLOT ' + (classSlot + 1) + ' · ' + (row.name || '') + (classData && classData.slot === classSlot ? ' · LEVEL ' + classData.level : '');
    byId('class-title').textContent = classGroup ? 'Class for the selected NPCs' : 'Class: ' + (row.name || 'NPC');
    byId('class-back').textContent = classGroup ? '\u2190 Back to group edit' : '\u2190 Back to NPC';
    Array.prototype.forEach.call(byId('class-table').querySelectorAll('th button'), function (b) {
      b.className = b.getAttribute('data-sort') === classSort.col ? 'sorted' : '';
    });
    var body = byId('class-rows'); body.textContent = '';
    var headed = false;
    rows.forEach(function (r) {
      if (r.extra && !headed) { headed = true; extraHeading(body, 9, extras.on.classes ? 'Other classes in your load order (Settings → Lists → Show all classes)' : 'Its current class, from another mod'); }
      var tr = document.createElement('tr'); tr.className = r.key === classPicked ? 'selected' : '';
      pickRow(tr, 'class', r.key, r.key === classPicked);
      setTip(tr, 'Click to compare it above and get an Apply button at the mouse; double-click to apply it.');
      var cell = function (text, cls) { var td = document.createElement('td'); if (cls) td.className = cls; td.textContent = text; tr.appendChild(td); return td; };
      var name = cell(r.label);
      if (r.key === current) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = 'current'; name.appendChild(t); }
      warnCell(cell(r.desc), r.warn); cell(r.best.join(', '));
      cell('H ' + r.split[0] + '% · M ' + r.split[1] + '% · S ' + r.split[2] + '%');
      cell(r.stats ? String(r.stats[18]) : '…', 'num'); cell(r.stats ? String(r.stats[19]) : '…', 'num'); cell(r.stats ? String(r.stats[20]) : '…', 'num');
      cell(r.pair); cell(r.plugin || '');
      body.appendChild(tr);
    });
    var picked = rows.filter(function (r) { return r.key === classPicked; })[0];
    var detail = byId('class-detail'); detail.textContent = '';
    if (!picked) return;
    var h = document.createElement('h3'); h.textContent = picked.label + (picked.record && picked.record !== picked.label ? ' (game name: ' + picked.record + ')' : ''); detail.appendChild(h);
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; detail.appendChild(e); };
    p(picked.desc);
    // 0.7.129 (item 83, pic 3): on an Actor's page this is in the Class… button's tip; Group edit keeps the line.
    if (classGroup && !groupMode) p((picked.pair ? 'Suggested combat style: ' + picked.pair + ' (change it with Change combat style…; picking a class never changes the style). ' : 'Picking a class never changes the combat style. ') + 'A class grants no spells, perks or gear.', 'hint');
    if (picked.note) p(picked.note, 'caution');
    warningsFirst(detail); // 0.7.88
    var now = classData && classData.slot === classSlot && Array.isArray(classData.now) && classData.now.length === 21 ? classData.now : null;
    if (picked.stats) {
      var names = SKILLS.concat(['Health', 'Magicka', 'Stamina']);
      // 0.7.128 (user, open item 77): three preview pages, Warrior / Thief / Mage stats, each Health / Magicka / Stamina
      // first, then that group's six skills; every value "now -> with the picked class" (green higher, red lower).
      var under = byId('class-under'); under.textContent = ''; under.hidden = true;
      detail.appendChild(classPreview(picked, now, classPreviewPage, true));
      // Too narrow for the box at this text size (small screen, large text): the three pages go under the table.
      var box = detail.querySelector('table.cpreview');
      if (box && box.offsetWidth > detail.clientWidth - 8 && detail.clientWidth > 0) {
        detail.removeChild(detail.lastChild);
        var moved = document.createElement('p'); moved.className = 'hint'; moved.id = 'class-preview-moved';
        moved.textContent = 'Not enough room above the table at this text size: the Warrior, Thief and Mage numbers are under the table (scroll down).';
        detail.appendChild(moved);
        [0, 1, 2].forEach(function (page) { under.appendChild(classPreview(picked, now, page, false)); });
        under.hidden = false;
      }
      p('Base values without buffs or damage. They follow the NPC\'s level: Actor Builder recalculates them whenever it changes.', 'hint');
      // Abilities (race, blessings, other mods) add on top of the class's base values: say so, with the resulting maximum.
      var bonus = classData && classData.slot === classSlot && Array.isArray(classData.bonus) && classData.bonus.length === 21 ? classData.bonus : null;
      var gains = [];
      if (bonus) names.forEach(function (label, i) {
        if (bonus[i]) gains.push((bonus[i] > 0 ? '+' : '') + bonus[i] + ' ' + label.toLowerCase() + (i >= 18 ? ' (maximum ' + (picked.stats[i] + bonus[i]) + ' with ' + picked.label + ')' : ''));
      });
      if (gains.length) p('On top of this, ' + (row.name || 'this NPC') + '\'s abilities (race, blessings, other mods) give ' + gains.join(', ') + '. The Overview tab shows the maximum with them.', 'hint ability-note');
    }
    if (classGroup) p('The numbers are for ' + (row.name || 'the first selected NPC') + ' (the first selected NPC); each NPC gets them at its own level and race.', 'hint');
  }
  function applyClass() {
    if (classGroup) { applyGroupClass(); return; }
    byId('class-feedback').textContent = 'Working…'; classAwaiting = send('class', classSlot, classPicked); renderClassPage();
  }
  function applyGroupClass() {
    var key = classPicked, group = classGroup;
    if (!key || !group) return;
    var label = classPageLabel(key);
    var items = []; // 0.7.131 (Q-R3-2): the class table stays open after Apply
    group.forEach(function (i) {
      if (currentClassKey(snapshot.slots[i]) === key) addResult(slotName(i) + ': already has that class.');
      else items.push({verb: 'class', slot: i, text: key});
    });
    runBatch('Change class to ' + label, items, function () { renderClassPage(); });
    renderClassPage();
  }

  // ---- 0.7.73 Change voice window (user 2026-11-17: "not a fan of the dropdown menus"): one sortable row per voice of
  // this NPC's sex with who uses it, its follower lines, how many recorded lines it has, its record and plugin;
  // Play sample / Stop play a short recorded line of the selected voice (the DLL picks one, with its words). ----
  // 0.7.74: 4-6 = a voice outside Actor Builder's checked list, from the game's own follower voice lists (vanilla, MFDE, none).
  // 0.7.78 (user 2026-11-22): one wording for "no follower lines" (was "None confirmed" for Actor Builder's voices, "None found" for others).
  var VOICE_FOLLOWER = {'-1': 'As Actor Builder made it', 0: 'Vanilla follower lines', 1: 'Needs Missing Follower Dialogue Edit or a similar mod', 2: 'No follower lines found', 3: 'Actor Builder\u2019s follower lines, with recorded child answers',
    4: 'Vanilla follower lines', 5: 'Needs Missing Follower Dialogue Edit or a similar mod', 6: 'No follower lines found'};
  // 0.7.75 (full LoreRim batch 3: playing such a line crashed the game): voices whose lines all sit in a compressed archive.
  var NO_SAMPLE = 'Sample unavailable: this mod packs its voice files in a compressed archive the game can’t preview from. NPCs with this voice still speak normally.';
  var NOT_TALKABLE = 'No greetings or everyday lines recorded for this voice: an NPC with it may not be talkable (the dialogue window may not open).';
  // 0.7.78 (B5): the DLL read the game's greeting lines and their conditions: none is open to an Actor with this voice.
  var NO_GREETING = 'No greeting an Actor could say with this voice: its greetings are written for particular characters or quests. An NPC with it may not be talkable (the dialogue window may not open).';
  // 0.7.83 (unique voices): with behaviour plugin 0.3.28+ (ownLines) Actor Builder adds its own silent greeting and
  // follower lines for a voice that has none, so such a voice stays talkable and recruitable.
  var OWN_GREETING = 'No greeting of its own for an Actor: Actor Builder adds a silent greeting instead, so you can still talk to an NPC with this voice. The dialogue window opens without a spoken greeting.';
  var OWN_FOLLOWER = 'No follower lines of its own: Actor Builder adds silent follower lines instead (Follow me, Wait here, Trade, Part ways). Tick "Can be recruited" in Follower… to recruit it by dialogue. Its answers have no recorded sound.';
  // 0.7.87 (user 2026-11-24): right after a voice change the first talk sometimes showed no options (cause unproven).
  var OWN_LINES_GAP = 'If the next conversation shows no options, end it and talk again in a few seconds.';
  function ownGreeting(r) { return !!(r && r.ownLines && r.greetings === 0); }
  function ownFollower(r) { return !!(r && r.ownLines && r.recruits === 0 && r.group !== 3); }
  function talkWarning(r) {
    if (!r || r.lines < 0) return '';
    if (ownGreeting(r)) return '';
    // 0.7.78 (full LoreRim Part 2: DLC2FemaleDarkElfCommoner warned by the file names although 19 greetings fit it):
    // once the DLL has counted the greetings, that count alone decides; the file-name check is for older data.
    if (r.greetings >= 0) return r.greetings === 0 ? NO_GREETING : '';
    return r.everyday === 0 ? NOT_TALKABLE : '';
  }
  var voiceSlot = -1, voiceData = null, voicePicked = '', voiceSort = {col: 'name', dir: 1}, voiceAwaiting = false, voiceQuery = '', voiceSample = null, voiceRetry = 0;
  var voicePlaying = ''; // 1.1.0-test19: the voice whose sample is sounding ('' = none)
  var voiceGroup = null; // 0.7.74 Group Edit: {slots: [...], female: bool} while the window chooses for several NPCs
  function voiceRowLabel(v) {
    if (v.key === 'Original') return 'Original voice (as Actor Builder made it)';
    if (isExtraKey(v.key)) return v.record || voiceLabel(v.key);
    return voiceLabel(v.key);
  }
  function voiceRows() {
    var live = voiceData && voiceData.slot === voiceSlot && Array.isArray(voiceData.voices) ? voiceData.voices : [];
    var rows = live.map(function (v) {
      return {key: v.key, label: voiceRowLabel(v), record: String(v.record || ''), group: Number(v.group), plugin: String(v.plugin || ''), users: String(v.users || ''),
        lines: Number(v.lines), everyday: v.everyday === undefined ? -1 : Number(v.everyday), greetings: v.greetings === undefined ? -1 : Number(v.greetings), recruits: v.recruits === undefined ? -1 : Number(v.recruits), ownLines: v.ownLines === true, compressed: v.compressed === true, extra: Number(v.group) >= 4, child: Number(v.group) === 3, original: v.key === 'Original'};
    });
    var q = voiceQuery.trim().toLowerCase();
    if (q) rows = rows.filter(function (r) { return r.key === voicePicked || (r.label + ' ' + r.record + ' ' + r.users + ' ' + r.plugin).toLowerCase().indexOf(q) !== -1; });
    var col = voiceSort.col, dir = voiceSort.dir;
    var value = function (r) {
      return col === 'users' ? r.users.toLowerCase() : col === 'follower' ? r.group : col === 'lines' ? r.lines : col === 'record' ? r.record.toLowerCase() :
        col === 'plugin' ? r.plugin.toLowerCase() : r.label.toLowerCase();
    };
    var part = function (r) { return r.original ? 0 : r.child ? 3 : r.extra ? 2 : 1; }; // 1.1.0-test19: the child voices last
    return rows.sort(function (a, b) {
      if (part(a) !== part(b)) return part(a) - part(b);
      var x = value(a), y = value(b);
      return (x < y ? -1 : x > y ? 1 : 0) * dir || (a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1);
    });
  }
  function currentVoiceKey() {
    var cur = voiceData && voiceData.slot === voiceSlot ? voiceData.current : '';
    return voiceData && voiceData.voices.some(function (v) { return v.key === cur && v.key !== 'Original'; }) ? cur : 'Original';
  }
  function renderVoicePage() {
    if (!snapshot || voiceSlot < 0) return;
    var row = snapshot.slots[voiceSlot], rows = voiceRows();
    var current = voiceGroup ? '' : currentVoiceKey(), suggestion = voiceGroup ? '' : suggestedVoice(row);
    var n = voiceGroup ? voiceGroup.slots.length : 0, sex = row.female ? 'female' : 'male';
    byId('voice-sub').textContent = voiceGroup ? 'GROUP EDIT \u00b7 ' + n + ' ' + sex.toUpperCase() + ' NPC' + (n === 1 ? '' : 'S') : 'SLOT ' + (voiceSlot + 1) + ' \u00b7 ' + (row.name || '') + ' \u00b7 ' + (row.female ? 'FEMALE' : 'MALE');
    byId('voice-title').textContent = voiceGroup ? 'Voice for the selected ' + sex + ' NPCs' : 'Voice: ' + (row.name || 'NPC');
    byId('voice-back').textContent = voiceGroup ? '\u2190 Back to group edit' : '\u2190 Back to NPC';
    Array.prototype.forEach.call(byId('voice-table').querySelectorAll('th button'), function (b) { b.className = b.getAttribute('data-sort') === voiceSort.col ? 'sorted' : ''; });
    var body = byId('voice-rows'); body.textContent = '';
    if (!rows.length) { var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 6; td0.className = 'hint'; td0.textContent = voiceData ? 'No voice matches.' : 'Reading the voices\u2026'; tr0.appendChild(td0); body.appendChild(tr0); }
    var headed = false, childHeaded = false;
    rows.forEach(function (r) {
      if (r.extra && !headed) { headed = true; extraHeading(body, 6, extras.on.voices ? 'Other voices in your load order (Settings \u2192 Lists \u2192 Show all voices)' : 'Its current voice, from another mod'); }
      if (r.child && !childHeaded) { childHeaded = true; extraHeading(body, 6, 'Child voices'); }
      var why = r.child ? childVoiceWhyAll() : '';
      var tr = document.createElement('tr'); tr.className = (r.key === voicePicked ? 'selected' : '') + (why ? ' unused' : '');
      pickRow(tr, 'voice', r.key, r.key === voicePicked);
      if (why) tr.setAttribute('aria-disabled', 'true');
      setTip(tr, why || 'Click to see it above and get Apply and Play sample at the mouse; double-click to apply it.');
      var cell = function (text, cls) { var td = document.createElement('td'); if (cls) td.className = cls; td.textContent = text; tr.appendChild(td); return td; };
      var name = cell(r.label);
      if (r.key === current) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = 'current'; name.appendChild(t); }
      if (r.key === suggestion && r.key !== current) { var s = document.createElement('span'); s.className = 'tag'; s.textContent = 'suggested for ' + row.race; name.appendChild(s); }
      cell(r.users || (r.original ? '' : 'No named NPC'));
      cell(ownFollower(r) ? 'Actor Builder’s silent lines' : VOICE_FOLLOWER[r.group] || '');
      var lines = warnCell(cell(r.lines < 0 ? '\u2026' : String(r.lines), 'num'), talkWarning(r) ? 'no greetings: may not be talkable' : '');
      if (r.compressed) { var ns = document.createElement('span'); ns.className = 'no-sample'; ns.textContent = ' no sample'; lines.appendChild(ns); }
      cell(r.record); cell(r.plugin);
      body.appendChild(tr);
    });
    var picked = rows.filter(function (r) { return r.key === voicePicked; })[0];
    var detail = byId('voice-detail'); detail.textContent = '';
    var sample = byId('voice-sample');
    sample.hidden = !voiceSample;
    if (voiceSample) sample.textContent = voiceSample;
    if (!picked) return;
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; detail.appendChild(e); return e; };
    var h = document.createElement('h3'); h.textContent = picked.label; detail.appendChild(h);
    if (!voiceGroup) p('Current voice: ' + voiceLabel(row.voice) + '.' + (suggestion && suggestion !== current ? '\nSuggested for ' + row.race + ': ' + voiceLabel(suggestion) + '.' : ''), 'hint voice-lines');
    if (picked.users) p('Used by ' + picked.users + '.');
    if (picked.child) { // 1.1.0-test19 (item 130)
      if (childVoiceWhyAll()) p(childVoiceWhyAll(), 'caution');
      p('With a child voice there is no marriage and no Lover: Marriageable goes off and Ally is the highest relationship.', 'hint');
      p('Answers to Follow me, Wait here, Trade and Part ways are recorded lines of the game\u2019s children, put there by Actor Builder.', 'hint');
    }
    p(picked.lines < 0 ? 'Counting its recorded lines\u2026' : picked.lines ? picked.lines + ' recorded lines in your load order.' : 'No recorded lines found in your load order: this NPC would be silent in recorded dialogue.', 'hint');
    if (picked.compressed) p(NO_SAMPLE, 'danger');
    if (talkWarning(picked)) p(talkWarning(picked), 'caution');
    if (ownGreeting(picked)) p(OWN_GREETING, 'hint');
    if (ownFollower(picked)) p(OWN_FOLLOWER, 'hint');
    else if (picked.group === 1 || picked.group === 5) p('Recruiting with this voice by dialogue needs Missing Follower Dialogue Edit, or another mod that adds follower lines for this voice.', 'hint');
    else if (picked.group === 2) p('No follower lines confirmed for this voice: recruiting by dialogue may not be offered.', 'hint');
    else if (picked.group === 6) p('No follower lines found for this voice: recruiting by dialogue will not be offered.', 'hint');
    if (ownGreeting(picked) || ownFollower(picked)) p(OWN_LINES_GAP, 'caution'); // 0.7.87 (2026-11-24 test)
    if (picked.extra) p(EXTRA_VOICE_NOTE, 'caution');
    warningsFirst(detail); // 0.7.88
  }
  function openVoicePage(slot, group) {
    if (pending || !snapshot) return;
    voiceGroup = group || null;
    voiceSlot = slot; voiceData = null; voicePicked = ''; voiceSort = {col: 'name', dir: 1}; voiceQuery = ''; voiceSample = null; voicePlaying = ''; voiceRetry = 0;
    byId('voice-search').value = '';
    byId('voice-feedback').textContent = '';
    showScreen('voice'); renderVoicePage();
    send('voiceinfo', slot);
  }
  function closeVoicePage() {
    send('voicestop', -1); voicePlaying = '';
    var group = voiceGroup; voiceSlot = -1; voiceGroup = null;
    if (group) { if (groupMode) { showScreen('groupedit'); renderDetails(); renderGroupEdit(); } } else { showScreen('npc'); renderDetails(); }
  }
  function applyVoice() {
    if (voiceGroup) { applyGroupVoice(); return; }
    byId('voice-feedback').textContent = 'Working…'; voiceAwaiting = send('voice', voiceSlot, voicePicked); renderVoicePage();
  }
  // The line is said by the game itself; the menu stays open. Another sample, or leaving the page, stops it.
  function playVoice() { if (send('voiceplay', voiceSlot, voicePicked)) { voiceSample = 'Loading a line…'; voicePlaying = voicePicked; } renderVoicePage(); }
  // 1.1.0-test19: while a sample plays, Play sample in the small box is Stop (no buttons on the left since test18).
  function stopVoice() { if (!send('voicestop', -1)) return; sampleEnded(); }
  function sampleEnded() { voicePlaying = ''; if (voiceSample) voiceSample = voiceSample.replace(/^Playing: /, 'Played: ').replace(/^(Playing a sample line|Loading a line).*$/, ''); renderVoicePage(); }
  function sampleButton() { if (voicePlaying === voicePicked) stopVoice(); else playVoice(); }
  // The game is asked now and then whether the line is still sounding, so Stop goes away by itself at the end.
  var sampleTimer = 0;
  function watchSample() {
    clearTimeout(sampleTimer);
    sampleTimer = setTimeout(function () { if (voicePlaying && screen === 'voice') { send('voicestate', -1); watchSample(); } }, 700);
  }
  window.npcbVoiceState = function (data) { if (voicePlaying && String(data) === '0') sampleEnded(); };
  // Why this Actor cannot have a child voice ('' = it can); the same rules as ChildVoices.h, which has the last word (a
  // wedding being arranged is only known there). For Group edit: the reason only when none of them can.
  function isChildVoice(key) { return key === 'MaleChild' || key === 'FemaleChild'; }
  function childVoiceWhy(row) {
    var s = savedSocial(row);
    if (snapshot.adultScenes && !row.child) return 'Child voices are not available for adults while OStim or SexLab is installed.';
    return s && s.married ? 'Your spouse cannot get a child voice.' : '';
  }
  function childVoiceWhyAll() {
    var whys = (voiceGroup ? voiceGroup.slots : [voiceSlot]).map(function (i) { return childVoiceWhy(snapshot.slots[i]); });
    return whys.every(function (w) { return !!w; }) ? whys[0] : '';
  }
  // 0.7.74 Group Edit: the picked voice for every selected NPC of that sex (one after another, like before).
  function applyGroupVoice() {
    var key = voicePicked, group = voiceGroup;
    if (!key || !group) return;
    var label = (voiceRows().filter(function (r) { return r.key === key; })[0] || {label: key}).label;
    var items = []; // 0.7.131 (Q-R3-2): stays open
    group.slots.forEach(function (i) {
      if (snapshot.slots[i].voice === key) addResult(slotName(i) + ': already has that voice.');
      else if (isChildVoice(key) && childVoiceWhy(snapshot.slots[i])) addResult(slotName(i) + ': ' + childVoiceWhy(snapshot.slots[i]) + ' No voice changed.', 'fail');
      else items.push({verb: 'voice', slot: i, text: key});
    });
    runBatch('Change voice to ' + label, items, function () { renderVoicePage(); });
    renderVoicePage();
  }
  window.npcbVoiceInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.voices) || next.slot !== voiceSlot) return;
    voiceData = next;
    if (!voicePicked && !voiceGroup) {
      var row = snapshot ? snapshot.slots[voiceSlot] : null, suggestion = row ? suggestedVoice(row) : '', current = currentVoiceKey();
      voicePicked = suggestion && suggestion !== current && next.voices.some(function (v) { return v.key === suggestion; }) ? suggestion : current;
    }
    renderVoicePage();
    // The DLL reads the game's voice files once, in the background: ask again until the line counts are there.
    if (next.indexing && voiceRetry < 20) { voiceRetry++; setTimeout(function () { if (voiceSlot === next.slot && screen === 'voice') send('voiceinfo', voiceSlot); }, 1500); }
  };
  window.npcbVoicePlayed = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next !== 'object') return;
    if (!voicePlaying) { if (next.ok) return; } // stopped before it started
    if (!next.ok) voicePlaying = ''; else watchSample();
    voiceSample = next.ok ? (next.text ? 'Playing: \u201c' + next.text + '\u201d' : 'Playing a sample line.') : String(next.message || 'No sample.');
    renderVoicePage();
  };
  function openClassPage(slot, group) {
    if (pending || !snapshot) return;
    classGroup = group || null;
    classSlot = slot; classPicked = classGroup ? '' : currentClassKey(snapshot.slots[slot]); classSort = {col: 'name', dir: 1};
    byId('class-feedback').textContent = '';
    classFilter.q = ''; buildClassFilters();
    showScreen('class'); renderClassPage();
    send('classinfo', slot);
  }
  function closeClassPage() {
    var group = classGroup; classSlot = -1; classGroup = null;
    if (group) { if (groupMode) { showScreen('groupedit'); renderDetails(); renderGroupEdit(); } } else { showScreen('npc'); renderDetails(); }
  }

  // ---- 0.7.31 combat style window (user 2026-11-08): plain words worked out from the live record (Requiem rewrites
  // most styles), fixed vanilla-based scale, 5-dot meters, optional raw CK values. ----
  // general: offensive, defensive, group offensive, melee, magic, ranged, shout, unarmed, staff score mults, avoid threat.
  // melee: attack staggered, power attack staggered, power attack blocking, bash, bash recoil, bash attack, bash power
  // attack, special attack. close: circle, fallback, flank distance, stalk time. flags: 1 dueling, 2 flanking, 4 dual wield.
  var STYLE_PAIRS = {Original: 'Original', Mage: 'DestructionMage', Battlemage: 'Sorcerer', Spellsword: 'Spellsword', Archer: 'Ranger',
    Warrior: 'Warrior', Champion: 'Warrior', Tank: 'Warrior', Berserker: 'Original', DualWielder: 'Rogue', Rogue: 'Rogue',
    Brawler: 'Monk', Veteran: 'Warrior', Champion2H: 'Warrior2H', Assassin: 'Assassin', VampireCaster: 'Necromancer', Pacifist: 'Mystic'};
  var ATTACKS = [['melee', 3], ['magic', 4], ['bow', 5], ['shouts', 6], ['fists', 7], ['staff', 8]];
  function stylePrefers(g) {
    var ranked = ATTACKS.map(function (a) { return [a[0], g[a[1]]]; }).sort(function (a, b) { return b[1] - a[1]; });
    var top = ranked[0][1];
    if (top <= 0) return 'Nothing (it barely attacks)';
    var strong = ranked.filter(function (a) { return a[1] >= 0.5 && a[1] >= top * 0.4; });
    if (strong.length >= 5) return 'Anything it carries';
    var rarely = ranked.filter(function (a) { return strong.indexOf(a) === -1 && a[1] > 0.15 && a[0] !== 'shouts'; });
    var cap = function (s) { return s.charAt(0).toUpperCase() + s.slice(1); };
    return strong.map(function (a) { return cap(a[0]); }).join(' › ') + (rarely.length ? ' · rarely ' + rarely.map(function (a) { return a[0]; }).join(', ') : '');
  }
  // Circle and Fallback only apply to Dueling styles, Flank distance and Stalk time only to Flanking styles (the CK
  // offers one or the other; user's reference 2026-11-08).
  function styleDistance(g, c, flags) {
    var ranged = Math.max(g[4], g[5]), close = Math.max(g[3], g[7]), back = (flags & 1) ? c[1] : 0;
    if (ranged > close) return back >= 0.5 ? [3, 'Fights at range, backs off'] : [2, 'Fights at range'];
    return back >= 0.5 ? [1, 'Up close, backs off when pressed'] : [0, 'Up close'];
  }
  function band(value, cuts, words) { for (var i = 0; i < cuts.length; i++) { if (value < cuts[i]) return [i, words[i]]; } return [cuts.length, words[cuts.length]]; }
  function styleAggression(g) { return band(g[0], [0.2, 0.4, 0.6, 0.85], ['Passive', 'Cautious', 'Balanced', 'Aggressive', 'Reckless']); }
  function styleDefence(g) {
    var b = band(g[1], [0.1, 0.3, 0.55], ['Barely defends', 'Light', 'Moderate', 'Heavy']);
    return [b[0], b[1] + (g[9] >= 0.5 ? ', dodges' : '')];
  }
  function stylePower(m) {
    var often = function (v) { return band(v, [0.3, 1, 2.5], ['rarely', 'sometimes', 'often', 'very often']); };
    var pa = often(Math.max(m[1], m[2])), bash = often(m[3]);
    return [pa[0] * 4 + bash[0], 'Power attacks ' + pa[1] + '; bashes ' + bash[1]];
  }
  function styleMovement(flags, c) {
    if (flags & 1) return 'Duels one foe' + (c[0] >= 0.5 ? ', circles' : '');
    if (flags & 2) return 'Flanks' + (c[3] >= 0.5 ? ', stalks' : '');
    return 'Straight at the target';
  }
  // [group, sentence, array, index, scale maximum]
  var STYLE_FIELDS = [
    ['General', 'How eagerly it attacks and presses (power attacks included)', 'general', 0, 1], ['General', 'How much it defends, e.g. blocks (dodge mods read this)', 'general', 1, 1],
    ['General', 'Extra aggression when its allies are near', 'general', 2, 1], ['General', 'Prefers melee weapons', 'general', 3, 10],
    ['General', 'Prefers magic', 'general', 4, 10], ['General', 'Prefers bows', 'general', 5, 10], ['General', 'Prefers shouts', 'general', 6, 10],
    ['General', 'Prefers fists', 'general', 7, 10], ['General', 'Prefers staves (only a usable staff it carries)', 'general', 8, 10], ['General', 'Tries to avoid incoming threats', 'general', 9, 1],
    ['Melee', 'Attacks a staggered foe', 'melee', 0, 5], ['Melee', 'Power attacks a staggered foe', 'melee', 1, 5],
    ['Melee', 'Power attacks a blocking foe', 'melee', 2, 5], ['Melee', 'Bashes in general (needs a shield)', 'melee', 3, 5],
    ['Melee', 'Bashes a recoiling foe', 'melee', 4, 5], ['Melee', 'Bashes a foe who is attacking', 'melee', 5, 5],
    ['Melee', 'Bashes a foe who is power attacking', 'melee', 6, 5], ['Melee', 'Uses special attacks it has', 'melee', 7, 5],
    ['Close range: dueling', 'Circles its target', 'close', 0, 1, 1], ['Close range: dueling', 'Backs away to make space', 'close', 1, 1, 1],
    ['Close range: flanking', 'Spacing while flanking', 'close', 2, 1, 2], ['Close range: flanking', 'Time spent stalking', 'close', 3, 1, 2],
    ['Long range', 'Strafes while shooting or casting', 'strafe', -1, 1]
  ];
  function fieldValue(s, f) { return f[3] < 0 ? Number(s[f[2]]) || 0 : Number((s[f[2]] || [])[f[3]]) || 0; }
  function meter(value, max) { var n = Math.max(0, Math.min(5, Math.round(5 * value / max))); return '●●●●●'.slice(0, n) + '○○○○○'.slice(0, 5 - n); }
  var styleSlot = -1, styleData = null, stylePicked = '', styleSort = {col: 'name', dir: 1}, styleAwaiting = false;
  var styleGroup = null; // 0.7.79 Group Edit: the selected NPCs while the window chooses for several
  function stylePageLabel(key) { return key === 'Original' ? 'Original (default)' : combatStyleLabel(key); }
  function styleRows() {
    var live = styleData && styleData.slot === styleSlot && Array.isArray(styleData.styles) ? styleData.styles : [];
    var rows = live.filter(function (s) { return Array.isArray(s.general) && s.general.length === 10 && Array.isArray(s.melee) && s.melee.length === 8 && Array.isArray(s.close) && s.close.length === 4; })
      .map(function (s) {
        var entry = COMBAT_STYLES.filter(function (c) { return c[0] === s.key; })[0];
        var dist = styleDistance(s.general, s.close, s.flags), aggr = styleAggression(s.general), def = styleDefence(s.general), pow = stylePower(s.melee);
        var extra = !!s.extra;
        return {key: s.key, raw: s, extra: extra, creature: !!s.creature, label: extra ? String(s.label || s.record || s.key) : stylePageLabel(s.key),
          desc: extra ? (s.users ? 'Used by ' + s.users + '.' : 'No NPC record uses it.') :
            s.key === 'Original' ? 'The style Actor Builder gave it: timid commoner melee.' : entry ? entry[3] : '',
          warn: extra && s.creature ? 'Not used by any humanoid NPC: a person may fight oddly with it.' : '', plugin: String(s.plugin || ''),
          prefers: stylePrefers(s.general), distance: dist, aggression: aggr, defence: def, power: pow, movement: styleMovement(s.flags, s.close),
          dual: (s.flags & 4) ? 'Yes' : 'No', pair: STYLE_PAIRS[s.key] ? classPageLabel(STYLE_PAIRS[s.key]) : ''};
      });
    var col = styleSort.col, dir = styleSort.dir;
    var value = function (r) {
      return col === 'distance' ? r.distance[0] : col === 'aggression' ? r.raw.general[0] : col === 'defence' ? r.raw.general[1] :
        col === 'power' ? r.power[0] : col === 'dual' ? r.dual : col === 'pair' ? r.pair.toLowerCase() : col === 'plugin' ? r.plugin.toLowerCase() : r.label.toLowerCase();
    };
    return rows.sort(function (a, b) {
      if (a.extra !== b.extra) return a.extra ? 1 : -1; // 0.7.68: the load order's other styles below Actor Builder's own
      var x = value(a), y = value(b);
      return (x < y ? -1 : x > y ? 1 : 0) * dir || (a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1);
    });
  }
  function currentStyleKey(row) { return isExtraKey(row.combatStyle) ? row.combatStyle : COMBAT_STYLES.some(function (c) { return c[0] === row.combatStyle; }) ? row.combatStyle : 'Original'; }
  function renderStylePage() {
    if (!snapshot || styleSlot < 0) return;
    var row = snapshot.slots[styleSlot], current = styleGroup ? '' : currentStyleKey(row), rows = styleRows();
    byId('style-sub').textContent = styleGroup ? 'GROUP EDIT · ' + styleGroup.length + ' NPC' + (styleGroup.length === 1 ? '' : 'S') : 'SLOT ' + (styleSlot + 1) + ' · ' + (row.name || '');
    byId('style-title').textContent = styleGroup ? 'Combat style for the selected NPCs' : 'Combat style: ' + (row.name || 'NPC');
    byId('style-back').textContent = styleGroup ? '\u2190 Back to group edit' : '\u2190 Back to NPC';
    Array.prototype.forEach.call(byId('style-table').querySelectorAll('th button'), function (b) { b.className = b.getAttribute('data-sort') === styleSort.col ? 'sorted' : ''; });
    // 0.7.82 (user 2026-11-23, Group Edit → Choose combat style…: clicking Mage jumped to the top): measuring the
    // header while the table was empty reset the scroll position; measure first, then rebuild.
    styleHeadHeight();
    var body = byId('style-rows'); body.textContent = '';
    if (!rows.length) { var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 11; td0.textContent = 'Reading the combat styles…'; tr0.appendChild(td0); body.appendChild(tr0); }
    var headed = false;
    rows.forEach(function (r) {
      if (r.extra && !headed) { headed = true; extraHeading(body, 11, extras.on.styles ? 'Other combat styles in your load order (Settings → Lists → Show all combat styles)' : 'Its current combat style, from another mod'); }
      var tr = document.createElement('tr'); tr.className = r.key === stylePicked ? 'selected' : '';
      pickRow(tr, 'style', r.key, r.key === stylePicked);
      setTip(tr, 'Click to see it above and get an Apply button at the mouse; double-click to apply it.');
      var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); return td; };
      var name = cell(r.label);
      if (r.key === current) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = 'current'; name.appendChild(t); }
      warnCell(cell(r.desc), r.warn); cell(r.prefers); cell(r.distance[1]); cell(r.aggression[1]); cell(r.defence[1]); cell(r.power[1]); cell(r.movement); cell(r.dual); cell(r.pair); cell(r.plugin);
      body.appendChild(tr);
    });
    var picked = rows.filter(function (r) { return r.key === stylePicked; })[0];
    var now = styleGroup ? null : rows.filter(function (r) { return r.key === current; })[0];
    var detail = byId('style-detail'); detail.textContent = '';
    if (!picked) return;
    var h = document.createElement('h3'); h.textContent = picked.label; detail.appendChild(h);
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; detail.appendChild(e); return e; };
    p(picked.desc);
    if (!styleGroup) { stylePages(detail, picked, now, p); return; }
    if (groupMode) { // 0.7.131 (parity): the same paged data as an Actor's page
      stylePages(detail, picked, null, p);
      return;
    }
    p((picked.pair ? 'Suggested class: ' + picked.pair + ' (change it with Change class…; picking a style never changes the class). ' : 'Picking a style never changes the class. ') + 'Applies from the next fight.', 'hint');
    var ck = showCk, group = ''; // 0.7.125 (decision 16): Settings > Lists
    var table = null;
    STYLE_FIELDS.forEach(function (f) {
      if (f[0] !== group) {
        group = f[0]; var g = document.createElement('h3'); g.className = 'style-group'; g.textContent = group; detail.appendChild(g);
        table = document.createElement('table'); detail.appendChild(table);
      }
      var v = fieldValue(picked.raw, f), was = now ? fieldValue(now.raw, f) : v;
      var tr = document.createElement('tr'), a = document.createElement('td'), b = document.createElement('td'), c = document.createElement('td');
      var unused = f[5] && !(picked.raw.flags & f[5]);
      a.textContent = f[1] + (unused ? ' (not used: this style ' + (f[5] === 1 ? 'does not duel' : 'does not flank') + ')' : '');
      if (unused) tr.className = 'unused';
      var m = document.createElement('span'); m.className = 'meter'; m.textContent = meter(v, f[4]); b.appendChild(m);
      if (ck) { var raw = document.createElement('span'); raw.className = 'ck'; raw.textContent = String(v); b.appendChild(raw); }
      if (now && picked.key !== now.key && v !== was) { b.className = v > was ? 'up' : 'down'; c.textContent = v > was ? 'more than now' : 'less than now'; c.className = b.className; }
      tr.appendChild(a); tr.appendChild(b); tr.appendChild(c); table.appendChild(tr);
    });
    var flags = document.createElement('h3'); flags.className = 'style-group'; flags.textContent = 'Flags'; detail.appendChild(flags);
    var yes = function (bit) { return (picked.raw.flags & bit) ? 'Yes' : 'No'; };
    p('Dueling (faces one foe at a time; uses the circle and back-away settings): ' + yes(1), 'flag-line');
    p('Flanking (works around to the side; uses the spacing and stalking settings): ' + yes(2), 'flag-line');
    p('Dual wielding (needs two one-handed weapons): ' + yes(4), 'flag-line');
    if (ck) p('DATA flags ' + picked.raw.flags + ' (1 dueling, 2 flanking, 4 dual wielding).', 'hint');
    if (ck) p('Record: ' + (picked.raw.record || '?') + ' from ' + (picked.raw.plugin || '?') + '. Meters: 5 dots = 1.0 for 0–1 settings, 10 for attack preferences, 5 for melee multipliers.', 'hint');
  }
  // 0.7.129 (item 83, pic 5 "SCAB notes 2"): on an Actor's page the style's data is paged like the class preview, with
  // the same ‹ › arrows: General / Weapons / Melee Atk / Bashes / Range. Range shows the close-range settings the style
  // uses: dueling or flanking (8 winning records in the LoreRim Default profile set both, so then both), then strafing.
  // Indexes into STYLE_FIELDS; 'dual' is the dual-wielding flag.
  var STYLE_PAGES = [['General', [0, 1, 2, 9]], ['Weapons', [3, 4, 5, 6, 7, 8, 'dual']], ['Melee Atk', [10, 11, 12]], ['Bashes', [13, 14, 15, 16, 17]], ['Range', [18, 19, 20, 21, 22]]];
  var stylePage = 0;
  function stylePages(detail, picked, now, p) {
    var n = STYLE_PAGES.length, page = STYLE_PAGES[stylePage];
    var head = document.createElement('div'); head.className = 'cpreview-head spreview-head';
    var turn = function (step) { stylePage = (stylePage + step + n) % n; renderStylePage(); };
    var prev = button('‹', false, function () { turn(-1); }), next = button('›', false, function () { turn(1); });
    prev.className = next.className = 'quiet'; prev.id = 'style-prev'; next.id = 'style-next';
    setTip(prev, 'Previous page (' + STYLE_PAGES[(stylePage + n - 1) % n][0] + ')'); setTip(next, 'Next page (' + STYLE_PAGES[(stylePage + 1) % n][0] + ')');
    var title = document.createElement('p'); title.className = 'cpreview-title'; title.textContent = page[0] + (now && now.key !== picked.key ? ': compared with now' : '');
    head.appendChild(prev); head.appendChild(title); head.appendChild(next); detail.appendChild(head);
    var table = document.createElement('table'); table.className = 'spreview'; table.setAttribute('data-page', page[0]); detail.appendChild(table);
    var flags = Number(picked.raw.flags) || 0, ck = showCk;
    var sub = function (text) { var tr = document.createElement('tr'), td = document.createElement('td'); tr.className = 'sub'; td.colSpan = 3; td.textContent = text; tr.appendChild(td); table.appendChild(tr); };
    var line = function (label, shown, raw, up, down) {
      var tr = document.createElement('tr'), a = document.createElement('td'), b = document.createElement('td'), c = document.createElement('td');
      a.textContent = label; b.textContent = shown;
      if (ck && raw !== null) { var r = document.createElement('span'); r.className = 'ck'; r.textContent = String(raw); b.appendChild(r); }
      if (up || down) { b.className = c.className = up ? 'up' : 'down'; c.textContent = up ? 'more than now' : 'less than now'; }
      tr.appendChild(a); tr.appendChild(b); tr.appendChild(c); table.appendChild(tr);
    };
    var field = function (i) {
      var f = STYLE_FIELDS[i], v = fieldValue(picked.raw, f), was = now ? fieldValue(now.raw, f) : v, diff = now && now.key !== picked.key && v !== was;
      line(f[1], meter(v, f[4]), v, diff && v > was, diff && v < was);
    };
    page[1].forEach(function (i) {
      if (i === 'dual') {
        var on = !!(flags & 4), wasOn = now ? !!(now.raw.flags & 4) : on, d = now && now.key !== picked.key && on !== wasOn;
        line('Dual wields (needs two one-handed weapons)', on ? 'Yes' : 'No', null, d && on, d && !on); return;
      }
      if (i === 18) { if (flags & 1) sub('Close range: dueling'); else if (!(flags & 2)) sub('Close range: neither dueling nor flanking (straight at the target)'); }
      if (i === 20 && (flags & 2)) sub('Close range: flanking');
      if ((i === 18 || i === 19) && !(flags & 1)) return;
      if ((i === 20 || i === 21) && !(flags & 2)) return;
      if (i === 22) sub('Long range');
      field(i);
    });
    // the meter cells keep the old class name (tests and the sheet read span.meter)
    Array.prototype.forEach.call(table.querySelectorAll('tr:not(.sub) td:nth-child(2)'), function (td) {
      var text = td.firstChild && td.firstChild.nodeType === 3 ? td.firstChild : null;
      if (text && /[●○]/.test(text.textContent)) { var m = document.createElement('span'); m.className = 'meter'; m.textContent = text.textContent; td.replaceChild(m, text); }
    });
    if (ck) p('DATA flags ' + picked.raw.flags + ' (1 dueling, 2 flanking, 4 dual wielding).', 'hint');
    if (ck) p('Record: ' + (picked.raw.record || '?') + ' from ' + (picked.raw.plugin || '?') + '. Meters: 5 dots = 1.0 for 0–1 settings, 10 for attack preferences, 5 for melee multipliers.', 'hint');
  }
  function applyStyle() {
    if (styleGroup) { applyGroupStyle(); return; }
    byId('style-feedback').textContent = 'Working…'; styleAwaiting = send('combatstyle', styleSlot, stylePicked); renderStylePage();
  }
  function applyGroupStyle() {
    var key = stylePicked, group = styleGroup;
    if (!key || !group) return;
    var label = (styleRows().filter(function (r) { return r.key === key; })[0] || {label: combatStyleLabel(key)}).label;
    var items = []; // 0.7.131 (Q-R3-2): stays open
    group.forEach(function (i) {
      if (currentStyleKey(snapshot.slots[i]) === key) addResult(slotName(i) + ': already uses that style.');
      else items.push({verb: 'combatstyle', slot: i, text: key});
    });
    runBatch('Change combat style to ' + label, items, function () { renderStylePage(); });
    renderStylePage();
  }
  // 0.7.79: the scroll bar starts below the header row (menu.css reads --npcb-head).
  function styleHeadHeight() {
    var head = byId('style-table').querySelector('thead'), wrap = byId('style-table').parentNode;
    if (head && wrap && wrap.style && head.offsetHeight > 0) wrap.style.setProperty('--npcb-head', head.offsetHeight + 'px');
  }
  function openStylePage(slot, group) {
    if (pending || !snapshot) return;
    styleGroup = group || null;
    styleSlot = slot; stylePicked = styleGroup ? '' : currentStyleKey(snapshot.slots[slot]); styleSort = {col: 'name', dir: 1};
    byId('style-feedback').textContent = '';
    showScreen('style'); renderStylePage();
    send('styleinfo', slot);
  }
  function closeStylePage() {
    var group = styleGroup; styleSlot = -1; styleGroup = null;
    if (group) { if (groupMode) { showScreen('groupedit'); renderDetails(); renderGroupEdit(); } } else { showScreen('npc'); renderDetails(); }
  }

  // ---- 0.7.33 group edit, part 1 (user 2026-11-08): pick NPCs (click, Shift-click range, Ctrl-click), then change
  // them together. The menu runs the existing one-NPC command for each selected NPC in turn and lists every answer.
  var groupSel = [], groupAnchor = -1, groupTab = 'stats', groupResults = [], runner = null, groupAwaitingClose = false;
  var groupSpellPick = '', groupSpellQuery = '';
  var groupSpellTicks = {}; // 0.7.90: Group Edit's spell tick boxes (spell id -> true)
  function groupTickedSpells(rows) { return Object.keys(groupSpellTicks).filter(function (id) { var e = spellEntry(id); return groupSpellTicks[id] && e && listOf(e) === groupSpellList && !hiddenSpells[spellKey(e)] && !(rows.length && rows.every(function (r) { return knowsSpell(r, id); })); }); }
  for (var gi = 0; gi < 20; gi++) groupSel.push(false);
  function selectedSlots() { var out = []; groupSel.forEach(function (on, i) { if (on) out.push(i); }); return out; }
  function slotName(i) { var row = snapshot && snapshot.slots[i]; return row && row.name ? row.name : 'Slot ' + (i + 1); }
  function addResult(text, cls) { groupResults.unshift({text: text, cls: cls || ''}); if (groupResults.length > 300) groupResults.length = 300; renderResults(); }
  function renderResults() {
    ['group-results', 'group-results-edit'].forEach(function (id) {
      var ul = byId(id); if (!ul) return; ul.textContent = '';
      if (!groupResults.length) { var none = document.createElement('li'); none.className = 'hint'; none.textContent = 'No group changes yet.'; ul.appendChild(none); return; }
      groupResults.forEach(function (r) { var li = document.createElement('li'); li.className = r.cls; li.textContent = r.text; ul.appendChild(li); });
    });
  }
  // A refusal reads like one: "Nothing changed", "No ... changed", "not available", "dead", "Choose one".
  // 0.7.37 (user 2026-11-09): every Actor Builder refusal ending ("No change made.", "Nothing reset.", ...) reads red.
  function isRefusal(text) { return /no change made|nothing (changed|queued|recorded|removed|reset|taught|saved|renamed|loaded)|nobody revived|no [a-z ]*changed|not available|unavailable|is dead|choose one|could not|refused|busy/i.test(text || ''); }
  // 0.7.79: opts.report(text, cls) and opts.progress (element id) let the NPC's Spells tab use the same queue.
  function runBatch(title, items, after, opts) {
    if (runner) return;
    var report = opts && opts.report ? opts.report : addResult;
    report(opts && opts.heading ? opts.heading : title + (items.length && !(opts && opts.report) ? ' (' + items.length + ' NPC' + (items.length === 1 ? '' : 's') + ')' : ''), 'head');
    if (!items.length) { report('Nothing to do for the selected NPCs.'); if (after) after(); return; }
    runner = {items: items, i: 0, expected: 0, after: after, report: report, progress: opts && opts.progress ? opts.progress : 'group-progress', spells: !!(opts && opts.spells)};
    runNext();
  }
  function runNext() {
    if (!runner) return;
    if (runner.i >= runner.items.length) {
      var done = runner; runner = null; byId(done.progress).textContent = '';
      if (done.after) done.after();
      renderGroupEdit(); return;
    }
    var it = runner.items[runner.i];
    runner.expected = (Number(snapshot.commandCount) || 0) + 1;
    byId(runner.progress).textContent = 'Working ' + (runner.i + 1) + ' / ' + runner.items.length + '…';
    pending = false;
    if (!send(it.verb, it.slot, it.text)) { runner.report(slotName(it.slot) + ': could not be sent.', 'fail'); runner.i++; runNext(); }
  }
  function takeRunnerAnswer(next) {
    if (!runner || !runner.expected || typeof next.commandCount !== 'number' || next.commandCount < runner.expected) return false;
    var it = runner.items[runner.i], name = slotName(it.slot), text = next.result || 'No answer.';
    runner.report(text.indexOf(name) === 0 || runner.spells ? text : name + ': ' + text, isRefusal(text) ? 'fail' : '');
    if (it.then) it.then(next);
    runner.i++; runner.expected = 0; pending = false;
    return true;
  }
  function toggleGroupRow(i, event) {
    if (runner) return;
    if (event && event.shiftKey && groupAnchor >= 0) {
      var on = groupSel[groupAnchor], lo = Math.min(groupAnchor, i), hi = Math.max(groupAnchor, i);
      for (var k = lo; k <= hi; k++) groupSel[k] = on;
    } else {
      groupSel[i] = !groupSel[i]; groupAnchor = i;
    }
    renderGroup();
  }
  function renderGroup() {
    if (!snapshot) return;
    var body = byId('group-rows'); body.textContent = '';
    snapshot.slots.forEach(function (row) {
      var tr = document.createElement('tr'); tr.className = groupSel[row.index] ? 'selected' : '';
      tr.onclick = function (event) { toggleGroupRow(row.index, event); };
      var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); return td; };
      cell(groupSel[row.index] ? '☑' : '☐'); cell(String(row.index + 1)); cell(builderName(row.index)).className = 'npc-id';
      cell(row.name || 'Unavailable');
      cell(row.state); cell(row.race || '');
      cell(classLabel(row['class'])); cell(row.stats ? String(row.stats.level) : '');
      var social = parseSocial(row.social);
      cell(!social ? '' : social.married ? 'Spouse' : social.following ? 'Following' : social.follower ? 'Can recruit' : '');
      fillDisposition(cell(''), row); // 0.7.88
      body.appendChild(tr);
    });
    var n = selectedSlots().length;
    byId('group-count').textContent = n + ' of 20 selected';
    byId('group-edit').disabled = !n || !!runner;
    byId('group-edit').textContent = 'Edit ' + n + ' selected';
    setTip(byId('group-edit'), n ? 'Change the ' + n + ' ticked Actor' + (n === 1 ? '' : 's') + ' together.' : 'Tick at least one Actor first.');
    renderResults();
  }
  function showGroupTab(tab) {
    if (tab === 'overview') tab = 'stats';
    if (!groupMode) return;
    if (behaviourEdit && behaviourEdit.group && tab !== groupTab) closeBehaviourEdit();
    if (PAGE_TAB[screen] && embedded(screen) && PAGE_TAB[screen] !== tab) leavePage(screen);
    groupTab = tab;
    if (screen !== 'groupedit' && !(PAGE_TAB[screen] && embedded(screen))) showScreen('groupedit');
    var first = tab === 'follower' ? 'follower' : groupPicker[tab];
    var open = PAGE_TAB[screen] === tab && embedded(screen), editing = behaviourEdit && behaviourEdit.group;
    if (first && !open && !editing) openGroupPicker(tab, first); else { showScreen(screen); renderDetails(); }
    renderGroupEdit();
  }
  function block(target, title, hint) {
    var d = document.createElement('div'); d.className = 'group-block';
    var h = document.createElement('h3'); h.textContent = title; d.appendChild(h);
    if (hint) { var p = document.createElement('p'); p.className = 'hint'; p.textContent = hint; d.appendChild(p); }
    target.appendChild(d); return d;
  }
  // 0.7.34 (user 2026-11-08): the group screen remembers each pick, so a picker keeps showing what was just applied.
  var groupPicks = {};
  // 0.7.129 (item 83, user 0826): every search box shows the word Search as greyed text inside it (placeholder text),
  // gone once something is typed.
  function searchBox(input) { input.placeholder = 'Search'; input.setAttribute('aria-label', 'Search'); return input; }
  function labelled(text, el) { var l = document.createElement('label'); l.textContent = text + ' '; l.appendChild(el); return l; }
  // 0.7.88: in a details box, warnings (yellow caution, red danger) go right under the box's heading, in their order.
  function warningsFirst(box) {
    var head = box.querySelector('h3');
    if (!head || head.parentNode !== box) return;
    var anchor = head;
    Array.prototype.slice.call(box.children).forEach(function (e) {
      if (e === head || !/(^| )(caution|danger)( |$)/.test(e.className)) return;
      box.insertBefore(e, anchor.nextSibling); anchor = e;
    });
  }
  function caution(target, text) { var p = document.createElement('p'); p.className = 'caution'; p.textContent = text; target.appendChild(p); }
  function renderGroupEdit() {
    if (!snapshot || !groupMode) return;
    var slots = selectedSlots(), busy = !!runner;
    var top = byId('gpanel-top'), wide = byId('gpanel-wide');
    top.textContent = ''; top.className = ''; wide.textContent = '';
    if (groupTab === 'stats') renderGroupStats(slots, wide);
    if (groupTab === 'behaviour') renderGroupBehaviour(slots, busy);
    if (groupTab === 'spells') renderGroupSpells(slots, busy);
    renderResults();
    renderDetails();
  }
  // 0.7.131 (Group edit parity, round 3): Group edit draws inside the Actor page (same tabs, left column, top-right box,
  // wide area and Apply frame), so its pages are the Actor's pages; what each button does for the group is unchanged.
  // Location, orders, Revive and Reset still close the menu to run (they run after it closes).
  function groupFollower(command, doable, rows) {
    if (runner || pending) return;
    var ids = doable.map(function (r) { return r.index; });
    addResult(command[1] + ' (' + ids.length + ' NPC' + (ids.length === 1 ? '' : 's') + '): runs after the menu closes', 'head');
    rows.forEach(function (r) { if (ids.indexOf(r.index) === -1) addResult(slotName(r.index) + ' skipped: ' + (command[0] === 'recruit' ? 'already following, or not deployed.' : 'not following you.'), 'fail'); });
    if (!ids.length) return;
    groupAwaitingClose = true;
    send('groupaction', -1, 'F:' + command[0] + ':' + ids.join(','));
  }
  // 1.1.0-test17 (user 2026-12-12): Deploy and Recall ask for a group too, like for one Actor: nothing puts them back.
  function groupMove(code, doable, rows) {
    var n = doable.length, actors = n + ' Actor' + (n === 1 ? '' : 's'), names = doable.map(function (r) { return slotName(r.index); }).join(', ');
    var out = doable.filter(function (r) { return String(r.state).toLowerCase() !== 'backstage'; }).length, left = rows.length - n;
    var text = code === 0 ? 'Brings ' + names + ' to where you stand' + (n === 1 ? '.' : ', one after another.') +
      (out ? ' ' + (n === 1 ? 'It is' : out === n ? 'They are all' : out + ' of them ' + (out === 1 ? 'is' : 'are')) + ' already out in the world and ' + (out === 1 ? 'does' : 'do') + ' not go back there by ' + (out === 1 ? 'itself.' : 'themselves.') : '') :
      'Sends ' + names + ' back to ' + (n === 1 ? 'its place' : 'their places') + ' in the backstage room' + (n === 1 ? '.' : ', one after another.');
    if (left) text += ' The other ' + (left === 1 ? 'one stays where it is' : left + ' stay where they are') + ' (not possible right now).';
    groupConfirm(code === 0 ? 'Bring ' + actors + ' to you?' : 'Recall ' + actors + ' backstage?', text, '',
      function () { groupAction(code, code === 0 ? 'Deploy / move to player' : 'Recall backstage', doable, rows); });
  }
  function groupRevive(dead, rows) {
    groupConfirm('Revive ' + dead.length + ' dead NPC' + (dead.length === 1 ? '' : 's') + '?',
      'Brings each one back to life where it fell (Skyrim’s Resurrect), then puts its Actor Builder survival and personality settings, class stats and look back.',
      'Reviving deletes ALL items in each revived NPC’s inventory. Take anything you want to keep from their bodies first.', function () {
        // 0.7.125 (decision 14): a second question, like Reset.
        groupConfirm('ARE YOU SURE?', 'Last check: this revives ' + dead.map(function (r) { return slotName(r.index); }).join(', ') + ' and deletes everything in their inventories.',
          'There is no undo.', function () { groupAction(9, 'Revive all dead', dead, rows); }, 'Yes, revive ' + dead.length);
      }, 'Continue…');
  }
  function groupReset(list, rows) {
    var n = list.length;
    groupConfirm('Reset ' + n + ' NPC' + (n === 1 ? '' : 's') + ' to default?',
      'They also stop being followers or marriage candidates (relationship back to Acquaintance) and go back to their backstage stations. Your spouse and your followers are never reset. A dead Actor is revived first, which deletes everything in its inventory. One that is not nearby is brought to you first. SkyrimNet memories are not touched.',
      'Reset cannot be undone: race, face, name, voice, combat style, class, taught spells, follower settings, personality and survival all go back to Actor Builder’s defaults for ' + n + ' NPC' + (n === 1 ? '' : 's') + '. Save first.',
      function () {
        groupConfirm('ARE YOU SURE?', 'Last check: this resets ' + list.map(function (r) { return slotName(r.index); }).join(', ') + '.',
          'This resets ALL ' + n + ' selected NPC' + (n === 1 ? '' : 's') + ' at once. There is no undo.', function () { groupAction(4, 'Reset to default', list, rows); }, 'Yes, reset all ' + n);
      }, 'Continue…', undefined, groupNpaNote(list));
  }
  function groupUnlearnAll(slots) {
    var removable = [], gone = [];
    slots.forEach(function (i) { knownSpells(snapshot.slots[i]).forEach(function (k) { if (k[2]) { removable.push({verb: 'removespell', slot: i, text: k[0]}); gone.push(k); } }); });
    var n = removable.length, word = taughtWord(gone);
    // 0.7.125 (A17): the normal two-step question.
    groupConfirm('Remove ' + n + ' taught ' + word + '?', 'Removes every spell and power Actor Builder taught to ' + slots.length + ' selected NPC' + (slots.length === 1 ? '' : 's') + '. Spells from an NPC’s own record or another mod stay.',
      noTomeNote(removable.map(function (x) { return x.text; })), function () {
      groupConfirm('ARE YOU SURE?', 'Last check: ' + n + ' ' + word + ' go from ' + slots.map(function (i) { return slotName(i); }).join(', ') + '.', 'There is no undo.',
        function () { runBatch('Remove all taught spells', removable); }, 'Yes, remove ' + n, '');
    }, 'Continue…', '');
  }
  // The left column of a Group edit tab: the same buttons, in the same places, as an Actor's tab.
  function renderGroupSide() {
    var target = byId('details'); target.textContent = '';
    if (!snapshot) return;
    var slots = selectedSlots(), rows = slots.map(function (i) { return snapshot.slots[i]; }), n = slots.length, tab = groupTab;
    var plural = function (k) { return k === 1 ? '' : 's'; };
    byId('npc-name').textContent = 'Edit ' + n + ' selected Actor' + plural(n);
    byId('npc-sub').textContent = 'GROUP EDIT · ' + slots.map(slotName).join(', ').toUpperCase();
    var group = function (text) { var p = document.createElement('p'); p.className = 'group'; p.textContent = text; target.appendChild(p); };
    var hint = function (text) { var p = document.createElement('p'); p.className = 'hint'; p.textContent = text; target.appendChild(p); return p; };
    var add = function (label, off, callback, tip, offTip, id, active) {
      var b = button(label, pending || !!runner || !n || off, callback);
      if (id) b.id = id;
      if (active) b.className = 'active';
      setTip(b, pending || runner ? 'Wait until the last change is done.' : off ? (offTip || tip) : tip);
      target.appendChild(b); return b;
    };
    var canDo = function (flag) { return rows.filter(function (r) { return r[flag]; }); };
    if (tab === 'stats') {
      group('LOCATION');
      add('Deploy / move to player (' + canDo('canDeploy').length + ')', !canDo('canDeploy').length, function () { groupMove(0, canDo('canDeploy'), rows); },
        'Bring every selected Actor to where you stand (asks first; closes the menu; they come one after another).', 'None of the selected Actors can be deployed right now.', 'group-deploy');
      add('Recall backstage (' + canDo('canRecall').length + ')', !canDo('canRecall').length, function () { groupMove(1, canDo('canRecall'), rows); },
        'Send each selected Actor back to its own backstage plinth (asks first; closes the menu; one already backstage is seated again).', 'None of the selected Actors can be recalled right now.', 'group-recall');
      group('START OVER');
      var dead = rows.filter(function (r) { return r.behaviour && r.behaviour.dead; });
      var rv = add('Revive ' + dead.length + ' dead…', !dead.length, function () { groupRevive(dead, rows); },
        dead.length + ' of the selected Actors ' + (dead.length === 1 ? 'is' : 'are') + ' dead (' + dead.map(function (r) { return slotName(r.index); }).join(', ') + '): revive ' + (dead.length === 1 ? 'it' : 'them') + ' (asks twice; closes the menu).',
        'Only for dead Actors: none of the selected is dead.', 'group-revive');
      if (dead.length && !pending && !runner) rv.className = 'glow';
      var resettable = canDo('canReset');
      add('Reset ' + resettable.length + ' selected…', !resettable.length, function () { groupReset(resettable, rows); },
        'Put the selected Actors back to the starting race, face, name, voice and settings (asks twice; closes the menu; never your spouse or followers).', 'None of the selected Actors can be reset right now.', 'group-reset');
      hint('Rename stays one Actor at a time (on its own Overview tab).');
    } else if (tab === 'follower') {
      group('ORDERS');
      FOLLOWER_COMMANDS.forEach(function (c) {
        var these = rows.filter(function (r) { return followerCommandsAllowed(r)[c[0]]; });
        add(c[1] + ' (' + these.length + ')', !these.length, function () { groupFollower(c, these, rows); },
          c[1] + ' for the ' + these.length + ' selected Actor' + plural(these.length) + ' that can do it now (closes the menu).', 'None of the selected Actors can do this now.', 'group-' + c[0]);
      });
      hint('These close the menu; Actor Builder passes each to whichever follower mod leads that Actor and lists the answers in Results when you open the menu again.' + (snapshot.severActions ? ' ' + COMMANDS_CHAT : ''));
    } else if (tab === 'combat') {
      group('COMBAT');
      add('Class…', false, function () { if (screen !== 'class') openGroupPicker('combat', 'class'); },
        'How the selected Actors’ skills, health, magicka and stamina grow with level; recalculated for each at its own level and race. Picking a class never changes the combat style; a class grants no spells, perks or gear.', '', 'group-class', screen === 'class');
      add('Combat style…', false, function () { if (screen !== 'style') openGroupPicker('combat', 'style'); },
        'How the selected Actors fight; applies from each one’s next fight. Picking a style never changes the class and grants no spells, weapons or perks.', '', 'group-style', screen === 'style');
      add('Survival…', false, function () { openGroupPicker('combat', 'survival'); },
        'Essential, protected or mortal: whether the selected Actors can die. Now: ' + groupBehaviourSummary(slots, 'survival') + '.', '', 'group-survival', !!(behaviourEdit && behaviourEdit.group && behaviourEdit.key === 'survival'));
    } else if (tab === 'biology') {
      group('RACE');
      add('Race…', false, function () { if (screen !== 'race') openGroupPicker('biology', 'race'); },
        'The race records as your load order has them. Each Actor changes after the menu closes, one after another; each must be loaded nearby.', '', 'group-race', screen === 'race');
      group('VOICE');
      [[false, 'men', 'male'], [true, 'women', 'female']].forEach(function (x) {
        var these = slots.filter(function (i) { return !!snapshot.slots[i].female === x[0]; });
        add('Voice for the ' + x[1] + ' (' + these.length + ')…', !these.length, function () { openGroupPicker('biology', 'voice-' + x[2]); },
          'Which recorded lines the selected ' + x[1] + ' speak, from the next line spoken (voices of that sex only).', 'None of the selected Actors is ' + x[2] + '.', 'group-voice-' + x[2],
          screen === 'voice' && !!voiceGroup && !!voiceGroup.female === x[0]);
      });
    } else if (tab === 'spells') {
      group('SPELLS');
      SPELL_LISTS.forEach(function (x) { // 1.1.0-test27: the same lists as an Actor's
        add(x.label, false, function () { openGroupSpellList(x.key); }, x.tip('every selected Actor'), '', x.groupId, groupSpellList === x.key);
      });
      var removable = 0;
      slots.forEach(function (i) { removable += unlearnable(snapshot.slots[i]).length; });
      add('Unlearn all…', !removable, function () { groupUnlearnAll(slots); },
        'Remove every spell and power the selected Actors were taught by Actor Builder (' + removable + '; asks twice). Those from their race, their own record or another mod stay.', 'No spells taught by Actor Builder to remove.', 'gspell-remove-all');
    } else if (tab === 'behaviour') {
      group('PERSONALITY');
      ['aggression', 'confidence', 'morality', 'assistance'].forEach(function (key, i) {
        add(PERSONALITY[i][0] + '…', false, function () { openBehaviourEdit(key, selectedSlots()); }, ABOUT[key] || ('Change ' + key + '.'), '', 'group-' + key,
          !!(behaviourEdit && behaviourEdit.group && behaviourEdit.key === key));
      });
    }
    paintNpcTabs();
  }
  // Opens a Group edit picker inside its tab (Q4 for Group edit too: a tab opens on its first picker, then the last one used).
  var groupPicker = {combat: 'class', biology: 'race'};
  function openGroupPicker(tab, picker) {
    if (pending || runner || !snapshot || !groupMode) return;
    var slots = selectedSlots();
    if (!slots.length) return;
    if (behaviourEdit && picker !== 'survival') closeBehaviourEdit();
    var key = picker.indexOf('voice') === 0 ? 'voice' : picker;
    if (PAGE_TAB[screen] && embedded(screen) && (screen !== key || key === 'voice')) leavePage(screen);
    if (picker === 'voice-male' || picker === 'voice-female') {
      var female = picker === 'voice-female', these = slots.filter(function (i) { return !!snapshot.slots[i].female === female; });
      if (!these.length) { picker = 'race'; key = 'race'; } else { groupPicker[tab] = picker; openVoicePage(these[0], {slots: these, female: female}); renderDetails(); return; }
    }
    groupPicker[tab] = picker;
    if (key === 'class') openClassPage(slots[0], slots.slice());
    else if (key === 'style') openStylePage(slots[0], slots.slice());
    else if (key === 'race') openRacePage(slots[0], slots.slice());
    else if (key === 'follower') openFollowerPage(slots[0], slots.slice());
    else if (key === 'survival') openBehaviourEdit('survival', slots.slice());
    renderDetails();
  }
  // Group confirmation: the normal confirmation window with only a title, description, red warning and the caution.
  // 0.7.82: only when NPA is installed and Actor Builder cannot vouch for this NPC's look (the DLL decides: resetNpaNote).
  var NPA_RESET_NOTE = 'If you gave this NPC a look with NPC Preset Applier, use its \u2018Revert to vanilla\u2019 too, to remove everything.';
  function npaNoteFor(row) { return !!(snapshot && snapshot.npaInstalled && row && row.resetNpaNote); }
  function groupNpaNote(list) {
    var names = list.filter(function (r) { return npaNoteFor(snapshot.slots[r.index]); }).map(function (r) { return slotName(r.index); });
    return names.length ? 'If you gave ' + names.join(', ') + ' a look with NPC Preset Applier, use its \u2018Revert to vanilla\u2019 on ' + (names.length === 1 ? 'that NPC' : 'each of them') + ' too, to remove everything.' : '';
  }
  function groupConfirm(title, description, danger, onConfirm, label, caution, npa) {
    cancel();
    proposal = {group: true, run: onConfirm};
    byId('confirm-title').textContent = title;
    byId('confirm-description').textContent = description;
    byId('confirm-npa').textContent = npa || ''; byId('confirm-npa').hidden = !npa;
    byId('confirm-warning').textContent = danger; byId('confirm-warning').hidden = !danger;
    var note = caution === undefined ? CAUTION_CLOSES : caution;
    byId('confirm-caution').textContent = note; byId('confirm-caution').hidden = !note;
    ['name-label', 'keep-label', 'noface-label', 'noface-note'].forEach(function (id) { byId(id).hidden = true; });
    byId('apply').textContent = label || 'Confirm & close menu'; byId('apply').hidden = false; byId('cancel').textContent = 'Cancel';
    byId('validation').textContent = ''; byId('confirmation').hidden = false; byId('cancel').focus(); // 0.7.125 (A17)
    questionAtMouse();
  }
  // Skipped NPCs get their reason now; the rest go to the DLL as one request and run after the menu closes.
  function groupAction(code, title, doable, rows) {
    if (runner || pending) return;
    var ids = doable.map(function (r) { return r.index; });
    addResult(title + ' (' + ids.length + ' NPC' + (ids.length === 1 ? '' : 's') + '): runs after the menu closes', 'head');
    rows.forEach(function (r) { if (ids.indexOf(r.index) === -1) addResult(slotName(r.index) + ' skipped: ' + (code === 9 ? 'not dead.' : 'not available for this right now (state: ' + r.state + ').'), 'fail'); });
    if (!ids.length) return;
    groupAwaitingClose = true;
    send('groupaction', -1, code + ':' + ids.join(','));
  }
  // 0.7.79 (user 2026-11-17 "not a fan of the dropdown menus"; chose the small table 2026-11-22): one row per setting
  // with what the selected NPCs have now; a row opens the same pop-up as one NPC's Behaviour tab, for all of them.
  var GROUP_BEHAVIOUR = ['survival', 'aggression', 'confidence', 'morality', 'assistance'];
  function groupBehaviourValue(row, key) {
    var info = behaviourSources(row);
    if (!info || info.dead) return null;
    if (key === 'survival') return Number(row.survivalPending) || info.wanted;
    return info.personality[GROUP_BEHAVIOUR.indexOf(key) - 1].value;
  }
  function behaviourValueLabel(key, value) { return key === 'survival' ? PROTECTION[value] ? PROTECTION[value][0] : String(value) : personalityLabel(GROUP_BEHAVIOUR.indexOf(key) - 1, value); }
  // "Aggressive (2), Unaggressive (1)"; dead or unreadable NPCs counted apart.
  function groupBehaviourSummary(slots, key) {
    var counts = {}, order = [], off = 0;
    slots.forEach(function (i) {
      var v = groupBehaviourValue(snapshot.slots[i], key);
      if (v === null) { off++; return; }
      if (!(v in counts)) { counts[v] = 0; order.push(v); }
      counts[v]++;
    });
    var text = order.map(function (v) { return behaviourValueLabel(key, v) + (slots.length > 1 ? ' (' + counts[v] + ')' : ''); }).join(', ');
    if (off) text += (text ? ', ' : '') + off + ' dead or unreadable';
    return text || 'Unknown';
  }
  // Personality, top right (like an Actor's Personality tab): one row per setting with what the selected Actors have now.
  function renderGroupBehaviour(slots, busy) {
    var target = byId('gpanel-top');
    var table = document.createElement('table'); table.className = 'behaviour-table' + (busy || !slots.length ? '' : ' editable'); table.id = 'group-behaviour-table';
    GROUP_BEHAVIOUR.slice(1).forEach(function (key) {
      var tr = document.createElement('tr'), a = document.createElement('td'), v = document.createElement('td');
      a.textContent = PERSONALITY[GROUP_BEHAVIOUR.indexOf(key) - 1][0];
      v.textContent = groupBehaviourSummary(slots, key);
      tr.appendChild(a); tr.appendChild(v);
      if (!busy && slots.length) { tr.tabIndex = 0; setTip(tr, 'Change ' + a.textContent.toLowerCase() + ' for the selected Actors'); tr.onclick = function () { openBehaviourEdit(key, selectedSlots()); };
        tr.onkeydown = pressRow; }
      table.appendChild(tr);
    });
    target.appendChild(table);
    var p = document.createElement('p'); p.className = 'hint'; p.textContent = 'Click a row or a button on the left to change it for every selected Actor; the change applies at once. Survival is on the Combat tab.';
    target.appendChild(p);
  }
  // 1.1.0-test18: the one button left under the left column (Actor and Group edit): it teaches the ticked spells. Ticks are
  // spread over the list, so there is no spot at the mouse for them. Greyed, not hidden, while nothing is ticked: the list
  // keeps its place. A single spell is taught from the box at the mouse.
  function ticksButton(slot, id, verb, count, busy, run, who, list) {
    slot.textContent = '';
    var b = button('', busy || !count, run), v = document.createElement('span'), w = document.createElement('span'), word = listWord(list), n = count + ' ' + word + (count === 1 ? '' : 's');
    b.id = id; v.className = 'apply-verb'; w.className = 'apply-name';
    v.textContent = verb; w.textContent = count ? n : '(tick ' + word + 's)'; b.appendChild(v); b.appendChild(w);
    setTip(b, count ? 'Teach the ' + n + ' ticked' + who + ', one after another.' : 'Tick ' + word + 's in the list to teach several at once. For one ' + word + ', click its name.');
    slot.appendChild(b);
  }
  // Teach spells for the group, laid out as an Actor's Teach spells: info pane top right (Hide spell / Hidden spells along
  // its bottom), filters and the list in the wide area, the Teach button for ticked spells in the left frame.
  var groupTickAnchor = '';
  function openGroupSpellList(kind) {
    if (groupSpellList === kind || runner || pending) return;
    groupSpellList = kind; groupSpellPick = ''; groupTickAnchor = '';
    if (byId('gspell-list')) byId('gspell-list').scrollTop = 0;
    renderGroupEdit();
    var b = byId(listInfo(kind).groupId); if (b && b.focus) b.focus();
  }
  function groupTeach(ids, slots, ticked, hand) { // ticked: the ids are the ticked spells, whose ticks go once they were taught; hand: L or R = only that version
    if (!ids.length || !slots.length || runner || pending) return;
    var plural = function (n) { return n === 1 ? '' : 's'; };
    // 0.7.94 (user 2026-11-25): an NPC that already knows a spell is asked too, so the game's own answer
    // ("<name> already knows <spell>.") reaches the Notification log like every other teach line.
    var items = [], toTeach = 0;
    ids.forEach(function (id) {
      var e = spellEntry(id);
      slots.forEach(function (i) {
        var row = snapshot.slots[i];
        if (!knowsSpell(row, id)) toTeach++;
        // 1.1.0-test27: each hand's version is a spell of its own; one the Actor has in another version is left out.
        spellVersions(e || {id: id}).forEach(function (v) { if ((!hand || v[0] === hand) && (hasRecord(row, v[1]) || !knowsVersion(row, e || {id: id}, v))) items.push({verb: 'teachspell', slot: i, text: v[1]}); });
      });
    });
    var title = ids.length === 1 ? 'Teach ' + (spellEntry(ids[0]) || {name: ids[0]}).name + (hand ? ' (' + HAND_LABEL[hand].toLowerCase() + ')' : '') : 'Teach ' + ids.length + ' ' + listWord(groupSpellList) + 's';
    if (!items.length) return;
    runBatch(title, items, function () { if (ticked) ids.forEach(function (id) { delete groupSpellTicks[id]; }); },
      {heading: title + ' (' + slots.length + ' NPC' + plural(slots.length) + ', ' + toTeach + ' to teach)'});
    renderGroupEdit();
  }
  function renderGroupSpells(slots, busy) {
    var rows = slots.map(function (i) { return snapshot.slots[i]; }), plural = function (n) { return n === 1 ? '' : 's'; };
    var wide = byId('gpanel-wide'), top = byId('gpanel-top');
    var box = document.createElement('div'); box.className = 'spell-filter-box'; wide.appendChild(box);
    var teachHint = document.createElement('p'); teachHint.className = 'hint'; teachHint.id = 'gspell-teach-hint';
    var word = listWord(groupSpellList);
    teachHint.textContent = 'Click a ' + word + ' for its Teach button, or double-click it to teach it to every selected Actor; tick several to teach them all at once. ' +
      (word === 'power' ? '' : 'Any Actor can learn any spell; it casts it in combat once its school skill is high enough. ');
    var browser = document.createElement('div'); browser.className = 'spell-browser';
    var list = document.createElement('ul'); list.className = 'spell-list'; list.id = 'gspell-list'; browser.appendChild(list);
    var tickedHere = function () { return Object.keys(groupSpellTicks).filter(function (id) { var e = spellEntry(id); return groupSpellTicks[id] && e && listOf(e) === groupSpellList; }); };
    var untick = button('Untick all', true, function () { tickedHere().forEach(function (id) { delete groupSpellTicks[id]; }); renderGroupEdit(); });
    untick.id = 'gspell-untick'; untick.className = 'quiet';
    var fill = function () {
      list.textContent = '';
      var result = filterSpellList(groupSpellQuery, rows), matches = result.list;
      // 0.7.90 (user 2026-11-24): a spell every selected Actor knows is greyed (no tick), still clickable.
      var partKey = [groupSpellList, slots.join(','), groupSpellQuery, JSON.stringify(spellFilter), JSON.stringify(spellsHidden), Object.keys(hiddenSpells).length].join('|');
      drawInParts(list, 'gspell-list', partKey, matches, function (s) { // 0.7.125 (A19)
        var all = rows.length && rows.every(function (r) { return knowsSpell(r, s.id); });
        var li = spellItem(s.name, (all ? 'Known · ' : '') + spellRowTag(s, s.cost), null, s.id === groupSpellPick, s.plugin);
        if (all) { li.className = (li.className ? li.className + ' ' : '') + 'known'; setTip(li, 'Every selected Actor knows it'); }
        var tick = document.createElement('input');
        tick.type = 'checkbox'; tick.className = 'spell-tick'; tick.checked = !all && !!groupSpellTicks[s.id];
        tick.disabled = all || busy || !slots.length;
        setTip(tick, all ? 'Every selected Actor knows it' : 'Tick to teach several ' + word + 's at once. Shift+click ticks (or unticks) every ' + word + ' between this one and the last one clicked.');
        tick.setAttribute('aria-label', 'Tick ' + s.name);
        // Shift+click: every spell from the last clicked one to this one gets the last one's state (as on an Actor's page).
        tick.onclick = function (event) {
          var ids = matches.map(function (m) { return m.id; }), a = ids.indexOf(groupTickAnchor), b = ids.indexOf(s.id);
          if (event && event.shiftKey && a >= 0 && b >= 0) {
            var on = !!groupSpellTicks[groupTickAnchor];
            for (var k = Math.min(a, b); k <= Math.max(a, b); k++) {
              if (rows.every(function (r) { return knowsSpell(r, ids[k]); })) continue;
              if (on) groupSpellTicks[ids[k]] = true; else delete groupSpellTicks[ids[k]];
            }
          } else { if (tick.checked) groupSpellTicks[s.id] = true; else delete groupSpellTicks[s.id]; groupTickAnchor = s.id; }
          renderGroupEdit();
        };
        tick.onchange = null;
        li.insertBefore(tick, li.firstChild);
        pickRow(li, 'gspell', s.id, s.id === groupSpellPick);
        setTip(li.querySelector('button.pick'), all ? 'Every selected Actor knows it: click to read what it does.' : 'Click to see what it does and get a Teach button at the mouse; double-click to teach it to every selected Actor.');
        return li;
      });
      if (!matches.length) { var li = document.createElement('li'); li.className = 'hint'; li.textContent = noMatchText(groupSpellList); list.appendChild(li); }
      if (byId('gspell-count')) byId('gspell-count').textContent = countText(result, matches.length, groupSpellList);
    };
    buildSpellFilters(box, 'gspell', true, function () { return groupSpellQuery; }, function (v) { groupSpellQuery = v; }, fill, {hint: teachHint, untick: untick});
    wide.appendChild(teachHint); wide.appendChild(browser);
    fill();
    var pick = spellEntry(groupSpellPick), ticked = groupTickedSpells(rows);
    var toHide = Object.keys(groupSpellTicks).filter(function (id) { var e = spellEntry(id); return groupSpellTicks[id] && e && listOf(e) === groupSpellList && spellKey(e) && !hiddenSpells[spellKey(e)]; });
    untick.disabled = busy || !tickedHere().length;
    setTip(untick, busy ? 'Wait until the spells being taught are done.' : untick.disabled ? 'No ' + word + ' is ticked.' : 'Untick every ticked ' + word + '.');
    // the info pane (top right)
    top.className = 'class-detail spell-pane';
    var preview = document.createElement('div'); preview.id = 'gspell-preview'; preview.className = 'spell-preview'; top.appendChild(preview);
    var para = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; preview.appendChild(e); return e; };
    if (!pick) para(!spellRowsOf(groupSpellList).length ? noneText(groupSpellList) : (ticked.length ? 'Click' : 'Pick') + ' a ' + word + ' to see what it does.', 'hint');
    else {
      var h = document.createElement('h3'); h.textContent = pick.name; preview.appendChild(h);
      var power = isPower(pick);
      para(spellMeta(pick), 'tag');
      para(spellTypeText(pick), 'hint');
      para(pick.desc || 'No description.');
      if (!power) para('Base cost ' + pick.cost + ' magicka' + (pick.conc ? ' per second.' : ' per cast.') + ' Each Actor pays its own cost (its skill and perks).', 'cost');
      listNotes(pick, 'an Actor').forEach(function (t) { para(t, 'hint'); });
      var knowers = rows.filter(function (r) { return knowsSpell(r, pick.id); });
      para(knowers.length ? 'Known by ' + knowers.length + ' of the ' + rows.length + ' selected: ' + knowers.map(function (r) { return slotName(r.index); }).join(', ') + '.' : 'None of the selected Actors knows it.', 'hint');
      var low = power ? [] : rows.filter(function (r) { var sk = npcSkill(r, pick.school); return sk !== null && sk < pick.skill; });
      if (low.length) para('Needs ' + pick.school + ' ' + pick.skill + ' to cast it in combat: ' + low.map(function (r) { return slotName(r.index) + ' (' + npcSkill(r, pick.school) + ')'; }).join(', ') + ' can learn it now and start using it once the skill gets there.', 'hint');
      if (pick.ai && !power) para('NPCs rarely or never cast this kind of spell in combat.', 'hint');
    }
    var tools = document.createElement('div'); tools.className = 'spell-side-tools'; top.appendChild(tools);
    var hide = button(toHide.length ? 'Hide ' + toHide.length + ' ' + word + plural(toHide.length) : pick ? 'Hide ' + pick.name : 'Hide ' + word, busy || (!toHide.length && !(pick && spellKey(pick))), function () {
      var ids = toHide.length ? toHide : [pick.id];
      var n = ids.filter(function (id) { return hideSpell(id, true); }).length;
      tickedHere().forEach(function (id) { delete groupSpellTicks[id]; });
      addResult(n + ' ' + word + (n === 1 ? ' is' : 's are') + ' hidden from the spell lists. Hidden spells… brings ' + (n === 1 ? 'it' : 'them') + ' back.');
      renderGroupEdit();
    });
    hide.id = 'gspell-hide-ticked'; hide.className = 'quiet'; setTip(hide, 'Hide the ticked (or picked) spells from every spell list (nothing changes on any Actor).'); tools.appendChild(hide);
    // 0.7.94 (user 2026-11-25): the same Hidden spells… window as on an Actor's Teach spells (one shared list).
    var hiddenN = hiddenSpellCount();
    var hiddenBtn = button('Hidden spells…' + (hiddenN ? ' (' + hiddenN + ')' : ''), busy, function () { openHiddenSpells('group'); });
    hiddenBtn.id = 'gspell-hidden-list'; hiddenBtn.className = 'quiet'; setTip(hiddenBtn, 'The spells you hid; unhide them here.'); tools.appendChild(hiddenBtn);
    ticksButton(byId('apply-gspells'), 'gspell-teach', 'Teach ' + slots.length + ':', ticked.length, busy || !slots.length, function () { groupTeach(ticked, selectedSlots(), true); },
      ' to the ' + slots.length + ' selected Actor' + plural(slots.length), groupSpellList);
  }
  var SKILL_SHORT = ['1H', '2H', 'Arch', 'Block', 'Smith', 'HvyA', 'LtA', 'Pick', 'Lock', 'Sneak', 'Alch', 'Speech', 'Alt', 'Conj', 'Dest', 'Ill', 'Rest', 'Ench'];
  function renderGroupStats(slots, target) {
    var box = document.createElement('div'); box.id = 'group-stats'; target.appendChild(box);
    var h = document.createElement('h3'); h.textContent = 'Stats'; box.appendChild(h);
    // 0.7.125 (A16): the short skill names explained in visible words (a tooltip was the only explanation).
    var key = document.createElement('p'); key.className = 'hint'; key.id = 'group-stats-key';
    key.textContent = SKILL_SHORT.map(function (k, i) { return k + ' = ' + SKILLS[i]; }).join(' · ');
    box.appendChild(key);
    var wrap = document.createElement('div'); wrap.className = 'table-wrap';
    var table = document.createElement('table'); table.className = 'stats-wide'; table.id = 'group-stats-table';
    var head = document.createElement('tr');
    ['NPC', 'Level', 'Class', 'Health', 'Magicka', 'Stamina'].concat(SKILL_SHORT).forEach(function (hd, i) { var th = document.createElement('th'); th.textContent = hd; if (i >= 6) setTip(th, SKILLS[i - 6]); head.appendChild(th); });
    table.appendChild(head);
    slots.forEach(function (i) {
      var row = snapshot.slots[i], st = row.stats, tr = document.createElement('tr');
      var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); };
      cell(slotName(i));
      if (!st || !Array.isArray(st.hms) || st.hms.length !== 6 || !Array.isArray(st.skills) || st.skills.length !== 18) { cell('Stats unavailable'); table.appendChild(tr); return; }
      cell(String(st.level)); cell(classLabel(row['class']));
      cell(st.hms[0] + ' / ' + st.hms[1]); cell(st.hms[2] + ' / ' + st.hms[3]); cell(st.hms[4] + ' / ' + st.hms[5]);
      st.skills.forEach(function (v) { cell(String(v)); });
      table.appendChild(tr);
    });
    wrap.appendChild(table); box.appendChild(wrap);
    var p = document.createElement('p'); p.className = 'hint'; p.textContent = 'Current / maximum values, as on each Actor’s Overview tab. Hover a skill heading for its full name.'; box.appendChild(p);
  }
  var groupMode = false; // 0.7.131: true from Edit selected until Back to selection (or a new opening)
  function openGroupEdit() { if (!selectedSlots().length || runner) return; groupSpellTicks = {}; groupMode = true; selected = -1; showScreen('groupedit'); showGroupTab(groupTab); }
  function leaveGroupEdit() {
    if (pending || runner) return;
    if (behaviourEdit) closeBehaviourEdit();
    if (PAGE_TAB[screen] && embedded(screen)) leavePage(screen);
    groupMode = false; showScreen('group'); renderGroup();
  }
  // ---- 0.7.22 behaviour: personality + essential/protected, with the source of every value ----
  var PERSONALITY = [
    ['Aggression', ['Unaggressive', 'Aggressive', 'Very aggressive', 'Frenzied'],
      ['Never starts a fight; defends itself and (with Assistance) its friends.', 'Attacks enemies on sight (bandits, hostile creatures). The vanilla follower setting.',
        'Also attacks neutral people on sight: guards and townsfolk. That is a crime, and you get the blame as its leader.', 'Attacks anyone on sight, you included.']],
    ['Confidence', ['Cowardly', 'Cautious', 'Average', 'Brave', 'Foolhardy'],
      ['Always flees from combat.', 'Flees from enemies stronger than itself.', 'Flees from much stronger enemies.', 'Rarely flees. The vanilla follower setting.', 'Never flees, whatever the odds.']],
    ['Morality', ['Any crime', 'Violence against enemies', 'Property crime only', 'No crime'],
      ['Will steal, trespass, attack and kill when told to.', 'Will attack enemies when told to, but not innocents.', 'Will steal or trespass when told to, never attack innocents.', 'Refuses every crime you ask of it.']],
    ['Assistance', ['Helps nobody', 'Helps allies', 'Helps friends and allies'],
      ['Stays out of fights it is not part of.', 'Joins fights to help allies.', 'Joins fights to help friends and allies (you included). The vanilla follower setting.']]
  ];
  var PROTECTION = [['', 'Essential'], ['Essential', 'Cannot die: knocked down instead of killed.'], ['Protected', 'Only you can kill it; anything else knocks it down.'], ['Mortal', 'Can be killed by anyone. Revive brings it back.']];
  // NPCB's own choice "P<0-3>[A#C#M#S#]" (P0 = never set = essential) -> {protection, values}.
  function parseBehaviourChoice(text) {
    var m = /^P([0-3])(?:A([0-3])C([0-4])M([0-3])S([0-2]))?$/.exec(text || '');
    if (!m) return null;
    return {protection: Number(m[1]) || 1, values: m[2] === undefined ? null : [Number(m[2]), Number(m[3]), Number(m[4]), Number(m[5])]};
  }
  function personalityLabel(i, value) { var names = PERSONALITY[i][1]; return value >= 0 && value < names.length ? names[value] : 'Unknown (' + value + ')'; }
  function pluginLabel(plugin) { return String(plugin || '').replace(/\.(esp|esm|esl)$/i, ''); }
  // Truth first: the engine's flags on the reference; then every source that sets them.
  function behaviourSources(row) {
    var b = row && row.behaviour, choice = parseBehaviourChoice(row && row.behaviourChoice);
    if (!b || !Array.isArray(b.av) || b.av.length !== 4 || !Array.isArray(b.record) || b.record.length !== 4) return null;
    var aliases = Array.isArray(b.aliases) ? b.aliases : [];
    var npcbAlias = function (a) { return a[0] === 'NPCBuilder.esp' && a[1] === 'NPCBBehaviourQuest'; };
    var sources = [];
    aliases.forEach(function (a) {
      if (!a[2]) return;
      // DevBench 2026-11-08: Skyrim's own follower quest flags its follower alias Protected.
      var vanillaFollower = a[0] === 'Skyrim.esm' && a[1] === 'DialogueFollower';
      sources.push({flag: a[2], npcb: npcbAlias(a), text: npcbAlias(a) ? 'Actor Builder (its Survival setting)' : vanillaFollower ? 'Skyrim’s follower system (followers are protected while they follow you; quest DialogueFollower)' : pluginLabel(a[0]) + ' (quest ' + a[1] + ', ' + a[0] + ')'});
    });
    if (b.baseEssential || b.baseProtected) {
      var flag = b.baseEssential ? 'essential' : 'protected';
      var fromRecord = !!b.baseEssential === !!b.recordEssential && !!b.baseProtected === !!b.recordProtected;
      sources.push({flag: flag, npcb: false, text: fromRecord ? 'Its base record (' + b.recordFile + ')' :
        b.sff && b.follower && b.baseEssential ? 'Simple Follower Framework (makes followers essential while they follow you)' :
        'Its base record flag, changed in game (an older Actor Builder version, a mod or the console; choosing Mortal or Protected clears an old Actor Builder one)'});
    }
    var state = b.dead ? 'Dead' : b.essential ? 'Essential' : b.protected ? 'Protected' : 'Mortal';
    var wanted = choice ? choice.protection : 1;
    var others = sources.filter(function (s) { return !s.npcb; });
    var note = '';
    if (!b.dead && PROTECTION[wanted][0] !== state) {
      note = 'Actor Builder is set to ' + PROTECTION[wanted][0] + (others.length ? ', but ' + others.map(function (s) { return s.text; }).join('; ') + ' ' + (others.length > 1 ? 'decide' : 'decides') + ' (' + state.toLowerCase() + ' wins).' : '; the game reports ' + state.toLowerCase() + '.');
    }
    if (!b.dead && (state === 'Essential' || state === 'Protected') && !sources.length) note = 'The game reports ' + state.toLowerCase() + ' but no quest alias or record flag explains it (a script set it).';
    var holders = aliases.filter(function (a) { return !npcbAlias(a); }).map(function (a) { return pluginLabel(a[0]); })
      .filter(function (p, i, all) { return all.indexOf(p) === i; });
    var personality = b.av.map(function (value, i) {
      var expected = choice && choice.values ? choice.values[i] : b.record[i];
      var source = value === expected ? (choice && choice.values ? 'Set by Actor Builder' : 'Actor Builder default') :
        'Changed by something else (Actor Builder: ' + personalityLabel(i, expected) + ')' +
        (holders.length ? '. Mods holding this NPC in a quest: ' + holders.join(', ') : '') +
        (holders.indexOf('SeverActions') !== -1 && i !== 2 ? '. SeverActions raises aggression, confidence and assistance for its followers' : '') +
        (i < 2 ? '. Fights and scripted scenes can change it for a while' : '');
      return {name: PERSONALITY[i][0], value: value, label: personalityLabel(i, value), source: source, differs: value !== expected};
    });
    return {state: state, sources: sources, note: note, dead: !!b.dead, wanted: wanted, choice: choice, personality: personality};
  }
  var ABOUT = {
    survival: 'Whether this NPC can die. Actor Builder sets it through its own quest. Other mods (Simple Follower Framework, SeverActions) can also keep an NPC alive, and the strongest setting wins: essential beats protected beats mortal. A survival change applies when you close the menu.',
    aggression: 'Whom this NPC attacks without being attacked first. It does not change how well it fights: that is its class and combat style.',
    confidence: 'Whether this NPC runs from a fight it is losing.',
    morality: 'Which crimes this NPC commits when you ask it to (follower commands such as taking an item or attacking someone). It never makes it commit crimes on its own.',
    assistance: 'Whose fights this NPC joins when it is not attacked itself.'
  };
  var behaviourEdit = null; // {key, slot, warned}
  function behaviourRows(row, info) {
    var survival = info.dead ? 'Use Revive to bring them back.' : info.sources.length ? info.sources.map(function (s) { return s.text; }).join('; ') :
      info.state === 'Mortal' ? 'Nothing keeps it alive (Actor Builder: ' + PROTECTION[info.wanted][0] + ')' : 'Unknown source';
    var pendingSurvival = Number(row.survivalPending) || 0;
    if (pendingSurvival >= 1 && pendingSurvival <= 3) survival += '. Pending: ' + PROTECTION[pendingSurvival][0] + ' (applies when you close the menu)';
    // 0.7.82: survival moved to the Survival… button (NPC page, Group Edit); the Personality tab lists the other four.
    var rows = [];
    info.personality.forEach(function (p) { rows.push({key: p.name.toLowerCase(), name: p.name, value: p.label, source: p.source, warn: p.differs}); });
    return rows;
  }
  function renderBehaviour(row) {
    var target = byId('panel-behaviour'); target.textContent = '';
    var info = behaviourSources(row);
    var para = function (text, cls) { var p = document.createElement('p'); if (cls) p.className = cls; p.textContent = text; target.appendChild(p); return p; };
    if (!info) { para('Personality unavailable for this NPC right now (NPCBuilder.esp 0.3.27 or newer is needed).', 'hint'); return; }
    var editable = !pending && row.canBehaviour && !info.dead;
    var table = document.createElement('table'); table.className = 'behaviour-table' + (editable ? ' editable' : '');
    behaviourRows(row, info).forEach(function (r) {
      var tr = document.createElement('tr'), a = document.createElement('td'), v = document.createElement('td'), s = document.createElement('td');
      a.textContent = r.name; v.textContent = r.value; s.textContent = r.source; if (r.warn) tr.className = 'differs';
      tr.appendChild(a); tr.appendChild(v); tr.appendChild(s);
      if (editable) { tr.tabIndex = 0; setTip(tr, 'Change ' + r.name.toLowerCase()); tr.onclick = function () { openBehaviourEdit(r.key); };
        tr.onkeydown = pressRow; }
      table.appendChild(tr);
    });
    target.appendChild(table);
    para(editable ? 'Click a row or a button on the left to change it; the change applies at once. Values are read live from the game while this menu is open, whoever set them; Actor Builder never overwrites another mod’s change on its own. Survival (essential, protected, mortal) is on the Combat tab.' :
      info.dead ? 'This NPC is dead: revive it first (Overview tab, Revive…).' : 'Personality cannot be changed right now.', 'hint');
  }
  // One popup per setting: what it controls, then every option with what it does; click an option to pick it.
  // 0.7.40 (user 2026-11-09): the dropdown is gone, the option list is the only selector (keyboard: Tab + Enter/Space).
  // 0.7.87 (user 2026-11-23): the pop-up's own button saves the rank (like Survival…); the tick boxes have their own button.
  var RANK_ABOUT = 'How this NPC feels about you. Friend or higher is needed to recruit or marry: an NPC that can be recruited or married never goes below Friend. The button below saves the rank; it applies when you close the menu.';
  // 0.7.87 (user 2026-11-23: keep all nine ranks, each with a note): docs/RESEARCH-RELATIONSHIP-RANKS.md section 7. Whether a
  // negative rank makes an NPC attack is not tested in game yet, so those notes say "may" and name the Aggression setting.
  var RANK_NOTES = {
    '-4': 'Hostile greetings; can’t be recruited. With a high Aggression it may attack you on sight.',
    '-3': 'Hostile greetings; can’t be recruited. With a high Aggression it may attack you on sight.',
    '-2': 'Hostile greetings; can’t be recruited. With a high Aggression it may attack you on sight.',
    '-1': 'Hostile greetings; can’t be recruited. The mildest of the hostile ranks.',
    '0': 'Neutral stranger (the default). Can’t be recruited or courted yet.',
    '1': 'Friendly greetings. Can be recruited, asked for favours, courted.',
    '2': 'Like Friend; a few quests and house deals want this.',
    '3': 'Close friend. Recruiting a follower sets this rank.',
    '4': 'Spouse-level rank. Does not marry them by itself.'
  };
  function savedSocial(row) { // what is saved for the NPC: a change waiting for the menu to close wins over the live values
    var s = parseSocial(row && row.social), w = parsePendingSocial(row && row.pendingSocial);
    if (!s && !w) return null;
    var out = s ? {follower: s.follower, marriage: s.marriage, rank: s.rank, following: s.following, married: s.married} : {follower: false, marriage: false, rank: 0, following: false, married: false};
    if (w) { out.follower = w.follower; out.marriage = w.marriage; out.rank = w.rank; }
    return out;
  }
  // Group Edit: "Friend (2), Ally (1)" from what each selected NPC has saved.
  function groupRankSummary(slots) {
    var counts = {}, order = [], off = 0;
    slots.forEach(function (i) {
      var s = savedSocial(snapshot.slots[i]);
      if (!s) { off++; return; }
      if (!(s.rank in counts)) { counts[s.rank] = 0; order.push(s.rank); }
      counts[s.rank]++;
    });
    var text = order.map(function (r) { return RANKS[String(r)] + (slots.length > 1 ? ' (' + counts[r] + ')' : ''); }).join(', ');
    return (text || 'unavailable') + (off ? (text ? ', ' : '') + off + ' unavailable' : '');
  }
  // One social change per NPC: the rank (or the tick boxes) given, the rest as saved; a follower or spouse-to-be stays Friend+.
  function socialItems(slots, change, report) {
    var items = [];
    slots.forEach(function (i) {
      var row = snapshot.slots[i], s = savedSocial(row);
      if (!s) { report(slotName(i) + ': follower settings are not readable right now. No change made.', 'fail'); return; }
      if (s.married) { report(slotName(i) + ' did not get follower settings changed because they are your spouse (locked).', 'fail'); return; }
      // The script would make a child an Ally instead (or a Friend, for Marriageable): leave it out.
      if (kidOf(row) && (change.marriage || Number(change.rank) === 4)) { report(slotName(i) + (row.child ? ' is a child' : ' has a child voice') + ': nothing changed. ' + kidNote([row]), 'fail'); return; }
      var follower = change.follower === undefined ? s.follower : change.follower, marriage = change.marriage === undefined ? s.marriage : change.marriage;
      if (s.following && !follower) { follower = true; report(slotName(i) + ' keeps follower eligibility because they are following you (dismiss them first).', 'fail'); }
      var rank = change.rank === undefined ? s.rank : Number(change.rank);
      if ((follower || marriage) && rank < 1) { rank = 1; report(slotName(i) + ': relationship raised to Friend, because recruiting and marriage need Friend or better.'); }
      items.push({verb: 'social', slot: i, text: socialText(follower, marriage, rank)});
    });
    return items;
  }
  // Shown in the box at the mouse, above "I understand, apply".
  function optionTip(value) { return behaviourEdit && behaviourEdit.key === 'aggression' && value >= 2 ? 'Click to read the warning and get an Apply button at the mouse.' : 'Click to get an Apply button at the mouse; double-click to apply it.'; }
  var AGGRESSION_WARNING = {2: 'Warning: Very aggressive NPCs attack guards and townsfolk on sight. That is a crime, and as its leader you may get the bounty. Save first.',
    3: 'Warning: Frenzied NPCs attack everyone on sight, you included, and anyone nearby. Save first.'};
  function openBehaviourEdit(key, group) {
    if (group) { openGroupBehaviourEdit(key, group); return; }
    if (pending || !snapshot || selected < 0) return;
    var row = snapshot.slots[selected], info = behaviourSources(row);
    if (!info || info.dead || !row.canBehaviour) return;
    behaviourEdit = {key: key, slot: selected, chosen: 0};
    var survival = key === 'survival', index = survival ? -1 : ['aggression', 'confidence', 'morality', 'assistance'].indexOf(key);
    var names = survival ? ['Essential', 'Protected', 'Mortal'] : PERSONALITY[index][1];
    var texts = survival ? [PROTECTION[1][1], PROTECTION[2][1], PROTECTION[3][1]] : PERSONALITY[index][2];
    var first = survival ? 1 : 0;
    var pendingSurvival = Number(row.survivalPending) || 0;
    var current = survival ? (pendingSurvival || info.wanted) : info.personality[index].value;
    byId('bd-title').textContent = (survival ? 'Survival' : PERSONALITY[index][0]) + ': ' + row.name;
    byId('bd-about').textContent = ABOUT[key];
    behaviourEdit.chosen = current;
    var note = '';
    if (survival) {
      var others = info.sources.filter(function (s) { return !s.npcb; });
      note = 'Now: ' + info.state + (pendingSurvival ? '; pending ' + PROTECTION[pendingSurvival][0] : '') + '. ' +
        (others.length ? 'Also keeping it alive: ' + others.map(function (s) { return s.text; }).join('; ') + '. That stays in force until that mod lets go.' : '') +
        (info.note ? ' ' + info.note : ''); // 0.7.82: was under the Survival row of the old Behaviour tab
    } else {
      note = 'Now: ' + info.personality[index].label + ' (' + info.personality[index].source + ').';
    }
    byId('bd-note').textContent = note;
    var render = function () {
      var list = byId('bd-options'); list.textContent = '';
      var chosen = behaviourEdit.chosen;
      names.forEach(function (label, i) {
        var value = i + first, li = document.createElement('li');
        li.className = (value === chosen ? 'chosen' : '') + (value === current ? ' current' : '');
        li.setAttribute('role', 'radio'); li.setAttribute('aria-checked', value === chosen ? 'true' : 'false');
        var h = document.createElement('strong'); h.textContent = label + (value === current ? ' (current)' : ''); li.appendChild(h);
        var p = document.createElement('span'); p.textContent = texts[i]; li.appendChild(p);
        pickRow(li, 'behaviour', value, value === chosen);
        setTip(li, optionTip(value));
        list.appendChild(li);
      });
      byId('bd-caution').textContent = survival ? CAUTION_SURVIVAL : ''; byId('bd-caution').hidden = !survival;
    };
    render = withPopCheck(keepRowFocus(render));
    behaviourEdit.draw = render; behaviourEdit.current = current;
    render();
    // 0.7.128 (Q3): on the actor page the choices open as a picker in the tab's wide area, not as a pop-up.
    var dlg = byId('behaviour-dialog'); byId('npc-pages').appendChild(dlg); dlg.className = 'inline'; dlg.removeAttribute('aria-modal');
    dlg.hidden = false;
    renderDetails();
    var picked = byId('bd-options').querySelector('li.chosen'); if (picked) picked.focus();
  }
  // 0.7.79 Group Edit: the same choices for several NPCs. 1.1.0-test18: "Relationship with you" is gone from here; it has its
  // own table on the Follower tab since 0.7.89.
  function openGroupBehaviourEdit(key, group) {
    if (pending || runner || !snapshot || !group.length) return;
    var survival = key === 'survival', index = GROUP_BEHAVIOUR.indexOf(key) - 1;
    var names = survival ? ['Essential', 'Protected', 'Mortal'] : PERSONALITY[index][1];
    var texts = survival ? [PROTECTION[1][1], PROTECTION[2][1], PROTECTION[3][1]] : PERSONALITY[index][2];
    var values = names.map(function (_, i) { return i + (survival ? 1 : 0); });
    var seen = group.map(function (i) { return groupBehaviourValue(snapshot.slots[i], key); });
    var current = seen.every(function (v) { return v !== null && v === seen[0]; }) ? seen[0] : null;
    behaviourEdit = {key: key, group: group, chosen: current === null ? values[0] : current, current: current};
    byId('bd-title').textContent = (survival ? 'Survival' : PERSONALITY[index][0]) + ': ' + group.length + ' selected NPC' + (group.length === 1 ? '' : 's');
    byId('bd-about').textContent = ABOUT[key];
    byId('bd-note').textContent = 'Now: ' + groupBehaviourSummary(group, key) + '.';
    var render = function () {
      var list = byId('bd-options'); list.textContent = '';
      var chosen = behaviourEdit.chosen;
      names.forEach(function (name, i) {
        var value = values[i], li = document.createElement('li');
        li.className = (value === chosen ? 'chosen' : '') + (value === current ? ' current' : '');
        li.setAttribute('role', 'radio'); li.setAttribute('aria-checked', value === chosen ? 'true' : 'false');
        var h = document.createElement('strong'); h.textContent = name + (value === current ? ' (all of them now)' : ''); li.appendChild(h);
        var t = document.createElement('span'); t.textContent = texts[i]; li.appendChild(t);
        pickRow(li, 'behaviour', value, value === chosen);
        setTip(li, optionTip(value));
        list.appendChild(li);
      });
      byId('bd-caution').textContent = survival ? CAUTION_SURVIVAL : ''; byId('bd-caution').hidden = !survival;
    };
    render = withPopCheck(keepRowFocus(render));
    behaviourEdit.draw = render;
    render();
    var dlg = byId('behaviour-dialog');
    // 0.7.131 (Group edit parity): inside Group edit the choices open in the tab's wide area, as on an Actor's page.
    if (groupMode) {
      if (PAGE_TAB[screen] && embedded(screen)) leavePage(screen);
      byId('npc-pages').appendChild(dlg); dlg.className = 'inline'; dlg.removeAttribute('aria-modal');
    }
    dlg.hidden = false;
    if (groupMode) renderDetails();
    var picked = byId('bd-options').querySelector('li.chosen'); if (picked) picked.focus();
  }
  function applyGroupBehaviourEdit() {
    var edit = behaviourEdit, key = edit.key, value = edit.chosen, group = edit.group;
    // 0.7.131 (Q-R3-2): inside Group edit the choices stay open; they are drawn again when the batch ends.
    var stay = groupMode && byId('behaviour-dialog').parentNode === byId('npc-pages');
    if (!stay) closeBehaviourEdit();
    var again = function () { if (stay && groupMode && behaviourEdit && behaviourEdit.group && behaviourEdit.key === key) openGroupBehaviourEdit(key, selectedSlots()); };
    var items = [], label = behaviourValueLabel(key, value), f = GROUP_BEHAVIOUR.indexOf(key) - 1;
    group.forEach(function (i) {
      var now = groupBehaviourValue(snapshot.slots[i], key);
      if (now === null) { addResult(slotName(i) + ': behaviour cannot be changed right now (dead or not readable).', 'fail'); return; }
      if (now === value) { addResult(slotName(i) + ': already ' + label.toLowerCase() + '.'); return; }
      items.push(key === 'survival' ? {verb: 'survival', slot: i, text: String(value)} : {verb: 'personality', slot: i, text: 'ACMS'.charAt(f) + value});
    });
    if (key === 'survival' && items.length) groupAwaitingClose = true;
    var title = (key === 'survival' ? 'Survival' : PERSONALITY[f][0]) + ': ' + label + (key === 'survival' ? ' (applies when you close the menu)' : '');
    // Afterwards: say where another mod or the game keeps a different value (truth first, like the Behaviour tab).
    runBatch(title, items, key === 'survival' ? again : function () {
      again();
      items.forEach(function (it) {
        var info = behaviourSources(snapshot.slots[it.slot]), p = info && info.personality[f];
        if (p && p.differs && p.value !== value) addResult(slotName(it.slot) + ' did not keep ' + p.name.toLowerCase() + ' ' + label + ' because ' + p.source.charAt(0).toLowerCase() + p.source.slice(1) + '.', 'fail');
      });
    });
  }
  function closeBehaviourEdit() {
    var dlg = byId('behaviour-dialog'), inline = dlg.parentNode === byId('npc-pages');
    behaviourEdit = null; dlg.hidden = true;
    if (inline) { byId('app').appendChild(dlg); dlg.className = 'modal'; dlg.setAttribute('aria-modal', 'true'); if (snapshot && ((selected >= 0 && onActorPage(screen)) || groupMode)) renderDetails(); }
  }
  function applyBehaviourEdit() {
    if (!behaviourEdit) return;
    if (behaviourEdit.group) { applyGroupBehaviourEdit(); return; }
    var key = behaviourEdit.key, value = behaviourEdit.chosen;
    var slot = behaviourEdit.slot; closeBehaviourEdit();
    if (key === 'survival') send('survival', slot, String(value));
    else send('personality', slot, {aggression: 'A', confidence: 'C', morality: 'M', assistance: 'S'}[key] + value);
  }
  // 0.7.87 (user 2026-11-24): Aggression above Aggressive gets a red tag (roster, NPC details, Group Edit list) and a note
  // in the Follower window. NPC 19 was left Very aggressive by an old test and fought people after being dismissed.
  function aggressionRisk(row) {
    var info = behaviourSources(row);
    if (!info || info.dead) return '';
    var v = info.personality[0].value;
    return v === 3 ? 'Frenzied' : v === 2 ? 'Very aggressive' : '';
  }
  var RISK_TEXT = {'Very aggressive': 'Attacks guards and townsfolk on sight (Personality tab → Aggression).', 'Frenzied': 'Attacks everyone on sight, you included (Personality tab → Aggression).'};
  function riskTag(risk) { var t = document.createElement('span'); t.className = 'tag risk-tag'; t.textContent = risk; setTip(t, RISK_TEXT[risk] || ''); return t; }
  // 0.7.88 (user 2026-11-24): a Disposition column (roster and Group Edit list): Aggression, then Confidence. Very aggressive
  // and Frenzied show as the red tag instead of the plain word (the tag moved here from the name).
  function fillDisposition(td, row) {
    td.className = 'disposition';
    var info = behaviourSources(row);
    if (!info || info.dead) { td.textContent = info && info.dead ? 'Dead' : ''; return; }
    var risk = aggressionRisk(row);
    if (risk) { var t = riskTag(risk); t.className += ' first'; td.appendChild(t); }
    else td.appendChild(document.createTextNode(personalityLabel(0, info.personality[0].value)));
    td.appendChild(document.createTextNode(' \u00b7 ' + personalityLabel(1, info.personality[1].value)));
  }
  var RANKS = {'-4': 'Archnemesis', '-3': 'Enemy', '-2': 'Foe', '-1': 'Rival', '0': 'Acquaintance', '1': 'Friend', '2': 'Confidant', '3': 'Ally', '4': 'Lover'};
  // "F1M0R2T0W0" -> {follower, marriage, rank, following, married}; null when unavailable.
  function parseSocial(text) {
    var m = /^F([01])M([01])R(-?[0-4])T([01])W([01])$/.exec(text || '');
    return m ? {follower: m[1] === '1', marriage: m[2] === '1', rank: Number(m[3]), following: m[4] === '1', married: m[5] === '1'} : null;
  }
  // 0.7.28: a follower change waiting for the menu to close, "F1M0R2" -> {follower, marriage, rank}; null = none.
  function parsePendingSocial(text) {
    var m = /^F([01])M([01])R(-?[0-4])$/.exec(text || '');
    return m ? {follower: m[1] === '1', marriage: m[2] === '1', rank: Number(m[3])} : null;
  }
  function socialText(follower, marriage, rank) { return 'F' + (follower ? 1 : 0) + 'M' + (marriage ? 1 : 0) + 'R' + rank; }

  // ---- 0.7.89 Follower & relationship window (user 2026-11-24: "its own window like the others, not a pop-up"). Top to
  // bottom: Recruit / Wait here / Follow me / Dismiss, two on/off toggles (glowing = on), and the relationship table, one
  // row per rank with a short line each (the shared note is said once, above the table). While a toggle is on, ranks
  // below Friend are greyed. Every click saves at once; Actor Builder applies it when the menu closes (as in 0.7.87).
  // Group Edit opens the same window for the selected NPCs (its commands stay on the Location tab). ----
  var followerSlot = -1, followerGroup = null, followerSaid = '';
  var RANK_ORDER = [4, 3, 2, 1, 0, -1, -2, -3, -4];
  var RANK_SHORT = {
    '4': 'Spouse-level rank. Doesn’t marry them by itself.',
    '3': 'Close friend. Recruiting a follower sets this rank.',
    '2': 'Like Friend; a few quests and house deals want this.',
    '1': 'Friendly. Can be recruited, asked for favours and courted.',
    '0': 'Neutral stranger (the default).',
    '-1': 'Dislikes you. The mildest hostile rank.',
    '-2': 'Hostile.',
    '-3': 'Hostile, more than a Foe.',
    '-4': 'Hostile: the worst rank.'
  };
  var RANK_TABLE_NOTE = 'How this NPC feels about you. Friend or better is needed to recruit or marry. The four ranks below Acquaintance all mean hostile greetings and no recruiting; with a high Aggression such an NPC may attack you on sight (not tested in the game yet).';
  var FOLLOWER_TOGGLES = [
    ['follower', 'Recruitable', 'On: they agree when you ask them in dialogue (“Follow me…”). The Recruit button works either way.'],
    ['marriage', 'Marriageable', 'On: you can propose while wearing an Amulet of Mara (after “The Bonds of Matrimony” has started: talk to Maramal in Riften).']
  ];
  var CHILD_NOTE = 'Not available for children: Marriageable and Lover. Ally is the highest relationship.'; // 1.0.1-test7
  // 1.1.0-test19 (item 130): the same with a child voice, whatever the race.
  var CHILD_VOICE_NOTE = 'Not available with a child voice: Marriageable and Lover. Ally is the highest relationship. Pick another voice first.';
  function kidOf(row) { return !!(row.child || row.childVoice); }
  function kidNote(rows) { return rows.some(function (r) { return r.child; }) ? CHILD_NOTE : CHILD_VOICE_NOTE; }
  var FOLLOWER_SAVES = 'Each toggle and each relationship row saves at once; Actor Builder applies it when you close the menu. Switching Recruitable or Marriageable on raises a relationship below Friend to Friend.';
  // 0.7.88 front door (option E step 1): the four commands go to Actor Builder's router in the DLL, the same one its own
  // dialogue lines use. It finds the follower mod that leads the NPC right now and checks the command took effect.
  var FOLLOWER_COMMANDS = [['recruit', 'Recruit'], ['wait', 'Wait here'], ['follow', 'Follow me'], ['dismiss', 'Dismiss']];
  var COMMANDS_NOTE = 'Recruit, Wait here, Follow me and Dismiss close the menu, then Actor Builder passes the command to whichever follower mod leads this NPC (the same as its own dialogue lines) and tells you if it didn’t work. Recruit works whether Recruitable is on or not: that toggle is for asking them yourself in dialogue.';
  var COMMANDS_CHAT = 'If you recruited them in SkyrimNet chat (SeverActions), dismiss them in chat too.';
  var ACCOMPANY_NOTE = 'Walking along with you (asked in chat), without being your follower: Wait here or Dismiss ends that.';
  function followerCommandsAllowed(row) { // which of the four make sense now (the router checks again in the game)
    var live = parseSocial(row.social) || {}, deployed = row.state.toLowerCase() === 'deployed';
    // 0.7.111: an NPC who only accompanies you (SkyrimNet's chat follow) is no follower, but Wait here / Dismiss end that.
    var along = deployed && !live.following && !!row.accompanying;
    return {recruit: deployed && !live.following, wait: deployed && (!!live.following || along), follow: deployed && !!live.following, dismiss: !!live.following || along};
  }
  function followerCommandsNote(row) {
    var notes = [COMMANDS_NOTE];
    if (row.state.toLowerCase() !== 'deployed') notes.push('Deploy them first: a backstage NPC can’t follow you.');
    if (snapshot && snapshot.severActions) notes.push(COMMANDS_CHAT);
    if (row.accompanying && !(parseSocial(row.social) || {}).following) notes.push(ACCOMPANY_NOTE);
    return notes.join(' ');
  }
  // What the toggles mean for this NPC (voice, following, aggression, backstage), from the saved settings.
  function followerNotes(row, s) {
    var notes = [], voice = VOICES.filter(function (v) { return v[0] === row.voice; })[0];
    var follower = s.follower || s.following, marriage = s.marriage;
    if (follower && voice && voice[2] === 2 && !extras.on.ownLines) notes.push('This voice (' + voiceLabel(row.voice) + ') has no confirmed follower lines; pick another voice to recruit by dialogue.');
    if (follower && voice && voice[2] === 1) notes.push('Recruiting with this voice by dialogue needs Missing Follower Dialogue Edit, or another mod that adds follower lines for this voice.');
    if (follower && isExtraKey(row.voice) && !extras.on.ownLines) notes.push('This voice (' + voiceLabel(row.voice) + ') is not on Actor Builder’s checked list: recruiting by dialogue may not be offered.');
    if (marriage && MARRIAGE_VOICES.indexOf(row.voice) === -1) notes.push('This voice (' + voiceLabel(row.voice) + ') has no marriage dialogue; pick another voice to propose.');
    if (s.following) notes.push('Following you: dismiss them to switch Recruitable off.');
    var risk = aggressionRisk(row); // 0.7.87 (user 2026-11-24)
    if (follower && risk) notes.push(risk + ': when it isn’t following you, it attacks people nearby.');
    if ((follower || marriage) && row.state.toLowerCase() !== 'deployed') notes.push('Takes effect once deployed; backstage NPCs cannot be recruited or married.');
    return notes;
  }
  function followerSlots() { return followerGroup ? followerGroup : followerSlot >= 0 ? [followerSlot] : []; }
  function openFollowerPage(slot, group) {
    if (pending || runner || !snapshot) return;
    followerGroup = group && group.length ? group.slice() : null;
    followerSlot = followerGroup ? followerGroup[0] : slot; followerSaid = ''; rankPicked = '';
    showScreen('follower'); renderFollowerPage();
  }
  function closeFollowerPage() {
    var group = followerGroup; followerSlot = -1; followerGroup = null; followerSaid = '';
    if (group) { if (groupMode) { showScreen('groupedit'); renderDetails(); renderGroupEdit(); } } else { showScreen('npc'); renderDetails(); }
  }
  var rankState = {current: null, why: {}}; // the table as drawn: the rank all shown Actors have, and why a rank is greyed
  var rankPicked = ''; // 1.1.0-test18, Group edit: the relationship row clicked last (lit while its box is open)
  // The toggles' state over the NPCs shown: 'on' (all), 'off' (none) or 'mixed'; the spouse is left out (locked),
  // and children for Marriageable (never available to them).
  function followerToggleState(key, saved) {
    if (key === 'marriage') saved = saved.filter(function (x) { return !x.child; });
    var on = saved.filter(function (x) { return key === 'follower' ? x.follower || x.following : x.marriage; }).length;
    return {on: on, of: saved.length, state: !saved.length || !on ? 'off' : on === saved.length ? 'on' : 'mixed'};
  }
  function renderFollowerPage() {
    if (!snapshot || followerSlot < 0) return;
    var group = followerGroup, slots = followerSlots(), row = snapshot.slots[followerSlot], busy = pending || !!runner;
    byId('follower-sub').textContent = group ? 'GROUP EDIT · ' + group.length + ' NPC' + (group.length === 1 ? '' : 'S') : 'SLOT ' + (followerSlot + 1) + ' · ' + (row.name || '');
    byId('follower-title').textContent = group ? 'Follower & relationship for the selected NPCs' : 'Follower & relationship: ' + (row.name || 'NPC');
    byId('follower-back').textContent = group ? '← Back to group edit' : '← Back to NPC';
    // a. the four commands (one NPC; Group Edit has them on its Location tab)
    byId('follower-commands').hidden = !!group;
    if (!group) {
      var allowed = followerCommandsAllowed(row);
      FOLLOWER_COMMANDS.forEach(function (c) {
        var b = byId('follower-' + c[0]);
        b.disabled = busy || !allowed[c[0]];
        b.onclick = function () { if (send('follower', followerSlot, c[0])) renderFollowerPage(); };
      });
    }
    byId('follower-commands-note').textContent = group ? 'Recruit, Wait here, Follow me and Dismiss for several NPCs are on Group Edit’s Location tab.' : followerCommandsNote(row);
    // b. the two toggles
    var saved = slots.map(function (i) { var x = savedSocial(snapshot.slots[i]); if (x) x.child = kidOf(snapshot.slots[i]); return x; }).filter(function (x) { return x && !x.married; });
    var states = {}, isChild = !group && !!row.child, kidRows = slots.map(function (i) { return snapshot.slots[i]; }).filter(kidOf), kids = kidRows.length, allKids = kids === slots.length;
    FOLLOWER_TOGGLES.forEach(function (t) {
      var st = followerToggleState(t[0], saved), b = byId('fp-' + t[0]);
      states[t[0]] = st.state;
      b.className = 'toggle' + (st.state === 'on' ? ' on' : st.state === 'mixed' ? ' mixed' : '');
      b.setAttribute('aria-pressed', st.state === 'on' ? 'true' : st.state === 'mixed' ? 'mixed' : 'false');
      b.textContent = t[1] + (st.state === 'on' ? ': on' : st.state === 'mixed' ? ': ' + st.on + ' of ' + st.of : ': off');
      setTip(b, t[2]);
      var locked = t[0] === 'follower' && !group && saved[0] && saved[0].following;
      // 1.0.1-test7 child Actors: never marriage-eligible (Actor Builder also refuses it in the game).
      var childLock = t[0] === 'marriage' && allKids;
      if (childLock) { b.textContent = t[1] + (kidNote(kidRows) === CHILD_NOTE ? ': not available for children' : ': not available with a child voice'); setTip(b, kidNote(kidRows)); }
      b.disabled = busy || !st.of || !!locked || childLock;
      b.onclick = function () { setFollowerFlag(t[0], st.state !== 'on'); };
    });
    // 1.0.1-test7: "Child can fight" (Actor Builder's child Actors only); saves at once, kept in the save.
    var fight = byId('fp-childfight');
    fight.hidden = !isChild;
    if (isChild) {
      fight.className = 'toggle' + (row.childFight ? ' on' : '');
      fight.setAttribute('aria-pressed', row.childFight ? 'true' : 'false');
      fight.textContent = 'Child can fight' + (row.childFight ? ': on' : ': off');
      setTip(fight, 'On: this child fights and can be hurt in a fight. Off: it runs away from fights like other children (it can still be hurt).');
      fight.disabled = busy;
      fight.onclick = function () { if (send('childfight', followerSlot, row.childFight ? '0' : '1')) renderFollowerPage(); };
    }
    // 1.2.1-test1 (roadmap 167): Reset Clothes, next to Child can fight. Actor Builder's child outfit again, once; closes the menu.
    var clothes = byId('fp-resetclothes');
    clothes.hidden = !isChild;
    if (isChild) {
      setTip(clothes, 'Puts Actor Builder\u2019s Child\u2019s Clothes and shoes on this child again, in place of any outfit it has now (another mod\u2019s too). A Hearthfire clothes token it wore comes back into its inventory. Closes the menu to run.');
      var clothesInfo = behaviourSources(row);
      clothes.disabled = busy || !!(clothesInfo && clothesInfo.dead);
      clothes.onclick = function () { send('resetclothes', followerSlot, ''); };
    }
    byId('fp-toggle-about').textContent = FOLLOWER_TOGGLES.map(function (t) { return t[1] + ' — ' + t[2]; }).join(' ');
    var notes = !group && saved[0] ? followerNotes(row, saved[0]) : [];
    if (allKids) notes.push(kidNote(kidRows));
    else if (kids) notes.push((kidRows.every(function (r) { return r.child; }) ? 'Children' : kidRows.some(function (r) { return r.child; }) ? 'Children and Actors with a child voice' : 'Actors with a child voice') + ' among them are left out of Marriageable and Lover.');
    if (group && slots.length > saved.length) notes.push('Your spouse is never changed.');
    byId('fp-notes').textContent = notes.join(' '); byId('fp-notes').hidden = !notes.length;
    byId('fp-caution').textContent = FOLLOWER_SAVES;
    // c. the relationship table; d. below Friend greyed while a toggle is on (for every NPC shown)
    var floor = states.follower === 'on' || (states.marriage === 'on' && !kids);
    var ranks = saved.map(function (x) { return x.rank; });
    var current = ranks.length && ranks.every(function (r) { return r === ranks[0]; }) ? ranks[0] : null;
    byId('fp-rank-note').textContent = RANK_TABLE_NOTE + (floor ? ' Recruitable or Marriageable is on, so the ranks below Friend are greyed.' : '') +
      (group ? ' Now: ' + groupRankSummary(slots) + '.' : '');
    var body = byId('fp-rank-rows'); body.textContent = '';
    rankState = {current: current, why: {}};
    RANK_ORDER.forEach(function (r) {
      var childBlocked = allKids && r === 4, tr = document.createElement('tr'), blocked = (floor && r < 1) || childBlocked;
      tr.className = ((group && rankPicked ? rankPicked === String(r) : r === current) ? 'selected' : '') + (blocked ? ' unused' : '');
      tr.setAttribute('data-rank', String(r));
      pickRow(tr, 'rank', r, r === current);
      if (blocked) { rankState.why[r] = childBlocked ? kidNote(kidRows) : 'Needs Recruitable and Marriageable off: recruiting and marriage need Friend or better.'; tr.setAttribute('aria-disabled', 'true'); setTip(tr, rankState.why[r]); }
      var name = document.createElement('td'); name.textContent = RANKS[String(r)];
      if (r === current) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = group && slots.length > 1 ? 'all of them now' : 'current'; name.appendChild(t); }
      var d = document.createElement('td'); d.textContent = RANK_SHORT[String(r)];
      tr.appendChild(name); tr.appendChild(d);
      if (!blocked) setTip(tr, group ? 'Click to get a Save button at the mouse; double-click to save it.' : 'Click to save it (applies when you close the menu).');
      body.appendChild(tr);
    });
    byId('fp-feedback').textContent = followerSaid;
  }
  function followerSaveOne(follower, marriage, rank, said) {
    var raised = (follower || marriage) && rank < 1;
    if (raised) rank = 1;
    if (send('social', followerSlot, socialText(follower, marriage, rank))) {
      followerSaid = 'Saved: applies when you close the menu.' + (raised ? ' Relationship raised to Friend: recruiting and marriage need Friend or better.' : '') + (said ? ' ' + said : '');
    }
    renderFollowerPage();
  }
  function followerSaveGroup(title, change) {
    var items = socialItems(followerGroup, change, addResult);
    if (items.length) groupAwaitingClose = true;
    followerSaid = title + ': saved for ' + items.length + ' NPC' + (items.length === 1 ? '' : 's') + '. Group Edit’s Results list each answer.';
    runBatch(title, items, function () { renderFollowerPage(); }, {progress: 'fp-progress'});
    renderFollowerPage();
  }
  function setFollowerFlag(key, value) {
    if (pending || runner) return;
    var label = key === 'follower' ? 'Recruitable' : 'Marriageable';
    if (followerGroup) {
      var change = {}; change[key] = value;
      followerSaveGroup(label + ': ' + (value ? 'on' : 'off') + ' (applies when you close the menu)', change); return;
    }
    var s = savedSocial(snapshot.slots[followerSlot]);
    if (!s || s.married) return;
    followerSaveOne(key === 'follower' ? value || s.following : s.follower || s.following, key === 'marriage' ? value : s.marriage, s.rank);
  }
  function setFollowerRank(rank) {
    if (pending || runner) return;
    rankPicked = '';
    if (followerGroup) { followerSaveGroup('Relationship with you: ' + RANKS[String(rank)] + ' (applies when you close the menu)', {rank: rank}); return; }
    var s = savedSocial(snapshot.slots[followerSlot]);
    if (!s || s.married) return;
    followerSaveOne(s.follower || s.following, s.marriage, rank);
  }
  function voiceLabel(key) {
    if (!key) return 'Unavailable';
    if (isExtraKey(key)) { var xv = extras.voiceMap[key]; return xv ? xv.label + (xv.female ? ' (female)' : ' (male)') : 'Voice from ' + (extraPlugin(key) || 'another mod'); }
    var known = VOICES.some(function (v) { return v[0] === key; });
    var text = key.replace(/^DLC\d/, '').replace(/^(Male|Female)/, '').replace(/([a-z])([A-Z])/g, '$1 $2');
    return known ? text + (/^Female/.test(key.replace(/^DLC\d/, '')) ? ' (female)' : ' (male)') : key;
  }
  function suggestedVoice(row) {
    if (row.child) return row.female ? 'FemaleChild' : 'MaleChild'; // 1.1.0-test19 (item 130): only suggested, never set
    var suffix = RACE_VOICES[String(row.race || '').replace(/ vampire$/, '')]; // 0.7.95: a vampire race suggests its race's voice
    var key = suffix ? (row.female ? 'Female' : 'Male') + suffix : '';
    // An adult with a child voice (it just grew up) and no voice of its race: its own voice.
    return VOICES.some(function (v) { return v[0] === key && !!v[1] === !!row.female; }) ? key : isChildVoice(row.voice) ? 'Original' : '';
  }
  function validName(value) {
    if (!value || !/[^ ]/.test(value) || /[\x00-\x1f\x7f]/.test(value)) return false;
    try { return encodeURIComponent(value).replace(/%[A-F\d]{2}/gi, 'x').length <= 64; }
    catch (_) { return false; }
  }
  // 0.7.28 (user 2026-11-08): which confirmations keep the menu open. 'now' = applied at once; 'pending' = saved when
  // the menu closes. Everything else (race, reset, revive, deploy, recall) closes the menu to run.
  var STAYS_OPEN = {childfight: 'now', voice: 'now', combatstyle: 'now', 'class': 'now', rename: 'pending', social: 'pending', savepreset: 'pending', deletepreset: 'now', capturenpc: 'now', renamepreset: 'now', vampireface: 'pending'}; // 0.7.101: the NPC page's vampire face switch waits for the close
  // Yellow notes (user 2026-11-08): every change the menu cannot show until it is closed and reopened says so.
  var CAUTION_PENDING = 'Saved when you close the menu. Until you close it and open it again, this menu shows the change as pending.';
  var CAUTION_CLOSES = 'This closes the menu to run. The menu shows the result only after you open it again (your hotkey, or your SKSE Menu Framework key → Actor Builder → Open Actor Builder menu).';
  var CAUTION_SURVIVAL = 'Survival changes when you close the menu. Until you close it and open it again, Actor Builder shows it as pending.';
  // Commands that change nothing in the game: no 'pending' lock, no Working… line. 0.7.56: the Options page ones
  // (settings file, bug report folder, Explorer) answer through npcbOptions.
  var QUIET = {poll: 1, spellcosts: 1, classinfo: 1, styleinfo: 1, voiceinfo: 1, voiceplay: 1, voicestop: 1, voicestate: 1, raceinfo: 1, perksinfo: 1, hotkeycapture: 1, hotkeyclear: 1, notifications: 1, presets: 1, copyinfo: 1, options: 1, setoption: 1, bugreport: 1, openfolder: 1};
  function envelope(verb, slot, text) {
    return [snapshot.generation, snapshot.session, verb, slot, text || ''].join('|');
  }
  function send(verb, slot, text) {
    if (!snapshot || pending || typeof window.npcbCommand !== 'function') return false;
    if (!QUIET[verb]) { pending = true; workingFor(verb, slot); }
    window.npcbCommand(envelope(verb, slot, text));
    if (verb === 'personality' || verb === 'survival' || STAYS_OPEN[verb]) {
      byId('feedback').textContent = 'Working…'; renderDetails();
    } else if (verb === 'teachspell' || verb === 'removespell' || verb === 'cleareffect') {
      if (!(runner && runner.spells)) byId('spells-feedback').textContent = 'Working…'; // 0.7.79: a batch keeps its lines
      spellListKey = ''; renderSpells(); renderDetails();
    } else if (!QUIET[verb]) {
      byId('feedback').textContent = 'Request sent. This window closes before gameplay operations run.';
      renderDetails();
    }
    return true;
  }
  // 0.7.125 Stage L (decisions 1-5): top tabs Roster / Group edit / Copy NPC / Notification log / Settings; the actor page
  // and Settings show their own smaller second row of tabs; the header names the page.
  var PAGE_NAMES = {roster: 'Roster', npc: 'Actor', 'class': 'Change class', voice: 'Change voice', race: 'Change race', style: 'Change combat style',
    follower: 'Follower & relationship', group: 'Group edit', groupedit: 'Group edit', log: 'Notification log', settings: 'Settings', presets: 'Load NPC', copy: 'Copy NPC'};
  // 0.7.128 (open item 77): the Race, Voice, Class, Combat style and Follower pages open INSIDE the actor page's tabs
  // (their section moves into #npc-pages, their info box into the top-right box); for Group Edit they stay pages.
  var PAGE_TAB = {'class': 'combat', style: 'combat', race: 'biology', voice: 'biology', follower: 'follower'};
  var PAGE_SECTION = {'class': 'class-page', style: 'style-page', race: 'race-page', voice: 'voice-page', follower: 'follower-page'};
  var PAGE_INFO = {'class': 'class-detail', style: 'style-detail', race: 'race-detail', voice: 'voice-detail'};
  var NPC_TABS = ['stats', 'follower', 'combat', 'spells', 'biology', 'behaviour', 'perks'];
  var tabPicker = {combat: 'class', biology: 'race'}; // Q4: the first button's picker, then the last one used
  function pageGroup(next) {
    return next === 'class' ? classGroup : next === 'style' ? styleGroup : next === 'race' ? raceGroup : next === 'voice' ? voiceGroup : next === 'follower' ? followerGroup : null;
  }
  // 0.7.131: Group edit's pickers open inside its tabs too (groupMode), the Actor's outside it.
  function embedded(next) { return !!PAGE_TAB[next] && (groupMode ? !!pageGroup(next) : !pageGroup(next)); }
  function onActorPage(next) { return next === 'npc' || embedded(next); }
  function placePage(key, inside) {
    var section = byId(PAGE_SECTION[key]), host = inside ? byId('npc-pages') : document.querySelector('.content');
    if (section.parentNode !== host) host.appendChild(section);
    var info = PAGE_INFO[key] && byId(PAGE_INFO[key]);
    if (info) { var to = inside ? byId('npc-info') : section; if (info.parentNode !== to) to.appendChild(info); }
  }
  function showScreen(next) {
    if (next === 'overview' || next === 'options') next = next === 'options' ? 'settings' : 'roster';
    // 0.7.131: Group edit ends on any page that is not one of its tabs or pickers.
    if (groupMode && next !== 'groupedit' && !(PAGE_TAB[next] && pageGroup(next))) groupMode = false;
    screen = next;
    var embed = embedded(next), actor = next === 'npc' || embed || next === 'groupedit';
    if (PAGE_TAB[next]) placePage(next, embed);
    if (embed && groupMode) groupTab = PAGE_TAB[next];
    else if (embed) { npcTab = PAGE_TAB[next]; if (tabPicker[npcTab]) tabPicker[npcTab] = next; }
    byId('roster').hidden = next !== 'roster';
    byId('npc').hidden = !actor;
    byId('class-page').hidden = next !== 'class';
    byId('voice-page').hidden = next !== 'voice';
    byId('race-page').hidden = next !== 'race';
    byId('style-page').hidden = next !== 'style';
    byId('follower-page').hidden = next !== 'follower';
    byId('group').hidden = next !== 'group';
    byId('log-page').hidden = next !== 'log';
    paintFeedback();
    byId('settings-page').hidden = next !== 'settings';
    byId('nav-settings').className = next === 'settings' ? 'active' : '';
    byId('preset-page').hidden = next !== 'presets';
    byId('copy-page').hidden = next !== 'copy';
    byId('nav-copy').className = next === 'copy' ? 'active' : '';
    byId('nav-log').className = next === 'log' ? 'active' : '';
    // 0.7.128 (open item 76): Group edit is a mode of the Roster (its button sits on the Roster), not a top tab.
    byId('nav-roster').className = next === 'roster' || actor || next === 'presets' || next === 'group' || next === 'groupedit' || PAGE_TAB[next] ? 'active' : '';
    byId('sub-npc').hidden = !actor;
    byId('sub-settings').hidden = next !== 'settings';
    var name = PAGE_NAMES[next] || '';
    if (actor && snapshot && selected >= 0 && snapshot.slots[selected]) name = snapshot.slots[selected].name || builderName(selected);
    if (actor && groupMode) name = 'Group edit';
    byId('page-name').textContent = name;
    if (actor) paintNpcTabs();
    checkMousePop(); // RACE-POPUP
    paintMoreBelowSoon();
  }
  // Which tab button is lit and which areas of the actor page show (left dock, top-right box, wide area).
  function paintNpcTabs() {
    paintNpcBar();
    if (groupMode) { paintGroupTabs(); return; }
    byId('gpanel-top').hidden = true; byId('gpanel-wide').hidden = true; byId('group-results-box').hidden = true; byId('group-progress').hidden = true;
    var t = npcTab, info = byId('npc-info'), inlineEdit = behaviourEdit && !behaviourEdit.group;
    NPC_TABS.forEach(function (k) { byId('tab-' + k).className = k === t ? 'active' : ''; });
    byId('panel-stats').hidden = t !== 'stats';
    byId('npc-summary').hidden = t !== 'stats';
    byId('panel-behaviour').hidden = t !== 'behaviour';
    byId('panel-perks').hidden = t !== 'perks';
    byId('perks-detail').hidden = t !== 'perks';
    byId('spells').hidden = t !== 'spells';
    byId('info-spells').hidden = t !== 'spells';
    byId('dock-follower').hidden = t !== 'follower';
    byId('dock-spells').hidden = t !== 'spells';
    byId('dock-perks').hidden = t !== 'perks';
    Object.keys(PAGE_INFO).forEach(function (k) { var d = byId(PAGE_INFO[k]); if (d.parentNode === info) d.hidden = screen !== k; else d.hidden = false; });
    var picker = PAGE_TAB[screen] === t && embedded(screen);
    // 0.7.129 (item 83): Teach spells shows the spell's info pane top right. 1.1.0-test18: the frame under the left column
    // holds only its Teach button for ticked spells; every list applies from the box at the mouse.
    var teach = t === 'spells' && spellView === 'teach';
    // 0.7.131 (item 94): Known spells shows the same pane (the clicked spell's info); Hide spell / Hidden spells only on Teach.
    byId('spell-pane').hidden = t !== 'spells';
    document.querySelector('#spell-pane .spell-side-tools').hidden = !teach;
    byId('effects-tools').hidden = !(t === 'spells' && spellView === 'effects');
    byId('npc-apply').hidden = byId('apply-spells').hidden = !teach; byId('apply-gspells').hidden = true;
    var top = t === 'stats' || t === 'behaviour' || t === 'perks' || t === 'spells' || (picker && !!PAGE_INFO[screen]);
    // The info pane keeps one size and scrolls inside (pickers and Teach spells); spells' Known view has no pane.
    var fixed = (picker && !!PAGE_INFO[screen]) || t === 'spells';
    document.querySelector('#npc .npc-grid').className = 'npc-grid' + (top ? '' : ' no-top') + (fixed ? ' fixed-info' : '');
    var hint = byId('npc-tab-hint'), idle = screen === 'npc' && !inlineEdit && (t === 'combat' || t === 'biology' || t === 'follower');
    var row = snapshot && selected >= 0 ? snapshot.slots[selected] : null, soc = row ? parseSocial(row.social) : null;
    hint.hidden = !idle;
    hint.textContent = t === 'combat' ? 'Pick Class…, Combat style… or Survival… on the left.' : t === 'biology' ? 'Pick Race… or Voice… on the left.' :
      t === 'follower' ? (soc && soc.married ? 'Your spouse: follower and relationship settings are locked.' : 'Follower settings are not available for this Actor right now.') : '';
  }
  // 0.7.131: the bar above the tabs (Back, Previous / Next Actor), for an Actor or for Group edit.
  function paintNpcBar() {
    byId('npc-back').textContent = groupMode ? '\u2190 Back to selection' : '\u2190 Back to roster';
    setTip(byId('npc-back'), groupMode ? 'Back to the Group edit list with your ticks (Esc).' : 'Back to the Roster (Esc).');
    document.querySelector('#npc .npc-step').hidden = groupMode;
    byId('tab-perks').hidden = groupMode;
  }
  // Group edit's tabs: the same areas as an Actor's (left column, top-right box, wide area, Teach frame).
  function paintGroupTabs() {
    var t = groupTab, info = byId('npc-info');
    NPC_TABS.forEach(function (k) { byId('tab-' + k).className = k === t ? 'active' : ''; });
    ['panel-stats', 'npc-summary', 'panel-behaviour', 'panel-perks', 'perks-detail', 'spells', 'info-spells', 'dock-follower', 'dock-spells', 'dock-perks', 'npc-tab-hint', 'spell-pane'].forEach(function (id) { byId(id).hidden = true; });
    Object.keys(PAGE_INFO).forEach(function (k) { var d = byId(PAGE_INFO[k]); if (d.parentNode === info) d.hidden = screen !== k; else d.hidden = false; });
    var picker = PAGE_TAB[screen] === t && embedded(screen), spells = t === 'spells';
    byId('npc-apply').hidden = byId('apply-gspells').hidden = !spells; byId('apply-spells').hidden = true;
    byId('gpanel-top').hidden = !(spells || t === 'behaviour');
    byId('gpanel-wide').hidden = false; byId('group-results-box').hidden = false; byId('group-progress').hidden = false;
    var top = spells || t === 'behaviour' || (picker && !!PAGE_INFO[screen]);
    var fixed = (picker && !!PAGE_INFO[screen]) || spells;
    document.querySelector('#npc .npc-grid').className = 'npc-grid' + (top ? '' : ' no-top') + (fixed ? ' fixed-info' : '');
  }
  // Leaves an open picker without the redraws its Back button does (a tab switch draws the new tab itself).
  function leavePage(key) {
    if (key === 'class') classSlot = -1; else if (key === 'style') styleSlot = -1; else if (key === 'race') raceSlot = -1;
    else if (key === 'voice') { send('voicestop', -1); voicePlaying = ''; voiceSlot = -1; } else if (key === 'follower') { followerSlot = -1; followerSaid = ''; }
    if (groupMode) { // 0.7.131: a Group edit picker goes back to its tab
      if (key === 'class') classGroup = null; else if (key === 'style') styleGroup = null; else if (key === 'race') raceGroup = null;
      else if (key === 'voice') voiceGroup = null; else if (key === 'follower') followerGroup = null;
      showScreen('groupedit'); return;
    }
    showScreen('npc');
  }
  // Opens the picker a tab shows (Q4): Class / Combat style / Survival on Combat, Race / Voice on Biology.
  function openTabPicker(tab, picker) {
    if (pending || !snapshot || selected < 0) return;
    picker = picker || tabPicker[tab];
    if (behaviourEdit && !behaviourEdit.group && picker !== 'survival') closeBehaviourEdit();
    if (PAGE_TAB[screen] && embedded(screen) && screen !== picker) leavePage(screen);
    tabPicker[tab] = picker;
    var r = snapshot.slots[selected], can = {'class': r.canClass, style: r.canCombatStyle, race: r.canRace, voice: r.canVoice, survival: true};
    if (!can[picker]) { renderDetails(); return; }
    if (picker === 'class') openClassPage(selected); else if (picker === 'style') openStylePage(selected);
    else if (picker === 'race') openRacePage(selected); else if (picker === 'voice') openVoicePage(selected);
    // 0.7.131 (item 86, user 0827): the left button of the picker that opened is lit at once (Combat opens on Class lit,
    // Biology on Race lit), not only after the next state update redraws the column.
    if (screen === picker) { renderDetails(); return; }
    if (picker === 'survival') { var row = snapshot.slots[selected], info = behaviourSources(row); if (info && !info.dead && row.canBehaviour) openBehaviourEdit('survival'); else { tabPicker[tab] = 'class'; renderDetails(); } }
  }
  // 0.7.128 (picker pattern 5): a second click on the same row within 0.45 s is a double-click = Apply. Timed by hand
  // because the first click redraws the table, so the browser's dblclick would land on a new row element.
  var lastPick = {kind: '', key: '', at: 0};
  function doublePick(kind, key) {
    var now = Date.now(), twice = lastPick.kind === kind && lastPick.key === key && now - lastPick.at < 450;
    lastPick = twice ? {kind: '', key: '', at: 0} : {kind: kind, key: key, at: now};
    return twice;
  }
  // ==== AT-MOUSE (1.1.0-test17, user 2026-12-12; grew out of 1.1.0's race popup): every question opens at the mouse, next
  // to the button or row that asked, never over it and never under the pointer. Two steps: 1 is #race-pop, the small box
  // after a click on a list row (1.1.0-test18: every list, see LISTS; the id is from the first one); 2 is #confirmation
  // itself with the class at-mouse (no dark veil), so its text, boxes, confirm button and Esc stay one piece of code. A box
  // with a text field (Rename, Save NPC, Rename preset) also gets the class typed: a light veil, and a click outside does
  // not close it. With no click to open at (the page opened it by itself), the question stays in the middle. ====
  // {step, list + key: the row it belongs to or '', opener, area, point, ctx, top: the opener's place, at: open time, side,
  //  sig: what the small box said, typed}
  var mousePop = null;
  function mousePopOpen() { return !!mousePop; }
  function mousePopBox() { return mousePop && mousePop.step === 2 ? byId('confirmation').querySelector('.dialog') : byId('race-pop'); }
  function insideMousePop(el) { var b = mousePop && mousePopBox(); return !!(b && el && b.contains(el)); }
  function popContext() {
    return [screen, selected, npcTab, groupMode, groupTab, raceSlot, raceGroup, classSlot, classGroup, styleSlot, styleGroup, voiceSlot, voiceGroup && voiceGroup.slots, followerSlot, followerGroup,
      spellSlot, spellView, spellList, groupSpellList, behaviourEdit ? behaviourEdit.key : ''].join('|');
  }
  // ---- list rows ----
  // Every row of a pick list is marked with its list and key. What takes the click and the focus is the row, or its name
  // button where the row also holds a tick box. One row per list is in the Tab order: the lit one, else the first.
  function pickRow(row, list, key, lit) {
    var el = rowFocus(row);
    row.setAttribute('data-pick', list); row.setAttribute('data-key', String(key)); el.tabIndex = lit ? 0 : -1;
    el.onclick = function (event) { clickRow(list, String(key), event); };
  }
  function rowFocus(row) { return row.querySelector('button.pick') || row; }
  function listRows(list) { return Array.prototype.slice.call(document.querySelectorAll('[data-pick="' + list + '"]')); }
  function rowEl(list, key) { return listRows(list).filter(function (r) { return r.getAttribute('data-key') === String(key); })[0] || null; }
  // The list row an element stands for (not its tick box); null when it is something else.
  function rowOf(el) {
    for (var r = el; r && r !== document && r.getAttribute; r = r.parentNode) if (r.getAttribute('data-pick')) return rowFocus(r).contains(el) ? r : null;
    return null;
  }
  function focusRow(list, key) {
    var row = rowEl(list, key), el = row && rowFocus(row);
    if (el && document.activeElement !== el) el.focus({preventScroll: true});
  }
  // Scrolls just enough to see the whole row: clear of the table's fixed header and of the "More below" strip (2 rem).
  function showRow(row) {
    if (!row) return;
    var rem = parseFloat(getComputedStyle(document.documentElement).fontSize) || 16;
    for (var p = row.parentNode; p && p !== document.body && p.nodeType === 1; p = p.parentNode) {
      if (!/(auto|scroll)/.test(window.getComputedStyle(p).overflowY) || p.scrollHeight <= p.clientHeight) continue;
      var r = row.getBoundingClientRect(), q = p.getBoundingClientRect(), head = p.classList.contains('table-wrap') ? p.querySelector('thead') : null;
      var top = q.top + p.clientTop + (head ? head.offsetHeight : 0) + 2, bottom = q.top + p.clientTop + p.clientHeight - 2.1 * rem;
      if (r.bottom > bottom) p.scrollTop += Math.ceil(r.bottom - bottom);
      r = row.getBoundingClientRect(); if (r.top < top) p.scrollTop -= Math.ceil(top - r.top);
    }
  }
  // A redraw replaces the rows: the focus goes back to the same row, and each list keeps one row in the Tab order.
  function keepRowFocus(render) {
    return function () {
      var had = rowOf(document.activeElement), list = had && had.getAttribute('data-pick'), key = had && had.getAttribute('data-key');
      var out = render.apply(this, arguments);
      if (had && !document.body.contains(had)) focusRow(list, key);
      Object.keys(LISTS).forEach(function (l) {
        var one = '[data-pick="' + l + '"]', first = document.querySelector(one);
        if (first && !document.querySelector(one + '[tabindex="0"],' + one + ' > button[tabindex="0"]')) rowFocus(first).tabIndex = 0;
      });
      return out;
    };
  }
  // What was clicked, so that it can be found again: a redraw replaces the buttons and rows, and a kept element measures 0.
  function openerOf(el) {
    var row = el && (el.getAttribute('data-pick') ? el : rowOf(el));
    return row ? {list: row.getAttribute('data-pick'), key: row.getAttribute('data-key'), el: row} : el ? {id: el.id || '', el: el} : null;
  }
  function openerEl(o) {
    var el = !o ? null : o.list ? rowEl(o.list, o.key) : o.id ? byId(o.id) : o.el;
    return el && document.body.contains(el) && el.offsetWidth ? el : null;
  }
  function focusOpener(o) { var el = openerEl(o); if (el && o.list) el = rowFocus(el); if (el && document.activeElement !== el) el.focus(); }
  function clearPlace(section) {
    var d = section.querySelector('.dialog');
    section.classList.remove('at-mouse'); section.classList.remove('typed'); d.classList.remove('flip');
    d.style.left = d.style.top = d.style.width = d.style.maxHeight = '';
  }
  function hideMousePop() {
    if (!mousePop) return;
    mousePop = null;
    if (byId('race-pop')) byId('race-pop').hidden = true;
    var q = byId('confirmation');
    if (q.classList.contains('at-mouse')) { q.hidden = true; proposal = null; }
    clearPlace(q);
  }
  // Where the click was. A click made with the keyboard (Enter) has no mouse position: null = use the row or button itself.
  // Should the game's web view leave detail at 0 for a real click, the last mouse press (under a second ago) says where.
  var lastPress = {x: 0, y: 0, at: 0};
  document.addEventListener('mousedown', function (event) { lastPress = {x: event.clientX, y: event.clientY, at: Date.now()}; }, true);
  function clickPoint(event) {
    if (event && event.detail > 0 && typeof event.clientX === 'number') return {x: event.clientX, y: event.clientY};
    return event && event.type === 'click' && Date.now() - lastPress.at < 1000 ? {x: lastPress.x, y: lastPress.y} : null;
  }
  // The last click on a button or list row, measured before anything is redrawn. Questions read it themselves, so the code
  // that asks one needs no change. A click inside a question (Continue…) keeps the first opener, for Esc and the checks below.
  var lastClick = null;
  document.addEventListener('click', function (event) {
    var el = event.target;
    while (el && el !== document && el.tagName !== 'BUTTON' && !rowOf(el)) el = el.parentNode;
    if (el && el !== document) el = rowOf(el) || el;
    lastClick = el && el !== document ? {opener: insideMousePop(el) ? mousePop.opener : openerOf(el), area: anchorArea(el), point: clickPoint(event), at: Date.now()} : null;
  }, true);
  function recentClick() { return lastClick && Date.now() - lastClick.at < 1000 && openerEl(lastClick.opener) && lastClick.area.right > lastClick.area.left ? lastClick : null; }
  // What the box must not cover. A list row: the part of it that can be seen (its table scrolls), and the right end of its
  // name. A button: the button, or its whole table row.
  function anchorArea(el) {
    var pick = !!el.getAttribute('data-pick'), host = !pick && el.parentNode && el.parentNode.tagName === 'TD' ? el.parentNode.parentNode : el;
    var r = host.getBoundingClientRect(), own = el.getBoundingClientRect(), top = Math.max(0, r.top), bottom = Math.min(window.innerHeight, r.bottom);
    for (var p = host.parentNode; p && p !== document.body && p.nodeType === 1; p = p.parentNode) {
      if (!/(auto|scroll|hidden)/.test(window.getComputedStyle(p).overflowY)) continue;
      var pr = p.getBoundingClientRect(), head = p.classList.contains('table-wrap') && p.querySelector('thead');
      // 1.1.0-test19: a tall row can be partly under the table's fixed header; that part cannot be seen either
      top = Math.max(top, pr.top + (head && !head.contains(host) ? head.offsetHeight : 0)); bottom = Math.min(bottom, pr.bottom);
    }
    var area = {button: !pick, top: top, bottom: Math.max(top, bottom), rawTop: own.top, left: own.left, right: own.right};
    if (pick) { var name = document.createRange(); name.selectNodeContents(rowFocus(el) === el ? el.children[0] : rowFocus(el)); area.nameRight = Math.max(r.left, name.getBoundingClientRect().right) + 8; }
    return area;
  }
  // Puts the box next to the pointer: above the row or button (the box's buttons are then the nearest part), else below it,
  // with a corner at the pointer's x. It tries the widths in turn, so long text gets wider before it gets a scroll bar. Only
  // when neither side can hold it, it goes beside the button or the row's name. The pointer is never inside the box.
  // aside (rem): starts that far beside the pointer, so a straight move up or down to the next row misses the box.
  function placeAtMouse(box, point, area, widths, aside) {
    var W = window.innerWidth, H = window.innerHeight, rem = parseFloat(getComputedStyle(document.documentElement).fontSize) || 16, m = 8, gap = 4;
    var at = point || {x: area.button ? Math.min(area.left + 2 * rem, (area.left + area.right) / 2) : area.left + 2 * rem, y: (area.top + area.bottom) / 2};
    var edgeUp = Math.min(area.top, at.y) - gap, edgeDown = Math.max(area.bottom, at.y) + gap, up = edgeUp - m, down = H - m - edgeDown;
    var put = function (left, top) { box.style.left = Math.round(left) + 'px'; box.style.top = Math.round(top) + 'px'; box.classList.toggle('flip', left + box.offsetWidth / 2 < at.x); }; // flip: buttons on the pointer's side
    var size = function (w, max) { box.style.width = w ? w + 'px' : ''; box.style.maxHeight = max ? Math.floor(max) + 'px' : 'none'; return {w: box.offsetWidth, h: box.offsetHeight}; };
    var off = (aside || 0) * rem;
    var across = function (w) { return at.x + off + w <= W - m ? at.x + off : at.x - off - w >= m ? at.x - off - w : Math.max(m, W - m - w); };
    put(0, 0);
    var wide = widths.map(function (w) { return w ? Math.min(w * rem, W - 2 * m) : 0; }), s;
    for (var i = 0; i < wide.length; i++) {
      s = size(wide[i], 0);
      if (s.h <= up) { put(across(s.w), edgeUp - s.h); return 'above'; }
      if (s.h <= down) { put(across(s.w), edgeDown); return 'below'; }
    }
    // Beside: next to the button, or over the rest of the row but not its name.
    var rightFrom = area.button ? area.right + gap : Math.max(area.nameRight, at.x + gap), leftTo = area.button ? area.left - gap : at.x - gap;
    var rightRoom = W - m - rightFrom, leftRoom = leftTo - (area.button ? m : area.nameRight);
    var room = Math.max(rightRoom, leftRoom), onRight = rightRoom >= leftRoom;
    var beside = function () { put(onRight ? rightFrom : leftTo - s.w, Math.max(m, Math.min(at.y, H - m - s.h))); };
    for (i = 0; i < wide.length; i++) {
      if (wide[i] > room) break;
      s = size(wide[i], 0);
      if (s.h <= H - 2 * m) { beside(); return 'beside'; }
    }
    // Very large text on a small screen: a narrower box beside a button, when that shows more than a scroll bar above or below.
    if (area.button && room >= 20 * rem) {
      s = size(Math.min(room, wide[wide.length - 1]), H - 2 * m);
      if (s.h > Math.max(up, down)) { beside(); return 'beside, narrow'; }
    }
    // Last resort: the larger side, as wide as allowed, with a scroll bar (the buttons stay in view).
    s = size(wide[wide.length - 1], Math.max(up, down));
    put(across(s.w), up >= down ? edgeUp - s.h : edgeDown); return up >= down ? 'above, scrolls' : 'below, scrolls';
  }
  var QUESTION_WIDTHS = [33.75, 44, 56];
  function placeQuestion(p, box) {
    p.side = placeAtMouse(box, p.point, p.area, QUESTION_WIDTHS);
    box.scrollTop = 0; p.bottom = box.getBoundingClientRect().bottom;
  }
  // propose and groupConfirm end here: the question they just filled goes to the mouse. The small box of a list names its
  // row itself (rowAsks); every other question uses the last click.
  var rowAsks = null; // {list, key, point}
  function askedFrom() {
    if (!rowAsks) return recentClick();
    var row = rowEl(rowAsks.list, rowAsks.key);
    // measured now: with very large text the box in the middle had pushed the page along
    return row && {opener: openerOf(row), point: rowAsks.point, area: anchorArea(row)};
  }
  function questionAtMouse(typed) {
    var c = askedFrom(); if (!c) return;
    var q = byId('confirmation');
    q.classList.add('at-mouse'); q.classList.toggle('typed', !!typed);
    if (rowAsks) c = askedFrom(); // again: without the veil's box the page is back in place
    mousePop = {step: 2, list: rowAsks ? rowAsks.list : '', key: rowAsks ? rowAsks.key : '', opener: c.opener, area: c.area, point: c.point, typed: !!typed, ctx: popContext(), top: openerEl(c.opener).getBoundingClientRect().top, at: Date.now()};
    hideTip(); placeQuestion(mousePop, mousePopBox());
  }
  // The two windows with a text field of their own (Save NPC, Rename preset).
  var typedBox = null; // {id, opener, area, point, side}
  function dialogAtMouse(id) {
    var c = askedFrom(); if (!c) return;
    byId(id).classList.add('at-mouse'); byId(id).classList.add('typed');
    typedBox = {id: id, opener: c.opener, area: c.area, point: c.point};
    hideTip(); placeQuestion(typedBox, byId(id).querySelector('.dialog'));
  }
  function dialogClosed(id, focusBack) {
    byId(id).hidden = true;
    if (!typedBox || typedBox.id !== id) return;
    var opener = typedBox.opener; typedBox = null; clearPlace(byId(id));
    if (focusBack) focusOpener(opener);
  }
  // A line of text appeared in a box someone types in: it grows away from the button it belongs to and stays on screen.
  function refitTyped() {
    var p = typedBox || (mousePop && mousePop.typed ? mousePop : null); if (!p) return;
    var box = typedBox ? byId(typedBox.id).querySelector('.dialog') : mousePopBox(), H = window.innerHeight, m = 8;
    box.style.maxHeight = H - 2 * m + 'px';
    var h = box.offsetHeight, top = /^above/.test(p.side) ? p.bottom - h : parseFloat(box.style.top) || m;
    box.style.top = Math.round(Math.max(m, Math.min(top, H - m - h))) + 'px';
  }
  // Group edit: the selected Actors that are not of this race yet (the same test as applyGroupRace).
  function othersOf(picked) {
    return raceGroup.map(function (i) { return snapshot.slots[i]; }).filter(function (r) {
      return !sameRace(r, picked);
    });
  }
  // Why this race cannot be applied now ('' = it can).
  function raceBlocked(picked) {
    var name = raceFullName(picked);
    if (pending || runner || (snapshot && snapshot.busy)) return 'Wait until the last change is done.';
    if (raceGroup) {
      var rows = raceGroup.map(function (i) { return snapshot.slots[i]; }), other = othersOf(picked);
      if (!other.length) return (rows.length === 1 ? 'Already ' : 'All ' + rows.length + ' are already ') + name + '.';
      return other.some(function (r) { return r.canRace; }) ? '' : 'None of them can change race right now.';
    }
    var row = snapshot.slots[raceSlot];
    if (raceData && raceData.slot === raceSlot && raceData.current === picked.key) return 'Already ' + name + '.';
    return row.canRace ? '' : 'Not possible right now (state: ' + (row.state || 'unknown') + ').';
  }
  function pickedRace(key) { return byKey(raceRows(), key); }
  // ---- the small box: one short entry per list ----
  // choose(key): lights the row and shows its info. box(key): what the box says: why (it cannot be done now; nothing else
  // is shown then), notes [[class, text]] above the buttons, buttons [{verb, name, run, ...}]. A button with asks opens a
  // question or window; with stays it leaves the box open. twice: the button a double-click presses; none when the box
  // holds a warning, so a double-click never skips one. direct(): the list has no box now; a click calls save(key).
  var WAIT = 'Wait until the last change is done.';
  function notNow(row) { return 'Not possible right now (state: ' + (row.state || 'unknown') + ').'; }
  function changing() { return pending || !!runner; }
  function byKey(rows, key) { return rows.filter(function (r) { return String(r.key) === String(key); })[0] || null; }
  // The common shape (Class, Combat style, Voice, Personality, Survival, Relationship, spells). o: name, notes, run, warn
  // (a double-click must not skip it); for one Actor: row, can, has; for a group: slots, can(row), has(row) and the words.
  function applyBox(o) {
    var verb = o.verb || 'Apply', to = o.to || ' to ', tail = o.tail || '', mark = /[.!?\u2026]$/.test(o.name) ? '' : '.', all = o.slots ? o.slots.map(function (i) { return snapshot.slots[i]; }) : [o.row];
    if (changing()) return {why: WAIT};
    var others = all.filter(function (r) { return !o.has(r); }), doable = others.filter(o.can), n = all.length;
    if (!others.length) return {why: o.already ? o.already(n) : n === 1 ? 'Already ' + o.name + mark : 'All ' + n + ' already have ' + o.name + mark};
    if (!doable.length) return {why: n === 1 ? notNow(all[0]) : o.none || 'None of them can change this right now.'};
    var go = {verb: (o.warn ? 'I understand, ' + verb.toLowerCase() : verb) + (o.slots ? to + (doable.length === n ? n : doable.length + ' of ' + n) : '') + tail + ': ', name: o.name, run: o.run, glow: o.warn === 'danger', tip: o.later ? 'Saved now; it changes when the menu closes.' : 'Done at once; the menu stays open.'};
    return {notes: o.notes || [], buttons: [go], twice: o.warn || (o.notes || []).length ? null : go};
  }
  function canFlag(flag) { return function (r) { return !!r[flag]; }; }
  function teachBox(id, slots, run) { // run(hand): '' = every hand the spell has
    var e = spellEntry(id); if (!e) return null;
    var one = function (name, hand, has) {
      return applyBox({verb: 'Teach', name: name, slots: slots.length > 1 || groupMode ? slots : null, row: snapshot.slots[slots[0]], can: canFlag('canSpells'), has: has,
        already: function (n) { return n === 1 ? slotName(slots[0]) + ' already knows ' + e.name + '.' : 'All ' + n + ' already know ' + e.name + '.'; }, run: function () { run(hand); }});
    };
    var all = function (r) { return knowsSpell(r, id); };
    if (!e.left) return one(e.name, '', all);
    // 1.1.0-test27: a left-hand and a right-hand version: the hand is picked here. A hand every Actor has is left out; with
    // one hand left there is one button. A double-click teaches whatever is missing (both hands).
    var both = one('Both hands', '', all); if (both.why) return both;
    var hands = spellVersions(e).map(function (v) { return one(HAND_LABEL[v[0]], v[0], function (r) { return knowsVersion(r, e, v); }); }).filter(function (b) { return !b.why; });
    if (hands.length === 1) return hands[0];
    return {notes: [], buttons: hands.map(function (b) { return b.buttons[0]; }).concat(both.buttons), twice: both.twice};
  }
  var LISTS = {
    race: {label: 'Change race', asks: true, choose: function (key) { racePicked = key; renderRacePage(); }, box: function (key) {
      var picked = byKey(raceRows(), key); if (!picked) return null;
      var why = raceBlocked(picked); if (why) return {why: why};
      var go = {verb: raceGroup ? 'Change ' + othersOf(picked).filter(canFlag('canRace')).length + ' to: ' : 'Apply: ', name: raceFullName(picked) + '\u2026', asks: true,
        run: function () { if (raceGroup) applyGroupRace(); else propose('race', raceSlot); }};
      return {notes: [], buttons: [go], twice: go};
    }},
    'class': {label: 'Change class', choose: function (key) { classPicked = key; renderClassPage(); }, box: function (key) {
      var r = byKey(classRows(), key); if (!r) return null;
      return applyBox({name: r.label, notes: r.warn ? [['caution', r.warn]] : [], slots: classGroup, row: snapshot.slots[classSlot], can: canFlag('canClass'), has: function (row) { return currentClassKey(row) === r.key; }, run: applyClass});
    }},
    style: {label: 'Change combat style', choose: function (key) { stylePicked = key; renderStylePage(); }, box: function (key) {
      var r = byKey(styleRows(), key); if (!r) return null;
      return applyBox({name: r.label, notes: r.warn ? [['caution', r.warn]] : [], slots: styleGroup, row: snapshot.slots[styleSlot], can: canFlag('canCombatStyle'), has: function (row) { return currentStyleKey(row) === r.key; }, run: applyStyle});
    }},
    voice: {label: 'Change voice', choose: function (key) { voicePicked = key; renderVoicePage(); }, box: function (key) {
      var r = byKey(voiceRows(), key); if (!r) return null;
      var notes = []; if (talkWarning(r)) notes.push(['caution', talkWarning(r)]); if (r.extra) notes.push(['caution', EXTRA_VOICE_NOTE]);
      var slots = voiceGroup ? voiceGroup.slots : [voiceSlot], refused = r.child ? childVoiceWhyAll() : '';
      if (r.child && !refused && slots.some(function (i) { var s = savedSocial(snapshot.slots[i]); return s && !childVoiceWhy(snapshot.slots[i]) && (s.marriage || s.rank === 4); })) {
        notes.push(['caution', 'With a child voice: Marriageable goes off and Lover becomes Ally' + (voiceGroup ? ' for those that have it.' : '.')]);
      }
      var box = applyBox({name: r.label, notes: notes, slots: voiceGroup && voiceGroup.slots, row: snapshot.slots[voiceSlot], can: function (row) { return !!row.canVoice && !(r.child && childVoiceWhy(row)); },
        has: function (row) { return voiceGroup ? row.voice === r.key : currentVoiceKey() === r.key; }, run: applyVoice});
      if (box.why === WAIT) return box;
      if (refused) box.why = box.why && /^A(lready|ll) /.test(box.why) ? box.why : refused;
      // The current voice, and a child voice this Actor cannot have, can be heard too: the box says so and still has Play sample.
      if (box.why) box = {notes: [['why', box.why]], buttons: [], twice: null};
      box.buttons.push({verb: '', name: voicePlaying === r.key ? '\u25A0 Stop' : '\u25B6 Play sample', live: true, stays: true, quiet: true, tip: voicePlaying === r.key ? 'Stops the sample.' : 'Plays one recorded line of this voice.', run: sampleButton, off: r.compressed ? NO_SAMPLE : r.lines === 0 ? 'No recorded lines to play.' : ''});
      return box;
    }},
    behaviour: {label: 'Change this setting', choose: function (key) { behaviourEdit.chosen = Number(key); behaviourEdit.draw(); }, box: function (key) {
      if (!behaviourEdit) return null;
      var edit = behaviourEdit, value = Number(key), survival = edit.key === 'survival', warn = edit.key === 'aggression' && value >= 2;
      return applyBox({name: behaviourValueLabel(edit.key, value), tail: survival ? ' when the menu closes' : '', later: survival, warn: warn ? 'danger' : '', notes: warn ? [['danger', edit.group ? AGGRESSION_WARNING[value].replace('its leader', 'their leader') : AGGRESSION_WARNING[value]]] : [], slots: edit.group, row: snapshot.slots[edit.slot],
        can: function (r) { return groupBehaviourValue(r, edit.key) !== null && !!r.canBehaviour; }, has: function (r) { return edit.group ? groupBehaviourValue(r, edit.key) === value : edit.current === value; },
        already: function (n) { return (n === 1 ? 'Already ' : 'All ' + n + ' are already ') + behaviourValueLabel(edit.key, value) + '.'; }, run: applyBehaviourEdit});
    }},
    // One Actor's relationship rows save with one click, as before (harmless, easily changed back). Group edit: a box.
    rank: {label: 'Relationship with you', direct: function () { return !followerGroup; }, save: function (key) { if (!changing() && !rankState.why[key] && Number(key) !== rankState.current) setFollowerRank(Number(key)); },
      choose: function (key) { rankPicked = key; renderFollowerPage(); }, box: function (key) {
        if (rankState.why[key]) return {why: rankState.why[key]};
        var of = function (r) { return savedSocial(r); }, lover = Number(key) === 4, kid = function (r) { return lover && kidOf(r); }, kids = followerGroup ? followerGroup.map(function (i) { return snapshot.slots[i]; }).filter(kid) : [];
        return applyBox({verb: 'Save', to: ' for ', later: true, name: RANKS[key], slots: followerGroup, can: function (r) { var s = of(r); return !!s && !s.married && !kid(r); }, none: kids.length ? kidNote(kids) : '', has: function (r) { var s = of(r); return !!s && s.rank === Number(key); },
          already: function (n) { return (n === 1 ? 'Already ' : 'All ' + n + ' are already ') + RANKS[key] + '.'; }, run: function () { setFollowerRank(Number(key)); }});
      }},
    spell: {label: 'Teach spell', choose: function (key) { spellPicked = key; spellListKey = ''; renderSpells(); }, box: function (key) { return teachBox(key, [spellSlot], function (hand) { teachOne(key, hand); }); }},
    gspell: {label: 'Teach spell', choose: function (key) { groupSpellPick = key; renderGroupEdit(); }, box: function (key) { return teachBox(key, selectedSlots(), function (hand) { groupTeach([key], selectedSlots(), false, hand); }); }},
    preset: {label: 'Saved NPC', asks: true, choose: function (key) { presetPicked = key; renderPresetPage(); }, box: function (key) {
      var p = presetById(key), row = snapshot.slots[selected]; if (!p || !row) return null;
      if (changing()) return {why: WAIT};
      var why = (p.sex === 'Female') !== !!row.female ? 'A ' + p.sex.toLowerCase() + ' NPC: cannot be loaded onto ' + (row.name || 'this NPC') + '.' : row.canRace ? '' : 'Loading is not possible right now (state: ' + (row.state || 'unknown') + ').';
      var load = {verb: '', name: 'Load\u2026', asks: true, run: loadPreset, off: why};
      return {notes: why ? [['why', why]] : [], buttons: [load, {verb: '', name: 'Rename\u2026', asks: true, quiet: true, tip: 'Give this saved NPC another name.', run: openRenameDialog}, {verb: '', name: 'Delete\u2026', asks: true, quiet: true, run: deletePreset}], twice: why ? null : load};
    }}
  };
  function boxText(box) { return JSON.stringify([box.why || '', box.notes || [], (box.buttons || []).map(function (b) { return [b.verb, b.live ? '' : b.name, b.off || '']; })]); } // live: the name may change while the box is open (Play sample / Stop)
  function clickRow(list, key, event) {
    var L = LISTS[list], point = clickPoint(event), twice = doublePick(list, key), again = mousePop && mousePop.step === 1 && mousePop.list === list && mousePop.key === key;
    cancel();
    if (L.direct && L.direct()) { L.save(key); return; }
    L.choose(key);
    var box = L.box(key); if (!box) return;
    if (twice && box.twice) { pressPick(list, key, box.twice, point); return; } // double-click: straight to it
    if (again && !twice) return; // a slow second click on the same row closes the box
    openPick(list, key, point);
  }
  function openPick(list, key, point) {
    var L = LISTS[list], say = L.box(key), row = rowEl(list, key), box = byId('race-pop'); if (!say || !row) return;
    if (!box) { box = document.createElement('div'); box.id = 'race-pop'; box.setAttribute('role', 'dialog'); byId('app').appendChild(box); }
    box.textContent = ''; box.className = say.why ? 'blocked' : ''; box.setAttribute('aria-label', L.label);
    (say.why ? [['', say.why]] : say.notes).forEach(function (n) { var p = document.createElement('p'); p.className = n[0]; p.textContent = n[1]; box.appendChild(p); });
    var bar = document.createElement('div'); bar.className = 'toolbar';
    (say.buttons || []).forEach(function (b, i) {
      var go = button('', !!b.off, function (event) {
        var at = clickPoint(event);
        // The second half of a double-click lands on nothing that changes an Actor; with a red warning a quick second key press neither.
        if ((at ? !b.asks : b.glow) && mousePop && Date.now() - mousePop.at < 400) return;
        pressPick(list, key, b, at);
      }), verb = document.createElement('span'), what = document.createElement('span');
      go.id = i ? 'race-pop-' + (i + 1) : 'race-pop-apply'; go.className = (b.quiet ? 'quiet' : '') + (b.glow ? ' warn-glow' : '');
      verb.className = 'apply-verb'; verb.textContent = b.verb; what.textContent = b.name;
      if (b.verb) go.appendChild(verb);
      go.appendChild(what); setTip(go, b.off || b.tip || 'Asks first.'); bar.appendChild(go);
    });
    if (bar.children.length) box.appendChild(bar);
    box.hidden = false; hideTip();
    var area = anchorArea(row), text = !say.why && say.notes.some(function (n) { return n[0] !== 'why'; });
    var side = placeAtMouse(box, point, area, text ? [26, 36, 48] : [0], L.asks ? 0 : 1.5);
    mousePop = {step: 1, list: list, key: key, opener: openerOf(row), ctx: popContext(), top: area.rawTop, at: Date.now(), sig: boxText(say), side: side};
    var first = popButtons()[0]; if (!point && first) first.focus();
  }
  function popButtons() { return Array.prototype.filter.call(byId('race-pop') ? byId('race-pop').querySelectorAll('button') : [], function (b) { return !b.disabled; }); }
  // One of the box's buttons, or a double-click on the row. Pressed with a key, the focus goes back to the row (a question
  // that opens takes it from there).
  function pressPick(list, key, b, point) {
    if (b.stays) { b.run(); return; }
    cancel(); if (!point) focusRow(list, key);
    rowAsks = {list: list, key: key, point: point};
    try { b.run(); } finally { rowAsks = null; }
  }
  // After a redraw or a page change: a box whose row, button, Actor or page is gone closes itself, and so does a small box
  // whose row moved (the voices' line counts arrive while the list is open) or whose text changed. A box with typed text
  // goes only when the Actor or page changed.
  function checkMousePop() {
    if (!mousePop) return;
    if (popContext() !== mousePop.ctx) { cancel(); return; }
    var el = openerEl(mousePop.opener);
    if (!el) { if (!mousePop.typed) cancel(); return; }
    if (mousePop.step !== 1) return;
    var say = LISTS[mousePop.list].box(mousePop.key);
    if (!say || boxText(say) !== mousePop.sig || Math.abs(el.getBoundingClientRect().top - mousePop.top) > 3) { cancel(); return; }
    (say.buttons || []).forEach(function (b, i) {
      var go = b.live && byId(i ? 'race-pop-' + (i + 1) : 'race-pop-apply'); if (!go || go.lastChild.textContent === b.name) return;
      go.lastChild.textContent = b.name; setTip(go, b.off || b.tip);
    });
  }
  function withPopCheck(render) { return function () { var out = render.apply(this, arguments); checkMousePop(); return out; }; }
  // A click anywhere else closes the popup, and still does what it normally does. A click within 0.4 s after a question
  // opened (the second half of a double-click) does nothing at all. List rows handle their own clicks (the popup moves).
  // A box with typed text stays open; its veil takes the click.
  document.addEventListener('click', function (event) {
    if (!mousePop || mousePop.typed || insideMousePop(event.target)) return;
    if (mousePop.step === 2 && Date.now() - mousePop.at < 400) { event.preventDefault(); event.stopPropagation(); return; }
    if (!rowOf(event.target)) cancel();
  }, true);
  // Scrolling moves the row or button away from the pointer: the popup closes. Redraws put the scroll position back, so
  // its real place is compared, not the event.
  document.addEventListener('scroll', function (event) {
    if (!mousePop || mousePop.typed || insideMousePop(event.target)) return;
    var el = openerEl(mousePop.opener);
    if (!el || Math.abs(el.getBoundingClientRect().top - mousePop.top) > 3) cancel();
  }, true);
  window.addEventListener('resize', function () {
    var p = typedBox || mousePop; if (!p) return;
    if (!typedBox && !mousePop.typed) { cancel(); return; }
    var el = openerEl(p.opener); if (el) p.area = anchorArea(el);
    p.point = null; placeQuestion(p, typedBox ? byId(typedBox.id).querySelector('.dialog') : mousePopBox());
  });
  // A press on the veil of a box with a text field changes nothing, so it must not take the focus out of the field either.
  ['confirmation', 'preset-dialog', 'rename-preset-dialog'].forEach(function (id) {
    byId(id).addEventListener('mousedown', function (event) { if (event.target === byId(id) && byId(id).classList.contains('typed')) event.preventDefault(); });
  });
  // ---- keyboard (and later the pad, which sends the same moves) ----
  // In a list Up / Down walk the rows, Enter (or Space) opens the box at the row with its first button focused, Enter again
  // presses it. Left / Right move between the buttons of a box or question. A held Enter or Space never runs through.
  //
  // The frame around the focused control: WebKit (the game's web view) does not count a focus set by the page as
  // :focus-visible after a mouse click, so the first arrow press moved the focus without showing it (user 2026-12-12: "it
  // requires two key presses"). The page itself remembers what was used last: the class keys on <html>.
  document.addEventListener('keydown', function () { document.documentElement.classList.add('keys'); }, true);
  document.addEventListener('mousedown', function () { document.documentElement.classList.remove('keys'); }, true);
  // The game's web view gets a key press and its character as two separate events: after a key press that already opened a
  // box, the character (keypress) still clicked the button that has the focus now, so one Enter would open and press it.
  // Browsers drop that keypress themselves.
  // It also names Space 'Unidentified' (key code 32).
  function isSpace(event) { return event.key === ' ' || event.keyCode === 32; }
  // Enter or Space on a table row that opens something (Overview, Personality): as a click on it. A held key does it once.
  function pressRow(event) { if (event.key !== 'Enter' && !isSpace(event)) return; event.preventDefault(); if (!event.repeat) this.onclick(); }
  function typingIn(el) { return el.tagName === 'INPUT' && el.type !== 'checkbox'; }
  var lastDown = null;
  document.addEventListener('keydown', function (event) { lastDown = event; lastClick = null; }, true);
  document.addEventListener('keypress', function (event) {
    if (event.key !== 'Enter' && event.key !== ' ' && event.keyCode !== 13 && event.keyCode !== 32) return;
    if (lastDown && (lastDown.defaultPrevented || lastDown.target !== event.target)) { event.preventDefault(); event.stopPropagation(); }
  }, true);
  function stepButtons(buttons, right) {
    var i = buttons.indexOf(document.activeElement), next = i < 0 ? (right ? 0 : buttons.length - 1) : i + (right ? 1 : -1);
    if (buttons[next]) buttons[next].focus();
  }
  document.addEventListener('keydown', function (event) {
    lastPress.at = 0; // a click that follows comes from this key
    if (hotkeyCapturing || navCapturing || event.defaultPrevented) return;
    var k = isSpace(event) ? ' ' : event.key, row = rowOf(event.target), enter = k === 'Enter', side = k === 'ArrowLeft' || k === 'ArrowRight';
    if ((enter || (k === ' ' && !typingIn(event.target))) && event.repeat && (mousePop || typedBox || row)) { event.preventDefault(); return; }
    if (mousePop && mousePop.step === 2) {
      if (!mousePop.typed && side) { event.preventDefault(); byId(k === 'ArrowLeft' ? 'apply' : 'cancel').focus(); }
      return;
    }
    if (proposal || typedBox) return;
    var inBox = mousePop && insideMousePop(event.target);
    if (mousePop && side) { event.preventDefault(); stepButtons(popButtons(), k === 'ArrowRight'); return; }
    if ((k === 'ArrowDown' || k === 'ArrowUp') && (row || mousePop)) {
      event.preventDefault();
      var list = row ? row.getAttribute('data-pick') : mousePop.list, from = row || rowEl(list, mousePop.key), rows = listRows(list), to = rows[rows.indexOf(from) + (k === 'ArrowDown' ? 1 : -1)];
      if (!from || !to) return;
      var key = to.getAttribute('data-key'), L = LISTS[list];
      cancel(); if (!(L.direct && L.direct())) L.choose(key);
      focusRow(list, key); showRow(rowEl(list, key));
      return;
    }
    if (!enter && !(k === ' ' && row && rowFocus(row) === row)) return;
    if (mousePop && !inBox && (!row || row.getAttribute('data-key') === mousePop.key)) { // opened with the mouse, now the keyboard
      event.preventDefault(); if (popButtons()[0]) popButtons()[0].focus(); return;
    }
    if (!row) return;
    event.preventDefault();
    var l = row.getAttribute('data-pick'), id = row.getAttribute('data-key');
    cancel();
    if (LISTS[l].direct && LISTS[l].direct()) { LISTS[l].save(id); return; }
    LISTS[l].choose(id); openPick(l, id, null);
  });
  // ==== end AT-MOUSE ====
  function button(label, disabled, callback) {
    var element = document.createElement('button');
    element.textContent = label; element.disabled = disabled; element.onclick = callback;
    return element;
  }
  function cancel() {
    hideMousePop(); // AT-MOUSE: always first
    proposal = null; byId('confirmation').hidden = true; byId('validation').textContent = '';
  }
  function propose(verb, slot) {
    if (pending || !snapshot || snapshot.busy) return;
    cancel(); proposal = {verb: verb, slot: slot};
    // 0.7.125 (C3): only rename, race, reset, revive, deploy and recall still ask here (voice, class, combat style and
    // follower have their own windows since 0.7.29-0.7.89; their dropdowns are gone).
    var row = snapshot.slots[slot], rename = verb === 'rename', race = verb === 'race', reset = verb === 'reset';
    var revive = verb === 'revive', home = String(row.state).toLowerCase() === 'backstage', state = behaviourSources(row), dead = !!(state && state.dead);
    if (race) proposal.race = racePicked || 'Nord';
    byId('confirm-title').textContent = revive ? 'Revive ' + row.name + '?' : reset ? 'Reset ' + row.name + ' to default?' : race ? 'Change ' + row.name + ' to ' + raceLabelFull(proposal.race) + '?' : rename ? 'Rename ' + row.name : verb === 'recall' ? (home ? 'Send ' + row.name + ' back to its station?' : 'Recall ' + row.name + ' backstage?') : home ? 'Deploy ' + row.name + '?' : 'Move ' + row.name + ' to you?';
    byId('confirm-description').textContent =
      revive ? 'Brings this NPC back to life where it fell (Skyrim’s Resurrect), then puts its Actor Builder survival and personality settings, class stats and look back.' : reset ? 'It also stops being a follower or marriage candidate (relationship back to Acquaintance), is essential again, and goes back to its backstage station. ' +
        (state ? '' : 'A dead Actor is revived first, which deletes everything in its inventory. ') + 'If it is not nearby, it is brought to you first. It must be out of combat and dialogue, and not following you. Its SkyrimNet memories and biography are not touched.' : race ? raceQuestionText(pickedRace(proposal.race) || {name: raceNameOf(proposal.race)}, [row], false) : rename ? 'Change the actual NPC display name. SkyrimNet identity and voice settings are separate.' :
      verb === 'recall' ? (home ? 'Seats ' + row.name + ' on its own backstage plinth again.' : 'Sends ' + row.name + ' back to its place in the backstage room.') :
      home ? 'Brings ' + row.name + ' from the backstage room to where you stand.' : 'Brings ' + row.name + ' to you from where it is now. It does not go back there by itself.';
    // 0.7.128 (open item 75, menu side): said only once the engine side (no default outfit) is installed and says so.
    if ((revive || reset) && snapshot.noDefaultOutfit) byId('confirm-description').textContent += ' ' + row.name + ' comes back without clothes (Actors have no default outfit). Give them gear yourself.';
    // 0.7.25 (user 2026-11-08): red warnings. In-game test: Resurrect emptied the NPC's inventory.
    var danger = revive ? 'Reviving deletes ALL items in this NPC’s inventory. Take anything you want to keep from its body first.' :
      reset ? 'Reset cannot be undone: race, face, name, voice, combat style, class, taught spells, follower settings, personality and survival all go back to Actor Builder’s defaults. Save first.' + (dead ? ' ' + row.name + ' is dead: it is revived first, which deletes ALL items in its inventory.' : '') : '';
    byId('confirm-warning').textContent = danger; byId('confirm-warning').hidden = !danger;
    // 0.7.82 (user 2026-11-23): Reset gives Actor Builder's look back, not what NPA added (skin tone, overlays).
    byId('confirm-npa').textContent = reset && npaNoteFor(row) ? NPA_RESET_NOTE : ''; byId('confirm-npa').hidden = !(reset && npaNoteFor(row));
    var stays = STAYS_OPEN[verb], caution = stays === 'now' ? '' : stays === 'pending' ? CAUTION_PENDING : CAUTION_CLOSES;
    byId('confirm-caution').textContent = caution; byId('confirm-caution').hidden = !caution;
    byId('apply').textContent = stays === 'now' ? 'Apply' : stays === 'pending' ? 'Apply when the menu closes' : reset || revive ? 'Continue…' : 'Confirm & close menu'; // 1.1.0-test17: a second question follows, as in Group edit
    byId('apply').hidden = false; byId('cancel').textContent = 'Cancel';
    byId('name-label').hidden = !rename; byId('name').value = '';
    // 0.7.56 (user 2026-11-14): Keep current face switched off. 0.7.95 (user 2026-11-26: "Only for vampire swaps"): back,
    // but only between a race and its own vampire race (Nord <-> Nord vampire); any other change gets the starter face.
    byId('keep-label').hidden = !(race && keepFaceOffered(slot, racePicked)); byId('keep').checked = false; byId('keep').disabled = false;
    // 0.7.102 (user 2026-11-28): Remove the vampire face, a box in this question, off by default.
    if (race) showFaceBox(racePicked, [slot]); else { byId('noface-label').hidden = true; byId('noface-note').hidden = true; }
    byId('validation').textContent = ''; byId('confirmation').hidden = false;
    // 0.7.125 (A17): every question starts on Cancel, so a stray Enter never confirms; Rename starts in its text box.
    if (rename) byId('name').focus(); else byId('cancel').focus();
    questionAtMouse(rename);
  }
  // ---- 0.7.19 spells ----

  // ---- 0.7.65 spell list sorting and filters (user 2026-11-15), shared by the NPC Spells tab and Group Edit. Tick boxes
  // all start ticked; unticking hides those spells. Kept in the browser's storage when it allows it (all NPCs). ----
  var SPELL_LEVELS = ['Novice', 'Apprentice', 'Adept', 'Expert', 'Master'];
  var SPELL_TYPES = [[1, 'Fire'], [2, 'Frost'], [4, 'Shock'], [8, 'Other damage & debuffs'], [16, 'Healing & cures'], [32, 'Summons & bound weapons'],
    [64, 'Wards'], [128, 'Armour & buffs'], [256, 'Calm, fear, frenzy & paralysis'], [512, 'Utility']];
  var SPELL_DELIVERY = [[0, 'Self'], [1, 'Touch'], [2, 'Aimed'], [4, 'At a location']];
  var SPELL_CASTING = [['ff', 'Fire and forget'], ['conc', 'Concentration (drains magicka while held)']];
  var SPELL_SORTS = [['school', 'School, then skill needed'], ['name', 'Name'], ['skill', 'Skill needed (low first)'], ['skill-desc', 'Skill needed (high first)'],
    ['cost', 'Magicka cost (low first)'], ['cost-desc', 'Magicka cost (high first)'], ['plugin', 'Mod']];
  function defaultSpellFilter() { return {sort: 'school', school: '', offLevel: {}, offType: {}, offDel: {}, offCast: {}, offHand: {}, castable: false, hideKnown: false, hideRare: false, creatures: false, open: false}; }
  var spellFilter = defaultSpellFilter(), spellsHidden = {}, spellQuery = '';
  // 0.7.125 (decision 13): the filters live in Settings.json as one short line (the DLL accepts only A-Z a-z 0-9 , : _ -):
  // so:<sort>,sc:<school>,lv:<levels off>,ty:<types off>,de:<deliveries off>,ca:<castings off>,o:<castable 1, hide known 2,
  // hide rare 4, panel open 8>. Hidden plugins are their own Settings.json list (hideSpellPlugin / unhideSpellPlugin).
  // 1.1.0-test27: o also has 16 = show creature spells (NPC spells and Powers: rows only creatures have).
  // 1.1.0-test29: ha:<hands off: left only 1, right only 2, either 4, both at once 8>.
  var SPELL_LISTS = [
    {key: 'tome', label: 'Spell tomes', id: 'spells-teach', groupId: 'group-teach', word: 'spell', none: 'No spell tomes found in this load order.', tip: function (who) { return 'Pick spells from the spell tomes to teach ' + who + '.'; }},
    {key: 'npc', label: 'NPC spells', id: 'spells-npc', groupId: 'group-npc-spells', word: 'spell', none: 'No NPC spells found in this load order.', tip: function (who) { return 'Pick spells other NPCs have in their own record to teach ' + who + '. No spell tome teaches these.'; }},
    {key: 'power', label: 'Powers', id: 'spells-powers', groupId: 'group-powers', word: 'power', none: 'No powers found in this load order.', tip: function (who) { return 'Pick powers an NPC or a race has to teach ' + who + '.'; }}];
  function listInfo(kind) { return SPELL_LISTS.filter(function (x) { return x.key === kind; })[0] || SPELL_LISTS[0]; }
  function listWord(kind) { return listInfo(kind).word; }
  function noneText(kind) { return listInfo(kind).none; }
  function noMatchText(kind) { return spellRowsOf(kind).length ? 'No ' + listWord(kind) + ' matches (check the search, filters and Hide plugins\u2026).' : noneText(kind); }
  function listNow() { return groupMode ? groupSpellList : spellList; }
  function spellRowsOf(kind) { return kind === 'tome' ? spellCatalog : npcCatalog[kind] || []; }
  function allSpellRows() { return spellCatalog.concat(npcCatalog.npc, npcCatalog.power); }
  function isPower(e) { return !!e && (e.kind === 'power' || e.kind === 'lesser'); }
  function listOf(e) { return isPower(e) ? 'power' : e && e.kind === 'npc' ? 'npc' : 'tome'; }
  // Every form ID a row stands for leads to the row: a known left-hand Firebolt finds the Firebolt row.
  function indexSpells() {
    spellIndex = {};
    npcCatalog.power.concat(npcCatalog.npc).forEach(function (s) { (s.all || []).forEach(function (id) { spellIndex[id] = s; }); spellIndex[s.id] = s; });
    spellCatalog.forEach(function (s) { spellIndex[s.id] = s; });
  }
  var HAND_LABEL = {L: 'Left hand', R: 'Right hand', LR: 'Left or right hand', E: 'Left or right hand', B: 'Both hands'};
  // The records a row teaches: [hand, form ID], one, or a left and a right one.
  function spellVersions(e) { return e.left ? [['L', e.left], ['R', e.right]] : [[e.hand || '', e.id]]; }
  function hasRecord(row, id) { return knownSpells(row).some(function (k) { return k[0] === id; }); }
  // The Actor has this record, or another one behind the row for the same hand (a version for either hand covers both).
  function knowsVersion(row, e, v) {
    var all = e.all || [];
    return knownSpells(row).some(function (k) { return k[0] === v[1] || (all.indexOf(k[0]) !== -1 && ((k[8] || '') === v[0] || k[8] === 'E')); });
  }
  // 1.1.0-test29 (roadmap 144): the Hand filter's group of a row. A spell tome's spell carries its hand in eq, because
  // hand means a row with a left and a right version. '' = it has no hand of its own (a few script spells).
  var SPELL_HANDS = [['L', 'Left hand only'], ['R', 'Right hand only'], ['E', 'Either hand'], ['B', 'Both hands at once']];
  function handGroup(s) { var h = s.hand || s.eq || ''; return h === 'LR' ? 'E' : h; }
  function handFilterOn() { return SPELL_HANDS.some(function (h) { return spellFilter.offHand[h[0]]; }); }
  // 1.1.0-test29 (roadmap 145 b): how long a spell lasts and whether it only works in combat, in plain words.
  function durationText(sec) {
    var n = Number(sec) || 0, say = function (v, w) { v = Math.round(v * 10) / 10; return v + ' ' + w + (v === 1 ? '' : 's'); };
    return n < 120 ? say(n, 'second') : n < 7200 ? say(n / 60, 'minute') : n < 172800 ? say(n / 3600, 'hour') : say(n / 86400, 'day');
  }
  function clarityNotes(e) {
    return [Number(e.dur) ? 'Lasts ' + (Number(e.upto) ? 'up to ' : '') + durationText(e.dur) + '.' : '',
      Number(e.combat) ? 'Only works in combat: outside a fight an NPC that casts it gets nothing from it.' : ''].filter(Boolean);
  }
  function powerKind(kind) { return kind === 'lesser' || kind === 3 ? 'Lesser power' : 'Power, once a day'; }
  // The line under a row's name (known or not is added by the caller).
  function spellRowTag(s, cost) {
    var fight = Number(s.combat) ? ' \u00b7 combat only' : '';
    if (isPower(s)) return powerKind(s.kind) + ' \u00b7 ' + (s.used || '') + fight;
    return s.level + ' ' + s.school + ' \u00b7 ' + cost + (s.conc ? ' magicka per second' : ' magicka') + (HAND_LABEL[s.hand] ? ' \u00b7 ' + HAND_LABEL[s.hand] : s.eq === 'B' ? ' \u00b7 ' + HAND_LABEL.B : '') + fight + (Number(s.cre) ? ' \u00b7 only creatures have it' : '');
  }
  function spellMeta(e) { return (isPower(e) ? powerKind(e.kind) : e.level + ' ' + e.school + ' (skill ' + e.skill + ')') + ' \u00b7 ' + e.plugin; }
  // What the info pane adds: for an NPC spell or a power, and (1.1.0-test29) for every spell how long it lasts.
  function listNotes(e, who) { return clarityNotes(e).concat(ownNotes(e, who)); }
  function ownNotes(e, who) {
    if (isPower(e)) return [(e.used ? e.used.charAt(0).toUpperCase() + e.used.slice(1) + '.' : ''), 'Powers cost no magicka and need no skill.', 'NPCs use powers less reliably than spells.'].filter(Boolean);
    if (e.kind !== 'npc') return e.eq === 'B' ? ['Hand: both hands at once.'] : [];
    var hand = {L: 'Hand: left only.', R: 'Hand: right only.', E: 'Hand: left or right.', B: 'Hand: both hands at once.',
      LR: 'Hand: left or right. Teach both and ' + who + ' can cast one from each hand.'}[e.hand];
    return [hand || '', e.twin ? 'Same main effect as the spell tome ' + e.twin + (Number(e.cheap) ? ', cheaper for an NPC.' : '.') : ''].filter(Boolean);
  }
  // "spells", "powers" or "spells and powers", for a list of known entries.
  function taughtWord(list) {
    var p = list.filter(function (k) { return Number(k[7]) >= 2; }).length, s = list.length - p;
    return p && s ? 'spells and powers' : (p ? 'power' : 'spell') + (list.length === 1 ? '' : 's');
  }
  function knownName(k) { return k[1] + (Number(k[7]) === 1 && /^[LRB]$/.test(k[8] || '') ? ' (' + HAND_LABEL[k[8]].toLowerCase() + ')' : ''); }
  var powerSort = 'name'; // Powers has no school, skill or cost to sort by; not kept between openings
  var SPELL_SCHOOLS = ['', 'Alteration', 'Conjuration', 'Destruction', 'Illusion', 'Restoration', 'Other'];
  function bitsOf(map, keys, byIndex) { var b = 0; keys.forEach(function (k, i) { if (map[k]) b |= byIndex ? 1 << i : k; }); return b; }
  function encodeSpellFilter(f) {
    return 'so:' + f.sort + ',sc:' + f.school + ',lv:' + bitsOf(f.offLevel, SPELL_LEVELS, true) + ',ty:' + bitsOf(f.offType, SPELL_TYPES.map(function (t) { return t[0]; }), false) +
      ',de:' + bitsOf(f.offDel, SPELL_DELIVERY.map(function (d) { return d[0]; }), true) + ',ca:' + bitsOf(f.offCast, ['ff', 'conc'], true) + ',ha:' + bitsOf(f.offHand, SPELL_HANDS.map(function (h) { return h[0]; }), true) +
      ',o:' + ((f.castable ? 1 : 0) | (f.hideKnown ? 2 : 0) | (f.hideRare ? 4 : 0) | (f.open ? 8 : 0) | (f.creatures ? 16 : 0));
  }
  function decodeSpellFilter(text) {
    var o = pageFields(text), f = defaultSpellFilter();
    var n = function (k) { var v = Number(o[k]); return isFinite(v) && v > 0 ? Math.floor(v) : 0; };
    if (SPELL_SORTS.some(function (x) { return x[0] === o.so; })) f.sort = o.so;
    if (SPELL_SCHOOLS.indexOf(o.sc || '') !== -1) f.school = o.sc || '';
    SPELL_LEVELS.forEach(function (l, i) { if (n('lv') & (1 << i)) f.offLevel[l] = true; });
    SPELL_TYPES.forEach(function (t) { if (n('ty') & t[0]) f.offType[t[0]] = true; });
    SPELL_DELIVERY.forEach(function (d, i) { if (n('de') & (1 << i)) f.offDel[d[0]] = true; });
    ['ff', 'conc'].forEach(function (c, i) { if (n('ca') & (1 << i)) f.offCast[c] = true; });
    SPELL_HANDS.forEach(function (h, i) { if (n('ha') & (1 << i)) f.offHand[h[0]] = true; });
    var flags = n('o'); f.castable = !!(flags & 1); f.hideKnown = !!(flags & 2); f.hideRare = !!(flags & 4); f.open = !!(flags & 8); f.creatures = !!(flags & 16);
    return f;
  }
  function saveSpellFilter() { pageSend('spellFilter=' + encodeSpellFilter(spellFilter)); }
  function spellDelivery(s) { var d = Number(s.del) || 0; return d === 3 ? 2 : d; }
  function spellTypes(s) { return Number(s.types) || 512; }
  function spellTypeText(s) {
    var t = spellTypes(s), names = SPELL_TYPES.filter(function (x) { return t & x[0]; }).map(function (x) { return x[1]; });
    if (isPower(s)) return 'Type: ' + names.join(', ');
    var del = SPELL_DELIVERY.filter(function (x) { return x[0] === spellDelivery(s); })[0];
    return 'Type: ' + names.join(', ') + ' \u00b7 ' + (del ? del[1] : 'Self') + ' \u00b7 ' + (s.conc ? 'Concentration' : 'Fire and forget');
  }
  function activeSpellFilters() {
    var f = spellFilter, n = 0, list = listNow();
    // Powers has no level, casting, school or "can cast" filter: only what its panel shows counts.
    if (list === 'power') { [f.offType, f.offDel].forEach(function (m) { n += Object.keys(m).filter(function (k) { return m[k]; }).length; }); return n + (f.hideKnown ? 1 : 0) + (f.creatures ? 1 : 0); }
    if (list === 'npc' && f.creatures) n++;
    [f.offLevel, f.offType, f.offDel, f.offCast, f.offHand].forEach(function (m) { n += Object.keys(m).filter(function (k) { return m[k]; }).length; });
    return n + (f.castable ? 1 : 0) + (f.hideKnown ? 1 : 0) + (f.hideRare ? 1 : 0) + (f.school ? 1 : 0);
  }
  // 0.7.79 Hide spell (user 2026-11-19): single spells left out of every spell list, kept by the DLL in Settings.json
  // (every save). Key: "<plugin, lower case>|<form ID inside the plugin>", so a load-order change keeps them hidden.
  var hiddenSpells = {}, hiddenPicked = '', hiddenConfirmAll = false;
  function spellKey(s) {
    var id = String(s && s.id || ''), plugin = String(s && s.plugin || '').toLowerCase();
    if (!/^[0-9A-F]{8}$/.test(id) || !plugin || id.slice(0, 2) === 'FF' || /["\\|]/.test(plugin) || plugin.length > 200) return '';
    return plugin + '|' + (id.slice(0, 2) === 'FE' ? id.slice(5) : id.slice(2)).replace(/^0+(?=.)/, '');
  }
  function setHiddenSpells(list) {
    if (!Array.isArray(list)) return;
    var next = {};
    list.forEach(function (k) { if (typeof k === 'string' && k) next[k] = true; });
    if (JSON.stringify(Object.keys(next).sort()) === JSON.stringify(Object.keys(hiddenSpells).sort())) return;
    hiddenSpells = next; spellListKey = '';
    if (!byId('spells').hidden) renderSpells();
    if (groupMode && groupTab === 'spells') renderGroupEdit();
    if (!byId('hidden-spells-dialog').hidden) renderHiddenSpells();
  }
  function hiddenSpellCount() { return Object.keys(hiddenSpells).length; }
  function hideSpell(id, quiet) {
    var entry = spellEntry(id), key = spellKey(entry);
    if (!key || hiddenSpells[key] || !snapshot || typeof window.npcbCommand !== 'function') return false;
    hiddenSpells[key] = true;
    window.npcbCommand(envelope('setoption', -1, 'hideSpell=' + key));
    if (spellPicked === id) spellPicked = '';
    if (groupSpellPick === id) groupSpellPick = '';
    if (spellTicks[id]) delete spellTicks[id];
    if (groupSpellTicks[id]) delete groupSpellTicks[id];
    if (quiet) return true;
    byId('spells-feedback').textContent = entry.name + ' is hidden from the spell lists. Hidden spells\u2026 brings it back.';
    spellListKey = ''; renderSpells();
    return true;
  }
  // 0.7.88 (user 2026-11-24: "ticked four, only one was hidden"): with spells ticked, Hide hides all of them.
  function spellsToHide() { return Object.keys(spellTicks).filter(function (id) { var e = spellEntry(id); return spellTicks[id] && e && listOf(e) === spellList && spellKey(e) && !hiddenSpells[spellKey(e)]; }); }
  function hideTicked() {
    var ids = spellsToHide();
    if (!ids.length) return hideSpell(spellPicked);
    var n = ids.filter(function (id) { return hideSpell(id, true); }).length;
    byId('spells-feedback').textContent = n + ' ' + listWord(spellList) + (n === 1 ? ' is' : 's are') + ' hidden from the spell lists. Hidden spells\u2026 brings them back.';
    spellListKey = ''; renderSpells();
    return n > 0;
  }
  function unhideSpell(key) {
    if (!key || !snapshot || typeof window.npcbCommand !== 'function') return;
    if (key === '*') hiddenSpells = {}; else delete hiddenSpells[key];
    window.npcbCommand(envelope('setoption', -1, 'unhideSpell=' + key));
    hiddenPicked = ''; hiddenConfirmAll = false; spellListKey = '';
    renderHiddenSpells(); renderSpells();
    if (groupMode && groupTab === 'spells') renderGroupEdit();
  }
  function hiddenSpellRows() {
    var byKey = {};
    allSpellRows().forEach(function (s) { var k = spellKey(s); if (k && hiddenSpells[k]) byKey[k] = s; });
    return Object.keys(hiddenSpells).map(function (k) { return {key: k, spell: byKey[k] || null}; })
      .sort(function (a, b) { var x = a.spell ? a.spell.name.toLowerCase() : '~' + a.key, y = b.spell ? b.spell.name.toLowerCase() : '~' + b.key; return x < y ? -1 : x > y ? 1 : 0; });
  }
  function renderHiddenSpells() {
    var rows = hiddenSpellRows(), ul = byId('hs-list'); ul.textContent = '';
    if (!rows.some(function (r) { return r.key === hiddenPicked; })) hiddenPicked = '';
    rows.forEach(function (r) {
      var s = r.spell;
      ul.appendChild(spellItem(s ? s.name : r.key, s ? (isPower(s) ? powerKind(s.kind) : s.level + ' ' + s.school + (s.kind === 'npc' ? ' \u00b7 NPC spell' : '')) : 'Not in this load order', function () { hiddenPicked = r.key; hiddenConfirmAll = false; renderHiddenSpells(); }, r.key === hiddenPicked, s ? s.plugin : ''));
    });
    if (!rows.length) { var li = document.createElement('li'); li.className = 'hint'; li.textContent = 'No hidden spells. Pick or tick a spell in a spell list and press Hide to hide it.'; ul.appendChild(li); }
    var picked = rows.filter(function (r) { return r.key === hiddenPicked; })[0];
    byId('hs-count').textContent = rows.length + ' hidden spell' + (rows.length === 1 ? '' : 's') + '.';
    byId('hs-unhide').textContent = picked ? 'Unhide ' + (picked.spell ? picked.spell.name : 'spell') : 'Unhide spell';
    byId('hs-unhide').disabled = !picked;
    byId('hs-all').disabled = !rows.length;
    byId('hs-confirm').hidden = !hiddenConfirmAll;
    byId('hs-confirm-text').textContent = 'Are you sure? All ' + rows.length + ' hidden spell' + (rows.length === 1 ? '' : 's') + ' come back into the spell lists.';
  }
  // 0.7.94: opened from an NPC's Teach spells… page ('npc') or from Group Edit → Spells ('group').
  var hiddenFrom = 'npc';
  function openHiddenSpells(from) { hiddenFrom = from === 'group' ? 'group' : 'npc'; hiddenPicked = ''; hiddenConfirmAll = false; renderHiddenSpells(); byId('hidden-spells-dialog').hidden = false; byId('hs-close').focus(); }
  function closeHiddenSpells() {
    hiddenConfirmAll = false; byId('hidden-spells-dialog').hidden = true;
    var back = byId(hiddenFrom === 'group' ? 'gspell-hidden-list' : 'spell-hidden-list'); if (back && back.focus) back.focus();
  }
  function hiddenSpellPlugins() { return Object.keys(spellsHidden).filter(function (k) { return spellsHidden[k]; }).length; }
  // Cost this NPC pays (the DLL's numbers on the Spells tab), else the base cost.
  function spellCost(s, single) { var c = single ? costFor(s.id) : undefined; return c === undefined ? s.cost : c; }
  // "Can cast now": school skill at the spell's level and the cost within maximum magicka.
  function canCastNow(row, s, single) {
    if (isPower(s)) return true;
    var skill = npcSkill(row, s.school), m = magicka(row);
    if (skill !== null && skill < s.skill) return false;
    return !m || spellCost(s, single) <= m.max;
  }
  // rows: the NPC(s) the list is for (one on the Spells tab, the selection in Group Edit).
  function filterSpellList(text, rows) {
    var f = spellFilter, single = rows.length === 1, q = String(text || '').trim().toLowerCase(), on = 0, out = [], pluginHidden = 0, spellHidden = 0, total = 0, creatures = 0;
    var list = listNow(), power = list === 'power';
    SPELL_TYPES.forEach(function (t) { if (!f.offType[t[0]]) on |= t[0]; });
    var byHand = !power && handFilterOn(), handShown = function (s) { var h = handGroup(s); return !!h && !f.offHand[h]; }; // a spell with no hand fits no hand
    spellRowsOf(list).forEach(function (s) {
      if (Number(s.cre) && !f.creatures) { creatures++; return; } // 1.1.0-test27: "Show creature spells", off by default
      total++;
      if (f.school && !power && s.school !== f.school) return;
      if (q && s.name.toLowerCase().indexOf(q) === -1 && String(s.desc || '').toLowerCase().indexOf(q) === -1) return;
      if (!(spellTypes(s) & on) || f.offDel[spellDelivery(s)]) return;
      if (!power && (f.offLevel[s.level] || f.offCast[s.conc ? 'conc' : 'ff'] || (f.hideRare && s.ai))) return;
      if (byHand && !handShown(s)) return;
      if (rows.length && f.hideKnown && rows.every(function (r) { return knowsSpell(r, s.id); })) return;
      if (rows.length && f.castable && !power && !rows.every(function (r) { return canCastNow(r, s, single); })) return;
      if (spellsHidden[pluginKey(s.plugin)]) { pluginHidden++; return; }
      if (hiddenSpells[spellKey(s)]) { spellHidden++; return; }
      out.push(s);
    });
    var mode = power ? powerSort : f.sort, dir = /-desc$/.test(mode) ? -1 : 1, key = mode.replace('-desc', '');
    var lower = function (s) { return s.name.toLowerCase(); };
    out.sort(function (a, b) {
      var x = 0, y = 0;
      if (key === 'skill') { x = a.skill; y = b.skill; }
      else if (key === 'cost') { x = spellCost(a, single); y = spellCost(b, single); }
      else if (key === 'plugin') { x = pluginKey(a.plugin); y = pluginKey(b.plugin); }
      else if (key === 'school') { x = a.school; y = b.school; if (x === y) { x = a.skill; y = b.skill; } }
      if (x < y) return -dir; if (x > y) return dir;
      return lower(a) < lower(b) ? -1 : lower(a) > lower(b) ? 1 : 0;
    });
    return {list: out, pluginHidden: pluginHidden, spellHidden: spellHidden, total: total, creatures: creatures};
  }
  function countText(result, shown, list) {
    var t = 'Showing ' + shown + (result.list.length > shown ? ' of ' + result.list.length + ' matching' : '') + ' of ' + result.total + ' ' + listWord(list) + 's.';
    if (result.creatures) t += ' ' + result.creatures + ' more only creatures have (Filters\u2026).';
    if (result.pluginHidden) t += ' ' + result.pluginHidden + ' hidden by Hide plugins\u2026';
    if (result.spellHidden) t += ' ' + result.spellHidden + ' hidden by Hide spell (Hidden spells\u2026).';
    return t;
  }
  // Builds the sort and filter controls into host. group: Group Edit wording. refresh: redraw the list.
  function buildSpellFilters(host, prefix, group, getText, setText, refresh, opts) {
    host.textContent = '';
    var list = listNow(), power = list === 'power', say = function (t) { return power ? t.replace(/spells/g, 'powers').replace(/Spells/g, 'Powers') : t; };
    var f = spellFilter, rebuild = function () { buildSpellFilters(host, prefix, group, getText, setText, refresh, opts); refresh(); };
    var row = document.createElement('div'); row.className = 'spell-filters';
    var search = document.createElement('input'); search.type = 'text'; search.id = prefix + '-search'; search.maxLength = 40; search.autocomplete = 'off'; search.spellcheck = false;
    search.value = getText(); search.oninput = function () { setText(search.value); refresh(); };
    row.appendChild(searchBox(search));
    host.appendChild(row);
    // 0.7.129 (item 83, pic 6): on an Actor's Teach spells, School and Sort are two cycle buttons side by side (a click
    // shows the next choice, Shift+click the one before, as QSNO's sort button); each is as wide as its longest label.
    { // 0.7.131: Group edit too (parity)
      var cycles = document.createElement('div'); cycles.className = 'cycle-row';
      if (!power) cycles.appendChild(cycleButton(prefix + '-school', SPELL_SCHOOLS.map(function (sc) { return [sc, 'School: ' + (sc || 'All')]; }), f.school,
        function (v) { f.school = v; saveSpellFilter(); rebuild(); }, 'Which school of magic to list. Click for the next one; right-click (or Shift+click) for the one before.'));
      cycles.appendChild(cycleButton(prefix + '-sort', SPELL_SORTS.filter(function (o) { return !power || o[0] === 'name' || o[0] === 'plugin'; }).map(function (o) { return [o[0], 'Sort: ' + o[1]]; }), power ? powerSort : f.sort,
        function (v) { if (power) powerSort = v; else { f.sort = v; saveSpellFilter(); } rebuild(); }, 'How the list is sorted. Click for the next order; right-click (or Shift+click) for the one before.'));
      host.appendChild(cycles);
    }
    var bar = document.createElement('div'); bar.className = 'toolbar spell-filter-bar';
    var more = document.createElement('button'); more.id = prefix + '-more'; more.className = 'quiet';
    more.onclick = function () { f.open = !f.open; saveSpellFilter(); rebuild(); };
    var hide = document.createElement('button'); hide.id = prefix + '-hide'; hide.className = 'quiet';
    hide.onclick = function () { openHideDialog('spells', rebuild); };
    var clear = document.createElement('button'); clear.id = prefix + '-clear'; clear.className = 'quiet'; clear.textContent = 'Clear filters';
    clear.onclick = function () { var keep = {sort: f.sort, open: f.open}; spellFilter = defaultSpellFilter(); spellFilter.sort = keep.sort; spellFilter.open = keep.open; saveSpellFilter(); rebuild(); };
    // 0.7.129 (item 83, user 0826 Spells 2): on an Actor's page Clear filters sits next to Filters... (Group edit unchanged).
    bar.appendChild(more); bar.appendChild(clear); bar.appendChild(hide);
    // 0.7.131 (item 89, user 0827): Untick all on this row, far right; greyed (not hidden) while nothing is ticked.
    var untick = opts && opts.untick ? opts.untick : group ? null : spellUntick(); if (untick) { untick.hidden = false; bar.appendChild(untick); }
    host.appendChild(bar);
    function labels() {
      var n = activeSpellFilters(), h = hiddenSpellPlugins();
      more.textContent = (f.open ? 'Hide filters' : 'Filters\u2026') + (n ? ' (' + n + ' on)' : '');
      more.className = 'quiet' + (f.open ? ' active' : ''); // 0.7.78 lit while the filters are shown
      hide.textContent = 'Hide plugins\u2026' + (h ? ' (' + h + ' hidden)' : '');
      clear.disabled = !n;
      // 0.7.129: item 78 gap (these had no tip)
      setTip(more, f.open ? 'Hide the filters.' : power ? 'Filter by type and delivery.' : 'Filter by level, type, delivery, casting and hand, or show only spells it can cast.');
      setTip(clear, n ? 'Turn every filter off (the sort stays).' : 'No filter is on.');
      setTip(hide, 'Pick plugins whose spells and powers are left out of the lists, for every Actor.');
    }
    labels();
    var panel = document.createElement('div'); panel.className = 'spell-filter-panel'; panel.id = prefix + '-panel'; panel.hidden = !f.open;
    // 0.7.66 (user 2026-11-16): All on / All off per row. 0.7.125 (decision 10): glowing chips (lit = shown) instead of
    // tick boxes.
    var tickRow = function (title, items, off) {
      var line = chipRow(title, items.map(function (it) {
        var c = chip(it[1] || it[0], !off[it[0]], function () {
          if (off[it[0]]) delete off[it[0]]; else off[it[0]] = true;
          var lit = !off[it[0]]; c.className = 'chip' + (lit ? ' on' : ''); c.setAttribute('aria-pressed', lit ? 'true' : 'false');
          saveSpellFilter(); labels(); refresh();
        }, prefix + '-f-' + title.toLowerCase() + '-' + String(it[0]).replace(/[^A-Za-z0-9]/g, ''));
        return c;
      }));
      var all = document.createElement('div'); all.className = 'tick-all';
      var on = document.createElement('button'); on.className = 'quiet'; on.textContent = 'All on';
      on.onclick = function () { items.forEach(function (it) { delete off[it[0]]; }); saveSpellFilter(); rebuild(); };
      var none = document.createElement('button'); none.className = 'quiet'; none.textContent = 'All off';
      none.onclick = function () { items.forEach(function (it) { off[it[0]] = true; }); saveSpellFilter(); rebuild(); };
      setTip(on, 'Show every ' + title.toLowerCase() + '.'); setTip(none, 'Hide every ' + title.toLowerCase() + '; then light the ones you want.');
      all.appendChild(on); all.appendChild(none); line.appendChild(all);
      panel.appendChild(line);
    };
    if (!power) tickRow('Level', SPELL_LEVELS.map(function (l) { return [l]; }), f.offLevel);
    tickRow('Type', SPELL_TYPES, f.offType);
    tickRow('Delivery', SPELL_DELIVERY, f.offDel);
    if (!power) tickRow('Casting', SPELL_CASTING, f.offCast);
    if (!power) tickRow('Hand', SPELL_HANDS, f.offHand);
    var onlyChips = [];
    [['castable', group ? 'Spells every selected NPC can cast now (skill and magicka)' : 'Spells this NPC can cast now (skill and magicka)'],
      ['hideKnown', group ? 'Hide spells every selected NPC knows' : 'Hide spells it already knows'],
      ['hideRare', 'Hide spells NPCs rarely cast'], ['creatures', 'Show creature spells']].forEach(function (it) {
      if ((power && (it[0] === 'castable' || it[0] === 'hideRare')) || (list === 'tome' && it[0] === 'creatures')) return;
      var c = chip(say(it[1]), !!f[it[0]], function () {
        f[it[0]] = !f[it[0]]; c.className = 'chip' + (f[it[0]] ? ' on' : ''); c.setAttribute('aria-pressed', f[it[0]] ? 'true' : 'false');
        saveSpellFilter(); labels(); refresh();
      }, prefix + '-' + it[0]);
      onlyChips.push(c);
    });
    panel.appendChild(chipRow('Only', onlyChips));
    host.appendChild(panel);
    // 0.7.129 (item 83, pic 7): "Showing N of M spells." at the end of the double-click hint line.
    var hintLine = opts && opts.hint ? opts.hint : byId('spell-teach-hint');
    var was = hintLine.querySelector('.spell-count-inline') || byId(prefix + '-count'); if (was && was.parentNode) was.parentNode.removeChild(was);
    var inline = document.createElement('span'); inline.className = 'spell-count spell-count-inline'; inline.id = prefix + '-count'; hintLine.appendChild(inline);
  }
  // 0.7.129 (item 83, pic 6): a button that steps through choices ([value, label]); every label sits in the same grid
  // cell (only the current one visible), so the button is as wide as the longest and never resizes.
  var cycleRightAt = 0;
  // 0.7.131 (item 89): Untick all lives in the filter bar, which is rebuilt (detached) on every filter change: held here.
  var spellUntickEl = null;
  function spellUntick() { return spellUntickEl || (spellUntickEl = byId('spell-untick')); }
  function cycleButton(id, choices, value, set, tip) {
    var at = Math.max(0, choices.map(function (c) { return c[0]; }).indexOf(value));
    var b = document.createElement('button'); b.type = 'button'; b.id = id; b.className = 'chip cycle';
    choices.forEach(function (c, i) {
      var sp = document.createElement('span'); sp.textContent = c[1]; sp.className = i === at ? 'cycle-now' : 'cycle-sizer';
      if (i !== at) sp.setAttribute('aria-hidden', 'true'); b.appendChild(sp);
    });
    b.setAttribute('aria-label', choices[at][1]); b.setAttribute('data-value', String(choices[at][0]));
    b.onclick = function (event) { var step = event && event.shiftKey ? choices.length - 1 : 1; set(choices[(at + step) % choices.length][0]); };
    // 0.7.131 (item 88, user 0827): right-click steps back. The step runs on the right button's mousedown; the context menu
    // event that follows only steps when no right mousedown came first (a web view that sends no right mousedown). The
    // button is redrawn by set(), so the guard is a time, not a flag on this element.
    var back = function () { set(choices[(at + choices.length - 1) % choices.length][0]); };
    b.onmousedown = function (event) { if (event && event.button === 2) { if (event.preventDefault) event.preventDefault(); cycleRightAt = Date.now(); back(); } };
    b.oncontextmenu = function (event) { if (event && event.preventDefault) event.preventDefault(); if (Date.now() - cycleRightAt > 400) { cycleRightAt = Date.now(); back(); } };
    setTip(b, tip);
    return b;
  }
  function spellPlugins() {
    var seen = {}, list = [];
    allSpellRows().forEach(function (s) { var k = pluginKey(s.plugin); if (!seen[k]) { seen[k] = {key: k, label: s.plugin || '(no plugin)', count: 0}; list.push(seen[k]); } seen[k].count++; });
    Object.keys(spellsHidden).forEach(function (k) { if (spellsHidden[k] && !seen[k]) { seen[k] = {key: k, label: hiddenPluginLabel(k), count: 0}; list.push(seen[k]); } });
    list.sort(function (a, b) { return a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1; });
    return list;
  }
  var SCHOOL_AV = {Alteration: 0, Conjuration: 1, Destruction: 2, Illusion: 3, Restoration: 4};
  function spellEntry(id) { return spellIndex[id]; }
  function knownSpells(row) { return row && row.spells && Array.isArray(row.spells.known) ? row.spells.known : []; }
  // For a row with a left and a right version: both.
  function knowsSpell(row, id) { var e = spellEntry(id); return e ? spellVersions(e).every(function (v) { return knowsVersion(row, e, v); }) : hasRecord(row, id); }
  function npcSkill(row, school) {
    var i = SCHOOL_AV[school], skills = row && row.spells ? row.spells.skills : null;
    return i === undefined || !skills || skills.length !== 5 ? null : skills[i];
  }
  // Plain-words note: NPC combat AI only picks a spell once its school skill reaches the spell's level
  // (DevBench 2026-11-07: Fireball at Destruction 49 = never cast, 50 = cast at once).
  function skillNote(row, entry) {
    var skill = npcSkill(row, entry.school);
    if (skill === null || skill >= entry.skill) return '';
    return 'Needs ' + entry.school + ' ' + entry.skill + ' to cast it in combat (now ' + skill + '). It can learn it now and starts using it once the skill gets there.';
  }
  function magicka(row) { return row && row.stats && row.stats.hms ? {now: row.stats.hms[2], max: row.stats.hms[3]} : null; }
  function costFor(id) { return spellCosts && spellCosts.slot === spellSlot && spellCosts.costs ? spellCosts.costs[id] : undefined; }
  // "Costs Aria 41 magicka per cast (base 56); dual cast about 115." + a warning above her maximum.
  function costText(row, entry) {
    var cost = costFor(entry.id), unit = entry.conc ? ' per second' : ' per cast', m = magicka(row), who = row.name || 'this NPC';
    if (cost === undefined) return 'Base cost ' + entry.cost + ' magicka' + unit + '.';
    var text = 'Costs ' + who + ' ' + cost + ' magicka' + unit + ' (base ' + entry.cost + ')';
    if (!entry.conc && spellCosts && spellCosts.dual) text += '; dual cast about ' + Math.round(cost * spellCosts.dual);
    text += '.';
    if (m && cost > m.max) text += ' That is more than ' + who + '’s maximum magicka (' + m.max + '): it cannot be cast yet.';
    return text;
  }
  function requestCosts() { if (spellSlot >= 0) send('spellcosts', spellSlot); }
  // 0.7.65: sub = second, quieter line under the tag (the mod the spell comes from).
  function spellItem(label, tag, onPick, picked, sub) {
    var li = document.createElement('li'); if (picked) li.className = 'picked';
    var pick = document.createElement('button'); pick.className = 'pick'; pick.textContent = label; pick.onclick = onPick; li.appendChild(pick);
    if (tag || sub) {
      var t = document.createElement('span'); t.className = 'tag'; t.textContent = tag || '';
      if (sub) { var m = document.createElement('span'); m.className = 'sub'; m.textContent = sub; t.appendChild(m); }
      li.appendChild(t);
    }
    return li;
  }
  function spellRefresh() { spellListKey = ''; renderSpells(); }
  function buildNpcSpellFilters() {
    buildSpellFilters(byId('spell-filter-box'), 'spell', false, function () { return spellQuery; }, function (v) { spellQuery = v; }, spellRefresh);
  }
  // 0.7.79 (user 2026-11-22): Enter or a double-click teaches the picked spell; tick boxes teach several, one after
  // another through Group Edit's queue (runBatch) of single teachspell commands.
  var spellBatchLines = [];
  function canTeach(row, id) { var e = spellEntry(id); return !!(e && row && row.canSpells && !pending && !runner && !knowsSpell(row, id)); }
  var spellTickAnchor = '';
  function spellTickRange(list, row, id) {
    var ids = list.map(function (s) { return s.id; }), a = ids.indexOf(spellTickAnchor), b = ids.indexOf(id);
    if (a < 0 || b < 0) return false;
    var on = !!spellTicks[spellTickAnchor];
    for (var k = Math.min(a, b); k <= Math.max(a, b); k++) {
      if (knowsSpell(row, ids[k])) continue;
      if (on) spellTicks[ids[k]] = true; else delete spellTicks[ids[k]];
    }
    return true;
  }
  function tickedSpells(row) { return Object.keys(spellTicks).filter(function (id) { var e = spellEntry(id); return spellTicks[id] && e && listOf(e) === spellList && !hiddenSpells[spellKey(e)] && !knowsSpell(row, id); }); }
  // The records still to teach for a row: those of one hand, or (hand '') of every hand it has.
  function toTeach(row, id, hand) {
    var e = spellEntry(id);
    return spellVersions(e).filter(function (v) { return (!hand || v[0] === hand) && !knowsVersion(row, e, v); }).map(function (v) { return v[1]; });
  }
  function teachOne(id, hand) {
    var row = snapshot && spellSlot >= 0 ? snapshot.slots[spellSlot] : null;
    if (!canTeach(row, id)) return false;
    var ids = toTeach(row, id, hand);
    if (!ids.length) return false;
    spellPicked = id; spellBatchLines = [];
    if (ids.length > 1) return teachRecords(ids, 'Teach ' + spellEntry(id).name + ' (both hands)', [id]);
    return send('teachspell', spellSlot, ids[0]);
  }
  function teachTicked() {
    var row = snapshot && spellSlot >= 0 ? snapshot.slots[spellSlot] : null;
    if (!row || pending || runner || !row.canSpells) return false;
    var ids = tickedSpells(row);
    if (!ids.length) return false;
    if (ids.length === 1) { delete spellTicks[ids[0]]; return teachOne(ids[0]); }
    var records = []; ids.forEach(function (id) { records = records.concat(toTeach(row, id, '')); });
    return teachRecords(records, 'Teach ' + ids.length + ' ' + listWord(spellList) + 's', ids);
  }
  // Teaches records (form IDs) one after another; rows: the list rows they came from, whose ticks go afterwards.
  function teachRecords(records, title, rows) {
    spellBatchLines = [];
    var report = function (text, cls) {
      if (cls === 'head') return;
      if (isRefusal(text)) spellBatchLines.push(text); byId('spells-feedback').textContent = spellBatchLines.join('\n'); // 0.7.129: only what was refused
    };
    var slot = spellSlot;
    runBatch(title, records.map(function (id) { return {verb: 'teachspell', slot: slot, text: id}; }), function () {
      rows.forEach(function (id) { delete spellTicks[id]; }); spellListKey = ''; requestCosts(); renderSpells();
    }, {report: report, progress: 'spells-progress', spells: true});
    spellListKey = ''; renderSpells();
    return true;
  }
  // 0.7.90 "Unlearn all…" (2026-11-25): removes every spell Actor Builder taught the NPC, after a second question.
  // Single removespell commands through the same queue as teaching (the DLL's existing Remove; no controller change).
  // 1.1.0-test17: the normal question at the mouse (it was a Yes / No strip above the table).
  function unlearnable(row) { return knownSpells(row).filter(function (k) { return k[2]; }); }
  // 1.1.0-test17 (user 2026-12-12): a spell in none of the lists (spell tomes; 1.1.0-test27: NPC spells and powers too)
  // is gone for good.
  function noTome(id) { return spellCatalog.length > 0 && !spellEntry(id); }
  // The red line for a list of spells about to go: how many can't be taught again ('' = all can).
  function noTomeNote(ids) {
    var n = ids.filter(noTome).length;
    if (!n) return '';
    if (n === ids.length) return n === 1 ? 'Actor Builder cannot teach it again.' : 'Actor Builder cannot teach them again.';
    return 'Actor Builder cannot teach ' + n + ' of the ' + ids.length + ' again.';
  }
  function askUnlearnAll() {
    var row = snapshot && spellSlot >= 0 ? snapshot.slots[spellSlot] : null, list = row ? unlearnable(row) : [], n = list.length;
    if (!n || pending || runner || !row.canSpells) return;
    var note = noTomeNote(list.map(function (k) { return k[0]; })), again = list.filter(function (k) { return !noTome(k[0]); }).length, stay = knownSpells(row).length - n;
    groupConfirm('Remove all ' + n + ' taught ' + taughtWord(list) + ' from ' + (row.name || 'this Actor') + '?',
      (!again ? '' : 'There is no undo, but you can teach ' + (again === n ? (n === 1 ? 'it' : 'them') : 'the other' + (again === 1 ? '' : 's')) + ' again from the spell lists. ') +
      (stay ? stay + ' ' + taughtWord(knownSpells(row).filter(function (k) { return !k[2]; })) + ' from its own record, its race or another mod stay' + (stay === 1 ? 's.' : '.') : ''),
      note, function () { unlearnAll(); }, 'Yes, remove ' + n, '');
  }
  function removeSpell(id, name) {
    var slot = spellSlot, who = snapshot.slots[slot].name || 'this Actor', run = function () { send('removespell', slot, id); };
    if (!noTome(id)) { run(); return; }
    groupConfirm('Remove ' + name + ' from ' + who + '?', 'It is in none of the spell lists.', 'Actor Builder cannot teach ' + name + ' again.', run, 'Remove', '');
  }
  function unlearnAll() {
    var row = snapshot && spellSlot >= 0 ? snapshot.slots[spellSlot] : null;
    if (!row || pending || runner || !row.canSpells) { renderSpells(); return false; }
    var list = unlearnable(row), slot = spellSlot;
    if (!list.length) { renderSpells(); return false; }
    spellBatchLines = [];
    var report = function (text, cls) {
      if (cls === 'head') return;
      if (isRefusal(text)) spellBatchLines.push(text); byId('spells-feedback').textContent = spellBatchLines.join('\n'); // 0.7.129: only what was refused
    };
    runBatch('Unlearn all', list.map(function (k) { return {verb: 'removespell', slot: slot, text: k[0]}; }), function () {
      spellListKey = ''; requestCosts(); renderSpells();
    }, {report: report, progress: 'spells-progress', spells: true});
    renderSpells();
    return true;
  }
  // Enter beside the list (not on a row: that opens its box): the ticked spells, else the box of the lit spell.
  function teachKey() { if (tickedSpells(snapshot.slots[spellSlot]).length) teachTicked(); else if (spellPicked) openPick('spell', spellPicked, null); }
  function renderSpellPreview(row) {
    var target = byId('spell-preview'); target.textContent = '';
    var entry = spellEntry(spellPicked);
    var none = tickedSpells(row);
    ticksButton(byId('apply-spells'), 'spell-preview-teach', 'Teach:', none.length, pending || !!runner || !row.canSpells, function () { teachTicked(); }, ' to ' + (row.name || 'this Actor'), spellList);
    if (!entry) {
      var p = document.createElement('p'); p.className = 'hint';
      p.textContent = !spellRowsOf(spellList).length ? noneText(spellList) : (none.length ? 'Click' : 'Pick') + ' a ' + listWord(spellList) + ' to see what it does.';
      target.appendChild(p);
      return;
    }
    var h = document.createElement('h3'); h.textContent = entry.name; target.appendChild(h);
    describeSpell(target, row, entry);
  }
  // A spell's or power's lines in an Actor's info pane, under its name.
  function describeSpell(target, row, entry) {
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; target.appendChild(e); };
    p(spellMeta(entry), 'tag'); p(spellTypeText(entry), 'hint'); p(entry.desc || 'No description.');
    if (!isPower(entry)) p(costText(row, entry), 'cost');
    listNotes(entry, row.name || 'this Actor').forEach(function (t) { p(t, 'hint'); });
    if (isPower(entry)) return;
    var note = skillNote(row, entry); if (note) p(note, 'hint');
    if (entry.ai) p('NPCs rarely or never cast this kind of spell in combat.', 'hint');
  }
  // 0.7.131 (item 95): a known spell's School / Tier / Magicka cells. Spell tome spells use the catalog; any other spell
  // the DLL's own fields (school and tier of its costliest effect, since 0.7.131) and its cost for this Actor.
  var spellKnownPicked = '';
  function knownColumns(k) {
    if (Number(k[7]) >= 2) return {school: '\u2014', tier: powerKind(Number(k[7])), cost: '\u2014', conc: false}; // 1.1.0-test27 powers
    var entry = spellEntry(k[0]), c = costFor(k[0]), conc = entry ? !!entry.conc : k[6] === 1 || k[6] === '1';
    return {school: entry ? entry.school : k[4] || '\u2014', tier: entry ? entry.level : k[5] || '\u2014',
      cost: c !== undefined ? c + (conc ? ' per second' : '') : entry ? entry.cost + (conc ? ' per second' : '') : '\u2014', conc: conc};
  }
  function renderKnownPreview(row) {
    var target = byId('spell-preview'); target.textContent = '';
    var k = knownSpells(row).filter(function (x) { return x[0] === spellKnownPicked; })[0];
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; target.appendChild(e); return e; };
    if (!k) { p(knownSpells(row).length ? 'Click a spell to see what it does.' : 'No spells to show.', 'hint'); return; }
    var entry = spellEntry(k[0]), col = knownColumns(k);
    var h = document.createElement('h3'); h.textContent = knownName(k); target.appendChild(h);
    if (entry) describeSpell(target, row, entry);
    else if (Number(k[7]) >= 2) { p(col.tier, 'tag'); p('In none of the spell lists, so Actor Builder has no description for it.', 'hint'); }
    else {
      p(col.tier + ' ' + col.school + (col.conc ? ' · concentration' : ''), 'tag');
      if (col.cost !== '\u2014') p('Costs ' + (row.name || 'this Actor') + ' ' + col.cost.replace(' per second', '') + ' magicka ' + (col.conc ? 'per second.' : 'per cast.'), 'cost');
      p('In none of the spell lists, so Actor Builder has no description for it.', 'hint');
    }
    p(k[2] ? 'Taught in game (by Actor Builder, the console or a mod): Remove takes it away.' : 'From ' + (row.name || 'this Actor') + '\u2019s ' + (Number(k[7]) >= 2 ? 'race, ' : '') + 'own record or another mod: Actor Builder cannot remove it.', 'hint');
  }
  // ---- 1.1.0-test29 (roadmap 143) Active effects: [spell id, name, effects, seconds left, caster, asleep, mod, description] ----
  var effectPicked = '';
  function activeEffects(row) { return row && row.spells && Array.isArray(row.spells.effects) ? row.spells.effects : []; }
  function leftText(sec) {
    var n = Math.max(0, Math.round(Number(sec) || 0)), m = Math.floor(n / 60), h = Math.floor(n / 3600);
    return n < 60 ? n + ' s' : n < 3600 ? m + ' min' + (n % 60 ? ' ' + n % 60 + ' s' : '') : n < 172800 ? h + ' h' + (m % 60 ? ' ' + m % 60 + ' min' : '') : Math.round(n / 86400) + ' days';
  }
  function castBy(e) { return e[4] === 'unknown' ? 'unknown' : e[4] || 'itself'; }
  function effectMod(e) { return e[6] || 'made in game'; } // the plugin the spell is from
  function clearEffect(id) { return send('cleareffect', spellSlot, id); }
  function renderEffects(row) {
    var body = byId('spells-effects-list'), list = activeEffects(row), who = row.name || 'this Actor'; body.textContent = '';
    if (!list.some(function (e) { return e[0] === effectPicked; })) effectPicked = '';
    if (!list.length) {
      var none = document.createElement('tr'), td = document.createElement('td'); td.colSpan = 5; td.className = 'hint';
      td.textContent = 'Nothing is running on ' + who + '. A spell, power or shout that lasts a while shows here until it ends.'; none.appendChild(td); body.appendChild(none);
    }
    list.forEach(function (e) {
      var tr = document.createElement('tr'); tr.className = (e[0] === effectPicked ? 'selected' : '') + (Number(e[5]) ? ' asleep' : '');
      tr.onclick = function () { effectPicked = e[0]; renderSpells(); };
      var cell = function (text) { var c = document.createElement('td'); c.textContent = text; tr.appendChild(c); return c; };
      var name = cell(e[1]), parts = e[2] && e[2] !== e[1] ? e[2] : '';
      if (parts) { var tag = document.createElement('span'); tag.className = 'tag'; tag.textContent = parts; name.appendChild(tag); }
      cell(effectMod(e)); // 1.1.0-test30 (item 151): which mod it comes from
      cell(castBy(e)); cell(leftText(e[3]) + (Number(e[5]) ? ' (asleep)' : ''));
      var rm = button('Remove', pending || !!runner || !row.canSpells, function (event) { if (event) event.stopPropagation(); clearEffect(e[0]); });
      rm.id = 'effect-remove-' + e[0]; setTip(rm, 'End ' + e[1] + ' on ' + who + ' when you close the menu.'); cell('').appendChild(rm);
      setTip(tr, 'Click to see what ' + e[1] + ' does.');
      body.appendChild(tr);
    });
    var target = byId('spell-preview'); target.textContent = '';
    var p = function (text, cls) { var el = document.createElement('p'); if (cls) el.className = cls; el.textContent = text; target.appendChild(el); };
    var pick = list.filter(function (e) { return e[0] === effectPicked; })[0];
    if (!pick) { p(list.length ? 'Click an effect to see what it does.' : 'No effects to show.', 'hint'); return; }
    var h = document.createElement('h3'); h.textContent = pick[1]; target.appendChild(h);
    p('Active effect \u00b7 from ' + effectMod(pick), 'tag');
    p(pick[7] || 'No description.');
    if (pick[2]) p('Effects: ' + pick[2] + '.', 'hint');
    p('Cast by ' + (pick[4] === 'unknown' ? 'someone who is gone' : pick[4] || who + ' itself') + '. Time left: ' + leftText(pick[3]) + '.', 'hint');
    if (Number(pick[5])) p('Asleep: it does nothing right now, because a condition of it is not met.', 'hint');
  }
  function renderSpells() {
    if (byId('spells').hidden || !snapshot || spellSlot < 0) return;
    var row = snapshot.slots[spellSlot];
    var m = magicka(row);
    byId('spells-magicka').textContent = ''; // 0.7.129 (item 83, pic 7): no "has X / Y magicka" line (Overview shows it)
    byId('spells-known-view').hidden = spellView !== 'known';
    byId('spells-teach-view').hidden = spellView !== 'teach';
    byId('spells-effects-view').hidden = spellView !== 'effects';
    SPELL_LISTS.forEach(function (x) { // 0.7.128: left column, the lit one is open
      var b = byId(x.id);
      b.className = spellView === 'teach' && spellList === x.key ? 'active' : '';
      setTip(b, pending || !row.canSpells ? 'Teaching is not possible right now.' : x.tip(row.name || 'this Actor'));
      b.disabled = pending || !row.canSpells;
    });
    byId('spells-back').className = spellView === 'known' ? 'active' : '';
    var running = activeEffects(row).length, fx = byId('spells-effects'), wipe = byId('effects-clear');
    fx.textContent = 'Active effects' + (running ? ' (' + running + ')' : ''); fx.className = spellView === 'effects' ? 'active' : '';
    setTip(fx, 'Spells, powers and shouts running on ' + (row.name || 'this Actor') + ' now; each can be ended early.');
    wipe.disabled = pending || !!runner || !row.canSpells || !running;
    setTip(wipe, running ? 'End every effect in this list on ' + (row.name || 'this Actor') + ', summons too, when you close the menu. Always-on effects stay.' : 'Nothing is running that could be ended.');
    setTip(byId('spells-back'), 'The spells and powers ' + (row.name || 'this Actor') + ' knows now; taught ones can be removed.');
    var canUnlearn = unlearnable(row);
    byId('spells-unlearn').hidden = spellView !== 'known';
    byId('spells-unlearn').disabled = pending || !!runner || !row.canSpells || !canUnlearn.length;
    setTip(byId('spells-unlearn'), canUnlearn.length ? 'Remove every spell and power ' + (row.name || 'this NPC') + ' was taught by Actor Builder' : 'No spells taught by Actor Builder to remove');
    if (spellView === 'effects') { renderEffects(row); return; }
    if (spellView === 'known') {
      // 0.7.131 (items 94, 95, user 0827: "separated into columns", and a click shows the spell's info top right like
      // Teach spells): Spell | School | Tier | Magicka | Remove (or where it comes from).
      var known = byId('spells-known'); known.textContent = '';
      var list = knownSpells(row);
      if (spellKnownPicked && !hasRecord(row, spellKnownPicked)) spellKnownPicked = '';
      // 1.1.0-test27: under headings Spells, NPC spells and Powers; a heading shows only when it has something, and plain
      // spells alone need none.
      var sections = [['Spells', 0, 0], ['NPC spells', 1, 1], ['Powers', 2, 3]].map(function (s) { return {title: s[0], rows: list.filter(function (k) { var n = Number(k[7]) || 0; return n >= s[1] && n <= s[2]; })}; });
      var headed = sections[1].rows.length + sections[2].rows.length > 0;
      var starts = [], sorted = []; sections.forEach(function (s) { if (headed && s.rows.length) starts[sorted.length] = s.title; sorted = sorted.concat(s.rows); });
      list = sorted;
      if (!list.length) { var none = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 5; td0.className = 'hint'; td0.textContent = 'No spells. Use Spell tomes, NPC spells or Powers to add some.'; none.appendChild(td0); known.appendChild(none); }
      list.forEach(function (k, at) {
        if (starts[at]) { var head = document.createElement('tr'), htd = document.createElement('td'); head.className = 'known-head'; htd.colSpan = 5; htd.textContent = starts[at]; head.appendChild(htd); known.appendChild(head); }
        var tr = document.createElement('tr'); tr.className = k[0] === spellKnownPicked ? 'selected' : '';
        tr.onclick = function () { spellKnownPicked = k[0]; renderSpells(); };
        var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); return td; };
        var col = knownColumns(k);
        var nameCell = cell(k[1]); cell(col.school); cell(col.tier); cell(col.cost);
        if (Number(k[7]) === 1 && HAND_LABEL[k[8]]) { var ht = document.createElement('span'); ht.className = 'tag'; ht.textContent = HAND_LABEL[k[8]]; nameCell.appendChild(ht); }
        var act = cell('');
        if (k[2]) {
          var rm = button('Remove', pending || !row.canSpells, function (event) { if (event) event.stopPropagation(); removeSpell(k[0], knownName(k)); });
          rm.id = 'spell-remove-' + k[0];
          setTip(rm, 'Remove ' + knownName(k) + ' from ' + (row.name || 'this Actor') + (noTome(k[0]) ? ' (asks first: Actor Builder cannot teach it again).' : '.')); act.appendChild(rm);
        } else { var t = document.createElement('span'); t.className = 'tag'; t.textContent = Number(k[7]) >= 2 ? 'from race / record / another mod' : 'from record / another mod'; act.appendChild(t); }
        setTip(tr, 'Click to see what ' + k[1] + ' does.');
        known.appendChild(tr);
      });
      renderKnownPreview(row);
      return;
    }
    if (byId('spell-search')) spellQuery = byId('spell-search').value;
    var word = listWord(spellList);
    byId('spell-teach-hint').firstChild.nodeValue = 'Click a ' + word + ' for its Teach button at the mouse, or double-click it to teach it; tick several to teach them all at once. ';
    var result = filterSpellList(spellQuery, [row]), matches = result.list;
    var key = [spellList, powerSort, spellSlot, spellQuery, JSON.stringify(spellFilter), JSON.stringify(spellsHidden), Object.keys(hiddenSpells).length, JSON.stringify(spellTicks), !!runner, spellPicked, pending, spellRowsOf(spellList).length, spellCosts ? spellCosts.slot + ':' + spellCosts.at : '',
      knownSpells(row).map(function (k) { return k[0]; }).join(','), m ? m.max : ''].join('|');
    if (key !== spellListKey) {
      spellListKey = key;
      var ul = byId('spell-catalog'), scroll = ul.scrollTop; ul.textContent = '';
      // 0.7.125 (A19): the whole list, drawn in parts of 150 as it scrolls (was: the first 250 only).
      var partKey = [spellList, powerSort, spellSlot, spellQuery, JSON.stringify(spellFilter), JSON.stringify(spellsHidden), Object.keys(hiddenSpells).length].join('|');
      drawInParts(ul, 'spell-catalog', partKey, matches, function (s) {
        var c = costFor(s.id);
        var have = s.left ? spellVersions(s).filter(function (v) { return knowsVersion(row, s, v); }) : []; // one hand of two
        var tag = (knowsSpell(row, s.id) ? 'Known · ' : have.length ? HAND_LABEL[have[0][0]] + ' known · ' : '') + spellRowTag(s, c !== undefined ? c : s.cost);
        var li = spellItem(s.name, tag, null, s.id === spellPicked, s.plugin);
        var known = knowsSpell(row, s.id), box = document.createElement('input');
        // 0.7.90 (user 2026-11-25): a known spell's row is greyed but still clickable, to read its description.
        if (known) { li.className = (li.className ? li.className + ' ' : '') + 'known'; setTip(li, 'Already known'); }
        box.type = 'checkbox'; box.className = 'spell-tick'; box.checked = !known && !!spellTicks[s.id];
        box.disabled = known || pending || !!runner || !row.canSpells;
        setTip(box, known ? 'Already known' : 'Tick to teach several ' + word + 's at once. Shift+click ticks (or unticks) every ' + word + ' between this one and the last one clicked.');
        box.setAttribute('aria-label', 'Tick ' + s.name);
        // 0.7.129 (item 83, user 0826 Spells 3): Shift+click sets every spell from the last clicked one to this one to the
        // last one's state, as Group edit's rows do; known spells in between are skipped.
        box.onclick = function (event) {
          if (event && event.shiftKey && spellTickRange(matches, row, s.id)) { spellListKey = ''; renderSpells(); return; }
          if (box.checked) spellTicks[s.id] = true; else delete spellTicks[s.id];
          spellTickAnchor = s.id; spellListKey = ''; renderSpells();
        };
        li.insertBefore(box, li.firstChild);
        pickRow(li, 'spell', s.id, s.id === spellPicked);
        setTip(li.querySelector('button.pick'), known ? 'Already known: click to read what it does.' : 'Click to see what it does and get a Teach button at the mouse; double-click to teach it.');
        return li;
      });
      if (!matches.length) { var empty = document.createElement('li'); empty.className = 'hint'; empty.textContent = noMatchText(spellList); ul.appendChild(empty); }
      if (byId('spell-count')) byId('spell-count').textContent = countText(result, matches.length, spellList);
      ul.scrollTop = scroll;
    }
    renderSpellPreview(row);
    var ticked = tickedSpells(row);
    var tickedNow = spellsToHide().length, untickBtn = spellUntick(); // 0.7.131 (item 89): greyed, never hidden
    untickBtn.hidden = false;
    untickBtn.disabled = !tickedNow || !!runner;
    setTip(untickBtn, runner ? 'Wait until the spells being taught are done.' : tickedNow ? 'Untick every ticked ' + word + ' (' + tickedNow + ').' : 'No ' + word + ' is ticked.');
    var pickedEntry = spellEntry(spellPicked), toHide = spellsToHide();
    byId('spell-hide-one').disabled = toHide.length ? false : !pickedEntry || !spellKey(pickedEntry);
    byId('spell-hide-one').textContent = toHide.length ? 'Hide ' + toHide.length + ' ' + word + (toHide.length === 1 ? '' : 's') : pickedEntry ? 'Hide ' + pickedEntry.name : 'Hide ' + word;
    byId('spell-hidden-list').textContent = 'Hidden spells\u2026' + (hiddenSpellCount() ? ' (' + hiddenSpellCount() + ')' : '');
  }
  function showTab(tab) {
    if (behaviourEdit && !behaviourEdit.group) closeBehaviourEdit();
    if (PAGE_TAB[screen] && embedded(screen) && PAGE_TAB[screen] !== tab) leavePage(screen);
    npcTab = tab;
    renderDetails();
    if (tab === 'spells') { spellListKey = ''; requestCosts(); renderSpells(); }
    if (tab === 'perks') { if (!perksData || perksData.slot !== selected) { perksData = null; perksPicked = ''; } renderPerks(); send('perksinfo', selected); }
    if (tab === 'follower' && screen !== 'follower') { var fr = snapshot.slots[selected], fs = parseSocial(fr.social); if (fr.canSocial && fs && !fs.married) openFollowerPage(selected); else renderDetails(); }
    if ((tab === 'combat' || tab === 'biology') && screen === 'npc') openTabPicker(tab);
  }
  // ---- 0.7.60 Perks & effects tab (user 2026-11-14): the NPC's perks, abilities/powers and active effects as the game has
  // them now, whoever added them, with the plugin each comes from; click a row for what it does. ----
  var perksData = null, perksFilter = 'all', perksSort = {col: 'kind', dir: 1}, perksPicked = '';
  // 0.7.62 (user 2026-11-14): "Hide plugins..." pop-up; unticked plugins' rows are left out of the list, for every NPC.
  // 0.7.125 (decision 13): kept in Settings.json (hidePerkPlugin / unhidePerkPlugin), every save and character.
  var perksHidden = {}, perksHiddenCount = 0;
  // 0.7.126 (review 0.7.125 row 2): forms with no plugin file (made in game) get NO_PLUGIN, a key Settings.json can keep
  // ('<' and '>' cannot be in a file name, so no real plugin has it; Settings.h kNoPluginKey is the same).
  var NO_PLUGIN = '<no plugin>';
  function pluginKey(plugin) { return String(plugin || '').toLowerCase() || NO_PLUGIN; }
  function hiddenPluginLabel(key) { return key === NO_PLUGIN ? '(no plugin)' : key; }
  function perkPlugins() {
    var d = perksData && perksData.slot === selected ? perksData : null, seen = {}, list = [];
    var add = function (plugin) { var k = pluginKey(plugin); if (!seen[k]) { seen[k] = {key: k, label: plugin || '(no plugin)', count: 0}; list.push(seen[k]); } seen[k].count++; };
    if (d) {
      (d.perks || []).forEach(function (p) { add(p.plugin); });
      (d.spells || []).forEach(function (s) { add(s.plugin); });
      (d.effects || []).forEach(function (e) { add(e.spellPlugin || e.plugin); });
    }
    Object.keys(perksHidden).forEach(function (k) { if (perksHidden[k] && !seen[k]) { seen[k] = {key: k, label: hiddenPluginLabel(k), count: 0}; list.push(seen[k]); } });
    list.sort(function (a, b) { return a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1; });
    return list;
  }
  // 0.7.65: the same pop-up also hides mods' spells from the spell lists (hideMode 'spells'; its own list).
  var hideMode = 'perks', hideAfter = null;
  function hideMap() { return hideMode === 'spells' ? spellsHidden : perksHidden; }
  function hideSend(key, hide) { if (key === '*' || validPluginKey(key)) pageSend((hide ? 'hide' : 'unhide') + (hideMode === 'spells' ? 'Spell' : 'Perk') + 'Plugin=' + key); }
  function hideChanged() { if (hideMode === 'spells') { if (hideAfter) hideAfter(); } else renderPerks(); }
  function hidePlugins() { return hideMode === 'spells' ? spellPlugins() : perkPlugins(); }
  function renderHideDialog() {
    var ul = byId('ph-list'), map = hideMap(); ul.textContent = '';
    byId('ph-text').textContent = hideMode === 'spells'
      ? 'Untick a mod to hide its spells from the spell lists (Spells tab and Group Edit, all NPCs). Nothing changes on any NPC: this only tidies the list.'
      : 'Untick a plugin to hide its perks, abilities and effects from the Perks & effects list (for all NPCs). Nothing changes on the NPC: this only tidies the list.';
    hidePlugins().forEach(function (p) {
      var li = document.createElement('li'), label = document.createElement('label'), box = document.createElement('input');
      label.className = 'check'; box.type = 'checkbox'; box.checked = !map[p.key];
      box.onchange = function () { if (box.checked) delete map[p.key]; else map[p.key] = true; hideSend(p.key, !box.checked); hideChanged(); };
      label.appendChild(box); label.appendChild(document.createTextNode(' ' + p.label + (p.count ? ' (' + p.count + ')' : hideMode === 'spells' ? ' (no spells now)' : ' (not on this NPC)')));
      li.appendChild(label); ul.appendChild(li);
    });
  }
  function openHideDialog(mode, after) { hideMode = mode === 'spells' ? 'spells' : 'perks'; hideAfter = after || null; renderHideDialog(); byId('perks-hide-dialog').hidden = false; byId('ph-close').focus(); }
  function closeHideDialog() { byId('perks-hide-dialog').hidden = true; }
  var PERK_FROM = {requiem: 'Requiem\u2019s rules (given by Actor Builder)', record: 'Actor Builder\u2019s record', game: 'Added in game (another mod)',
    added: 'Added in game (Actor Builder spells, console or a mod)', race: 'Race'};
  // 0.7.78 (user 2026-11-22): the "Given by" column, short; PERK_FROM stays the longer "because" line under the list.
  var GIVEN_BY = {requiem: 'Requiem’s rules (Actor Builder)', record: 'Actor Builder’s record', game: 'Another mod (in game)',
    added: 'Added in game', race: 'Race'};
  function givenBy(item) {
    if (!item) return '';
    if (item.rule && item.source !== 'requiem') return 'Requiem’s rules (already there)';
    return GIVEN_BY[item.source] || item.source || '';
  }
  function fromText(item) {
    var base = PERK_FROM[item.source] || item.source;
    return item.rule && item.source !== 'requiem' ? base + '; Requiem’s rules give it too, so Actor Builder did not add it again' : base;
  }
  var KIND_ORDER = {'Perk': 0, 'Ability': 1, 'Power': 2, 'Lesser power': 3, 'Spell': 4, 'Other': 5, 'Active effect': 6};
  function perkRows() {
    var d = perksData && perksData.slot === selected ? perksData : null, rows = [];
    if (!d) return rows;
    (d.perks || []).forEach(function (p) {
      rows.push({key: 'p' + p.id, group: 'perk', kind: 'Perk', name: p.name, from: fromText(p), given: givenBy(p), plugin: p.plugin, src: p,
        requiem: p.source === 'requiem', rule: p.source === 'requiem' || !!p.rule});
    });
    (d.spells || []).forEach(function (s) {
      rows.push({key: 's' + s.id, group: 'spell', kind: SPELL_KIND[s.type] || (s.type === 'voice' ? 'Shout' : s.type === 'disease' ? 'Disease' : 'Other'),
        name: s.name, from: fromText(s), given: givenBy(s), plugin: s.plugin, src: s, requiem: s.source === 'requiem', rule: s.source === 'requiem' || !!s.rule});
    });
    (d.effects || []).forEach(function (e, i) {
      rows.push({key: 'e' + i + ':' + e.name + ':' + e.spell, group: 'effect', kind: 'Active effect', name: e.name || '(unnamed effect)',
        from: (e.spell || '(no spell)') + (e.caster ? ' (cast by ' + e.caster + ')' : ''), plugin: e.spellPlugin || e.plugin, src: e, inactive: e.inactive});
      rows[rows.length - 1].given = rows[rows.length - 1].from;
    });
    // 0.7.78 "Requiem's rules" filter: everything the rules give, whether Actor Builder added it or it was already there.
    rows = rows.filter(function (r) { return perksFilter === 'all' || (perksFilter === 'rule' ? !!r.rule : r.group === perksFilter); });
    perksHiddenCount = 0;
    rows = rows.filter(function (r) { var hide = !!perksHidden[pluginKey(r.plugin)]; if (hide) perksHiddenCount++; return !hide; });
    var col = perksSort.col, dir = perksSort.dir;
    rows.sort(function (a, b) {
      var x = col === 'kind' ? KIND_ORDER[a.kind] : String(a[col] || '').toLowerCase(), y = col === 'kind' ? KIND_ORDER[b.kind] : String(b[col] || '').toLowerCase();
      if (x === undefined) x = 9; if (y === undefined) y = 9;
      if (x < y) return -dir; if (x > y) return dir;
      return String(a.name).toLowerCase() < String(b.name).toLowerCase() ? -1 : 1;
    });
    return rows;
  }
  function perksStatusText(d, row) {
    var who = (row && row.name) || 'This NPC';
    if (!d) return 'Reading what ' + who + ' has now\u2026';
    if (!d.available) return 'Requiem Auto NPC Patcher\u2019s rule files are not in this load order: Actor Builder gives no Requiem perks. Everything listed comes from the record, the race or other mods.';
    if (!d.enabled) return 'Requiem perks are switched off in Settings (Lists tab): Actor Builder gives ' + who + ' no Requiem perks.';
    // 0.7.78: the same count as the log: all the rules give, and how many of those the NPC already had.
    var c = d.ruleCount && typeof d.ruleCount.perks === 'number' ? d.ruleCount : null;
    var mine = c ? c.perks : (d.perks || []).filter(function (p) { return p.source === 'requiem'; }).length;
    var abil = c ? c.abilities : (d.spells || []).filter(function (s) { return s.source === 'requiem'; }).length;
    var already = c ? c.already : 0;
    // 0.7.76: a class on none of Requiem's lists gets its type guessed from the class's skills.
    return (d.category ? who + ' counts as a Requiem ' + d.category.toLowerCase() + (d.guessed ? ' (guessed from the class’s skills: Requiem’s rules don’t list this class). ' : ' (from its class). ') : '') + 'Requiem\u2019s rules give it ' + mine + ' perk' + (mine === 1 ? '' : 's') +
      ' and ' + abil + ' abilit' + (abil === 1 ? 'y' : 'ies') + (already ? ' (' + already + ' of them already on the NPC)' : '') +
      '; Actor Builder applies them and they follow every class or race change.' +
      // 0.7.127: the patcher's health/magicka/stamina per-level abilities are left out (the class already grows those).
      (c && c.statLeftOut ? ' Requiem’s health, magicka and stamina per-level abilit' + (c.statLeftOut === 1 ? 'y' : 'ies') + ' (' + c.statLeftOut + ') ' +
        (c.statLeftOut === 1 ? 'is' : 'are') + ' left out: ' + who + '’s class already makes those grow with level.' : '');
  }
  function renderPerks() {
    if (npcTab !== 'perks' || !snapshot || selected < 0) return;
    var row = snapshot.slots[selected], d = perksData && perksData.slot === selected ? perksData : null, rows = perkRows();
    byId('perks-status').textContent = perksStatusText(d, row) + (perksHiddenCount ? ' ' + perksHiddenCount + ' row' + (perksHiddenCount === 1 ? '' : 's') + ' hidden (Hide plugins\u2026).' : '');
    var hiddenPlugins = Object.keys(perksHidden).filter(function (k) { return perksHidden[k]; }).length;
    byId('perks-hide').textContent = 'Hide plugins\u2026' + (hiddenPlugins ? ' (' + hiddenPlugins + ' hidden)' : '');
    Array.prototype.forEach.call(document.querySelectorAll('.perk-filters button[data-filter]'), function (b) { b.className = b.getAttribute('data-filter') === perksFilter ? 'active' : ''; });
    Array.prototype.forEach.call(byId('perks-table').querySelectorAll('th button'), function (b) { b.className = b.getAttribute('data-sort') === perksSort.col ? 'sorted' : ''; });
    var body = byId('perks-rows'); body.textContent = '';
    if (!rows.length) {
      var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 4; td0.className = 'hint';
      td0.textContent = d ? 'Nothing of this kind on ' + (row.name || 'this NPC') + ' now.' : 'Loading\u2026'; tr0.appendChild(td0); body.appendChild(tr0);
    }
    rows.forEach(function (r) {
      var tr = document.createElement('tr'); tr.className = (r.key === perksPicked ? 'selected' : '') + (r.inactive ? ' unused' : '');
      tr.onclick = function () { perksPicked = r.key; renderPerks(); };
      var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); return td; };
      var name = cell(r.name);
      if (r.rule) { var t = document.createElement('span'); t.className = 'tag'; t.textContent = 'Requiem'; name.appendChild(t); }
      cell(r.kind + (r.inactive ? ' (not active now)' : '')); cell(r.given || ''); cell(r.plugin || '');
      body.appendChild(tr);
    });
    var picked = rows.filter(function (r) { return r.key === perksPicked; })[0], detail = byId('perks-detail'); detail.textContent = '';
    if (!picked) { if (rows.length) { var hint = document.createElement('p'); hint.className = 'hint'; hint.textContent = 'Click a row to see what it does.'; detail.appendChild(hint); } return; }
    var h = document.createElement('h3'); h.textContent = picked.name; detail.appendChild(h);
    var p = function (text, cls) { var e = document.createElement('p'); if (cls) e.className = cls; e.textContent = text; detail.appendChild(e); return e; };
    var s = picked.src;
    if (picked.group === 'perk') {
      p(s.desc ? s.desc : 'This perk has no description text (many NPC perks are internal: they only change numbers in fights).', s.desc ? '' : 'hint');
      p('Perk ' + s.id + ' from ' + (s.plugin || 'an unknown plugin') + (s.rank > 1 ? ', rank ' + s.rank : '') + (s.hidden ? ', hidden in the game\u2019s perk menu' : '') + '. On ' + (row.name || 'the NPC') + ' because: ' + picked.from + '.', 'hint');
    } else if (picked.group === 'spell') {
      if (s.desc) p(s.desc);
      (s.effects || []).forEach(function (e) {
        p(e.name + (e.desc ? ': ' + e.desc : '') + (e.magnitude ? ' (magnitude ' + e.magnitude + (e.duration ? ', ' + e.duration + ' s' : '') + ')' : ''));
      });
      if (!s.desc && !(s.effects || []).length) p('No description text.', 'hint');
      p(picked.kind + ' ' + s.id + ' from ' + (s.plugin || 'an unknown plugin') + '. On ' + (row.name || 'the NPC') + ' because: ' + picked.from + '.', 'hint');
    } else {
      p(s.desc ? s.desc : 'No description text for this effect.', s.desc ? '' : 'hint');
      p('Magnitude ' + s.magnitude + (s.duration > 0 ? ', ' + s.elapsed + ' of ' + s.duration + ' s run' : ' (lasts while its source stays)') + (s.inactive ? '. Not active now (its conditions are not met).' : '.'), 'hint');
      p('Effect from ' + (s.plugin || 'an unknown plugin') + '; source: ' + (s.spell || 'unknown') + (s.spellPlugin ? ' (' + s.spellPlugin + ')' : '') + (s.caster ? ', cast by ' + s.caster : '') + '.', 'hint');
    }
  }
  window.npcbPerksInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next.slot !== 'number' || !Array.isArray(next.perks)) return;
    perksData = next;
    renderPerks();
    if (snapshot && selected === next.slot && onActorPage(screen) && npcTab === 'stats') renderDetails();
  };
  function openSpells(slot) {
    if (!snapshot) return;
    spellSlot = slot; spellView = 'known'; spellPicked = ''; spellKnownPicked = ''; effectPicked = ''; spellListKey = ''; spellTicks = {};
    byId('spells-feedback').textContent = '';
    showTab('spells');
  }
  function closeSpells() { byId('spells').hidden = true; byId('info-spells').hidden = true; spellSlot = -1; }
  // 0.7.20 stats page: level, health/magicka/stamina (current / maximum), 18 skills in three groups.
  var SKILL_GROUPS = [['Combat', [0, 1, 2, 3, 4, 5]], ['Magic', [12, 13, 14, 15, 16, 17]], ['Stealth', [6, 7, 8, 9, 10, 11]]];
  function renderStats(row) {
    var target = byId('panel-stats'); target.textContent = '';
    var st = row && row.stats;
    if (!st || !Array.isArray(st.hms) || st.hms.length !== 6 || !Array.isArray(st.skills) || st.skills.length !== 18) {
      var none = document.createElement('p'); none.className = 'hint'; none.textContent = 'Stats unavailable for this NPC right now.'; target.appendChild(none); return;
    }
    var bars = document.createElement('div'); bars.className = 'stat-bars';
    [['Level', String(st.level)], ['Health', st.hms[0] + ' / ' + st.hms[1]], ['Magicka', st.hms[2] + ' / ' + st.hms[3]], ['Stamina', st.hms[4] + ' / ' + st.hms[5]]].forEach(function (b) {
      var d = document.createElement('div'); d.textContent = b[0] + ': ' + b[1]; bars.appendChild(d);
    });
    target.appendChild(bars);
    var grid = document.createElement('div'); grid.className = 'stat-grid';
    SKILL_GROUPS.forEach(function (g) {
      var col = document.createElement('div'), h = document.createElement('h3'); h.textContent = g[0]; col.appendChild(h);
      var table = document.createElement('table');
      g[1].forEach(function (i) {
        var tr = document.createElement('tr'), a = document.createElement('td'), b = document.createElement('td');
        a.textContent = SKILLS[i]; b.textContent = st.skills[i]; tr.appendChild(a); tr.appendChild(b); table.appendChild(tr);
      });
      col.appendChild(table); grid.appendChild(col);
    });
    target.appendChild(grid);
    var note = document.createElement('p'); note.className = 'hint';
    note.textContent = 'Current values, as the console’s getav shows them (buffs and damage included). Maximums are without temporary effects.';
    target.appendChild(note);
  }
  function openNpc(index) {
    if (pending) return;
    selected = index; spellSlot = index; spellView = 'known'; spellPicked = ''; spellKnownPicked = ''; effectPicked = ''; spellListKey = ''; spellCosts = null; spellTicks = {};
    byId('spells-feedback').textContent = '';
    if (PAGE_TAB[screen] && embedded(screen)) leavePage(screen);
    if (!perksData || perksData.slot !== index) { perksData = null; perksPicked = ''; }
    showScreen('npc'); showTab(npcTab);
    if (!perksData && npcTab !== 'perks') send('perksinfo', index); // Q12 (user 2026-12-05): the perks count for Current settings
  }
  // ---- 0.7.78 previous / next NPC (user 2026-11-22): buttons in the NPC bar and keys (default Q / E, Options), in the
  // roster's order, wrapping from NPC 20 to NPC 1; the open tab stays. Keys are ignored while typing or with a window open. ----
  // navEndedAt (0.7.126, review row 3): when a key capture last ended, however it ended; the open hotkey is ignored for
  // 600 ms after it (the DLL's hotkey call arrives a frame or more after the page took the key).
  var navKeys = ['Q', 'E'], navCapturing = '', navCancelledAt = 0, navEndedAt = 0;
  function validNavKey(k) { return typeof k === 'string' && (/^[A-Z0-9]$/.test(k) || k === 'PageUp' || k === 'PageDown'); }
  function navKeyName(event) {
    if (!event) return '';
    var code = event.keyCode || event.which || 0;
    if ((code >= 65 && code <= 90) || (code >= 48 && code <= 57)) return String.fromCharCode(code);
    if (code === 33) return 'PageUp';
    if (code === 34) return 'PageDown';
    var k = event.key;
    if (typeof k !== 'string') return '';
    if (k.length === 1) k = k.toUpperCase();
    return validNavKey(k) ? k : '';
  }
  function navKeyLabel(k) { return k === 'PageUp' ? 'Page Up' : k === 'PageDown' ? 'Page Down' : k; }
  function setNavKeys(keys) {
    if (Array.isArray(keys) && keys.length === 2 && validNavKey(keys[0]) && validNavKey(keys[1]) && keys[0] !== keys[1]) navKeys = [keys[0], keys[1]];
  }
  function stepIndex(from, step, count) { return count > 0 ? ((from + step) % count + count) % count : -1; }
  function stepNpc(step) {
    if (pending || !snapshot || selected < 0 || !onActorPage(screen) || !snapshot.slots.length) return;
    var next = stepIndex(selected, step, snapshot.slots.length);
    if (next >= 0 && next !== selected) openNpc(next);
  }
  function navTyping(event) {
    var t = event && event.target, tag = t && t.tagName ? String(t.tagName).toLowerCase() : '';
    return tag === 'input' || tag === 'textarea' || tag === 'select' || !!(t && t.isContentEditable);
  }
  function anyDialogOpen() {
    return Array.prototype.some.call(document.querySelectorAll('.modal'), function (m) { return !m.hidden; });
  }
  function navKeyAllowed(event) {
    return onActorPage(screen) && selected >= 0 && !!snapshot && !pending && !runner && !hotkeyCapturing && !navCapturing && !proposal && !behaviourEdit &&
      !(event && (event.ctrlKey || event.altKey || event.metaKey || event.repeat)) && !navTyping(event) && !anyDialogOpen();
  }
  function renderNavButtons() {
    var count = snapshot ? snapshot.slots.length : 0, ok = selected >= 0 && count > 1;
    var label = function (step) {
      var i = stepIndex(selected, step, count), row = snapshot && i >= 0 ? snapshot.slots[i] : null;
      return row ? builderName(i) + (row.name ? ' (' + row.name + ')' : '') + ' — key ' + navKeyLabel(navKeys[step < 0 ? 0 : 1]) : '';
    };
    byId('npc-prev').disabled = !ok || pending; byId('npc-next').disabled = !ok || pending;
    byId('npc-prev').textContent = '‹ Previous Actor (' + navKeyLabel(navKeys[0]) + ')';
    byId('npc-next').textContent = 'Next Actor (' + navKeyLabel(navKeys[1]) + ') ›';
    setTip(byId('npc-prev'), ok ? 'Go to ' + label(-1) : ''); setTip(byId('npc-next'), ok ? 'Go to ' + label(1) : '');
  }
  function builderName(index) { return index < 10 ? 'Actor M' + (index + 1) : 'Actor F' + (index - 9); } // 0.7.122: ActorLabel.h
  function renderSelection() {
    Array.prototype.forEach.call(byId('rows').children, function (tr, i) { tr.className = i === selected ? 'selected' : ''; });
  }
  // 0.7.128 actor page redesign (open item 77): seven tabs, each with only its own buttons in the left column. Button
  // ids that tests and tips use stay (npc-survival, npc-vampire-face, preset-save, preset-load).
  function renderDetails() {
    if (groupMode) { renderGroupSide(); return; }
    var target = byId('details'); target.textContent = '';
    if (!snapshot || selected < 0) { byId('npc-name').textContent = 'No character selected'; byId('npc-sub').textContent = ''; return; }
    var row = snapshot.slots[selected], tab = npcTab, name = row.name || 'this Actor';
    byId('npc-name').textContent = row.name || 'Slot ' + (selected + 1);
    byId('npc-sub').textContent = 'SLOT ' + (selected + 1) + ' · ' + builderName(selected).toUpperCase() + ' · ' + String(row.state).toUpperCase() + (row.stats ? ' · LEVEL ' + row.stats.level : '');
    renderNavButtons();
    var info = behaviourSources(row), dead = !!(info && info.dead), s = parseSocial(row.social);
    var vface = Number(row.vampireFace), vfacePending = Number(row.vampireFacePending);
    var vfaceShown = vface === 0 || vface === 1, vfaceWaiting = vfaceShown && (vfacePending === 0 || vfacePending === 1);
    var vfaceOff = vfaceShown && row.vampireFaceHere === 0; // 0.7.103: no normal skin for this race in the load order
    var group = function (text) { var p = document.createElement('p'); p.className = 'group'; p.textContent = text; target.appendChild(p); };
    var DEAD_TIP = 'Dead: revive ' + name + ' first (Overview tab, Revive…).';
    var add = function (label, off, callback, tip, offTip, id, active) {
      var b = button(label, pending || off, callback);
      if (id) b.id = id;
      if (active) b.className = 'active';
      setTip(b, pending ? 'Waiting for the game to finish the last change.' : off ? (offTip || tip) : tip);
      target.appendChild(b); return b;
    };
    if (tab === 'stats') {
      group('NAME');
      add('Rename', !row.canRename, function () { propose('rename', selected); }, 'Change ' + name + '\u2019s in-game name (applies when you close the menu).', 'Renaming is not possible right now (the Actor must be set up and not busy).', 'npc-rename');
      group('LOCATION');
      var deployed = row.state.toLowerCase() === 'deployed';
      add(deployed ? 'Move to Player' : 'Deploy', !row.canDeploy, function () { propose('deploy', selected); },
        deployed ? 'Bring ' + name + ' to where you stand (closes the menu).' : 'Send ' + name + ' out into the world, next to you (closes the menu).', dead ? DEAD_TIP : 'Not possible right now (the Actor must be set up and not busy).', 'npc-deploy');
      var backstage = row.state.toLowerCase() === 'backstage';
      add(backstage ? 'Return to station' : 'Recall backstage', !row.canRecall, function () { propose('recall', selected); },
        backstage ? 'Seat ' + name + ' on its own backstage plinth again (closes the menu).' : 'Send ' + name + ' back to the backstage room (closes the menu).', dead ? DEAD_TIP : 'Not possible right now.', 'npc-recall');
      group('PRESETS');
      add('Save NPC…', !row.canRename, openSaveDialog, 'Save ' + name + '\u2019s name, race, voice, class, style, spells and settings as a preset (no face).', 'Saving is not possible right now.', 'preset-save');
      add('Load NPC…', !row.canRace, openPresetPage, 'Load a saved preset onto ' + name + ' (closes the menu, like a race change).', dead ? DEAD_TIP : 'Loading is not possible right now (the Actor must be alive and loaded nearby).', 'preset-load');
      group('START OVER');
      // 0.7.128 (user, open item 77): Revive sits above Reset; greyed while alive, glowing gold while dead.
      var revive = add('Revive…', !dead || !row.canBehaviour, function () { propose('revive', selected); },
        name + ' is dead: revive ' + name + ' here.', dead ? 'Not possible right now.' : 'Only for a dead Actor. ' + name + ' is alive.', 'npc-revive');
      if (dead && row.canBehaviour && !pending) revive.className = 'glow';
      add('Reset to default…', !row.canReset, function () { propose('reset', selected); }, 'Put ' + name + ' back to the starting race, face, name, voice and settings (asks twice).', 'Reset is not possible right now (never for your spouse).', 'npc-reset');
    } else if (tab === 'combat') {
      group('COMBAT');
      add('Class…', !row.canClass, function () { if (screen !== 'class') openTabPicker('combat', 'class'); }, 'How ' + name + '\u2019s skills, health, magicka and stamina grow with level; the table shows what ' + name + ' would have with each class now. Picking a class never changes the combat style (Pairs well with suggests one). A class grants no spells, perks or gear.', dead ? DEAD_TIP : 'Not possible right now (the Actor must be set up, alive and not busy).', 'npc-class', screen === 'class');
      add('Combat style…', !row.canCombatStyle, function () { if (screen !== 'style') openTabPicker('combat', 'style'); }, 'How ' + name + ' fights: what it attacks with first, how close it gets, how hard it presses and how much it defends. Picking a style never changes the class (Pairs well with suggests one); it applies from the next fight and grants no spells, weapons or perks.', dead ? DEAD_TIP : 'Not possible right now (the Actor must be set up, alive and not busy).', 'npc-style', screen === 'style');
      // Q1 (user 2026-12-05): "Survival is not a personality trait, so no. Stick it in combat."
      add('Survival…', !row.canBehaviour || !info || dead, function () { openTabPicker('combat', 'survival'); },
        'Essential, protected or mortal: whether ' + name + ' can die.', dead ? DEAD_TIP : 'Survival cannot be changed right now.', 'npc-survival', !!(behaviourEdit && behaviourEdit.key === 'survival'));
    } else if (tab === 'biology') {
      group('RACE');
      add('Race…', !row.canRace, function () { if (screen !== 'race') openTabPicker('biology', 'race'); }, 'The race records as your load order has them: skill bonuses, starting health, magicka and stamina, powers and abilities.', dead ? DEAD_TIP : 'Not possible right now (the Actor must be alive and loaded nearby).', 'npc-race', screen === 'race');
      if (vfaceShown) {
        var vfaceNext = (vfaceWaiting ? vfacePending : vface) === 1 ? 0 : 1, vfaceSlot = selected;
        if (!(vfaceOff && vfaceNext === 1)) { // 0.7.103: no Remove button where the race has no normal skin
          add(vfaceNext === 1 ? 'Remove the vampire face' : 'Give back the vampire face', !row.canRace, function () { send('vampireface', vfaceSlot, String(vfaceNext)); },
            'Applies when you close the menu: the head is rebuilt with the normal race\u2019s skin, or with the vampire skin again. The vampire eyes and teeth stay, and so does a slight sunken face shape.', dead ? DEAD_TIP : 'Not possible right now.', 'npc-vampire-face');
        }
      }
      group('VOICE');
      add('Voice…', !row.canVoice, function () { if (screen !== 'voice') openTabPicker('biology', 'voice'); }, 'Which recorded lines ' + name + ' speaks (voices of its sex only), from the next line spoken. \u25B6 Play sample plays a short line of the picked voice.', dead ? DEAD_TIP : 'Not possible right now (the Actor must be set up, alive and not busy).', 'npc-voice', screen === 'voice');
    } else if (tab === 'behaviour') {
      group('PERSONALITY');
      ['aggression', 'confidence', 'morality', 'assistance'].forEach(function (key, i) {
        add(PERSONALITY[i][0] + '…', !row.canBehaviour || !info || dead, function () { openBehaviourEdit(key); },
          ABOUT[key] || ('Change ' + key + '.'), dead ? DEAD_TIP : 'Personality cannot be changed right now.', 'npc-' + key, !!(behaviourEdit && behaviourEdit.key === key && !behaviourEdit.group));
      });
    }
    renderSettingsTable(row, info, s, vfaceShown, vface, vfaceWaiting, vfacePending, vfaceOff);
    renderStats(row);
    renderBehaviour(row);
    paintNpcTabs();
  }
  // 0.7.128: Overview's Current settings table (Setting / Value / Edit it on); a row opens the tab where it changes (Q5).
  var TAB_NAMES = {stats: 'Overview', follower: 'Follower', combat: 'Combat', spells: 'Spells', biology: 'Biology', behaviour: 'Personality', perks: 'Perks & effects'};
  function renderSettingsTable(row, info, s, vfaceShown, vface, vfaceWaiting, vfacePending, vfaceOff) {
    var body = byId('npc-summary-lines'); body.textContent = '';
    var add = function (label, value, tab, picker, pendingRow, extra) {
      var tr = document.createElement('tr'), a = document.createElement('td'), v = document.createElement('td'), t = document.createElement('td');
      a.textContent = label; var sep = document.createElement('span'); sep.className = 'sep'; sep.textContent = ': '; a.appendChild(sep); v.textContent = value;
      if (extra) { v.appendChild(document.createTextNode(' ')); v.appendChild(extra); }
      if (tab) { var tag = document.createElement('span'); tag.className = 'tab-tag'; tag.textContent = TAB_NAMES[tab]; t.appendChild(tag); } else t.textContent = 'read only';
      tr.appendChild(a); tr.appendChild(v); tr.appendChild(t);
      if (pendingRow) tr.className = 'pending';
      if (tab) {
        tr.className += ' link'; tr.tabIndex = 0;
        setTip(tr, 'Open the ' + TAB_NAMES[tab] + ' tab' + (picker && picker !== 'survival' ? ' with the ' + {'class': 'Class', style: 'Combat style', race: 'Race', voice: 'Voice'}[picker] + ' table' : ''));
        tr.onclick = function () { if (pending) return; if (picker) tabPicker[tab] = picker; showTab(tab); };
        tr.onkeydown = pressRow;
      }
      body.appendChild(tr);
    };
    var dead = !!(info && info.dead), waiting = parsePendingSocial(row.pendingSocial);
    add('In-game name', row.name || 'Unavailable', 'stats');
    if (row.pendingName) add('Pending', 'Rename to "' + row.pendingName + '" when the menu closes', 'stats', '', true);
    if (waiting) add('Pending', 'Relationship ' + RANKS[String(waiting.rank)] + ' · recruitable: ' + (waiting.follower ? 'yes' : 'no') + ' · marriageable: ' + (waiting.marriage ? 'yes' : 'no') + ' when the menu closes', 'follower', '', true);
    var survivalWaiting = Number(row.survivalPending) || 0;
    if (info && survivalWaiting >= 1 && survivalWaiting <= 3) add('Pending', 'Survival ' + PROTECTION[survivalWaiting][0] + ' when the menu closes', 'combat', 'survival', true);
    if (vfaceWaiting) add('Pending', 'Vampire face ' + (vfacePending === 1 ? 'removed' : 'the game\u2019s') + ' when the menu closes', 'biology', 'race', true);
    if (row.pendingSave) add('Pending', 'Saved as preset "' + row.pendingSave + '" when the menu closes', 'stats', '', true);
    add('Where', dead ? 'Dead (Revive on this tab)' : s && s.following ? 'Following you' : String(row.state || 'Unavailable'), 'stats');
    add('Level', row.stats ? String(row.stats.level) + ' (follows the game)' : 'Unavailable', '');
    add('Race', row.race || 'Unavailable', 'biology', 'race');
    if (vfaceShown) add('Vampire face', (vface === 1 ? 'Removed (a slight sunken face shape stays)' : 'The game\u2019s') + (vfaceOff && vface !== 1 ? ' (removing it is not available for this race)' : ''), 'biology', 'race');
    add('Voice', voiceLabel(row.voice), 'biology', 'voice');
    add('Class', classLabel(row['class']), 'combat', 'class');
    add('Combat style', combatStyleLabel(row.combatStyle), 'combat', 'style');
    if (!s) add('Follower', 'Unavailable', 'follower');
    else {
      add('Follower', s.married ? 'Your spouse' : s.following ? 'Following you' : s.follower ? 'Can be recruited' : 'No', 'follower');
      add('Relationship', RANKS[String(s.rank)] || String(s.rank), 'follower');
      add('Recruitable', s.follower ? 'Yes' : 'No', 'follower');
      add('Marriageable', s.marriage ? 'Yes' : 'No', 'follower');
    }
    var known = knownSpells(row).length, taught = unlearnable(row).length;
    add('Spells', known ? known + ' known' + (taught ? ' (' + taught + ' taught by Actor Builder, removable)' : '') : 'None', 'spells');
    if (info) {
      add('Survival', info.state, 'combat', 'survival');
      var risk = aggressionRisk(row);
      var riskNote = function () { var w = document.createElement('span'); w.appendChild(riskTag(risk)); var n = document.createElement('span'); n.className = 'hint'; n.textContent = ' ' + (RISK_TEXT[risk] || ''); w.appendChild(n); return w; };
      info.personality.forEach(function (p, i) { add(p.name, p.label, 'behaviour', '', false, i === 0 && risk ? riskNote() : null); });
    } else add('Personality', 'Unavailable', 'behaviour');
    // Q12 (user 2026-12-05): the DLL's perks reading for this Actor is asked when the page opens (openNpc).
    var d = perksData && perksData.slot === selected ? perksData : null;
    var count = function (n, one, many) { return n + ' ' + (n === 1 ? one : many); };
    add('Perks & effects', d ? count((d.perks || []).length, 'perk', 'perks') + ', ' + count((d.spells || []).length, 'ability or power', 'abilities and powers') + ', ' + count((d.effects || []).length, 'active effect', 'active effects') : 'Counting\u2026', 'perks');
    add('Preset', row.pendingSave ? 'Will be saved as "' + row.pendingSave + '" when the menu closes' : 'None waiting', 'stats');
  }
  // 0.7.58 (user 2026-11-14: clicks on the roster "ignored"): the DLL answers every 500 ms poll with the whole
  // state; rebuilding the page each time could drop a click whose press and release fell on either side of a
  // rebuild. Identical data changes nothing, so it is skipped.
  var lastReceived = '';
  // 0.7.129 (item 83, pic 4): the last-action line shows only on the Notification log. Elsewhere only what needs
  // attention shows there: a refusal (the change did not happen) or a lost roster.
  var lastResult = '', rosterLost = false;
  function paintFeedback() {
    byId('feedback').textContent = rosterLost && !lastResult ? 'Roster unavailable. Close this menu and open it again.' :
      screen === 'log' || isRefusal(lastResult) ? lastResult : '';
  }
  window.npcbReceive = function (data) {
    if (data === lastReceived) return;
    lastReceived = data;
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.slots) || next.slots.length !== 20) return;
    var changed = !snapshot || snapshot.generation !== next.generation || snapshot.session !== next.session;
    // 0.7.28 (user 2026-11-08): every opening starts on the roster once Actor Builder is set up; the Overview stays
    // reachable (Enable, status, About) and is shown while setup is still needed.
    // 0.7.126: a new opening forgets the last Settings answer (the options request just below brings a fresh one).
    if (changed) { hideTip(); optionsData = null; pending = false; selected = -1; classSlot = -1; classData = null; classGroup = null; styleSlot = -1; styleData = null; styleGroup = null; runner = null; groupMode = false; byId('group-progress').textContent = ''; ['spells-progress', 'spells-feedback', 'fp-progress'].forEach(function (id) { byId(id).textContent = ''; }); /* 0.7.131 (item 93): no stale "Working N / M" after a reopen */ cancel(); closeSaveDialog(); closeRenameDialog(); /* 1.1.0-test18: a hotkey close left them open */ closeBehaviourEdit(); closeSpells(); spellCosts = null; screen = 'roster'; pageSession = ''; }
    snapshot = next;
    // 0.7.125 (decisions 12, 13): every opening asks for the options (page settings and QSNO's colour preset).
    if (changed && typeof window.npcbCommand === 'function') window.npcbCommand(envelope('options', -1, ''));
    // After-close answers come back as one line per NPC (group actions) or one line (pending changes).
    if (changed && groupAwaitingClose && next.result) { groupAwaitingClose = false; String(next.result).split('\n').reverse().forEach(function (line) { if (line) addResult('After closing the menu: ' + line, isRefusal(line) ? 'fail' : ''); }); }
    var runnerAdvanced = takeRunnerAnswer(next);
    if (next.result) { pending = false; }
    // 0.7.128 (open item 80): QSNO's colours come with the state at every opening; applied before the page shows.
    if (changed && next.qso && typeof next.qso === 'object') qsoApply(next.qso.found ? Number(next.qso.theme) || 0 : 0);
    var firstShow = byId('app').hidden;
    byId('app').hidden = false;
    if (firstShow || changed) measureLayout();
    paintWorking();
    byId('build').textContent = 'Build ' + next.build;
    setNavKeys(next.navKeys);
    setHiddenSpells(next.hiddenSpells);
    byId('about-build').textContent = 'Actor Builder menu build ' + next.build + '.';
    byId('status').textContent = next.status;
    // 0.7.125 (decision 2): the Overview's status line is a roster banner, shown only when it says something is wrong.
    byId('status').hidden = !next.status || /^Ready\b/.test(String(next.status));
    // 0.7.56 one-time notice after a crash that involved Actor Builder (the DLL sends it during one opening only).
    if (next.crashNotice && next.crashNotice !== crashDismissed) { byId('crash-text').textContent = next.crashNotice; byId('crash-banner').hidden = false; }
    else byId('crash-banner').hidden = true;
    lastResult = next.result || ''; rosterLost = !next.rosterAvailable; paintFeedback();
    // 0.7.84 (A1): no Enable button; while the save is not set up the Overview says it sets itself up on close.
    byId('setup-note').hidden = !next.settingUp;
    var rows = byId('rows'); rows.textContent = '';
    next.slots.forEach(function (row) {
      var tr = document.createElement('tr'); tr.className = row.index === selected ? 'selected' : '';
      tr.onclick = function () { openNpc(row.index); };
      var number = document.createElement('td'); number.textContent = row.index + 1; tr.appendChild(number);
      // 0.7.42 (user 2026-11-09): the NPC's fixed identity, whatever it is named now (presets can give two NPCs one name).
      var builder = document.createElement('td'); builder.className = 'npc-id'; builder.textContent = builderName(row.index); tr.appendChild(builder);
      var name = document.createElement('td'); name.appendChild(button((row.name || 'Unavailable') + (row.pendingName ? ' (→ ' + row.pendingName + ')' : ''), pending, function (event) { if (event) event.stopPropagation(); openNpc(row.index); }));
      // 0.7.131 (item 91, user 0827): the tip shows over the whole row, not only the Named button (tipTarget walks up to the row).
      setTip(tr, pending ? 'Wait until the last change is done.' : 'Open this Actor’s page (its tabs: Overview, Follower, Combat, Spells, Biology, Personality, Perks & effects).'); tr.appendChild(name); // 0.7.128 item 78
      var cell = function (text) { var td = document.createElement('td'); td.textContent = text; tr.appendChild(td); return td; };
      var social = parseSocial(row.social);
      cell(row.state); cell(row.race || ''); cell(classLabel(row['class'])); cell(row.stats ? String(row.stats.level) : '');
      cell(!social ? '' : social.married ? 'Spouse' : social.following ? 'Following' : social.follower ? 'Can recruit' : '');
      fillDisposition(cell(''), row); // 0.7.88
      rows.appendChild(tr);
    });
    if ((screen === 'npc' || (screen === 'class' && !classGroup) || (screen === 'style' && !styleGroup) || (screen === 'race' && !raceGroup) || screen === 'presets' || (screen === 'voice' && !voiceGroup)) && selected < 0) screen = 'roster';
    if (screen === 'race') renderRacePage();
    renderDetails(); showScreen(screen);
    if (screen === 'class') {
      if (classAwaiting && next.result && classSlot >= 0) { classAwaiting = false; byId('class-feedback').textContent = ''; send('classinfo', classSlot); }
      renderClassPage();
    }
    if (screen === 'group') renderGroup();
    if (screen === 'follower') { if (followerSlot < 0) screen = 'roster'; else renderFollowerPage(); } // 0.7.89
    if (screen === 'presets') renderPresetPage();
    // 0.7.43 Copy NPC: the button needs a remembered target; answers to Capture / Rename show on their page.
    byId('nav-copy').disabled = !next.copyTarget || pending;
    byId('nav-copy').textContent = next.copyTarget ? 'Copy NPC: ' + next.copyTarget.name : 'Copy NPC';
    // 0.7.125 (A16): the greyed tab says why in visible words on the roster (a disabled button shows no tooltip).
    setTip(byId('nav-copy'), next.copyTarget ? 'Copy ' + next.copyTarget.name + ' into the preset list.' : 'Greyed: look at an NPC (crosshair on it) just before opening the menu, then Copy NPC can read it.');
    byId('copy-hint').hidden = !!next.copyTarget;
    if (copyAwaiting && typeof next.commandCount === 'number' && next.commandCount >= copyAwaiting && next.result) { copyAwaiting = 0; byId('copy-feedback').textContent = next.result; }
    if (presetAwaiting && typeof next.commandCount === 'number' && next.commandCount >= presetAwaiting && next.result) { presetAwaiting = 0; presetSays(next.result); if (!isRefusal(next.result)) presetPicked = presetThen; if (screen === 'presets') renderPresetPage(); }
    if (screen === 'copy') renderCopyPage();
    if (screen === 'log' && String(next.logSequence || '') !== logRequested) requestLog();
    // Group edit panels hold the player's picks: redraw them only on a tab switch or when a batch ends, never on a poll.
    if (groupMode) renderResults();
    if (runnerAdvanced) runNext();
    paintMoreBelowSoon();
    if (screen === 'style') {
      if (styleAwaiting && next.result && styleSlot >= 0) { styleAwaiting = false; byId('style-feedback').textContent = ''; }
      renderStylePage();
    }
    if (screen === 'voice') {
      if (voiceAwaiting && next.result && voiceSlot >= 0) { voiceAwaiting = false; byId('voice-feedback').textContent = ''; send('voiceinfo', voiceSlot); }
      renderVoicePage();
    }
    if (!byId('spells').hidden) {
      if (next.result && byId('spells-feedback').textContent === 'Working…') { spellListKey = ''; requestCosts(); }
      if (next.result && !(runner && runner.spells) && !runnerAdvanced) byId('spells-feedback').textContent = ''; // 0.7.129: no last-action line
      renderSpells();
    }
  };
  // 0.7.41 NPC presets (user design 2026-11-09, docs/PLAN-080-NPC-PRESETS.md). The DLL keeps the files; the list
  // comes back through npcbPresets. Save waits for the menu to close; Load closes it (like a race change).
  var presetList = null, presetPicked = '', presetSlot = -1;
  // Same folder id the DLL uses (Presets::IdFor): two names with the same id are the same preset.
  function presetId(name) {
    var id = '';
    // one '_' per UTF-8 byte of anything else, exactly like the DLL
    var bytes = unescape(encodeURIComponent(name));
    for (var i = 0; i < bytes.length; i++) { var c = bytes.charAt(i); id += /[A-Za-z0-9 _.\-]/.test(c) ? c : '_'; }
    id = id.replace(/^[ .]+/, '').replace(/[ .]+$/, '');
    if (!id) id = 'preset';
    var stem = id.split('.')[0].toUpperCase();
    if (/^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$/.test(stem)) id = '_' + id;
    return id;
  }
  function presetById(id) {
    var list = presetList && presetList.presets ? presetList.presets : [];
    for (var i = 0; i < list.length; i++) { if (list[i].id.toLowerCase() === String(id).toLowerCase()) return list[i]; }
    return null;
  }
  window.npcbPresets = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.presets)) return;
    presetList = next;
    if (presetPicked && !presetById(presetPicked)) presetPicked = '';
    renderPresetPage(); checkPresetName();
  };
  function openSaveDialog() {
    if (pending || !snapshot || selected < 0) return;
    var row = snapshot.slots[selected];
    if (!row.canRename) return;
    presetSlot = selected;
    byId('ps-title').textContent = 'Save NPC: ' + (row.name || 'Slot ' + (selected + 1));
    byId('ps-name').value = row.pendingSave || row.name || '';
    byId('ps-validation').hidden = true;
    byId('preset-dialog').hidden = false;
    send('presets', -1);
    checkPresetName(); byId('ps-name').focus(); dialogAtMouse('preset-dialog');
  }
  function closeSaveDialog(focusBack) { dialogClosed('preset-dialog', focusBack); presetSlot = -1; }
  function checkPresetName() {
    if (byId('preset-dialog').hidden) return;
    var name = byId('ps-name').value, existing = name ? presetById(presetId(name)) : null;
    byId('ps-exists').hidden = !existing;
    byId('ps-exists').textContent = existing ? 'A preset named "' + existing.name + '" (' + existing.npcName + ', saved ' + existing.saved + ') already exists: saving replaces it.' : '';
    byId('ps-save').textContent = existing ? 'Replace when the menu closes' : 'Save when the menu closes';
    refitTyped();
  }
  function savePreset() {
    var name = byId('ps-name').value, slot = presetSlot;
    if (!validName(name)) {
      byId('ps-validation').textContent = 'Enter a non-blank name of at most 64 UTF-8 bytes, without control characters.';
      byId('ps-validation').hidden = false; refitTyped(); return;
    }
    closeSaveDialog(); send('savepreset', slot, name);
  }
  function openPresetPage() {
    if (pending || !snapshot || selected < 0) return;
    presetPicked = ''; presetSays('');
    showScreen('presets'); renderPresetPage(); send('presets', -1);
  }
  // 0.7.59 (user 2026-11-14): newest saved NPC first by default; every column sorts (click again to reverse).
  var presetSort = {col: 'saved', dir: -1};
  function presetSortValue(p, col) {
    if (col === 'spells') return Number(p.spells) || 0;
    var text = col === 'race' ? raceLabel(p.race) : col === 'class' ? classLabel(p['class']) : col === 'style' ? combatStyleLabel(p.style) :
      col === 'voice' ? voiceLabel(p.voice) : String(p[col] || '');
    return text.toLowerCase();
  }
  function sortedPresets(list) {
    var col = presetSort.col, dir = presetSort.dir;
    return list.slice().sort(function (a, b) {
      var x = presetSortValue(a, col), y = presetSortValue(b, col);
      return (x < y ? -1 : x > y ? 1 : 0) * dir || (String(b.saved) < String(a.saved) ? -1 : String(b.saved) > String(a.saved) ? 1 : 0);
    });
  }
  function renderPresetPage() {
    if (screen !== 'presets' || !snapshot || selected < 0) return;
    var row = snapshot.slots[selected], female = !!row.female;
    byId('preset-sub').textContent = 'SLOT ' + (selected + 1) + ' · ' + (row.name || '') + ' · ' + (female ? 'FEMALE' : 'MALE');
    byId('preset-title').textContent = 'Load NPC onto ' + (row.name || 'Slot ' + (selected + 1));
    var body = byId('preset-rows'); body.textContent = '';
    var list = presetList && presetList.presets ? sortedPresets(presetList.presets, row) : null;
    Array.prototype.forEach.call(byId('preset-table').querySelectorAll('th button'), function (b) {
      b.className = b.getAttribute('data-sort') === presetSort.col ? 'sorted' : '';
    });
    if (!list || !list.length) {
      var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 10; td0.className = 'hint';
      td0.textContent = list ? 'No saved NPCs yet. Use Save NPC on an NPC page, or Copy NPC.' : 'Loading…'; tr0.appendChild(td0); body.appendChild(tr0);
    } else {
      list.forEach(function (p) {
        var fits = (p.sex === 'Female') === female, tr = document.createElement('tr');
        tr.className = (fits ? '' : 'disabled ') + (p.id === presetPicked ? 'selected' : '');
        pickRow(tr, 'preset', p.id, p.id === presetPicked);
        setTip(tr, fits ? 'Click for Load, Rename and Delete at the mouse; double-click to load it (asks first).' : 'A ' + p.sex.toLowerCase() + ' NPC: cannot be loaded onto ' + (row.name || 'this NPC') + '. Click to rename or delete it.');
        [p.name, p.npcName, p.sex, raceLabel(p.race), classLabel(p['class']), combatStyleLabel(p.style), voiceLabel(p.voice), String(p.spells), p.saved, p.source || ''].forEach(function (text) {
          var td = document.createElement('td'); td.textContent = text; tr.appendChild(td);
        });
        body.appendChild(tr);
      });
    }
    var picked = presetPicked ? presetById(presetPicked) : null;
    // 0.7.56: presets no longer carry faces; one saved with a face by an older version says that face is not used.
    var oldFace = !!picked && (picked.face === 'file' || picked.face === 'starter');
    byId('preset-face-note').hidden = !oldFace;
    byId('preset-face-note').textContent = oldFace ? 'This preset was saved with a face by an older Actor Builder version. Faces are no longer loaded: ' + (row.name || 'this NPC') + ' keeps its face if the race already matches, otherwise gets that race’s plain starter face.' : '';
  }
  // 0.7.125 (C3): the confirmation's hidden race dropdown is gone; its labels live here.
  var RACE_LABELS = {Argonian: 'Argonian', ArgonianVampire: 'Argonian vampire', Breton: 'Breton', BretonVampire: 'Breton vampire', DarkElf: 'Dark Elf',
    DarkElfVampire: 'Dark Elf vampire', HighElf: 'High Elf', HighElfVampire: 'High Elf vampire', Imperial: 'Imperial', ImperialVampire: 'Imperial vampire',
    Khajiit: 'Khajiit', KhajiitVampire: 'Khajiit vampire', Nord: 'Nord', NordVampire: 'Nord vampire', Orc: 'Orc', OrcVampire: 'Orc vampire',
    Redguard: 'Redguard', RedguardVampire: 'Redguard vampire', WoodElf: 'Wood Elf', WoodElfVampire: 'Wood Elf vampire',
    NordChild: 'Nord Child', ImperialChild: 'Imperial Child', RedguardChild: 'Redguard Child', BretonChild: 'Breton Child'}; // 1.0.1-test7
  function raceLabel(key) { return Object.prototype.hasOwnProperty.call(RACE_LABELS, key) ? RACE_LABELS[key] : String(key || ''); }
  function loadPreset() {
    var picked = presetPicked ? presetById(presetPicked) : null, slot = selected;
    if (!picked || slot < 0) return;
    var row = snapshot.slots[slot], who = row.name || 'this NPC';
    groupConfirm('Load "' + picked.name + '" onto ' + who + '?',
      who + ' gets the preset’s name (' + picked.npcName + '), race, voice, class, combat style, taught spells and powers, behaviour and follower & relationship settings. The spells it was taught before are removed. It keeps its face if the race already matches, otherwise it gets that race’s plain starter face. Its inventory is not touched. It must be alive and nearby, out of combat and dialogue.',
      'This replaces ' + who + '’s current setup and cannot be undone (except with Reset, which goes back to Actor Builder’s defaults). Save first; save this NPC as a preset first if you want to keep it.',
      function () {
        groupConfirm('ARE YOU SURE?', 'Last check: load "' + picked.name + '" onto ' + who + '.',
          'Everything listed before is replaced on ' + who + '. There is no undo.', function () { send('loadpreset', slot, picked.id); }, 'Yes, load it');
      }, 'Continue…');
  }
  // 1.1.0-test18 (item 131: a delete that failed looked like one that worked): Delete and Rename wait for the game's answer.
  // Only a success moves the lit row on; a refusal shows red above the list and the preset stays lit.
  var presetThen = '';
  function presetSays(text) { var p = byId('preset-feedback'); p.textContent = text; p.className = isRefusal(text) ? 'danger' : ''; }
  function presetCommand(verb, text, then) {
    var awaiting = (Number(snapshot.commandCount) || 0) + 1;
    if (!send(verb, -1, text)) return;
    presetAwaiting = awaiting; presetThen = then; presetSays('Working…');
  }
  function deletePreset() {
    var picked = presetPicked ? presetById(presetPicked) : null;
    if (!picked) return;
    groupConfirm('Delete preset "' + picked.name + '"?', 'Removes it from this list for every save. NPCs that used it keep their look.',
      '', function () { presetCommand('deletepreset', picked.id, ''); }, 'Delete preset',
      'Nothing is erased: the preset folder moves to SKSE/Plugins/NPCB/Presets/.deleted, where you can move it back.');
  }
  // 0.7.43 Rename preset (user design 2026-11-09): auto names pile up. Files only; the menu stays open.
  var renameId = '';
  function openRenameDialog() {
    var picked = presetPicked ? presetById(presetPicked) : null;
    if (pending || !picked) return;
    renameId = picked.id;
    byId('rp-title').textContent = 'Rename preset "' + picked.name + '"';
    byId('rp-name').value = picked.name;
    byId('rp-validation').hidden = true;
    byId('rename-preset-dialog').hidden = false;
    byId('rp-name').focus(); dialogAtMouse('rename-preset-dialog');
  }
  function closeRenameDialog(focusBack) { dialogClosed('rename-preset-dialog', focusBack); renameId = ''; }
  function renamePreset() {
    var name = byId('rp-name').value, id = renameId;
    if (!validName(name)) {
      byId('rp-validation').textContent = 'Enter a non-blank name of at most 64 UTF-8 bytes, without control characters.';
      byId('rp-validation').hidden = false; refitTyped(); return;
    }
    var existing = presetById(presetId(name));
    if (existing && existing.id.toLowerCase() !== String(id).toLowerCase()) {
      byId('rp-validation').textContent = 'A preset named "' + existing.name + '" already exists. Pick another name.';
      byId('rp-validation').hidden = false; refitTyped(); return;
    }
    closeRenameDialog();
    presetCommand('renamepreset', id + '|' + name, presetId(name));
  }
  var presetAwaiting = 0;

  // 0.7.43 Copy NPC (docs/PLAN-081-COPY-NPC.md): the DLL remembers the NPC last under the crosshair; this page shows
  // what a capture would copy (red = not copied as it is) and Capture writes it into the preset list.
  var copyInfo = null, copyRef = '', copyAwaiting = 0;
  function openCopyPage() {
    if (pending || !snapshot || !snapshot.copyTarget) return;
    copyRef = snapshot.copyTarget.ref; copyInfo = null;
    byId('copy-feedback').textContent = '';
    showScreen('copy'); renderCopyPage(); send('copyinfo', -1, copyRef);
  }
  window.npcbCopyInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next.ok !== 'boolean') return;
    copyInfo = next; renderCopyPage();
  };
  function renderCopyPage() {
    if (screen !== 'copy') return;
    var info = copyInfo, body = byId('copy-rows'); body.textContent = '';
    // 0.7.125 (decision 18): no caption line; an Actor's fixed name goes into the title.
    byId('copy-title').textContent = info && info.ok ? 'Copy NPC: ' + info.name + (info.builder >= 0 ? ' (' + builderName(info.builder) + ')' : '') : 'Copy NPC';
    if (!info) {
      var tr0 = document.createElement('tr'), td0 = document.createElement('td'); td0.colSpan = 3; td0.className = 'hint'; td0.textContent = 'Reading…';
      tr0.appendChild(td0); body.appendChild(tr0);
    } else if (info.ok) {
      info.rows.forEach(function (r) {
        var tr = document.createElement('tr');
        var what = document.createElement('td'); what.textContent = r.field; tr.appendChild(what);
        // 0.7.45 (user 2026-11-10): "not copied" must read as red: the value and its note in bright red.
        var value = document.createElement('td'); value.textContent = r.value; if (r.tone === 2) value.className = 'copy-red';
        if (r.note) { var note = document.createElement('div'); note.className = r.tone === 2 ? 'copy-red copy-note' : r.tone === 1 ? 'ok' : 'hint'; note.textContent = r.note; value.appendChild(note); }
        tr.appendChild(value);
        // 0.7.47 (user 2026-11-11): "shown only" in yellow; a copied row with a red note got Actor Builder's nearest
        // choice instead of the NPC's own (unique voice, class, combat style, capped aggression): "Substituted" in red.
        var copied = document.createElement('td');
        copied.textContent = !r.copy ? 'shown only' : r.tone === 2 ? 'Substituted' : 'copied';
        copied.className = !r.copy ? 'copy-yellow' : r.tone === 2 ? 'copy-red' : 'ok'; tr.appendChild(copied);
        body.appendChild(tr);
      });
      // 0.7.128 (open item 75, Q10): an outfit is never copied or saved; said once so nobody expects it.
      if (!info.rows.some(function (r) { return /outfit/i.test(r.field); })) {
        var otr = document.createElement('tr'), ow = document.createElement('td'), ov = document.createElement('td'), oc = document.createElement('td');
        otr.id = 'copy-outfit'; ow.textContent = 'Outfit'; ov.textContent = 'Not copied (presets carry no clothes or gear)'; oc.textContent = 'not copied'; oc.className = 'copy-yellow';
        otr.appendChild(ow); otr.appendChild(ov); otr.appendChild(oc); body.appendChild(otr);
      }
    }
    var refusal = info && (!info.ok || info.refusal) ? (info.refusal || 'That NPC cannot be read.') : '';
    byId('copy-refusal').hidden = !refusal; byId('copy-refusal').textContent = refusal;
    var can = !!(info && info.ok && !info.refusal) && !pending;
    byId('copy-capture').disabled = !can;
    byId('copy-capture').textContent = info && info.ok ? 'Capture as preset "' + info.presetName + '"' : 'Capture as preset';
    byId('copy-refresh').disabled = pending || !copyRef;
  }
  function captureNpc() {
    if (!copyInfo || !copyInfo.ok || copyInfo.refusal || pending) return;
    copyAwaiting = (Number(snapshot.commandCount) || 0) + 1;
    byId('copy-feedback').textContent = 'Working…';
    send('capturenpc', -1, copyInfo.ref);
    renderCopyPage();
  }
  // 0.7.37 notification log (user 2026-11-09): every Actor Builder message since the game was started, kept by the DLL.
  // The list is fetched only when the page is open and the DLL's sequence number changed.
  var logData = null, logRequested = '';
  function requestLog() {
    if (!snapshot || screen !== 'log') return;
    if (send('notifications', -1)) logRequested = String(snapshot.logSequence || '');
  }
  function renderLog() {
    var ul = byId('log-list'); ul.textContent = '';
    var entries = logData && Array.isArray(logData.entries) ? logData.entries : [];
    if (!entries.length) { var none = document.createElement('li'); none.className = 'hint'; none.textContent = logData ? 'No notifications yet.' : 'Loading…'; ul.appendChild(none); return; }
    entries.forEach(function (e) {
      if (!Array.isArray(e) || e.length < 3) return;
      var li = document.createElement('li');
      li.className = e[2] ? 'sep' : isRefusal(e[1]) ? 'fail' : 'ok'; // not 'note': that class is the boxed hint panel
      var time = document.createElement('span'); time.className = 'time'; time.textContent = e[0];
      li.appendChild(time); li.appendChild(document.createTextNode(e[2] ? '— ' + e[1] + ' —' : e[1]));
      ul.appendChild(li);
    });
  }
  // ---- 0.7.125 Stage L (decision 12, MENU-STYLE-GUIDE.md 9.5): the colours follow the preset picked in Quest Search and
  // Notification Overlay (QSNO, same author, GPL like this mod). Copied from QSNO view/boxes.js (1.5.0: PRESETS, the colour
  // maths and derive(), unchanged); the DLL reads iTheme from QSNO's QuestSearchOverlay_Settings.ini and sends it in the
  // options JSON (qsoFound, qsoTheme). Unknown id, no line or no QSNO: Thalmor (id 0), QSNO's own default. ----
  var QSO = (function () {
  var GROUPS = ['Classic', 'Factions', 'Ruins and realms', 'Peoples', 'Holds', 'Other worlds', 'Accessibility'];
  var PRESETS = [
    { id: 0, g: 0, name: 'Thalmor', bg: '#0c0a08', acc: '#c9a961', ink: '#e8e0cc', muted: '#a39a86', warn: '#d08a6a' },
    { id: 6, g: 0, name: 'Vanilla', bg: '#060606', acc: '#d9d9d9', ink: '#f4f4f4', muted: '#9c9c9c' },

    { id: 1, g: 1, name: 'Stormcloak', bg: '#101a2c', acc: '#d9a877' },
    { id: 2, g: 1, name: 'Empire', bg: '#2a0d0f', acc: '#f1ebe3' },
    { id: 7, g: 1, name: 'Dark Brotherhood', bg: '#0a0606', acc: '#ff4d55' },
    { id: 8, g: 1, name: 'Thieves Guild', bg: '#1b140e', acc: '#93ab7c' },
    { id: 9, g: 1, name: 'College of Winterhold', bg: '#0f1229', acc: '#bdb6e2' },
    { id: 10, g: 1, name: 'Companions', bg: '#1d1e20', acc: '#d3a27a' },
    { id: 11, g: 1, name: 'Dawnguard', bg: '#20170f', acc: '#c3c7cd' },
    { id: 12, g: 1, name: 'Volkihar', bg: '#0d070c', acc: '#ff4a78' },
    { id: 13, g: 1, name: 'Greybeards', bg: '#26272a', acc: '#ecebe6' },
    { id: 14, g: 1, name: 'Blades', bg: '#1e1e20', acc: '#e3956d' },

    { id: 15, g: 2, name: 'Dwemer', bg: '#423412', acc: '#8fd8c8' },
    { id: 16, g: 2, name: 'Daedric', bg: '#0a0605', acc: '#ec6431' },
    { id: 17, g: 2, name: 'Nordic ruins', bg: '#1b2026', acc: '#a2d4ea' },

    { id: 18, g: 3, name: 'Dragonborn', bg: '#1b1815', acc: '#f28c30' },
    { id: 19, g: 3, name: 'Dunmer', bg: '#1c1a1a', acc: '#ff7b69' },
    { id: 20, g: 3, name: 'Argonian', bg: '#0f1b13', acc: '#52c2b1' },
    { id: 21, g: 3, name: 'Khajiit', bg: '#2a2217', acc: '#f2aa35', ink: '#f1e4c8' },
    { id: 22, g: 3, name: 'Falmer', bg: '#161a1e', acc: '#abd1e8' },

    { id: 23, g: 4, name: 'Whiterun', bg: '#1d1e16', acc: '#d6b44a', ink: '#e7e5d2' },
    { id: 24, g: 4, name: 'Windhelm', bg: '#132a36', acc: '#efe5d2' },
    { id: 25, g: 4, name: 'Solitude', bg: '#3a0b14', acc: '#c4bcb9', line: '#c22f3d', k: { line: 0.85, faint: 0.45, mid: 0.85, strong: 0.95 } },
    { id: 26, g: 4, name: 'Markarth', bg: '#121a0c', acc: '#cfa93d' },

    { id: 3, g: 5, name: 'Wasteland terminal', bg: '#030a04', acc: '#45ff7d', ink: '#b4f5c4' },
    { id: 4, g: 5, name: 'Mojave', bg: '#0a0703', acc: '#ff9d2e', ink: '#ffdcae' },
    { id: 5, g: 5, name: 'Frontier colony', bg: '#182029', acc: '#bcb07e' },

    { id: 27, g: 6, name: 'High contrast', bg: '#000000', acc: '#ffd60a', ink: '#ffffff', muted: '#d8d8d8', warn: '#ff9f7a',
      k: { alpha: 1, soft: 0.24, line: 0.7, faint: 0.4, mid: 0.8, strong: 0.85, field: 0.1, fieldHi: 0.16, hover: 0.12 } },
    { id: 28, g: 6, name: 'Colour-blind safe', bg: '#0d1117', acc: '#56b4e9', ink: '#f2f2f2', warn: '#e69f00' }
  ];
  var BY_ID = {};
  PRESETS.forEach(function (p) { BY_ID[p.id] = p; });

  // ---- colour maths ----
  function rgb(h) { var n = parseInt(h.slice(1), 16); return [n >> 16 & 255, n >> 8 & 255, n & 255]; }
  function pad2(v) { var t = Math.round(Math.max(0, Math.min(255, v))).toString(16); return t.length < 2 ? '0' + t : t; }
  function hex(c) { return '#' + c.map(pad2).join(''); }
  function mix(a, b, t) { var x = rgb(a), y = rgb(b); return hex([0, 1, 2].map(function (i) { return x[i] + (y[i] - x[i]) * t; })); }
  function over(top, alpha, under) { return mix(under, top, alpha); }  // top at alpha over under
  function rgba(h, a) { var c = rgb(h); return 'rgba(' + c[0] + ', ' + c[1] + ', ' + c[2] + ', ' + a + ')'; }
  function lum(h) {
    var c = rgb(h).map(function (v) { v /= 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); });
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
  }
  function contrast(a, b) { var x = lum(a), y = lum(b); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); }
  function hue(h) {
    var c = rgb(h).map(function (v) { return v / 255; });
    var mx = Math.max.apply(0, c), mn = Math.min.apply(0, c), d = mx - mn;
    if (!d) return -1;
    var hh = mx === c[0] ? ((c[1] - c[2]) / d) % 6 : mx === c[1] ? (c[2] - c[0]) / d + 2 : (c[0] - c[1]) / d + 4;
    return (hh * 60 + 360) % 360;
  }
  function sat(h) { var c = rgb(h); var mx = Math.max.apply(0, c), mn = Math.min.apply(0, c); return mx ? (mx - mn) / mx : 0; }
  function hueGap(a, b) { var d = Math.abs(hue(a) - hue(b)); return Math.min(d, 360 - d); }

  var K = { alpha: 0.94, soft: 0.14, line: 0.35, faint: 0.15, mid: 0.5, strong: 0.55, field: 0.05, fieldHi: 0.07, hover: 0.05 };
  var WARNS = ['#d08a6a', '#e8c35e', '#8fb8ff'];  // terracotta, straw, sky: the first far enough in hue from the accent

  // The lower contrast of fg over the panel with pure black and with pure white behind it (the worst backdrops).
  function worst(fg, fgAlpha, panelBg, alpha, softOver) {
    var lo = 99;
    ['#000000', '#ffffff'].forEach(function (behind) {
      var p = over(panelBg, alpha, behind);
      if (softOver) p = over(softOver.c, softOver.a, p);
      var f = fgAlpha < 1 ? over(fg, fgAlpha, p) : fg;
      lo = Math.min(lo, contrast(f, p));
    });
    return lo;
  }

  // A preset -> every token. Guards lift a colour toward white in small steps until it passes the readability checks
  // (none fires on the shipped presets; they are there in case a preset is ever added carelessly).
  function derive(p) {
    var k = {};
    Object.keys(K).forEach(function (n) { k[n] = p.k && p.k[n] !== undefined ? p.k[n] : K[n]; });
    var acc = p.acc, a = k.alpha, bg = p.bg, n = 0, fixes = [];
    while (worst(acc, 1, bg, a, { c: acc, a: k.soft }) < 4.5 && n++ < 40) acc = mix(acc, '#ffffff', 0.04);
    if (acc !== p.acc) fixes.push('accent');
    var ink = p.ink || mix('#f0f0f0', acc, 0.15);
    n = 0;
    while (worst(ink, 1, bg, a, { c: acc, a: k.soft }) < 7 && n++ < 40) ink = mix(ink, '#ffffff', 0.1);
    if (p.ink && ink !== p.ink) fixes.push('ink');
    var mt = 0.33, muted = p.muted || mix(ink, bg, mt);
    n = 0;
    while (worst(muted, 1, bg, a, { c: acc, a: k.soft }) < 4.5 && n++ < 30) muted = p.muted ? mix(muted, '#ffffff', 0.05) : mix(ink, bg, (mt -= 0.02));
    if (p.muted && muted !== p.muted) fixes.push('muted');
    var warn = p.warn;
    if (!warn) {
      warn = WARNS[2];
      for (var i = 0; i < WARNS.length; i++) {
        if (sat(acc) < 0.25 || hueGap(WARNS[i], acc) >= 22) { warn = WARNS[i]; break; }
      }
    }
    n = 0;
    while (worst(warn, 1, bg, a) < 4.5 && n++ < 30) warn = mix(warn, '#ffffff', 0.05);
    var lc = p.line || acc;  // borders and frames
    var t = {
      '--ink': ink, '--muted': muted, '--gold': acc, '--warn': warn,
      '--panel': rgba(bg, a), '--panel-solid': rgba(bg, Math.max(a, 0.98)),
      '--gold-soft': rgba(acc, k.soft), '--line': rgba(lc, k.line), '--line-faint': rgba(lc, k.faint),
      '--line-mid': rgba(lc, k.mid), '--line-strong': rgba(lc, k.strong),
      '--glow-lo': rgba(acc, 0.25), '--glow-hi': rgba(acc, 0.75), '--glow-tab': rgba(acc, 0.45), '--glow-tab-in': rgba(acc, 0.18),
      '--on-gold': p.id === 0 ? '#12100c' : mix(bg, '#000000', 0.25),
      '--field': rgba('#ffffff', k.field), '--field-hi': rgba('#ffffff', k.fieldHi), '--hover': rgba('#ffffff', k.hover)
    };
    var r = {
      ink: worst(ink, 1, bg, a), inkSel: worst(ink, 1, bg, a, { c: acc, a: k.soft }),
      muted: worst(muted, 1, bg, a), mutedSel: worst(muted, 1, bg, a, { c: acc, a: k.soft }),
      hint: worst(muted, 0.75, bg, a), acc: worst(acc, 1, bg, a), accSel: worst(acc, 1, bg, a, { c: acc, a: k.soft }),
      warn: worst(warn, 1, bg, a), onGold: contrast(t['--on-gold'], acc)
    };
    return { tokens: t, report: r, fixes: fixes, p: p };
  }

    return {GROUPS: GROUPS, PRESETS: PRESETS, BY_ID: BY_ID, derive: derive};
  })();
  var QSO_PRESETS = QSO.PRESETS, qsoCurrent = -1;
  // Apply preset id (an unknown id = Thalmor) to the page's colour tokens; the same id again does nothing.
  function qsoApply(id) {
    var p = QSO.BY_ID[Number(id)] || QSO.BY_ID[0];
    if (p.id === qsoCurrent) return p.id;
    qsoCurrent = p.id;
    var d = QSO.derive(p), root = document.documentElement;
    Object.keys(d.tokens).forEach(function (name) { root.style.setProperty(name, d.tokens[name]); });
    return p.id;
  }
  // ---- 0.7.125 Stage L: our own tooltip box (A16). PrismaUI draws no title tooltips, so every tip is a data-tip
  // attribute shown by one box after a short hover; it hides on a click, a key or the wheel.
  // 0.7.128 (open item 78): a greyed button lets the mouse through (menu.css button:disabled), so the watcher looks for
  // a greyed button under the mouse by its rectangle; the target is found again on every move (FCW's pattern), so a
  // tip also shows after the page redraws under a still mouse. ----
  var tipBox = null, tipTimer = 0, tipFor = null;
  function setTip(el, text) { if (!el) return; if (text) el.setAttribute('data-tip', text); else el.removeAttribute('data-tip'); }
  function hideTip() { window.clearTimeout(tipTimer); tipFor = null; if (tipBox) tipBox.hidden = true; }
  function tipTarget(el) {
    for (; el && el !== document; el = el.parentNode) if (el.getAttribute && el.getAttribute('data-tip')) return el;
    return null;
  }
  function greyedUnder(el, x, y) {
    if (!el || !el.querySelectorAll || typeof x !== 'number') return null;
    var hit = null;
    Array.prototype.some.call(el.querySelectorAll('button:disabled[data-tip]'), function (b) {
      var r = b.getBoundingClientRect();
      if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom && r.width > 0) { hit = b; return true; }
      return false;
    });
    return hit;
  }
  function considerTip(event) {
    if (mousePopOpen() && !insideMousePop(event.target)) { hideTip(); return; } // AT-MOUSE: no tip over the popup
    var el = greyedUnder(event.target, event.clientX, event.clientY) || tipTarget(event.target);
    if (el === tipFor) return;
    hideTip();
    if (!el) return;
    tipFor = el;
    tipTimer = window.setTimeout(function () {
      if (!document.body.contains(el) || !el.getAttribute('data-tip')) return;
      if (!tipBox) { tipBox = document.createElement('div'); tipBox.id = 'tip'; tipBox.setAttribute('role', 'tooltip'); document.body.appendChild(tipBox); }
      tipBox.textContent = el.getAttribute('data-tip'); tipBox.style.left = '0px'; tipBox.hidden = false; // 0.7.126 (row 11): measured at the left edge, at full width
      var r = el.getBoundingClientRect(), w = tipBox.offsetWidth, h = tipBox.offsetHeight;
      var x = Math.min(Math.max(4, r.left), window.innerWidth - w - 4), y = r.bottom + 6;
      if (y + h > window.innerHeight - 4) y = Math.max(4, r.top - h - 6);
      tipBox.style.left = x + 'px'; tipBox.style.top = y + 'px';
    }, 350);
  }
  document.addEventListener('mouseover', considerTip);
  document.addEventListener('mousemove', considerTip);
  ['mousedown', 'keydown', 'wheel'].forEach(function (type) { document.addEventListener(type, hideTip, true); });
  document.addEventListener('mouseout', function (event) { if (!event.relatedTarget) hideTip(); }); // QSNO: the mouse left the view

  // ---- 0.7.125 (A11, A12): "More below: scroll down" and the wider scroll bar on every list that scrolls. Based on QSNO's
  // paintMoreBelow (view/overlay.js 1.5.0): one bar per scroller with more below its bottom edge, placed over that edge
  // (fixed, so the page layout does not move). The same pass measures each table's header for its scroll bar. ----
  var MORE_SCROLLERS = '.content, .table-wrap, .spell-list, .results-list, .dialog', moreBars = [], morePending = 0;
  function clippedAway(el, r) {
    for (var p = el.parentNode; p && p !== document.body && p.nodeType === 1; p = p.parentNode) {
      if (!/(auto|scroll|hidden)/.test(window.getComputedStyle(p).overflowY)) continue;
      var pr = p.getBoundingClientRect();
      if (r.bottom > pr.bottom + 2 || r.bottom < pr.top + 24) return true;
    }
    return false;
  }
  function paintMoreBelow() {
    window.clearTimeout(morePending); morePending = 0;
    var used = 0, modal = null;
    Array.prototype.forEach.call(document.querySelectorAll('.modal'), function (m) { if (!m.hidden) modal = m; });
    Array.prototype.forEach.call(document.querySelectorAll(MORE_SCROLLERS), function (el) {
      var r = el.getBoundingClientRect();
      if (!r.width || !r.height) { el.classList.remove('scrolls'); return; }
      if (el.classList.contains('table-wrap')) {
        var head = el.querySelector('thead');
        el.style.setProperty('--npcb-head', (head ? head.offsetHeight : 0) + 'px');
      }
      var scrolls = el.scrollHeight > el.clientHeight + 4;
      el.classList.toggle('scrolls', scrolls);
      if (!scrolls || el.scrollHeight - el.clientHeight - el.scrollTop <= 4) return;
      if (modal ? !modal.contains(el) : false) return;
      if (r.height < 48 || clippedAway(el, r)) return;
      var bar = moreBars[used];
      if (!bar) { bar = moreBars[used] = document.createElement('div'); bar.textContent = '\u25BE More below: scroll down \u25BE'; bar.setAttribute('aria-hidden', 'true'); document.body.appendChild(bar); }
      used++;
      bar.className = 'more-below' + (modal ? ' in-modal' : '');
      bar.hidden = false; bar.scroller = el;
      bar.style.left = (r.left + el.clientLeft) + 'px'; bar.style.width = el.clientWidth + 'px';
      var keep = el.parentNode.classList.contains('at-mouse') ? el.querySelector('.toolbar').offsetHeight : 0; // AT-MOUSE: above its buttons
      bar.style.top = (r.top + el.clientTop + el.clientHeight - bar.offsetHeight - keep) + 'px';
    });
    for (var i = used; i < moreBars.length; i++) { moreBars[i].hidden = true; moreBars[i].scroller = null; }
  }
  function paintMoreBelowSoon() { if (!morePending) morePending = window.setTimeout(paintMoreBelow, 0); }
  document.addEventListener('scroll', paintMoreBelowSoon, true);
  window.addEventListener('resize', paintMoreBelowSoon);
  document.addEventListener('click', paintMoreBelowSoon);

  // ---- 0.7.125 (A19): long lists draw in parts of 150 rows as they scroll (no cap). A redraw with the same filters
  // draws at least as many rows as before, so the scroll position survives. ----
  var PART_ROWS = 150, partShown = {};
  function drawInParts(ul, id, key, items, drawOne) {
    var before = partShown[id], shown = 0;
    var upTo = function (n) {
      n = Math.min(items.length, n);
      for (; shown < n; shown++) ul.appendChild(drawOne(items[shown]));
      partShown[id] = {key: key, shown: shown};
      ul.setAttribute('data-shown', String(shown));
    };
    upTo(Math.max(PART_ROWS, before && before.key === key ? before.shown : 0));
    ul.onscroll = function () { if (shown < items.length && ul.scrollTop + ul.clientHeight >= ul.scrollHeight - 300) upTo(shown + PART_ROWS); };
    return shown;
  }

  // ---- 0.7.125 (decision 13): page settings in Settings.json. Text size, class and spell filters and the hidden spell /
  // perk plugins go to the DLL with setoption and come back in the options JSON ("page"). They are applied once per menu
  // opening (the first options answer); after that the page is in charge, so an answer to an older change cannot undo a
  // newer one. One-time import: a value the browser's storage still holds (0.7.62-0.7.124) and Settings.json lacks is
  // sent once, then pageImported=1. Written with npcbCommand directly (send() refuses while an action is pending). ----
  var pageSession = '', showCk = false;
  function pageFields(text) {
    var o = {};
    String(text || '').split(',').forEach(function (kv) { var i = kv.indexOf(':'); if (i > 0) o[kv.slice(0, i)] = kv.slice(i + 1); });
    return o;
  }
  function pageSend(text) { if (snapshot && typeof window.npcbCommand === 'function') window.npcbCommand(envelope('setoption', -1, text)); }
  function readStored(key) { try { return window.localStorage.getItem(key); } catch (_) { return null; } }
  function storedMap(key) { try { var m = JSON.parse(readStored(key) || '{}'); return m && typeof m === 'object' ? m : {}; } catch (_) { return {}; } }
  // 0.7.126 (review rows 2, 12): the same check as Settings.h ValidPluginKey: at most 200 UTF-8 bytes, no control
  // characters, no " \\ |, lower case. A key the DLL would refuse is never sent.
  function utf8Bytes(k) { try { return unescape(encodeURIComponent(k)).length; } catch (_) { return Infinity; } }
  function validPluginKey(k) { return typeof k === 'string' && k.length > 0 && utf8Bytes(k) <= 200 && !/["\\|\x00-\x1f\x7f]/.test(k) && k === k.toLowerCase(); }
  function listMap(list) { var m = {}; (Array.isArray(list) ? list : []).forEach(function (k) { if (validPluginKey(k)) m[k] = true; }); return m; }
  function applyPage(o) {
    var page = o && o.page;
    if (!page || typeof page !== 'object' || !snapshot) return;
    showCk = !!page.showCk;
    var session = snapshot.generation + ':' + snapshot.session;
    if (pageSession === session) return;
    pageSession = session;
    var size = Number(page.textSize) || 0, cf = String(page.classFilter || ''), sf = String(page.spellFilter || '');
    var sp = listMap(page.spellPlugins), pp = listMap(page.perkPlugins), out = [];
    if (!page.imported) {
      var oldSize = Number(readStored('npcbTextSize'));
      if (!size && oldSize >= 70 && oldSize <= 200) { size = Math.round(oldSize / 10) * 10; out.push('textSize=' + size); }
      var oldClass = storedMap('npcbClassFilter');
      if (!cf && Object.keys(oldClass).length) {
        cf = encodeClassFilter({skills: oldClass.skills && typeof oldClass.skills === 'object' ? oldClass.skills : {}, people: !!oldClass.people, open: !!oldClass.open});
        out.push('classFilter=' + cf);
      }
      var oldSpell = storedMap('npcbSpellFilters');
      if (!sf && Object.keys(oldSpell).length) {
        var f = defaultSpellFilter();
        Object.keys(f).forEach(function (k) { if (oldSpell[k] !== undefined && oldSpell[k] !== null && typeof oldSpell[k] === typeof f[k]) f[k] = oldSpell[k]; });
        sf = encodeSpellFilter(f); out.push('spellFilter=' + sf);
      }
      [['npcbSpellsHidden', sp, 'Spell'], ['npcbPerksHidden', pp, 'Perk']].forEach(function (x) {
        if (Object.keys(x[1]).length) return;
        var old = storedMap(x[0]);
        // 0.7.62-0.7.124 kept the "(no plugin)" row as '' (row 2): it comes over as NO_PLUGIN.
        Object.keys(old).slice(0, 500).forEach(function (k) { var key = k === '' ? NO_PLUGIN : k; if (old[k] && validPluginKey(key) && !x[1][key]) { x[1][key] = true; out.push('hide' + x[2] + 'Plugin=' + key); } });
      });
      out.push('pageImported=1');
    }
    textSize = size >= TEXT_MIN && size <= TEXT_MAX ? size : 100; applyTextSize();
    var q = classFilter.q; decodeClassFilter(cf, classFilter); classFilter.q = q;
    spellFilter = decodeSpellFilter(sf);
    spellsHidden = sp; perksHidden = pp;
    out.forEach(pageSend);
    spellListKey = '';
    if (screen === 'class' && classSlot >= 0) { buildClassFilters(); renderClassPage(); }
    if (!byId('spells').hidden && spellView === 'teach') { buildNpcSpellFilters(); renderSpells(); }
    if (groupMode && groupTab === 'spells') renderGroupEdit();
    if (screen === 'npc' && npcTab === 'perks') renderPerks();
  }

  // ---- 0.7.56 Settings page (was Options; user design 2026-11-14, Stage L tabs): global settings (Settings.json), the
  // bug report, where the logs are. Display / Keys / Lists / Help. ----
  var crashDismissed = '', optionsData = null, hotkeyCapturing = false, settingsTab = 'display';
  // [button id, Settings.json key, what On does, what Off does] (A7: the tip under each button follows its value)
  var OPT_TOGGLES = [
    ['opt-all-classes', 'allClasses', 'On: the Change class window and Group edit also list every other class in your load order, with the NPCs that use each.', 'Off: only Actor Builder\u2019s own classes are listed. An NPC keeps the class it has.'],
    ['opt-all-styles', 'allStyles', 'On: every other combat style in your load order is listed too. Some are made for creatures: a person may fight oddly with them.', 'Off: only Actor Builder\u2019s own combat styles are listed. An NPC keeps the style it has.'],
    ['opt-all-voices', 'allVoices', 'On: adult voices used by people in your load order are listed too, unique voices included (Delphine, Ulfric Stormcloak\u2026). Recorded game lines may be silent with them.', 'Off: only the standard voices are listed. An NPC keeps the voice it has.'],
    ['opt-requiem', 'requiemPerks', 'On: Actors get the perks and abilities Requiem gives an NPC of their class and race (Requiem Auto NPC Patcher\u2019s rules); they follow every class or race change. Not the health, magicka and stamina per-level abilities: an Actor\u2019s class already makes those grow with level.', 'Off: Actor Builder gives no Requiem perks.'],
    ['opt-show-ck', 'showCk', 'On: the combat style window adds the raw Creation Kit numbers and flags.', 'Off: the combat style window shows plain words only.'],
    ['opt-detailed', 'detailedLog', 'On: extra detail goes into NPCBMenu.log (menu timing, the Actors’ head parts once per game load, dialogue conditions).', 'Off: the normal log. Leave it off unless you are asked for more detail.']
  ];
  function optValue(o, key) { return key === 'requiemPerks' ? o.requiemPerks !== false : key === 'showCk' ? !!(o.page && o.page.showCk) : !!o[key]; }
  // 0.7.126 (review 0.7.125 row 1): asked with npcbCommand directly (send() refuses while an action is pending, which left the
  // page on Loading…); the last answer stays on show until the new one arrives.
  function openSettings(tab) {
    if (!snapshot) return;
    showScreen('settings'); showSettingsTab(tab || settingsTab); renderOptions();
    if (typeof window.npcbCommand === 'function') window.npcbCommand(envelope('options', -1, ''));
  }
  function showSettingsTab(tab) {
    settingsTab = tab;
    ['display', 'keys', 'lists', 'help'].forEach(function (t) { byId('stab-' + t).className = t === tab ? 'active' : ''; byId('spanel-' + t).hidden = t !== tab; });
    byId('settings-page').parentNode.scrollTop = 0;
    paintMoreBelowSoon();
  }
  function renderOptions() {
    var o = optionsData || {};
    OPT_TOGGLES.forEach(function (x) {
      var on = optValue(o, x[1]), b = byId(x[0]);
      b.textContent = optionsData ? (on ? 'On' : 'Off') : '\u2026';
      b.className = 'toggle' + (optionsData && on ? ' on' : '');
      b.setAttribute('aria-pressed', on ? 'true' : 'false');
      b.disabled = !optionsData;
      byId(x[0] + '-tip').textContent = optionsData ? (on ? x[2] : x[3]) : 'Loading\u2026';
    });
    [['allClasses', 'classes'], ['allStyles', 'styles'], ['allVoices', 'voices']].forEach(function (x) { if (optionsData) extras.on[x[1]] = !!o[x[0]]; });
    // 0.7.63 hotkey: while capturing, the box asks for the key and the page ignores keys (the DLL reads it).
    hotkeyCapturing = !!o.capturing;
    byId('opt-hotkey').textContent = hotkeyCapturing ? 'Press a key\u2026 (Esc cancels)' : o.hotkey ? 'Current hotkey: ' + o.hotkey : 'No hotkey assigned';
    byId('opt-hotkey').className = 'hotkey-box' + (hotkeyCapturing ? ' waiting' : o.hotkey ? '' : ' none');
    byId('opt-hotkey-set').disabled = !optionsData || hotkeyCapturing;
    byId('opt-hotkey-clear').disabled = !optionsData || hotkeyCapturing || !o.hotkey;
    byId('opt-requiem-status').textContent = o.requiemStatus || '';
    // 0.7.78 previous / next NPC keys.
    [['prev', 0, 'Previous Actor: ', 'Q'], ['next', 1, 'Next Actor: ', 'E']].forEach(function (x) {
      var waiting = navCapturing === x[0];
      byId('opt-' + x[0]).textContent = waiting ? 'Press a letter, a number, Page Up or Page Down… (Esc cancels)' : x[2] + navKeyLabel(navKeys[x[1]]);
      byId('opt-' + x[0]).className = 'hotkey-box' + (waiting ? ' waiting' : '');
      byId('opt-' + x[0] + '-set').disabled = !optionsData || !!navCapturing || hotkeyCapturing;
      byId('opt-' + x[0] + '-reset').disabled = !optionsData || !!navCapturing || hotkeyCapturing || navKeys[x[1]] === x[3];
    });
    byId('opt-report').disabled = !optionsData || !!o.busy;
    byId('opt-uninstall').disabled = !optionsData; // 0.7.120
    [['opt-settings-path', 'settings'], ['opt-log', 'log'], ['opt-prevlog', 'previousLog'], ['opt-papyrus', 'papyrus'], ['opt-crashes', 'crashes'], ['opt-reports', 'reports']].forEach(function (p) {
      byId(p[0]).textContent = o[p[1]] || (optionsData ? '(unknown)' : 'Loading…');
    });
    // 0.7.125 (decision 12): which colours, and where to change them.
    // 0.7.126 (review row 5): QSNO's own order: the player's choice on QSNO's Settings page (QuestSearchOverlay_Settings.ini
    // in My Games), else [Look] iTheme in QSNO's QuestSearchOverlay.ini, else QSNO's default (Thalmor).
    var themeId = Number(o.qsoTheme), preset = QSO.BY_ID[themeId], where = o.qsoSource === 'player' ? ' (your choice on QSNO\u2019s Settings page)' :
      o.qsoSource === 'ini' ? ' (from QSNO\u2019s QuestSearchOverlay.ini, [Look] iTheme; no choice saved on its Settings page)' : '';
    byId('opt-colours').textContent = !optionsData ? 'Loading\u2026' : !o.qsoFound ?
      'Thalmor, the default colours. With Quest Search and Notification Overlay installed, this menu follows the colour preset picked there.' :
      !(themeId >= 0) ? 'Thalmor, Quest Search and Notification Overlay\u2019s default colours (no preset picked there yet). Pick one there (J, the gear, Look \u203a Colours); this menu follows the next time it opens.' :
      'Following Quest Search and Notification Overlay\u2019s colour preset: ' + (preset ? preset.name : 'Thalmor (the preset saved there is unknown here)') + where + '. Change it there (J, the gear, Look \u203a Colours); this menu follows the next time it opens.';
    if (o.message) byId('opt-feedback').textContent = o.message;
  }
  window.npcbOptions = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next !== 'object') return;
    optionsData = next;
    qsoApply(next.qsoFound ? next.qsoTheme : 0);
    setNavKeys(next.navKeys);
    setHiddenSpells(next.hiddenSpells);
    applyPage(next);
    renderOptions();
    if (screen === 'style') renderStylePage();
  };
  window.npcbNotifications = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.entries)) return;
    logData = next; renderLog();
  };
  window.npcbStyleInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next.slot !== 'number' || !Array.isArray(next.styles)) return;
    styleData = next; renderStylePage();
  };
  window.npcbClassInfo = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next.slot !== 'number' || !Array.isArray(next.classes)) return;
    classData = next; renderClassPage();
  };
  window.npcbSpellCatalog = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!Array.isArray(next)) return;
    spellCatalog = next.filter(function (s) { return s && typeof s.id === 'string' && /^[0-9A-F]{8}$/.test(s.id) && typeof s.name === 'string'; });
    indexSpells(); spellListKey = ''; renderSpells();
  };
  // 1.1.0-test27: {spells: [...], powers: [...]}, once per opening (DLL Spells::NpcCatalogJson).
  window.npcbNpcCatalog = function (data) {
    var next, hex = /^[0-9A-F]{8}$/;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || !Array.isArray(next.spells) || !Array.isArray(next.powers)) return;
    var valid = function (s) { return s && typeof s.id === 'string' && hex.test(s.id) && typeof s.name === 'string' && Array.isArray(s.all) && (!s.left || (hex.test(s.left) && hex.test(s.right || ''))); };
    npcCatalog = {npc: next.spells.filter(valid), power: next.powers.filter(valid)};
    indexSpells(); spellListKey = ''; renderSpells();
    if (groupMode && groupTab === 'spells') renderGroupEdit();
  };
  // 0.7.82 (user 2026-11-23): every window keeps its scroll position when it is redrawn (picking a row, a tick box,
  // an answer from the game). Only lists and tables that had scrolled are touched; opening a window still starts it at the top.
  // 0.7.94 (user 2026-11-25: Group Edit → Spells jumped to the top after every tick): a window that rebuilds its list
  // (Group Edit's tabs do) gets a NEW element, so the scroll position is handed to the list that took the old one's
  // place: same class, same position inside the nearest parent with an id that survived the redraw.
  var SCROLLERS = '.content, .table-wrap, .spell-list, .hs-list, .results-list, .dialog';
  function scrollAnchor(el) {
    for (var p = el.parentNode; p && p !== document; p = p.parentNode) if (p.id) return p;
    return document.body;
  }
  function keepScroll(render) {
    return function () {
      var saved = [];
      Array.prototype.forEach.call(document.querySelectorAll(SCROLLERS), function (el) {
        if (!el.scrollTop) return;
        var anchor = scrollAnchor(el), cls = (el.className || '').split(' ')[0], index = -1;
        if (cls) index = Array.prototype.indexOf.call(anchor.querySelectorAll('.' + cls), el);
        saved.push({el: el, top: el.scrollTop, anchor: anchor, cls: cls, index: index});
      });
      try { return render.apply(this, arguments); } finally {
        paintMoreBelowSoon();
        saved.forEach(function (s) {
          var el = s.el;
          if (!document.body.contains(el)) {
            el = s.cls && s.index >= 0 && document.body.contains(s.anchor) ? s.anchor.querySelectorAll('.' + s.cls)[s.index] : null;
            if (!el || saved.some(function (o) { return o.el === el; })) return;
          }
          if (el.scrollTop !== s.top) el.scrollTop = s.top;
        });
      }
    };
  }
  // AT-MOUSE: the check for an open box runs last, after the scroll position and the focused row are back.
  var keepList = function (render) { return withPopCheck(keepRowFocus(keepScroll(render))); };
  renderRacePage = keepList(renderRacePage); renderClassPage = keepList(renderClassPage); renderVoicePage = keepList(renderVoicePage);
  renderStylePage = keepList(renderStylePage); renderFollowerPage = keepList(renderFollowerPage); renderGroup = keepScroll(renderGroup); renderGroupEdit = keepList(renderGroupEdit);
  renderHiddenSpells = keepScroll(renderHiddenSpells); renderPerks = keepScroll(renderPerks); renderPresetPage = keepList(renderPresetPage);
  renderCopyPage = keepScroll(renderCopyPage); renderSpells = keepList(renderSpells); renderDetails = withPopCheck(keepScroll(renderDetails));
  function openSpellList(kind) {
    if (spellList !== kind) { spellList = kind; spellPicked = ''; spellTickAnchor = ''; byId('spell-catalog').scrollTop = 0; }
    spellView = 'teach'; buildNpcSpellFilters(); spellListKey = ''; renderSpells(); paintNpcTabs(); byId('spell-search').focus();
  }
  SPELL_LISTS.forEach(function (x) { byId(x.id).onclick = function () { openSpellList(x.key); }; });
  byId('spells-back').onclick = function () { spellView = 'known'; renderSpells(); paintNpcTabs(); };
  byId('spells-unlearn').onclick = askUnlearnAll;
  byId('spells-effects').onclick = function () { spellView = 'effects'; renderSpells(); paintNpcTabs(); };
  byId('effects-clear').onclick = function () { clearEffect('all'); };
  byId('spell-hide-one').onclick = function () { hideTicked(); };
  // 0.7.131 (item 88, user 0827): the right button never opens a context menu (it steps cycle buttons back).
  document.addEventListener('contextmenu', function (event) { if (event && event.preventDefault) event.preventDefault(); });
  spellUntick().onclick = function () { spellsToHide().concat(tickedSpells(snapshot.slots[spellSlot])).forEach(function (id) { delete spellTicks[id]; }); spellListKey = ''; renderSpells(); };
  // Enter on Teach spells, not on a row or button: see teachKey (not while typing in a box or a window is open).
  document.addEventListener('keydown', function (event) {
    if (event.key !== 'Enter' || event.repeat || event.defaultPrevented || mousePop || byId('spells').hidden || spellView !== 'teach' || screen !== 'npc' || !snapshot || spellSlot < 0 || anyDialogOpen() || proposal || behaviourEdit) return;
    var t = event.target, tag = t && t.tagName ? t.tagName.toLowerCase() : '';
    if (tag === 'textarea' || tag === 'select' || (tag === 'input' && t.type !== 'checkbox')) return;
    if (tag === 'button') return; // buttons keep their own Enter; a spell's name opens its box
    event.preventDefault();
    teachKey();
  });
  byId('spell-hidden-list').onclick = function () { openHiddenSpells('npc'); };
  byId('hs-close').onclick = closeHiddenSpells;
  byId('hs-unhide').onclick = function () { if (hiddenPicked) unhideSpell(hiddenPicked); };
  byId('hs-all').onclick = function () { hiddenConfirmAll = true; renderHiddenSpells(); byId('hs-yes').focus(); };
  // 0.7.87 (user 2026-11-23): nothing is left to do in the window after "Unhide all", so it closes.
  byId('hs-yes').onclick = function () {
    var n = hiddenSpellCount(), text = n + ' hidden spell' + (n === 1 ? ' is' : 's are') + ' back in the spell lists.';
    unhideSpell('*'); closeHiddenSpells();
    if (hiddenFrom === 'group') addResult(text); else byId('spells-feedback').textContent = text;
  };
  byId('hs-no').onclick = function () { hiddenConfirmAll = false; renderHiddenSpells(); };
  byId('tab-stats').onclick = function () { if (groupMode) showGroupTab('stats'); else showTab('stats'); };
  byId('tab-follower').onclick = function () { if (groupMode) showGroupTab('follower'); else showTab('follower'); };
  byId('tab-combat').onclick = function () { if (groupMode) showGroupTab('combat'); else showTab('combat'); };
  byId('tab-spells').onclick = function () { if (groupMode) showGroupTab('spells'); else if (npcTab !== 'spells') openSpells(selected); };
  byId('tab-biology').onclick = function () { if (groupMode) showGroupTab('biology'); else showTab('biology'); };
  byId('tab-behaviour').onclick = function () { if (groupMode) showGroupTab('behaviour'); else showTab('behaviour'); };
  byId('tab-perks').onclick = function () { showTab('perks'); };
  // 0.7.128: the Follower orders and the Spells / Perks buttons live in the left column; the info lines top right.
  byId('dock-follower').appendChild(byId('follower-commands')); byId('dock-follower').appendChild(byId('follower-commands-note'));
  ['spells-feedback', 'spells-progress', 'spells-magicka'].forEach(function (id) { byId('info-spells').appendChild(byId(id)); });
  byId('npc-info').appendChild(byId('perks-detail'));
  // 0.7.129 (item 83, Q-R2-2): on Teach spells the spell's info pane sits top right (fixed size, scrolls inside, like the
  // other pickers' info panes), with Hide spell and Hidden spells... along its bottom edge; the list below gets the width.
  (function () {
    var pane = document.createElement('div'); pane.id = 'spell-pane'; pane.className = 'class-detail spell-pane'; pane.hidden = true;
    var tools = document.querySelector('.spell-side-tools:not(#effects-tools)');
    pane.appendChild(byId('spell-preview')); pane.appendChild(tools); byId('npc-info').appendChild(pane);
    pane.appendChild(byId('effects-tools')); // 1.1.0-test30 (item 152): Clear all sits under the effect's info
    tools.parentNode === pane && document.querySelector('#spells-teach-view .spell-side') && (document.querySelector('#spells-teach-view .spell-side').hidden = true);
  })();
  byId('perks-refresh').onclick = function () { send('perksinfo', selected); };
  byId('perks-hide').onclick = function () { openHideDialog('perks'); };

  // ---- 0.7.66 Text size (user 2026-11-16): the root size every rem in menu.css follows, in 10% steps. 0.7.125 (A4,
  // decision 13): 70%-200%, kept in Settings.json (setoption textSize=...). ----
  var textSize = 100, TEXT_MIN = 70, TEXT_MAX = 200;
  function applyTextSize() {
    document.documentElement.style.fontSize = (16 * textSize / 100) + 'px';
    var box = byId('opt-text-size'); if (box) box.textContent = textSize + '%';
    if (byId('opt-text-down')) byId('opt-text-down').disabled = textSize <= TEXT_MIN;
    if (byId('opt-text-up')) byId('opt-text-up').disabled = textSize >= TEXT_MAX;
    if (byId('opt-text-reset')) byId('opt-text-reset').disabled = textSize === 100;
    measureLayout();
    paintMoreBelowSoon();
  }
  function setTextSize(next) {
    textSize = Math.max(TEXT_MIN, Math.min(TEXT_MAX, Math.round(next / 10) * 10));
    pageSend('textSize=' + textSize);
    applyTextSize();
  }
  byId('opt-text-down').onclick = function () { setTextSize(textSize - 10); };
  byId('opt-text-up').onclick = function () { setTextSize(textSize + 10); };
  byId('opt-text-reset').onclick = function () { setTextSize(100); };
  applyTextSize();
  byId('ph-close').onclick = closeHideDialog;
  byId('ph-all').onclick = function () { var map = hideMap(); Object.keys(map).forEach(function (k) { delete map[k]; }); hideSend('*', false); renderHideDialog(); hideChanged(); };
  byId('ph-none').onclick = function () { var map = hideMap(); hidePlugins().forEach(function (p) { if (!map[p.key]) { map[p.key] = true; hideSend(p.key, true); } }); renderHideDialog(); hideChanged(); };
  Array.prototype.forEach.call(document.querySelectorAll('.perk-filters button[data-filter]'), function (b) {
    b.onclick = function () { perksFilter = b.getAttribute('data-filter'); renderPerks(); };
  });
  Array.prototype.forEach.call(byId('perks-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var col = b.getAttribute('data-sort'); perksSort = {col: col, dir: perksSort.col === col ? -perksSort.dir : 1}; renderPerks(); };
  });
  byId('bd-close').onclick = closeBehaviourEdit;
  byId('ps-save').onclick = savePreset;
  byId('ps-cancel').onclick = function (event) { closeSaveDialog(!clickPoint(event)); };
  byId('ps-name').oninput = checkPresetName;
  byId('ps-name').onkeydown = function (event) { if (event && event.key === 'Enter' && !event.repeat) savePreset(); }; // not a held Enter: it may be the one that opened the box
  // 0.7.78 (user 2026-11-22): Enter in the Rename box saves and closes it, like the Save button.
  byId('name').onkeydown = function (event) {
    if (!event || !(event.key === 'Enter' || event.keyCode === 13) || !proposal || proposal.verb !== 'rename') return;
    if (event.preventDefault) event.preventDefault();
    if (!event.repeat) byId('apply').onclick();
  };
  byId('preset-back').onclick = function () { if (!pending) { showScreen('npc'); renderDetails(); showTab(npcTab); } };
  byId('rp-save').onclick = renamePreset;
  byId('rp-cancel').onclick = function (event) { closeRenameDialog(!clickPoint(event)); };
  byId('rp-name').onkeydown = function (event) { if (event && event.key === 'Enter' && !event.repeat) renamePreset(); };
  byId('nav-copy').onclick = openCopyPage;
  byId('copy-capture').onclick = captureNpc;
  byId('copy-refresh').onclick = function () { if (!pending && copyRef) { copyInfo = null; renderCopyPage(); send('copyinfo', -1, copyRef); } };
  byId('npc-back').onclick = function () { if (groupMode) { leaveGroupEdit(); return; } if (!pending) { if (behaviourEdit && !behaviourEdit.group) closeBehaviourEdit(); if (PAGE_TAB[screen] && embedded(screen)) leavePage(screen); selected = -1; showScreen('roster'); renderDetails(); } };
  byId('npc-prev').onclick = function () { stepNpc(-1); };
  byId('npc-next').onclick = function () { stepNpc(1); };
  // 0.7.78 previous / next NPC keys: the menu reads them itself (keys inside the menu); Options saves them in Settings.json.
  function chooseNavKey(which, key) {
    var other = navKeys[which === 'prev' ? 1 : 0], hot = optionsData && Array.isArray(optionsData.hotkeyNavKeys) ? optionsData.hotkeyNavKeys : [];
    navCapturing = ''; navEndedAt = Date.now();
    if (!key) { renderOptions(); byId('opt-feedback').textContent = 'That key cannot be used. Pick a letter, a number, Page Up or Page Down.'; return; }
    if (key === other) { renderOptions(); byId('opt-feedback').textContent = navKeyLabel(key) + ' is already the key for the ' + (which === 'prev' ? 'next' : 'previous') + ' actor. Nothing changed.'; return; }
    // 0.7.126 (review row 4): the open hotkey also closes the menu, so it cannot be an Actor key too (the DLL checks it as well).
    if (hot.indexOf(key) !== -1) { renderOptions(); byId('opt-feedback').textContent = navKeyLabel(key) + ' is the hotkey that opens and closes Actor Builder, so it cannot also be the ' + (which === 'prev' ? 'Previous' : 'Next') + ' Actor key. Nothing changed.'; return; }
    send('setoption', -1, which + 'Key=' + key);
    renderOptions();
  }
  ['prev', 'next'].forEach(function (which) {
    byId('opt-' + which + '-set').onclick = function () { navCapturing = which; byId('opt-' + which + '-set').blur(); renderOptions(); };
    byId('opt-' + which + '-reset').onclick = function () { chooseNavKey(which, which === 'prev' ? 'Q' : 'E'); };
  });
  document.addEventListener('keydown', function (event) {
    if (!navCapturing) return;
    event.preventDefault(); event.stopPropagation();
    var code = event.keyCode || event.which || 0;
    if (event.key === 'Escape' || event.key === 'Esc' || code === 27) { navCapturing = ''; navCancelledAt = navEndedAt = Date.now(); renderOptions(); return; }
    if (event.key === 'Shift' || event.key === 'Control' || event.key === 'Alt' || code === 16 || code === 17 || code === 18) return;
    chooseNavKey(navCapturing, event.ctrlKey || event.altKey || event.metaKey ? '' : navKeyName(event));
  }, true);
  document.addEventListener('keydown', function (event) {
    if (!navKeyAllowed(event)) return;
    var key = navKeyName(event);
    if (!key || (key !== navKeys[0] && key !== navKeys[1])) return;
    event.preventDefault();
    stepNpc(key === navKeys[0] ? -1 : 1);
  });
  window.npcbSpellCosts = function (data) {
    var next;
    try { next = JSON.parse(data); } catch (_) { return; }
    if (!next || typeof next.slot !== 'number' || !next.costs || typeof next.costs !== 'object') return;
    next.at = Date.now(); spellCosts = next; spellListKey = ''; renderSpells();
  };
  byId('class-back').onclick = function () { if (!pending) closeClassPage(); };
  byId('race-back').onclick = function () { if (!pending) closeRacePage(); };
  Array.prototype.forEach.call(byId('preset-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var col = b.getAttribute('data-sort'); presetSort = {col: col, dir: presetSort.col === col ? -presetSort.dir : (col === 'saved' || col === 'spells' ? -1 : 1)}; renderPresetPage(); };
  });
  Array.prototype.forEach.call(byId('race-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var col = b.getAttribute('data-sort'); raceSort = {col: col, dir: raceSort.col === col ? -raceSort.dir : (col === 'name' ? 1 : -1)}; renderRacePage(); };
  });
  byId('style-back').onclick = function () { if (!pending) closeStylePage(); };
  byId('follower-back').onclick = function () { if (!pending && !runner) closeFollowerPage(); }; // 0.7.89
  byId('voice-back').onclick = function () { if (!pending) closeVoicePage(); };
  byId('voice-search').oninput = function () { voiceQuery = byId('voice-search').value; renderVoicePage(); };
  Array.prototype.forEach.call(byId('voice-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var c = b.getAttribute('data-sort'); voiceSort = voiceSort.col === c ? {col: c, dir: -voiceSort.dir} : {col: c, dir: c === 'lines' ? -1 : 1}; renderVoicePage(); };
  });
  Array.prototype.forEach.call(byId('style-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var col = b.getAttribute('data-sort'); styleSort = {col: col, dir: styleSort.col === col ? -styleSort.dir : (col === 'name' || col === 'pair' ? 1 : -1)}; renderStylePage(); };
  });
  Array.prototype.forEach.call(byId('class-table').querySelectorAll('th button'), function (b) {
    b.onclick = function () { var col = b.getAttribute('data-sort'); classSort = {col: col, dir: classSort.col === col ? -classSort.dir : (col === 'name' || col === 'pair' ? 1 : -1)}; renderClassPage(); };
  });
  // 0.7.128 (open item 76): the Roster's Group edit button switches the Roster into tick mode and back. The ticks stay,
  // even after the menu closes (Q9, user 2026-12-05: "it's really awesome for testing stuff or making a few edits in a row").
  byId('nav-group').onclick = function () { if (!pending) { showScreen('group'); renderGroup(); } };
  byId('group-mode-off').onclick = function () { if (!runner) showScreen('roster'); };
  byId('group-all').onclick = function () { if (!runner) { groupSel = groupSel.map(function () { return true; }); renderGroup(); } };
  byId('group-none').onclick = function () { if (!runner) { groupSel = groupSel.map(function () { return false; }); groupAnchor = -1; renderGroup(); } };
  byId('group-edit').onclick = openGroupEdit;
  byId('group-clear').onclick = function () { groupResults = []; renderResults(); };
  byId('nav-roster').onclick = function () { if (!pending) { selected = -1; showScreen('roster'); renderDetails(); } };
  byId('nav-log').onclick = function () { showScreen('log'); renderLog(); requestLog(); };
  byId('nav-settings').onclick = function () { openSettings(); };
  ['display', 'keys', 'lists', 'help'].forEach(function (t) { byId('stab-' + t).onclick = function () { showSettingsTab(t); }; });
  byId('crash-options').onclick = function () { crashDismissed = snapshot ? snapshot.crashNotice : ''; byId('crash-banner').hidden = true; openSettings('help'); };
  byId('crash-dismiss').onclick = function () { crashDismissed = snapshot ? snapshot.crashNotice : ''; byId('crash-banner').hidden = true; };
  byId('opt-hotkey-set').onclick = function () {
    if (!send('hotkeycapture', -1)) return;
    hotkeyCapturing = true; byId('opt-hotkey-set').blur();
    byId('opt-hotkey').textContent = 'Press a key\u2026 (Esc cancels)'; byId('opt-hotkey').className = 'hotkey-box waiting';
    byId('opt-hotkey-set').disabled = true; byId('opt-hotkey-clear').disabled = true;
  };
  byId('opt-hotkey-clear').onclick = function () { send('hotkeyclear', -1); };
  // The key pressed for the hotkey must not also click a button or type into the page.
  document.addEventListener('keydown', function (event) { if (hotkeyCapturing) { event.preventDefault(); event.stopPropagation(); } }, true);
  // 0.7.125 (A7): On/Off buttons; each click sends the opposite of what Settings.json says now.
  OPT_TOGGLES.forEach(function (x) {
    byId(x[0]).onclick = function () { if (optionsData) send('setoption', -1, x[1] + '=' + (optValue(optionsData, x[1]) ? '0' : '1')); };
  });
  // 0.7.120 (user 2026-12-04 "Build the button", docs/PLAN-UNINSTALL-SAFETY.md): runs after the menu closes.
  byId('opt-uninstall').onclick = function () {
    groupConfirm('PREPARE TO UNINSTALL?', 'Actor Builder checks that no Actor is your spouse or follower, then sends every Actor who is out in the world backstage. Then: save in a NEW slot, quit, and remove Actor Builder.',
      '', function () { send('uninstall', -1); }, 'Prepare & close menu');
  };
  byId('opt-report').onclick = function () { byId('opt-report').disabled = true; byId('opt-feedback').textContent = 'Writing the bug report…'; send('bugreport', -1); };
  byId('opt-open-reports').onclick = function () { send('openfolder', -1, 'reports'); };
  byId('opt-open-logs').onclick = function () { send('openfolder', -1, 'logs'); };
  byId('opt-github').onclick = function () { send('openfolder', -1, 'github'); }; // 0.7.121
  byId('close').onclick = function () { cancel(); send('close', -1); };
  byId('cancel').onclick = function (event) {
    var opener = mousePop && !clickPoint(event) ? mousePop.opener : null; // AT-MOUSE: pressed with a key, the focus goes back
    cancel(); focusOpener(opener);
  };
  byId('apply').onclick = function () {
    if (!proposal) return;
    if (proposal.group) { var run = proposal.run; cancel(); run(); return; }
    if (proposal.verb === 'reset') {
      var resetSlot = proposal.slot, who = snapshot && snapshot.slots[resetSlot] ? snapshot.slots[resetSlot].name : 'this NPC';
      groupConfirm('ARE YOU SURE?', 'Last check: this resets ' + who + ' to Actor Builder\u2019s defaults.', 'There is no undo.',
        function () { send('reset', resetSlot, ''); }, 'Yes, reset ' + who);
      return;
    }
    // 0.7.125 (decision 14): Revive asks twice, like Reset (Resurrect empties the inventory).
    if (proposal.verb === 'revive') {
      var reviveSlot = proposal.slot, named = snapshot && snapshot.slots[reviveSlot] ? snapshot.slots[reviveSlot].name : 'this NPC';
      groupConfirm('ARE YOU SURE?', 'Last check: this revives ' + named + ' and deletes everything in its inventory.', 'There is no undo.',
        function () { send('revive', reviveSlot, ''); }, 'Yes, revive ' + named);
      return;
    }
    var raceKey = proposal.race || 'Nord';
    var text = proposal.verb === 'race' ? raceKey + (byId('keep').checked && !byId('keep').disabled ? '+keep' : '') + raceFaceFlag(raceKey) : proposal.verb === 'rename' ? byId('name').value : '';
    if (proposal.verb === 'rename' && !validName(text)) {
      byId('validation').textContent = 'Enter a non-blank name of at most 64 UTF-8 bytes, without control characters.'; refitTyped(); return;
    }
    var confirmed = proposal; cancel(); send(confirmed.verb, confirmed.slot, text);
  };
  var lastEscape = 0;
  window.npcbEscape = function () {
    var now = Date.now();
    if (now - lastEscape < 200) return;
    lastEscape = now;
    if (hotkeyCapturing) return;
    if (!byId('working').hidden) { closeWhileWorking(); return; } // 0.7.128 (open item 72): Esc leaves while it waits
    // The DLL also reports Esc: the Esc that cancelled waiting for a key must not also leave the page.
    if (navCapturing || now - navCancelledAt < 600) { navCapturing = ''; navCancelledAt = navEndedAt = now; renderOptions(); return; }
    hideTip();
    if (mousePopOpen()) { var opener = mousePop.opener; cancel(); focusOpener(opener); return; } // AT-MOUSE: the popup closes first, its button or row gets the focus
    // 0.7.125 (A10): Esc in a search box that has text clears it first.
    var active = document.activeElement;
    if (active && active.tagName && active.tagName.toLowerCase() === 'input' && /-search$/.test(active.id || '') && active.value && !anyDialogOpen()) {
      active.value = ''; if (typeof active.oninput === 'function') active.oninput(); return;
    }
    // 0.7.125 (A8): one level per Esc. An open pop-up closes first; a window opened from the actor page goes back to it;
    // Teach spells goes back to Known spells; the actor page and the other top tabs go to the Roster; the Roster closes.
    if (behaviourEdit) closeBehaviourEdit(); else if (!byId('hidden-spells-dialog').hidden) { if (hiddenConfirmAll) { hiddenConfirmAll = false; renderHiddenSpells(); } else closeHiddenSpells(); } else if (!byId('perks-hide-dialog').hidden) closeHideDialog(); else if (!byId('preset-dialog').hidden) closeSaveDialog(true); else if (!byId('rename-preset-dialog').hidden) closeRenameDialog(true); else if (proposal) cancel();
    else if (groupMode) leaveGroupEdit(); // 0.7.131: Group edit (a tab or one of its pickers) goes back to the selection
    else if (screen === 'npc' && spellView !== 'known' && !byId('spells').hidden) byId('spells-back').onclick();
    else if (screen === 'presets') byId('preset-back').onclick(); else if (screen === 'class') byId('class-back').onclick(); else if (screen === 'race') byId('race-back').onclick(); else if (screen === 'style') byId('style-back').onclick(); else if (screen === 'voice') byId('voice-back').onclick(); else if (screen === 'follower') { if (embedded('follower')) byId('npc-back').onclick(); else byId('follower-back').onclick(); } else if (screen === 'npc') byId('npc-back').onclick();
    else if (screen !== 'roster') { if (!runner) showScreen('roster'); }
    else send('close', -1);
  };
  // 0.7.125 Stage L (gap list A9, style guide 3.6): the DLL calls this when the open hotkey is pressed with the menu open.
  // It closes the menu, except while a text box has focus (the key is typing) or a key is being picked in Settings.
  // 0.7.126: not within 600 ms after a Previous / Next key was picked (review row 3: that key may be the hotkey, and the
  // DLL's call comes after the page took it), and not while an action is pending (row 7: close is refused then, so an
  // open question box is left alone too).
  window.npcbHotkey = function () {
    if (hotkeyCapturing || navCapturing || Date.now() - navEndedAt < 600 || !snapshot) return;
    // 0.7.128 (open item 72; review nit 7): while waiting, the key closes the menu (the close request skips the wait).
    if (workingBusy()) { closeWhileWorking(); return; }
    var active = document.activeElement, tag = active && active.tagName ? active.tagName.toLowerCase() : '';
    if (tag === 'textarea' || (tag === 'input' && !/^(checkbox|radio|button)$/i.test(active.type || ''))) return;
    hideTip(); cancel(); send('close', -1);
  };
  document.addEventListener('keydown', function (event) {
    if (event.key === 'Escape' || event.key === 'Esc' || event.keyCode === 27 || event.which === 27 || event.keyIdentifier === 'U+001B') {
      event.preventDefault(); event.stopPropagation();
      window.npcbEscape();
    }
  });
  // Poll cached state and acknowledge asynchronous Hide/Unfocus even after a
  // confirmed command. Hidden views never receive new gameplay requests here.
  window.setInterval(function () {
    if (snapshot && typeof window.npcbCommand === 'function') window.npcbCommand(envelope('poll', -1, ''));
    // 0.7.128 (open item 80): the opening's options ask is repeated until an answer arrives (it can be lost while the
    // menu waits for keyboard focus); it carries the text size and the other page settings.
    if (snapshot && !optionsData && typeof window.npcbCommand === 'function') window.npcbCommand(envelope('options', -1, ''));
  }, 500);
  // ---- 0.7.128 (open item 78): a tip on every control. Static ones here; buttons drawn later get theirs where they are
  // made, and a greyed one says why. tipsCovered() is the browser check that none is left without. ----
  var STATIC_TIPS = {
    'close': 'Close Actor Builder (Esc, or the menu key).',
    'nav-roster': 'The 20 Actors: click one to open their page.', 'nav-log': 'Every Actor Builder message since the game started.',
    'nav-settings': 'Text size, keys, lists, bug report and help.',
    'tab-stats': 'Name, place, presets, stats and the current settings.', 'tab-follower': 'Orders, Recruitable / Marriageable and the relationship with you.',
    'tab-combat': 'Class, combat style and survival.', 'tab-spells': 'Known spells; teach or remove spells.', 'tab-biology': 'Race (and the vampire face) and voice.',
    'tab-behaviour': 'Aggression, confidence, morality and assistance.', 'tab-perks': 'Perks, abilities, powers and active effects the game gives this Actor now.',
    'stab-display': 'Text size.', 'stab-keys': 'The menu key and the Previous / Next Actor keys.', 'stab-lists': 'Which classes, styles and voices the lists show; Requiem perks.',
    'stab-help': 'Bug report, logs and uninstall help.',
    'crash-options': 'Open Settings (bug report).', 'crash-dismiss': 'Hide this notice.',
    'nav-group': 'Tick several Actors and change them together.', 'group-mode-off': 'Leave Group edit (the ticks stay).',
    'group-all': 'Tick all 20 Actors.', 'group-none': 'Untick every Actor.', 'group-clear': 'Empty the Results list.',
    'npc-back': 'Back to the Roster (Esc).',
    'spell-hide-one': 'Hide this spell from every spell list (nothing changes on any Actor).', 'spell-hidden-list': 'The spells you hid; unhide them here.',
    'spell-untick': 'Untick every ticked spell.',
    'perks-f-all': 'Show everything.', 'perks-f-perk': 'Show only perks.', 'perks-f-spell': 'Show only abilities and powers.',
    'perks-f-effect': 'Show only the effects running now.', 'perks-f-rule': 'Show only what Requiem\u2019s rules give.',
    'perks-hide': 'Pick plugins whose perks and effects are left out of this list.', 'perks-refresh': 'Read the perks and effects from the game again.',
    'class-back': 'Back (Esc).', 'race-back': 'Back (Esc).',
    'style-back': 'Back (Esc).', 'voice-back': 'Back (Esc).',
    'follower-back': 'Back (Esc).',
    'follower-recruit': 'Ask this Actor to follow you.', 'follower-wait': 'Tell this follower to wait here.', 'follower-follow': 'Tell this follower to follow you again.',
    'follower-dismiss': 'Part ways with this follower.', 'fp-follower': 'Whether this Actor can be recruited as a follower.', 'fp-marriage': 'Whether this Actor can be married.',
    'copy-capture': 'Save the NPC you looked at as a preset.', 'copy-refresh': 'Read the NPC again.',
    'opt-text-down': 'Smaller text (down to 70%).', 'opt-text-up': 'Larger text (up to 200%).', 'opt-text-reset': 'Back to 100%.',
    'opt-hotkey-set': 'Press a new key to open Actor Builder.', 'opt-hotkey-clear': 'No key (open it from the SKSE Menu Framework).',
    'opt-prev-set': 'Press a new key for Previous Actor.', 'opt-prev-reset': 'Previous Actor on Q again.', 'opt-next-set': 'Press a new key for Next Actor.',
    'opt-next-reset': 'Next Actor on E again.', 'opt-all-classes': 'Also list every other class in your load order.', 'opt-all-styles': 'Also list every other combat style.',
    'opt-all-voices': 'Also list every other voice.', 'opt-requiem': 'Give Actors the perks Requiem\u2019s rules list for their class and race.',
    'opt-show-ck': 'Show the raw Creation Kit values in the combat style box.', 'opt-report': 'Collect the logs into one zip for a bug report.',
    'opt-github': 'Open the GitHub issue page.', 'opt-open-reports': 'Open the folder with your bug reports.', 'opt-open-logs': 'Open the folder with the logs.',
    'opt-uninstall': 'Steps to remove Actor Builder from a save.', 'opt-detailed': 'Write more detail into NPCBMenu.log.',
    'preset-back': 'Back to the Actor (Esc).',
    'apply': 'Do it.', 'cancel': 'Change nothing.', 'ps-save': 'Save the preset when the menu closes.', 'ps-cancel': 'Save nothing.',
    'hs-unhide': 'Put the picked spell back in the lists.', 'hs-all': 'Put every hidden spell back.', 'hs-close': 'Close.', 'hs-yes': 'Unhide them all.', 'hs-no': 'Keep them hidden.',
    'ph-all': 'Show every plugin.', 'ph-none': 'Hide every plugin.', 'ph-close': 'Close.', 'rp-save': 'Rename it.', 'rp-cancel': 'Change nothing.',
    'bd-close': 'Close without changing anything.'
  };
  Object.keys(STATIC_TIPS).forEach(function (id) { var el = byId(id); if (el && !el.getAttribute('data-tip')) setTip(el, STATIC_TIPS[id]); });
  Array.prototype.forEach.call(document.querySelectorAll('th button[data-sort]'), function (b) { setTip(b, 'Sort by ' + b.textContent.trim() + ' (click again to reverse).'); });
  // The browser check (tests): visible buttons and tabs without a tip.
  function tipsCovered() {
    return Array.prototype.filter.call(document.querySelectorAll('button'), function (b) {
      return b.offsetWidth > 0 && !b.getAttribute('data-tip') && !tipTarget(b);
    }).map(function (b) { return b.id || b.textContent; });
  }

  // ---- 0.7.128 (open item 72, user 2026-12-05): a large centred "Working…" box while an action is pending. It shows after
  // 0.3 s of waiting (a quick action does not flash it), or at once when a click or key is ignored because of the wait,
  // and goes away the moment the menu takes input again. Esc and the menu key still close the menu while it shows. ----
  var workingSince = 0, workingForced = false, workingText = '';
  var WORKING_TEXT = {'class': 'Changing the class', combatstyle: 'Changing the combat style', voice: 'Changing the voice', teachspell: 'Teaching spells',
    removespell: 'Removing spells', cleareffect: 'Ending active effects', personality: 'Changing the personality', survival: 'Saving survival', social: 'Saving follower settings',
    follower: 'Passing the order on', childfight: 'Saving Child can fight', resetclothes: 'Resetting the clothes', rename: 'Saving the new name', vampireface: 'Saving the vampire face', savepreset: 'Saving the preset',
    deletepreset: 'Deleting the preset', renamepreset: 'Renaming the preset', capturenpc: 'Capturing the NPC'};
  function workingBusy() { return !!snapshot && (pending || !!runner); }
  function paintWorking() {
    var busy = workingBusy(), box = byId('working');
    if (!busy) { workingSince = 0; workingForced = false; if (!box.hidden) { box.hidden = true; } return; }
    if (!workingSince) workingSince = Date.now();
    if (!workingForced && Date.now() - workingSince < 300) return;
    var what = runner && runner.progress && byId(runner.progress) ? byId(runner.progress).textContent : '';
    byId('working-what').textContent = what || workingText || 'Waiting for the game to finish the last change.';
    if (box.hidden) { hideTip(); box.hidden = false; }
  }
  function workingFor(verb, slot) {
    var who = snapshot && slot >= 0 && snapshot.slots[slot] ? snapshot.slots[slot].name || builderName(slot) : '';
    workingText = WORKING_TEXT[verb] ? WORKING_TEXT[verb] + (who ? ' for ' + who : '') + '\u2026' : '';
  }
  window.setInterval(paintWorking, 100);
  ['mousedown', 'keydown'].forEach(function (type) {
    document.addEventListener(type, function (event) {
      if (!workingBusy() || !byId('working').hidden) return;
      if (type === 'keydown' && (event.key === 'Escape' || event.key === 'Esc' || event.keyCode === 27)) return;
      workingForced = true; paintWorking();
    }, true);
  });
  // The box catches every click, so nothing underneath reacts later by surprise.
  byId('working').addEventListener('mousedown', function (event) { event.preventDefault(); event.stopPropagation(); });
  byId('working').addEventListener('click', function (event) { event.preventDefault(); event.stopPropagation(); });
  // Close while waiting: the close request goes out even though the page is waiting (REVIEW-0.7.125-STAGE-L nit 7).
  function closeWhileWorking() {
    if (!snapshot || typeof window.npcbCommand !== 'function') return false;
    hideTip(); cancel(); window.npcbCommand(envelope('close', -1, '')); return true;
  }

  // ---- 0.7.128 (Q11 and the large-text rule): when the top part (title, two tab rows, Actor bar) would take more than a
  // third of the screen, the title row and the eyebrow line fold away ('slim'); when tables would show fewer than 6 rows
  // ('big'), they lose their own scroll bar and the page scrolls as one. Measured, not tied to one text size. ----
  function measureLayout() {
    var root = document.documentElement, rem = parseFloat(getComputedStyle(root).fontSize) || 16, h = window.innerHeight || 1080;
    root.classList.remove('slim');
    var head = document.querySelector('header'), tabs = document.querySelector('.top-tabs'), sub = byId('sub-npc');
    var top = (head ? head.offsetHeight : 0) + (tabs ? tabs.offsetHeight : 0) + (sub && !sub.hidden ? sub.offsetHeight : 0) + 6 * rem;
    if (top > h / 3) root.classList.add('slim');
    // six table rows (about 2.2 rem each) plus their heading must fit under the top part
    root.classList.toggle('big', h - top < 6 * 2.2 * rem + 12 * rem);
  }
  window.addEventListener('resize', measureLayout);
  window.npcbValidation = {talkWarning: talkWarning, givenBy: givenBy, stepIndex: stepIndex, navKeyName: navKeyName, validNavKey: validNavKey, navKeyAllowed: navKeyAllowed, validName: validName, presetId: presetId, voices: VOICES, voiceLabel: voiceLabel, suggestedVoice: suggestedVoice, sameRace: sameRace, raceFullName: raceFullName, raceLabel: raceLabel, combatStyles: COMBAT_STYLES, combatStyleLabel: combatStyleLabel, classes: CLASSES, classLabel: classLabel, classSummary: classSummary, parseSocial: parseSocial, parseBehaviourChoice: parseBehaviourChoice, behaviourSources: behaviourSources, socialText: socialText, parsePendingSocial: parsePendingSocial, stays: STAYS_OPEN, classInfo: CLASS_INFO, bestSkills: bestSkills, splitShares: splitShares, stylePrefers: stylePrefers, styleDistance: styleDistance, styleAggression: styleAggression, styleDefence: styleDefence, stylePower: stylePower, styleMovement: styleMovement, meter: meter, styleFields: STYLE_FIELDS, isRefusal: isRefusal, selectedSlots: selectedSlots, groupConfirm: groupConfirm, skillNote: skillNote, costText: costText, spellKey: spellKey,
    // 0.7.125 Stage L
    encodeSpellFilter: encodeSpellFilter, decodeSpellFilter: decodeSpellFilter, encodeClassFilter: encodeClassFilter, decodeClassFilter: decodeClassFilter,
    qsoTheme: qsoApply, qsoPresets: QSO_PRESETS, defaultSpellFilter: defaultSpellFilter, spellSorts: SPELL_SORTS, spellSchools: SPELL_SCHOOLS, spellLevels: SPELL_LEVELS,
    spellTypes: SPELL_TYPES, spellDelivery: SPELL_DELIVERY, skills: SKILLS, validPluginKey: validPluginKey, pluginKey: pluginKey, noPlugin: NO_PLUGIN, paintMoreBelow: paintMoreBelow, moreBars: function () { return moreBars; },
    textSize: function () { return textSize; }, spellFilter: function () { return spellFilter; }, classFilter: function () { return classFilter; },
    spellsHidden: function () { return spellsHidden; }, npcTab: function () { return npcTab; }, canFollowerTab: function () { var r = snapshot.slots[selected], f = parseSocial(r.social); return !!(r.canSocial && f && !f.married && !pending); }, tipsCovered: tipsCovered, measureLayout: measureLayout,
    quietTab: function (t) { if (behaviourEdit && !behaviourEdit.group) closeBehaviourEdit(); if (PAGE_TAB[screen] && embedded(screen) && PAGE_TAB[screen] !== t) leavePage(screen); npcTab = t; renderDetails(); }, perksHidden: function () { return perksHidden; }, showCk: function () { return showCk; }, screen: function () { return screen; }};
}());