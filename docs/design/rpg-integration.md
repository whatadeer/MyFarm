# Wiring the RPG rules into the game

The phase 3-7 rules ([`rpg.md`](rpg.md)) currently live in six standalone
modules that nothing in the game calls yet. Each has host tests:

| Module | Test |
|---|---|
| `core/rpg_balance.h` | covered by the tests below (milestones in `test_survival`) |
| `core/survival.*` | `test_survival` |
| `core/gear.*` | `test_gear` |
| `core/recipes.*` | `test_recipes` |
| `core/magic.*` | `test_magic` |
| `core/spirits.*` | `test_spirits` |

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
3. Tile and Placed changes, crop and glyph routing (§4).
4. The save format, v14 (§5).
5. Rules that change existing behaviour: kill XP, yields, homes, eating, sleeping, knockout (§6).
6. Scene work: meters, safe zones, combat, crafting menus, spirits, magic UI (§7).
7. Art and world gen: shrines, restored-biome look, foes, ghosts, bosses, sprites (§8).

---

## 1. Skills

| File | Change |
|---|---|
| `core/skills.h` | Append `Cooking = 10, Smithing = 11, Alchemy = 12, Combat = 13, Spiritcraft = 14` to `enum class Skill`. Set `kSkillCount = 15`. Values must match `rpg::RpgSkill`. |
| `core/skills.cpp` | Append the five names to `kSkillNames` (copy `rpg::kRpgSkillNames`). The curve is unchanged. |
| `core/rpg_balance.h` | Delete `RpgSkill`, `kRpgSkillFirst`, `kRpgSkillCount`, `kAllSkillCount` and `kRpgSkillNames`. Keep `SkillIdx`/`sk()`, or replace them with plain `Skill`: recipes and milestones already gate on old and new skills alike. |
| `scenes/world_scene.cpp` | The `kSkillIcon[core::kSkillCount]` table in `awardXp` (around line 100) needs five more icons. Suggestions: Cooking = a dish, Smithing = Copper Bar, Alchemy = Potion, Combat = Wood Sword, Spiritcraft = Sap Flask. |
| `scenes/world_scene.cpp` `awardXp` | When a level-up crosses a `kMilestones` entry, show it ("Farming 20: Greenhouse!"). That is how players find out what opened up. |
| `scenes/world_scene_draw.cpp` | The Skills tab loop (around line 2567) iterates `kSkillCount`. Check that 15 rows fit on the bottom screen; it may need paging. |
| `tests/test_skills.cpp` | Any check that assumes 10 skills. |

## 2. Items

| File | Change |
|---|---|
| `core/item_db.h` | Append every entry of `rpg::RpgItemId`, in order, to the end of `ItemIdValue`, after the port's own appends and just before `kItemCount`. There are 82 items. Drop the `kRpg` prefix, or keep the names with `using` aliases. |
| `core/item_db.cpp` | Append the rows of `rpg::kRpgItemDefs` to `kItemTable` in the same order. Rename `kItemOre`'s display name to `"Copper Ore"`. The enum name stays, so saves and tables don't move. |
| `core/rpg_balance.h` | Delete `kRpgItemBase`, `kRpgItemDefs`, `isRpgItem` and `anyItemDef`. `anyItemDef(id)` becomes `&kItemTable[id]`. Keep `glyphSeedFor`, `isGlyphSeed` and `spellOfSeed`, rebased on the new first-glyph id. |
| `core/item_db.h` (optional) | Add `ItemCategory::Weapon`, `Armour` and `Food`. Weapons and armour ride on `Tool` today, and dishes and potions on `Crop`. If you add categories, update `survival.cpp`'s `keptOnKnockout` (it keeps Tool items) to also keep Weapon and Armour. |
| `scenes/world_scene_draw.cpp` | The item-to-sprite switch (around line 232) needs a sprite for each new item (§8). |

Item IDs are saved as `u32` (`writeInventory`), so appending is save-safe.
Never insert an item in the middle of the enum.

## 3. Replace ItemBag with Inventory

`rpg::ItemBag` exists only because `core::Inventory` looks up
`kItemTable[id].maxStack`, which would read out of range on a pre-merge RPG id.
After §2:

