# Wiring the RPG rules into the game

The phase 3-7 rules ([`rpg.md`](rpg.md)) currently live in five standalone
modules that nothing in the game calls yet. Each has host tests:

| Module | Test |
|---|---|
| `core/rpg_balance.h` | covered by the four tests below |
| `core/survival.*` | `test_survival` |
| `core/gear.*` | `test_gear` |
| `core/recipes.*` | `test_recipes` |
| `core/magic.*` | `test_magic` |

Those modules don't touch any existing file, so the web/iOS port branch can
merge first with no conflicts. This document is the checklist for connecting
them after that merge: every existing file that changes, and every new field in
the save.

The top-level Makefile globs `source/core/*.cpp`, so these modules already
compile into the 3DS binary as unused code. They are plain C++17 with no
exceptions or RTTI. A web build that globs `core/` will pick them up the same
way.

Every placeholder in the code is marked `TODO(rpg-merge)`. Running
`git grep "TODO(rpg-merge)"` finds them all.

> The port branch is editing `source/platform`, `source/scenes`, world gen and
> biomes, critters, `balance.h`, `item_db` and `kBuildables` right now. Line
> numbers and exact function names below are from `main` at the time of
> writing (8cfeb87). Check each one against the merged tree before relying on
> it.

## Merge order

Each step leaves `make -C tests` green.

1. IDs: skills and items (§1, §2).
2. Swap ItemBag for Inventory in the RPG modules (§3).
3. Tile and Placed changes, and crop routing (§4).
4. The save format, v14 (§5).
5. Rules that feed existing actions: yields, XP, eating, sleeping (§6).
6. Scene work: meters, combat, crafting menus, magic UI (§7).
7. Art and world gen: shrines, foes, bosses, sprites (§8).

---

## 1. Skills

| File | Change |
|---|---|
| `core/skills.h` | Append `Cooking = 10, Smithing = 11, Alchemy = 12, Combat = 13, Spiritcraft = 14` to `enum class Skill`. Set `kSkillCount = 15`. Values must match `rpg::RpgSkill`. |
| `core/skills.cpp` | Append the five names to `kSkillNames` (copy `rpg::kRpgSkillNames`). The curve is unchanged. |
| `core/rpg_balance.h` | Delete `RpgSkill`, `kRpgSkillFirst`, `kRpgSkillCount`, `kAllSkillCount` and `kRpgSkillNames`. Replace `RpgSkill::X` with `Skill::X` in `recipes.*`. |
| `scenes/world_scene.cpp` | The `kSkillIcon[core::kSkillCount]` table in `awardXp` (around line 100) needs five more icons. Suggestions: Cooking = a dish, Smithing = Copper Bar, Alchemy = Potion, Combat = Wood Sword, Spiritcraft = Sap Flask. |
| `scenes/world_scene_draw.cpp` | The Skills tab loop (around line 2567) iterates `kSkillCount`. Check that 15 rows fit on the bottom screen; it may need paging. |
| `tests/test_skills.cpp` | Any check that assumes 10 skills. |

## 2. Items

| File | Change |
|---|---|
| `core/item_db.h` | Append every entry of `rpg::RpgItemId`, in order, to the end of `ItemIdValue`, after the port's own appends and just before `kItemCount`. Drop the `kRpg` prefix (`kRpgCopperBar` → `kItemCopperBar`), or keep the names with `using` aliases to reduce churn. |
| `core/item_db.cpp` | Append the rows of `rpg::kRpgItemDefs` to `kItemTable` in the same order. Rename `kItemOre`'s display name from `"Ore"` to `"Copper Ore"`. The enum name stays, so saves and tables don't move. |
| `core/rpg_balance.h` | Delete `kRpgItemBase`, `kRpgItemDefs`, `isRpgItem` and `anyItemDef`. `anyItemDef(id)` becomes `&kItemTable[id]`. Keep `glyphSeedFor`, `isGlyphSeed` and `spellOfSeed`, rebased on the new first-glyph id. |
| `core/item_db.h` (optional) | Add `ItemCategory::Weapon`, `Armour` and `Food`. Weapons and armour ride on `Tool` today, and dishes and potions on `Crop`. If you add categories, update `survival.cpp`'s `keptOnKnockout` (it keeps Tool items) to also keep Weapon and Armour. |
| `scenes/world_scene_draw.cpp` | The item-to-sprite switch (`case core::kItemPotion: return atlas_item_potion_idx;`, around line 232) needs a sprite for each new item. See §8. |

