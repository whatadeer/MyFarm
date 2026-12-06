# art/rpg - original survival-RPG sprites

Original pixel art in the style of Cup Nooble's Sprout Lands packs, drawn
in code by `tools/gen_rpg_art.py` (re-run it to regenerate everything
here; it does not need the packs). Palettes are sampled from the packs'
own sprites; no pack pixels are copied. Nothing here is wired into the
game build yet: these are source art for the RPG phases.

`contact_sheet.png` shows every sprite at 4x with its file name.

Conventions: inventory icons carry the packs' cream sticker halo; world
objects stand on the `#504086` ground shadow; strips are frames laid out
left to right, 16px wide unless noted.

| File | Size | Use |
|---|---|---|
| `seed_{bloom,frost,ember,hollow}.png` | 16x16 | Glyph seed inventory icon for each Wildcraft school; the 3x3 rune mark shows the school (sprig, star, flame, crescent). |
| `plant_{bloom,frost,ember,hollow}.png` | 64x16 (4 frames) | Glyph plant growth stages 1-4 on enchanted soil. Stage 4 is the school's own bloom: meadow rosette, ice shards, flame bulb, ghost-lantern pod. |
| `enchanted_soil.png` | 32x16 (2 frames) | Enchanted soil tile with a glyph ring; tiles seamlessly; the 2 frames shimmer. |
| `fx_{school}_cast.png` | 48x16 (3 frames) | Spell cast: motes spiral in while the core gathers. |
| `fx_{school}_impact.png` | 48x16 (3 frames) | Spell impact: flash, expanding ring, scattered fragments. |
| `icon_sap.png` | 16x16 | Sap (mana) bar icon: an amber sap drop with a leaf. |
| `station_forge.png` | 16x16 | Smithing station: stone forge with a fire mouth and chimney. |
| `station_stove.png` | 16x16 | Cooking station: cast-iron stove with a copper pot and stovepipe. |
| `station_alchemy.png` | 32x16 | Alchemy station: wooden table with two flasks and a copper alembic. |
| `weapon_sword_{wood,stone,copper,gold,gem}.png` | 16x16 | Weapon icons for the five tiers. |
| `armor_{helmet,chest,shield,boots}.png` | 16x16 | Armour icons: iron helmet, iron chestplate, iron-rimmed wooden shield, leather boots. |
| `warm_{hat,scarf,mittens,coat}.png` | 16x16 | Warm-clothing icons for the cold/survival layer. |
| `potion_{health,sap,frost,spirit}.png` | 16x16 | Potions: health (heart bottle), Sap restore (vial), frostward tonic (flask), spirit draught (square bottle). |
| `shrine_ruined.png` / `shrine_restored.png` | 32x32 | Spiritcraft shrine before and after restoration: broken arch with toppled, unlit glyph stone, then whole arch with the glyph stone glowing. |
| `hud_hunger.png`, `hud_warmth.png` | 16x16 | Survival bar icons: hunger (roast drumstick), warmth (flame). |
| `hud_sap_bar.png` | 32x8 (4 pieces) | Sap bar pieces, 8x8 each: left cap, empty middle, full middle, right cap. Repeat the middle pieces to fill the bar. |
| `status_{cold,burning,wellfed}.png` | 16x16 | Status-effect icons. |
| `skill_{cooking,smithing,alchemy,combat,spiritcraft}.png` | 16x16 | Skill icons: pan with an egg, anvil, bubbling flask, crossed swords, glyph ring. |
| `tool_{pickaxe,axe}_{wood,stone,copper,gold,gem}.png` | 16x16 | Tiered tools that match the sword tiers. |
| `weapon_staff_{bloom,frost,ember,hollow}.png` | 16x16 | Casting staffs, each with the school's orb. |
| `weapon_bow.png`, `weapon_spear.png` | 16x16 | Wooden bow; stone-tipped spear. |
| `food_{stew,skewer,pie}.png` | 16x16 | Cooking results: vegetable stew, roast mushroom skewer, berry pie. |
| `ingr_{frost_petal,ember_ash,hollow_dust,bloom_moss}.png` | 16x16 | Alchemy ingredients, one per school. |
| `item_clone_mirror.png` | 16x16 | Clone Mirror, the top of the Hollow school. |
| `item_tree_heart.png` | 16x16 | The Ancient Tree's heart (endgame). |
| `item_drop_bag.png` | 16x16 | Bag left behind by the knockout rule. |
| `proj_{bloom,frost,ember,hollow}.png` | 32x16 (2 frames) | Spell projectiles flying right; play them between the cast and impact effects. |
| `ghost_wild.png` | 64x16 (4 frames) | Hostile night ghost (phase 3): idle float bob x2, drifting with its tail waving x2. |
| `ghost_calm.png` | 32x16 (2 frames) | Ghost calming: eyes close and it blushes, then it warms halfway to a spirit villager. Play it before switching to a villager sprite. |
| `spirit_villager_{a,b,c}.png` | 64x16 (4 frames) | Spirit villagers (calmed ghosts), told apart by a leaf sprout, a red scarf or a lantern: idle x2, float x2. |
| `spirit_wisp.png` | 64x16 (4 frames) | Small helper wisp: a 4-frame flicker with drifting sparks. |
| `shrine_{bloom,frost,ember,hollow}_ruined.png` | 32x32 | Biome shrine before restoration (broken, toppled, unlit glyph): Bloom mossy standing stone, Frost ice obelisk, Ember brick brazier-hearth, Hollow arched headstone. |
| `shrine_{bloom,frost,ember,hollow}_restored.png` | 32x32 | The same shrine restored, with the school glyph lit (unlocks that biome's school). |
| `shrine_{bloom,frost,ember,hollow}_glow.png` | 96x32 (3 frames) | Awakening animation played when a shrine is restored: glow motes rise, then the glyph flares. |
| `boss_meadow_{idle,move,attack,hurt}.png` | 32x32 frames: idle 2, move 2, attack 3, hurt 1 | Thornback Boar, the Meadow (Bloom) boss: idle bob, walk, attack (windup, charge kicking up soil, recover), hurt flash. |
| `boss_snow_{idle,move,attack,hurt}.png` | as above | Rimehorn Elk, the Snowlands (Frost) boss: idle, walk, attack (windup, ice spikes burst from the ground, recover), hurt flash. |
| `boss_ember_{idle,move,attack,hurt}.png` | as above | Cinder Toad, the Campfire (Ember) boss: idle, hop (crouch, airborne), attack (windup, ember spit, recover), hurt flash. |
| `boss_hollow_{idle,move,attack,hurt}.png` | as above | Lantern Wraith, the Fall/graves (Hollow) boss: floating bob, drift with a changing hem, attack (windup, lantern flare, recover), hurt flash. |
| `contact_sheet.png` | - | Review sheet; not a game asset. |