| Old | New |
|---|---|
| `countOf(bag, item)` | `Inventory::countOf(item)` |
| `take(bag, item, n)` | `Inventory::remove(item, n)` (same all-or-nothing contract) |
| `give(bag, item, n)` | `Inventory::add(item, n)`, which returns how many fit. Where the gift matters, check for room **before** spending: `craft()`, `answerRequest()` (lesson gifts), and `restoreShrine()` (first glyph seed) |

- **`survival.cpp` `knockOut`:** iterate the 24 inventory slots. The satchel
  becomes `GroundItem`s (overworld) or a mine satchel (§5).
- **Tests:** the RPG test files construct ItemBags directly. Port them to
  `Inventory`.

## 4. Tiles, placeables, crops and glyphs

| File | Change |
|---|---|
| `core/tile.h` | Append `Placed::Forge`, `Cauldron`, `SapTap`, `Greenhouse`, `SpiritLantern`, `HotSpring` and `Shrine` (decoTier = School, 0-3). Append them; never insert. |
| `core/tile.h` | Add `bool enchanted = false;` (glyph soil: stays after harvest, cleared by un-tilling) and `bool quickened = false;` (Bloom's Quicken: set once, cleared on plant and harvest, like `watered`). |
| `core/tile.cpp` | `useShovel`'s `Untilled` case clears `enchanted`. `plantCrop`/`harvestCrop` clear `quickened`. |
| `core/crop.cpp` | **Growth.** `cropStageOf` becomes `rpg::boostedCropStage(timestamp, now, sps, stages, watered, quickened)`. It returns the same as today when not quickened (`test_magic` pins the 1.5× watered case). A Greenhouse tile multiplies by `kGreenhouseGrowthPct` the same way. |
| `core/crop.cpp` | **Glyph plots** reuse the crop fields: `hasCrop = true`, `cropSpeciesId = kGlyphSpeciesBase + spell` (use 128, far above the 14 crops), `timestamp` = planted-at, `watered` = fed with Glyph Fertilizer. Every function that indexes `kCropSpeciesTable[tile.cropSpeciesId]` (`cropStageOf`, `canHarvest`, `harvestCrop`, and any scene draw code) must route ids at or above 128 to `rpg::glyphStage` / `glyphMature`. `harvestCrop` returns `kItemNone` for them: glyph harvest goes through `rpg::harvestGlyph`. **This is the one silent-crash risk:** without the guard, the first glyph tile indexes past the end of the crop table. |
| `core/actions.h/.cpp` | The A-button resolver gains these kinds, each with a prompt label: `Cook`, `Smith`, `Brew`, `CollectSap`, `EnchantSoil`, `PlantGlyph`, `HarvestGlyph`, `Fertilize`, `RestoreShrine` / `SummonBoss`, `CalmSpirit` (at a wandering ghost), `TalkSpirit` (at a housed spirit: shows the request, or answers it when held), and `Eat` in the overworld (today eating is mine-only, see `tryEat`). Add `test_actions` cases for each. |
| `scenes/world_scene_internal.h` | **`kBuildables` gates move from Building levels to the unlocks.** Forge = Mining 10, Cauldron = Mycology 10, Sap Tap = Logging 5 (must be next to a tree), Greenhouse = Farming 20, Spirit Lantern and Hot Spring = taught blueprints (`knowsBlueprint`). **Homes come down:** Hut 70 → 10, Cottage 80 → 25, Manor 90 → 45 (`kMilestones`). Spirit villagers can't be the central system if homes arrive at level 70. Clone Mirror: Building 100 **and** `canBuildCloneMirror` (Mirror Bind learned). Each row needs a gate callback or field beyond today's single Building level. |

## 5. Save format: v14

`save.cpp` is at `kVersion = 13`, `kMinVersion = 6`. Bump it to **14**. Every
new field is appended inside an existing gate, or as a new `version >= 14`
block, with a default for older saves. Write order must match read order
exactly.

| Where in the stream | New data | Type | Default when loading < v14 |
|---|---|---|---|
| Skill XP loop | 15 slots instead of 10 | `u32` × 15 | slots 10-14 = 0. Extend the `skillsInFile` ladder: `version >= 14 ? kSkillCount : version >= 13 ? 10 : ...` |
| Right after `stamina` | `hp` (moves from `WorldScene::hp_` into `GameState`) | `u8` | `maxHpFor(Combat)` |
| | `SurvivalState`: `fullness`, `warmth`, `starveT`, `freezeT`, `regenT`, `warmedSec`, `chillWardSec`, `staminaTonicSec`, `ironskinSec`, `swiftSec`, `nightWardSec`, `preserveSec`, `wetSec` | `f32` × 13 | `SurvivalState{}` |
| | `preservePct` | `u16` | 100 |
| | `returnCharm`, `phoenixPct` | `u8` × 2 | 0 |
| | armour `Loadout` (helm, body, boots) | `u32` × 3 | `kItemNone` |
| | `MagicState`: `sap` | `f32` | `kSapBase` |
| | `schoolsUnlocked`, `bossesDefeated` | `u8` × 2 | 0 |
| | `harvests[16]` | `u8` × 16 | 0 |
| | `sapBonusUses` | `u8` | 0 |
| | `bossLastKill[5]` | `i64` × 5 | 0 |
| | `heartAwakened` | `u8` | 0 |
| | `stokeCharges` | `i16` | 0 |
| | `VillageState`: `lessonsTaught[7]` | `u8` × 7 | 0 |
| | `taughtRecipes` | `u64` | 0 |
| | `blueprints` | `u8` | 0 |
| | spirits: `u32` count, then per spirit `kind u8, seed u32, trust u8, nextRequestAt i64, homeX i32, homeY i32` | vector | empty |
| After the hives vector | Sap Taps: `u32` count, then per tap `x i32, y i32, lastCollectedAt i64` (same shape as `HiveData`; add `SapTapData` + `sapTaps` to `GameState`) | vector | empty |
| | Mine satchels: `u32` count, then per satchel `floor u16, x u8, y u8` plus an inventory block (`writeInventory`'s format). One per floor; a second knockout on the same floor merges into it | vector | empty |
| `writeTile` / `readTile` | Pack `tilled` (bit 0), `enchanted` (bit 1) and `quickened` (bit 2) into the existing tilled byte, so chunks don't grow. When < v14: `tilled = b != 0`, the others false | packed `u8` | false |

Not saved:

- Shrine positions come from world gen (§8), and "restored" is the
  `schoolsUnlocked` bit.
- Restored biomes are derived (`biomeRestored`).
- The overworld satchel is ordinary `groundItems`.
- Wandering ghosts are transient, like night foes.
- The mine satchel's x/y only mean "where you fell" if
  `generateMineFloor(floor, rng)` reproduces the same floor. If it doesn't (the
  caller's rng state varies), drop the satchel at the floor's arrival point
  instead.

Also:

- `core/game_state.h`: add `hp`, `survival`, `armour`, `magic`, `village`,
  `sapTaps` and `mineSatchels`. `skillXp[kSkillCount]` grows by itself.
- `tests/test_save.cpp`: add a v14 round-trip that sets every field to a
  non-default value. Load a v13 fixture and check the defaults above. Check
  the packed tile byte both ways.

## 6. Rules that change existing behaviour

| File | Change |
|---|---|
| **`scenes/world_scene.cpp` `attackSwing`, around line 2496** | **Kill XP moves to Combat.** Today `awardXp(core::Skill::Mining, e.kind == 0 ? kXpKillSlime : kXpKillBat)` pays mine kills into Mining. Change it to `Skill::Combat`. Mining keeps its node XP (around line 2551). Night-foe and boss kills award Combat the same way. |
| `scenes/world_scene.cpp` `attackSwing` | Replace the inline `dmg = axe/pickaxe ? 2 : 1` with `rpg::weaponDef(sel.item)`'s `damage`, `reach` (replaces `off * 0.9f`) and `cooldownSec`, after `canWield` with the Combat level. Add Charged Swing and Parry (Combat 10/30, `rpg_balance.h` numbers). |
| `scenes/world_scene.cpp` `hurtPlayer` | `hp_ -= rpg::damageTaken(raw, totalDefense(armour, survival.ironskinSec > 0))`. |
| **`scenes/world_scene.cpp` `hurtPlayer`, around line 2459** | **One knockout rule everywhere.** Today the mine's `hp_ <= 0` calls `exitMine("You blacked out...")` with no loss. Both the mine and the overworld now call `rpg::knockOut`. Overworld: the satchel goes to `groundItems` at the tile and you teleport home. Mine: the satchel goes to `mineSatchels[floor]` and you `exitMine` as today. |
| `core/balance.h` | Keep `kMaxHp` as base hearts; everything else reads `rpg::maxHpFor(Combat)`. Optionally fold `rpg_balance.h` in; it's included by path either way. |
| `core/gathering.cpp` | Rock tier 2's ore becomes `kItemGoldOre`, with Geodes at Mining 40. Mushroom tier 1/2 yields Glowcap/Skullcap at Mycology 15/40. Bushes give Wild Honey at Foraging 30. Harvests get Seed Saving (Farming 10) and Bumper Crops (Farming 50). After each forage, mine, chop or dig, roll `rpg::rollGlyphSeed(activity, climate, rng)`, with Glyph Sense (Foraging 15) ×1.5 on forage rolls. Multiply rare-variant spawn odds by `rareSpawnPct(magic, climate)` in world gen. |
| `core/fishing.cpp` / catch code | After a catch, `rollGlyphSeed(Activity::Fish, ...)`. Ice Fishing (Fishing 20) allows casting on Snowlands ice. Spearfishing (Fishing 40) and Treasure Diving (Swimming 35) are new dive actions (§7). |
| `core/mine_gen.cpp` | Gold Ore on floors ≥ 8. |
| `core/mine_combat.cpp` | `healValueOf(item)` becomes `rpg::consumableOf(item)->heal`. The values are identical by design. |
| `core/critters.cpp` (herding collect) | Pigs give `kItemTruffle` instead of `kItemMushroom` (Truffle Hunting, Herding 6). Grown alpacas also give Wool once Herding is 30 (Shearing). |
| `scenes/world_scene.cpp` `tryEat` | Use `rpg::consume` with `ConsumeMods{Cooking ≥ 40, Alchemy ≥ 40}`. Eating is allowed at full HP when Fullness is below max. Route `sapRestore` and `maxSapBonus` to magic. |
| Sleep (around line 1487) | `rpg::applySleep(state_->survival)` next to the HP refill (now `maxHpFor(Combat)`). |
| Sprint / stamina code | Stamina regen × `SurvivalTick::staminaRegenMul`, speed × `speedMul`. Long Stride (Athletics 45) drain × 0.75. Dodge Roll (Athletics 20). Hold Breath (Swimming 15). |

## 7. Scene work (after the port)

All of this is in `source/scenes/`. None of it exists yet.

### Every frame

- Build an `rpg::Environment`:
  - `climate` = `climateOf(biomeAt(player))`
  - `darkness(now)`
  - rain
  - indoors or mine flags
  - `nearCampfire`: scan radius 3 for a Campfire, Kindle fire or Hot Spring.
    The Hot Spring is +3 within 4 tiles; add a `heat` override if needed
  - `nearLamp`
  - `insulation` = `totalInsulation(armour)`
  - sprinting and swimming flags
- Call `tickSurvival` and apply `hpDelta`.
- Call `regenSap`, with the grove flag set inside a restored shrine's
  10-tile grove.

### Night

- Each `kNightSpawnCheckSec` seconds, build a `NightSpot`:
  - nearest light and nearest Spirit Lantern
  - distance to the Camp
  - indoors flag
  - `biomeRestored(magic, climate)`
- Then call `nightSpawnChancePct`, `rollNightFoe` and `nightFoeHp`. On that
  same check, `rollWanderingSpirit` may produce a ghost instead.
- Foe AI reuses `mineFoeTick`, with a blocked callback that also treats
  `inSafeLight(...)` tiles as walls, so foes won't enter a safe zone.
- Despawn at `nightFoesFlee`. A Frostling's touch subtracts `chillOnHit`.

### Spirit villagers

- **Ghosts.** A wandering ghost is a soft, non-hostile sprite. A on it runs
  `canCalm` / `calmSpirit`. Pass the capacity from `spiritCapacity(...)`
  (count of placed Huts, Cottages and Manors), and pass the home: the first
  home with a free slot.
- **Housed spirits** float near their home by day and go indoors at night. A
  on one shows `currentRequest` as an emote-style bubble with the item icon.
  If the player holds it, `answerRequest`. Then show the lesson ("The Farmer
  taught you: Garden Salad") or the gift. Award `xp` to Spiritcraft.
- **Crafting menus** list taught recipes only once
  `recipeKnown(r, village.taughtRecipes)` is true. Locked rows can say "a
  spirit could teach this".

### HUD

- Top screen: Fullness, Warmth and Sap bars beside stamina, each hidden while
  full.
- Hearts loop over `maxHpFor(Combat)/2`.

### Menus

- **Crafting:** the Workbench menu reused per `Station`, using `canCraft`
  (shows not-known, level lock and missing items) and `craft`. Pass
  `&magic.stokeCharges` at the Forge. Award `outcome.xp` to `recipe.skill`,
  which may be Herding or Logging.
- **Equipment tab:** three armour slots, using `equip()`.
- **Spells tab:** known spells (`spellRank > 0`) with Sap costs. Wire each
  `CastResult::power`:

  | Spell | Wiring |
  |---|---|
  | Quicken | for crop tiles in radius with `canQuicken(stage, quickened)`, set `quickened` |
  | Preserve | `castPreserve(survival, power)` |
  | Chill Ward | `survival.chillWardSec = power` |
  | Phoenix Ash | `survival.phoenixPct = power` |
  | Kindle | spawn a timed fire (heat and safe zone) |
  | Stoke | already applied in `castSpell` |
  | Hollow Helper | spawn a timed `clone_brain` worker limited to one task in 4 tiles |
  | Mirror Bind | teleport the clone to the player |
  | the damage spells | hit foes in range |

  Award `xp` to Spiritcraft.
- **Clone Mirror:** its work radius becomes `cloneWorkRadius(magic, spirit)`
  instead of the constant `kCloneWorkRadius`.

### Bosses

- Summon with `canSummonBoss` at a restored shrine.
- Fight using `bossDef` and `damageToBoss`, or `damageToWarden` for the
  Warden.
- On a kill, `recordBossKill`. Award `BossDef::xp` to Combat, the glyph seed
  every time, and the shard on the first kill.

## 8. World gen and art (port branch territory)

- **Shrines.** One per school, placed by a deterministic function of
  `(seed, biome region)` beside the biome generator. Rule: the first region of
  that biome at least N tiles from spawn gets a 3×3 ruin. Bloom N = 60 (inside
  the quiet core, so the first shrine is safe to reach), Frost = the Snowlands
  edge, Ember = 200, Hollow = 300. Stamp it as `Placed::Shrine`, decoTier =
  school.
- **The fading land.**
  - Every biome renders desaturated until `biomeRestored`. The heartland
    starts at, say, 70% saturation and the Fall at 40%, since it is "halfway
    to death".
  - Restoring fades it to full colour.
  - World gen's rare-variant odds use `rareSpawnPct`.
- **Fall biome.** Set `rpg::Climate::Fall` to the port's fall/graves `Biome`
  value in `rpg_balance.h`. If the Biome numbering differs from
  Meadow 0 … Snow 4, replace `climateOf()` with an explicit switch and widen
  `kAmbientCold`.
- **Sprites** (`tools/prep_assets.py` + `gfx/`):
  - 82 item icons (12 materials, 8 weapons, 12 armour, 18 dishes, 10 potions,
    6 placeables, 16 glyph seeds; one seed sprite tinted per school is fine)
  - glyph growth stages
  - the six new placeables
  - 4 shrines in ruined and restored states
  - 4 night foes
  - wandering ghosts and 7 spirit-villager looks (tinted ghosts are fine)
  - 5 bosses
  - enchanted-soil and quickened overlays
  - meter icons
- **Sounds:** reuse the existing set (Hit/Kill/Eat/LevelUp). A chime for
  calming a spirit would help.