Item IDs are saved as `u32` (`writeInventory`), so appending is save-safe.
Never insert an item in the middle of the enum.

## 3. Replace ItemBag with Inventory

`rpg::ItemBag` (in `rpg_balance.h`) exists only because `core::Inventory`
looks up `kItemTable[id].maxStack`, which would read out of range on a
pre-merge RPG id. After §2:

| Old | New |
|---|---|
| `countOf(bag, item)` | `Inventory::countOf(item)` |
| `take(bag, item, n)` | `Inventory::remove(item, n)` (same all-or-nothing contract) |
| `give(bag, item, n)` | `Inventory::add(item, n)`, which returns how many fit and can come up short when the bag is full. `recipes.cpp`'s `craft()` must check for room **before** it spends ingredients |

- **`survival.cpp` `knockOut`:** iterate the 24 inventory slots instead of the
  vector. The satchel becomes `GroundItem`s at the knockout tile, spread to
  free neighbours if one tile can't hold every stack.
- **Tests:** the four RPG test files construct ItemBags directly. Port them to
  `Inventory`.

## 4. Tiles, placeables and crops

| File | Change |
|---|---|
| `core/tile.h` | Append `Placed::Forge`, `Placed::Cauldron`, `Placed::SapTap` and `Placed::Shrine` (decoTier = School, 0-3). Append them; never insert. |
| `core/tile.h` | Add `bool enchanted = false;` to `Tile`. The glyph plot's soil stays enchanted after harvest. Un-tilling (B) clears it. |
| `core/tile.cpp` | `canTill`/`tillTile` are unchanged. `useShovel`'s `Untilled` case also clears `enchanted`. |
| `core/crop.h/.cpp` | **Glyph plots reuse the crop fields:** `hasCrop = true`, `cropSpeciesId = kGlyphSpeciesBase + spell` (use `kGlyphSpeciesBase = 128`, far above the 14 crops), `timestamp` = planted-at, `watered` = fed with Glyph Fertilizer. Every function that indexes `kCropSpeciesTable[tile.cropSpeciesId]` (`cropStageOf`, `canHarvest`, `harvestCrop`, plus any scene draw code) must route ids at or above `kGlyphSpeciesBase` to `rpg::glyphStage` / `glyphMature` (build a `GlyphPlot{spell, timestamp, watered}`). `plantCrop` must refuse glyph ids, and `harvestCrop` must return `kItemNone` for them: glyph harvest goes through `rpg::harvestGlyph`, which also updates `MagicState`. **This is the one silent-crash risk:** without the guard, the first glyph tile indexes past the end of the crop table. |
| `core/actions.h/.cpp` | The A-button resolver gains these kinds, each with a prompt label: `Cook` (Campfire), `Smith` (Forge, and the Workbench's new rows), `Brew` (Cauldron), `CollectSap` (ready Sap Tap), `EnchantSoil` (Sap Flask selected on tilled, un-enchanted soil), `PlantGlyph` (glyph seed on enchanted, empty soil), `HarvestGlyph` (mature glyph), `Fertilize` (Glyph Fertilizer on a growing glyph), `RestoreShrine` / `SummonBoss` (at a shrine), and `Eat` in the overworld (today eating is mine-only, see `tryEat`). Add `test_actions` cases for each. |
| `scenes/world_scene_internal.h` | Add `kBuildables` rows: Forge `rpg::kCostForge` with Building ≥ `kForgeBuildingReq` (8), Cauldron `kCostCauldron` (10), Sap Tap `kCostSapTap` (4). A Sap Tap must be placed orthogonally next to a tree. |

## 5. Save format: v14

`save.cpp` is at `kVersion = 13`, `kMinVersion = 6`. Bump it to **14**. Every
new field is appended inside an existing gate, or as a new `version >= 14`
block, with a default for older saves. Write order must match read order
exactly.

| Where in the stream | New data | Type | Default when loading < v14 |
|---|---|---|---|
| Skill XP loop | 15 slots instead of 10 (the loop already runs to `kSkillCount`) | `u32` × 15 | slots 10-14 = 0. Extend the `skillsInFile` ladder: `version >= 14 ? kSkillCount : version >= 13 ? 10 : ...` |
| Right after `stamina` | `hp` (moves from `WorldScene::hp_` into `GameState`) | `u8` | `maxHpFor(Combat level)` |
| | `SurvivalState` (`survival.h`): `fullness`, `warmth`, `starveT`, `freezeT`, `regenT`, `warmedSec`, `chillWardSec`, `staminaTonicSec`, `ironskinSec`, `swiftSec`, `nightWardSec`, `wetSec` | `f32` × 12 | `SurvivalState{}` (full meters, no buffs) |
| | `returnCharm`, `phoenixPct` | `u8` × 2 | 0, 0 |
| | armour `Loadout` (helm, body, boots) | `u32` × 3 | `kItemNone` |
| | `MagicState` (`magic.h`): `sap` | `f32` | `kSapBase` |
| | `schoolsUnlocked`, `bossesDefeated` | `u8` × 2 | 0 |
| | `harvests[16]` | `u8` × 16 | 0 |
| | `sapBonusUses` | `u8` | 0 |
| | `bossLastKill[5]` | `i64` × 5 | 0 |
| | `heartAwakened` | `u8` | 0 |
| After the hives vector | Sap Taps: `u32` count, then per tap `x i32, y i32, lastCollectedAt i64`. Same shape as `HiveData`; add `struct SapTapData` + `std::vector<SapTapData> sapTaps` to `GameState` with `sapTapAt(x, y)` | vector | empty |
| `writeTile` / `readTile` | `enchanted`: pack it into the existing `tilled` byte (bit 0 tilled, bit 1 enchanted), so chunks don't grow. Read `b & 1` for tilled and `(b >> 1) & 1` for enchanted when `version >= 14`; when < 14, `tilled = b != 0`, enchanted false. Glyph plots need nothing new (see §4) | packed `u8` | false |

Shrine positions are **not** saved: they come from world gen (§8), and
"restored" is the `schoolsUnlocked` bit. The satchel is ordinary
`groundItems`, which are already saved. The equipped weapon is whatever is
selected, as today: weapons live in the tool belt or inventory.

Also:

- `core/game_state.h`: add `int hp`, `rpg::SurvivalState survival`,
  `rpg::Loadout armour`, `rpg::MagicState magic` and `sapTaps`.
  `skillXp[kSkillCount]` grows by itself once §1 is done. `newGame()` leaves
  the defaults.
- `tests/test_save.cpp`: add a v14 round-trip that sets every new field to a
  non-default value. Load a v13 fixture and check the defaults above. Check
  the packed tilled/enchanted byte in both directions.

## 6. Rules that change existing behaviour

| File | Change |
|---|---|
| `core/balance.h` | Keep `kMaxHp` as the base hearts; everything reads `rpg::maxHpFor(Combat)` instead. Move `kXpKillSlime`/`kXpKillBat` award sites from `Skill::Mining` to `Skill::Combat` (`world_scene.cpp` `attackSwing`, around line 2496). Optionally fold the `rpg_balance.h` constants into `balance.h` sections, or keep `rpg_balance.h` as a sibling. Either works; the code includes it by path. |
| `core/gathering.cpp` (shared yield table) | Ore from tier-2 rocks yields `kItemGoldOre` instead of `kItemOre` (tiers 0-1 stay `kItemOre`, now "Copper Ore"). After each forage, mine, chop or dig, the caller rolls `rpg::rollGlyphSeed(activity, climateOf(biome), rng)`. |
| `core/fishing.cpp` / scene catch code | After a catch, `rollGlyphSeed(Activity::Fish, climate, rng)`. |
| `core/mine_gen.cpp` | Gold Ore nodes or drops on floors ≥ 8 (rpg.md §4.1). |
| `core/mine_combat.cpp` | `healValueOf(item)` becomes `rpg::consumableOf(item)->heal`. The raw values are identical by design (`test_survival` pins honey = 3). `kAttackCooldownSec` becomes `rpg::weaponDef(item).cooldownSec`. |
| `core/critters.cpp` (herding collect) | A grown Alpaca's collection also gives 1 `kItemWool` with 50% chance. |
| `scenes/world_scene.cpp` `attackSwing` | Replace the inline `dmg = axe/pickaxe ? 2 : 1` with `rpg::weaponDef(sel.item).damage`, its `reach` (replaces `off * 0.9f`) and its `cooldownSec`, after checking `canWield` with the Combat level. |
| `scenes/world_scene.cpp` `hurtPlayer` | `hp_ -= rpg::damageTaken(raw, totalDefense(armour, survival.ironskinSec > 0))`. In the overworld, `hp <= 0` calls `rpg::knockOut` and teleports home. The mine keeps "woke at the shaft", with no item loss. |
| `scenes/world_scene.cpp` `tryEat` | Uses `rpg::consume`. Eating is allowed at full HP when Fullness is below max. Route `sapRestore` to `restoreSap` and `maxSapBonus` to `drinkPhilosophersSap`. |
| `scenes/world_scene.cpp` Sleep (around line 1487) | Add `rpg::applySleep(state_->survival)` next to `hp_ = kMaxHp`. Full hearts on waking now means `maxHpFor(Combat)`. |
| Sprint / stamina code | Multiply stamina regen by `SurvivalTick::staminaRegenMul` and move speed by `speedMul`. |

## 7. Scene work (after the port)

All of this is in `source/scenes/`. None of it exists yet.

### Every frame (overworld)

- Build an `rpg::Environment`:
  - `climate` = `climateOf(biomeAt(player))`
  - `darkness(now)`
  - `weatherAt(...) == Rain`
  - indoors or mine flags
  - `nearCampfire` / `nearLamp`: scan radius 3 or 2 for `Placed::Campfire` /
    `Lamp`, plus any live Kindle fire
  - `insulation` = `totalInsulation(armour)`
  - sprinting and swimming flags
- Call `tickSurvival` and apply `hpDelta`.
- Call `regenSap`, with the grove flag set within `kShrineGroveRadius` of a
  restored shrine.

### Night foes

- Each `kNightSpawnCheckSec` seconds, compute `nightSpawnChancePct`, then
  `rollNightFoe` and `nightFoeHp`.
- AI can reuse `mine_combat`'s `mineFoeTick` (the walker path) with the
  overworld `blocksMovement`.
- Despawn when `nightFoesFlee(darkness)`.
- A Frostling's touch subtracts `chillOnHit` from Warmth.

### HUD

- Top screen: Fullness, Warmth and Sap bars next to the stamina bar. Each
  bar is hidden while full, like stamina.
- Hearts drawing (`world_scene_draw.cpp` around line 889) loops over
  `maxHpFor(Combat)/2` hearts instead of 3.

### Menus

- **Crafting** reuses the Workbench menu, filtered by `Station`, with entries
  from `recipeTable()`. Show the level lock and missing ingredients
  (`canCraft`). On success, award `outcome.xp` to `recipe.skill`.
- **Equipment:** a new bottom-screen tab, or a row in Inventory, with three
  armour slots. Use `equip()` and give back what it returns.
- **Spells:** a new bottom-screen tab lists known spells (`spellRank > 0`)
  with Sap cost. Pick one to cast with a button. Wire each spell's
  `CastResult::power` to its effect as described in rpg.md §6.4; the effect
  code is scene work. Award `xp` to Spiritcraft.
  - **Chill Ward, Hearth Glow, Phoenix Ash, Kindle:** set the matching
    `SurvivalState` timer or flag, or spawn the Kindle fire.

### Bosses

- `canSummonBoss` at a restored shrine.
- Fight using `bossDef` and `damageToBoss`, or `damageToWarden` for the
  Warden.
- On a kill, `recordBossKill`. Award `BossDef::xp` to Combat, the glyph seed
  every time, and the shard when it returns true.

## 8. World gen and art (port branch territory)

- **Shrines.** One per school, placed by a deterministic function of
  `(seed, biome region)` beside the biome generator (`chunk.cpp`, now the
  port's). Rule: the first region of that biome at least N tiles from spawn
  gets a 3×3 ruin. Bloom shrine N = 60, Frost = Snowlands edge, Ember = 200,
  Hollow = 300. Stamp it as `Placed::Shrine`, decoTier = school.
- **Fall biome.** Set `rpg::Climate::Fall` to the port's fall/graves `Biome`
  value in `rpg_balance.h`. If the Biome numbering differs from
  Meadow 0 … Snow 4, replace `climateOf()` with an explicit switch and widen
  `kAmbientCold`.
- **Sprites** (`tools/prep_assets.py` + `gfx/`):
  - 74 item icons (9 materials and shards, 8 weapons, 12 armour, 16 dishes,
    10 potions, 3 stations, 16 glyph seeds; one shared seed sprite tinted per
    school is fine)
  - glyph plant growth stages, at least one set per school
  - the Forge, Cauldron and Sap Tap placeables
  - 4 shrines in ruined and restored states
  - 4 night foes
  - 5 bosses
  - an enchanted-soil overlay
  - meter icons
- **Sounds:** reuse the existing set where possible (Hit/Kill/Eat/LevelUp).
