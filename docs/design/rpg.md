# MyFarm survival RPG: phases 3-7 spec

This is the rulebook for turning MyFarm into a survival RPG: survival
(phase 3), gear and bosses (4), five new skills (5), Wildcraft magic (6), and
shrines plus the endgame (7). Every number here is also in code, in host-tested
modules that no scene uses yet:

| Module | Covers |
|---|---|
| [`source/core/rpg_balance.h`](../../source/core/rpg_balance.h) | new item, skill and spell IDs; every tunable constant |
| [`source/core/survival.*`](../../source/core/survival.h) | Fullness, Warmth, buffs, food values, knockout, night threats |
| [`source/core/gear.*`](../../source/core/gear.h) | weapon and armour tables, damage formulas, bosses, the Warden |
| [`source/core/recipes.*`](../../source/core/recipes.h) | every Cooking, Smithing and Alchemy recipe, and the craft transaction |
| [`source/core/magic.*`](../../source/core/magic.h) | Sap, glyph seeds and plots, spell ranks, casting, shrines, the Ancient Heart |

If this document and the code disagree, the code wins. Fix the document.
[`rpg-integration.md`](rpg-integration.md) says how to wire it all in.

## 0. Ground rules

The design follows the game's existing pacing and conventions:

- **Two clocks.** Things in the world (crops, regrowth, animals, and now glyph
  plots, Sap Taps and boss rematches) run on wall-clock time through
  `growth_timer.h`, so they keep going while the app is closed. Things in your
  body (Fullness, Warmth, buffs, Sap regen) run on play time (`dt`), so nobody
  comes back from a week away to a starved character.
- **One day is 48 real minutes** (`kDayLengthSec`). There are 14 h of daylight
  and roughly 20 real minutes of real dark. Night rules key off
  `core::darkness()`.
- **Levels use the existing curve** (`skills.cpp`, base 40 XP, ×1.05 per level,
  cap 100). Total XP needed to reach each level:

  | Level | 5 | 10 | 15 | 20 | 30 | 40 | 50 | 60 | 75 | 100 |
  |---|---|---|---|---|---|---|---|---|---|---|
  | Total XP | 172 | 439 | 780 | 1,216 | 2,484 | 4,550 | 7,919 | 13,407 | 28,754 | 99,347 |

- **HP is in half-hearts.** `kMaxHp = 6` (three hearts). Foes hit for 1-2 and
  bosses for 2-4. All numbers stay that small.
- **Nothing is handed out.** Every new item comes from the world, a station or
  a boss.

---

## Phase 3: Survival

### 3.1 Fullness (hunger)

| Rule | Value |
|---|---|
| Max / new game | 100 / 100 |
| Drain | 100 per 2,400 s of play (40 min, just under a day), so two or three meals a day |
| Sprinting | drain ×1.5 |
| Hard swimming | drain ×1.25 |
| Chilled (Warmth < 30) | drain ×1.25 (shivering) |
| Hungry (< 25) | stamina regen ×0.5 |
| Fed (≥ 50) | +1 HP every 60 s |
| Well fed (≥ 80) | +1 HP every 20 s, stamina regen ×1.25 (unless chilled) |
| Starving (0) | −1 HP every 30 s; no regen |
| Sleeping in a bed | −20 Fullness (the night is fast-forwarded), Warmth to full |

**Food values.** Raw food heals exactly what `mine_combat.cpp`'s
`healValueOf` heals today, so nothing gets weaker. Raw food also adds a little
Fullness. Cooked dishes are where the real Fullness is.

| Raw food | Fullness | Heal |
|---|---|---|
| Berries | 6 | 1 |
| Mushroom | 4 | 1 |
| Apple, Orange, Pear, Peach | 12 | 2 |
| Egg | 6 | 1 |
| Milk | 10 | 2 |
| Honey | 8 | 3 |
| Carrot, Turnip | 8 | 0 |
| Tomato | 10 | 0 |
| Pumpkin | 15 | 0 |
| Cauliflower, Eggplant | 10 | 1 |
| Lettuce, Radish | 6 | 1 |
| Beetroot, Cucumber | 8 | 1 |
| Starfruit | 20 | 3 |
| Corn | 10 | 2 |
| Minnow (FishSmall) | 8 | 2 |
| Shrimp, Clownfish | 6 | 2 |
| Snail | 4 | 2 |
| FishMed, Octopus | 12 | 3 |
| Crab | 10 | 3 |
| Seahorse | 8 | 3 |
| FishBig | 18 | 4 |
| Lobster, Turtle | 16 | 4 |
| Ray | 14 | 4 |

Wheat and Sunflower aren't eaten raw. Dishes are in §5.3.

### 3.2 Warmth

| Rule | Value |
|---|---|
| Max / new game | 100 / 100 |
| Chilled (< 30) | stamina regen ×0.5, hunger ×1.25 |
| Freezing (0) | −1 HP every 20 s, move speed ×0.8, no regen |
| Recovery | +0.5/s wherever the air isn't cold (ambient cold = 0) |

Ambient cold per second is interpolated between the day and night values by
`darkness()`:

| Climate | Day | Night | Empty from full, unprotected |
|---|---|---|---|
| Meadow / Birch / Cherry | 0 | 0.06 | a 20-min night costs ~72: chilled, never frozen |
| Pine | 0 | 0.10 | ~17 min of night |
| Fall | 0.02 | 0.10 | ~17 min of night |
| Snow | 0.15 | 0.30 | 11 min by day, ~5.5 min at night |
| any rain front | +0.05 | +0.05 | |
| snowfall (a rain front in Snow) | +0.10 | +0.10 | |
| wet (60 s after swimming) | +0.10 | +0.10 | |
| indoors, or in the mine | 0 | 0 | steady temperature |

**Warmth sources** add heat per second (net = heat − cold):

| Source | Heat/s | Range |
|---|---|---|
| Lit Campfire (existing `Placed::Campfire`) | +2.0 | 3 tiles (beats even a Snowlands night) |
| *Kindle* spell fire | +2.0 | 3 tiles, for its duration |
| Lamp | +0.15 | 2 tiles |
| Indoors (any interior room) | +0.5 | plus ambient cold drops to 0 |
| Bed | Warmth to 100 | on sleep |

**Cold reducers** multiply the cold before it is applied:

| Reducer | Effect |
|---|---|
| Armour insulation | cold × (1 − Σ insulation), capped at 80%. A full wool set gives 60% |
| *Warmed* buff (warm dishes, Honey Tea, Warming Brew, *Hearth Glow*) | cold ×0.5 |
| *Chill Ward* spell | cold ×0 |

### 3.3 Buffs from potions

| Buff | Duration (play) | Effect |
|---|---|---|
| Warmed | per dish (300-900 s), Warming Brew 600 s | cold ×0.5 |
| Stamina Tonic | 120 s | stamina refilled, regen ×2 |
| Ironskin | 180 s | +4 defense |
| Swiftfoot | 120 s | move ×1.25 |
| Night Ward | 300 s | no night spawns near you |
| Elixir of Return | until used | the next knockout drops nothing |
| Phoenix Ash (spell) | until used | the next knockout revives you on the spot |

### 3.4 Hearts

You start with three hearts (6 HP) and gain one more heart (+2 HP) for every 15
Combat levels, up to 9 hearts (18 HP) at Combat 90 or higher. HP now persists in
the save, because starving between sessions has to stick.

### 3.5 Soft knockout

When HP reaches 0, from any cause:

1. **Phoenix Ash armed:** you revive on the spot at its rank's % of max HP. The
   charge is used up. Nothing else happens.
2. **Otherwise** you wake at your Camp (or at spawn if you have no Camp) with:
   - 50% of max HP
   - Fullness at least 30
   - Warmth at least 50
3. **Item loss.** Half of every carried stack, rounded up, goes into a satchel
   of ground items left on the tile where you fell. A stack of 1 is lost
   completely. Existing `GroundItem`s never expire, so you can go back for it.
4. **Never lost:** tools, weapons and armour (any Tool-category item) and Heart
   Shards.
5. **Elixir of Return active:** you still go home, but nothing drops.

The mine keeps its current blackout. You wake at the shaft and lose nothing:
the mine has no knockout drop.

### 3.6 Night threats

| Rule | Value |
|---|---|
| Spawn checks | every 15 s while `darkness ≥ 0.6`, overworld only |
| No spawn within | 8 tiles of a lit Campfire/Lamp/Kindle, 12 tiles of the Camp, or while Night Ward is active |
| Cap | 4 at once |
| Chance per check | 20% + 1% per 20 tiles from spawn, max 60% |
| Despawn | they melt away when `darkness < 0.3` (dawn) |
| Distance scaling | +1 HP per 100 tiles from spawn (max +6); XP +2 per bonus HP |

| Foe | Where | HP | Touch damage | Speed (tiles/s) | Combat XP | Special |
|---|---|---|---|---|---|---|
| Wisp | Meadow/Birch/Cherry (75%) | 4 | 1 | 1.5 | 10 | |
| Shade | Pine; 25% of temperate spawns | 6 | 1 | 1.8 | 12 | |
| Frostling | Snow | 8 | 2 | 1.4 | 14 | each touch also removes 10 Warmth |
| Gravewalker | Fall | 10 | 2 | 1.1 | 18 | |

---

## Phase 4: Gear and bosses

### 4.1 Materials

| Material | Source |
|---|---|
| Copper Ore | the existing `kItemOre`, renamed. Ore drops from tier-0/1 rocks, which already show copper art |
| Gold Ore | ore drops from tier-2 rocks (gold art), and mine floors 8+ |
| Copper Bar | Forge: 3 Copper Ore + 1 Coal |
| Gold Bar | Forge: 3 Gold Ore + 2 Coal |
| Wool | collecting a grown Alpaca: 1 Wool alongside its hay, 50% of the time |
| Gems | the existing Ruby, Diamond, Emerald and Amethyst from the deep mine |
| Sap Flask | a Sap Tap (§6.1) |

### 4.2 Weapons

The swing point sits at `reach` tiles in front of the player. The cooldown
replaces `kAttackCooldownSec` (0.4 s). Combat level gates wielding; Smithing
level gates crafting (§5.3).

| Weapon | Damage | Cooldown (s) | Reach | Combat req | School |
|---|---|---|---|---|---|
| Bare hands / any non-weapon | 1 | 0.40 | 0.9 | 1 | |
| Axe, Pickaxe (existing) | 2 | 0.40 | 0.9 | 1 | |
| Wood Sword | 2 | 0.38 | 0.9 | 1 | |
| Stone Sword | 3 | 0.42 | 0.9 | 8 | |
| Copper Sword | 4 | 0.38 | 1.0 | 20 | |
| Gold Sword | 5 | 0.34 | 1.0 | 40 | |
| Emerald Blade | 7 | 0.30 | 1.2 | 60 | Bloom |
| Diamond Blade | 7 | 0.30 | 1.2 | 60 | Frost |
| Ruby Blade | 7 | 0.30 | 1.2 | 60 | Ember |
| Amethyst Blade | 7 | 0.30 | 1.2 | 60 | Hollow |

A gem blade's hits count as its school. That matters for boss weaknesses and
for the Warden (§4.5).

### 4.3 Armour

There are three slots: Helm, Body and Boots. Defense adds up across slots, and
so does insulation (capped at 80%).

| Piece | Slot | Defense | Insulation | Combat req |
|---|---|---|---|---|
| Wool Hood | Helm | 1 | 15% | 1 |
| Wool Coat | Body | 2 | 30% | 1 |
| Wool Boots | Boots | 1 | 15% | 1 |
| Copper Helm | Helm | 2 | 5% | 15 |
| Copper Mail | Body | 3 | 10% | 15 |
| Copper Boots | Boots | 2 | 5% | 15 |
| Gold Helm | Helm | 3 | 5% | 35 |
| Gold Plate | Body | 4 | 10% | 35 |
| Gold Boots | Boots | 3 | 5% | 35 |
| Crystal Helm | Helm | 4 | 10% | 55 |
| Crystal Plate | Body | 6 | 15% | 55 |
| Crystal Boots | Boots | 4 | 10% | 55 |

Set totals:

| Set | Defense | Insulation |
|---|---|---|
| Wool | 4 | 60% |
| Copper | 7 | 20% |
| Gold | 10 | 20% |
| Crystal | 14 | 35% |

Wool is the Snowlands kit and metal is the fighting kit. Mixing slots is the
point.

### 4.4 Damage formulas

| Formula | Rule |
|---|---|
| Damage taken | `max(1, round(raw × 10 / (10 + defense)))`, where defense includes Ironskin's +4 |
| Hit on a boss | `max(1, raw − bossDefense)`, then ×2 for the boss's weakness school, or ÷2 (min 1) for its own school |
| Hit on an ordinary foe | the weapon's damage (`applyHit` is unchanged) |

Worked example: a 4-damage hit against the full Crystal set (defense 14) deals
2.

### 4.5 Bosses

Each biome boss wakes when its shrine is restored (§7) and is fought at the
shrine. The first kill drops the school's Heart Shard. Every kill drops the
school's capstone glyph seed. You can rematch a boss once per real day-cycle
(`kBossRematchSec`).

| Boss | Home | School | Weak to | HP | Touch | Defense | Suggested Combat | XP |
|---|---|---|---|---|---|---|---|---|
| Thornmother | Meadow | Bloom | Ember | 60 | 2 | 0 | 15 | 300 |
| Rimefang | Snow | Frost | Ember | 90 | 3 | 2 | 30 | 450 |
| Cinderhorn | Pine | Ember | Frost | 120 | 3 | 3 | 45 | 600 |
| The Hollow King | Fall | Hollow | Bloom | 160 | 4 | 4 | 60 | 800 |
| Heartwood Warden | Ancient Tree | — | — | 4 × 60 | 4 | 0 | 75 | 2,000 |

Each biome boss drops its own school's capstone glyph:

| Boss | Glyph dropped |
|---|---|
| Thornmother | *Verdant Burst* |
| Rimefang | *Blizzard* |
| Cinderhorn | *Phoenix Ash* |
| The Hollow King | *Wither* |

**Heartwood Warden.** The Warden fights in four 60-HP phases, in the order
Bloom → Frost → Ember → Hollow. Only damage of the current phase's school
lands: spells of that school, or the matching gem blade. Plain steel does
nothing. A single hit can't carry over into the next phase, so every school
has to land its own blows.

---

## Phase 5: Skills

The five new skills continue the `Skill` enum as IDs 10-14 on the existing
curve. Like today's skills, each stays hidden until you first perform it.

### 5.1 XP sources

| Skill | XP from |
|---|---|
| **Cooking** | each dish cooked at a Campfire, using the per-recipe XP in §5.3 (5-90) |
| **Smithing** | each smelt or forge at the Forge or Workbench, per recipe (5-260) |
| **Alchemy** | each brew at the Cauldron, per recipe (8-200) |
| **Combat** | night foes 10/12/14/18 (+2 per bonus HP); bosses 300/450/600/800/2,000. The mine's slime/bat kills (8/6) move here from Mining |
| **Spiritcraft** | tapping a Sap Flask 5; enchanting soil 3; planting a glyph 5; harvesting a glyph 20/35/60/120 (by its slot in the school); casting = Sap spent; restoring a shrine 500 |

### 5.2 Unlocks by level

Crafting skills share one perk: stackable outputs (dishes, bars, potions) have
a `level/4`% chance, capped at 25%, to come out doubled. Gear never doubles.

| Skill | Lvl 1 | Then |
|---|---|---|
| Cooking | Roast Minnow, Toasted Mushroom | 2 Fried Egg · 5 Berry Tart · 6 Bread · 8 Honey Tea · 10 Veggie Soup · 15 Fish Stew · 18 Pancakes · 22 Garden Salad · 25 Pumpkin Soup · 28 Cauliflower Gratin · 30 Fruit Bowl · 35 Seafood Platter · 50 Starfruit Glaze · 65 Hearth Feast |
| Smithing | Copper Bar, Wood Sword | 3 Wool Hood/Boots · 5 Stone Sword, Wool Coat · 15 Copper Sword · 16/18/22 Copper Boots/Helm/Mail · 30 Gold Bar · 35 Gold Sword · 36/38/42 Gold Boots/Helm/Plate · 55 gem blades · 58/60/65 Crystal Boots/Helm/Plate |
| Alchemy | Healing Potion | 5 Stamina Tonic · 10 Warming Brew · 12 Sap Tincture · 20 Ironskin · 25 Swiftfoot · 30 Night Ward · 35 Glyph Fertilizer · 40 Greater Healing · 55 Elixir of Return · 75 Philosopher's Sap |
| Combat | wield Wood Sword, wear Wool | +1 heart every 15 levels · 8 Stone · 15 Copper armour · 20 Copper Sword · 35 Gold armour · 40 Gold Sword · 55 Crystal armour · 60 gem blades |
| Spiritcraft | Sap Tap (Building 4), enchant soil; max Sap +2/level | 5 Bloom Shrine · 20 Frost Shrine · 35 Ember Shrine · 50 Hollow Shrine · 75 the Ancient Heart; spell levels in §6.4 |

Stations are built with the Hammer like any buildable. Costs are wood/stone,
and the Building level gates each one:

| Station | Cost | Building req |
|---|---|---|
| Forge | 10 / 20 | 8 |
| Cauldron | 8 / 6 | 10 |
| Sap Tap | 6 / 2 | 4 |

Cooking uses the existing Campfire, and Workbench recipes use the existing
Workbench.

### 5.3 Recipes

All crafting is instant, like the Workbench today. "W" marks a dish that also
grants the *Warmed* buff for that many seconds.

**Cooking (Campfire)**

| Dish | Ingredients | Lvl | XP | Fullness | Heal | W |
|---|---|---|---|---|---|---|
| Roast Minnow | Minnow | 1 | 6 | 25 | 2 | |
| Toasted Mushroom | Mushroom ×2 | 1 | 5 | 20 | 1 | |
| Fried Egg | Egg | 2 | 6 | 20 | 1 | |
| Berry Tart | Berries ×3, Wheat | 5 | 10 | 35 | 2 | |
| Bread | Wheat ×3 | 6 | 10 | 40 | 1 | |
| Honey Tea | Honey, Berries | 8 | 8 | 15 | 1 | 480 |
| Veggie Soup | Carrot, Turnip, Radish | 10 | 14 | 45 | 2 | 300 |
| Fish Stew | FishMed, Carrot, Milk | 15 | 20 | 60 | 3 | 300 |
| Pancakes | Wheat ×2, Egg, Milk | 18 | 18 | 55 | 2 | |
| Garden Salad | Lettuce, Cucumber, Tomato | 22 | 22 | 50 | 3 | |
| Pumpkin Soup | Pumpkin, Milk | 25 | 26 | 60 | 3 | 420 |
| Cauliflower Gratin | Cauliflower, Milk, Wheat | 28 | 24 | 55 | 3 | |
| Fruit Bowl | Apple, Orange, Pear, Peach | 30 | 30 | 60 | 3 | |
| Seafood Platter | Crab, Shrimp, Lobster | 35 | 40 | 80 | 4 | |
| Starfruit Glaze | Starfruit, Honey | 50 | 60 | 70 | 5 | |
| Hearth Feast | Corn, Beetroot, Eggplant, FishBig | 65 | 90 | 100 | 6 | 900 |

**Smithing (Forge, unless marked Workbench)**

| Item | Ingredients | Lvl | XP |
|---|---|---|---|
| Copper Bar | Copper Ore ×3, Coal | 1 | 8 |
| Gold Bar | Gold Ore ×3, Coal ×2 | 30 | 20 |
| Wood Sword *(Workbench)* | Wood ×5 | 1 | 5 |
| Stone Sword *(Workbench)* | Wood ×2, Stone ×6 | 5 | 10 |
| Copper Sword | Wood, Copper Bar ×4 | 15 | 30 |
| Gold Sword | Copper Bar ×2, Gold Bar ×4 | 35 | 60 |
| Emerald / Diamond / Ruby / Amethyst Blade | Gold Bar ×3, that gem ×3, Sap Flask ×2 | 55 | 120 |
| Wool Hood *(Workbench)* | Wool ×4 | 3 | 8 |
| Wool Coat *(Workbench)* | Wool ×8 | 5 | 14 |
| Wool Boots *(Workbench)* | Wool ×3, Hay | 3 | 7 |
| Copper Helm | Copper Bar ×3 | 18 | 30 |
| Copper Mail | Copper Bar ×6 | 22 | 55 |
| Copper Boots | Copper Bar ×2 | 16 | 22 |
| Gold Helm | Gold Bar ×3, Copper Bar | 38 | 70 |
| Gold Plate | Gold Bar ×6, Copper Bar ×2 | 42 | 130 |
| Gold Boots | Gold Bar ×2, Copper Bar | 36 | 50 |
| Crystal Helm | Gold Bar ×2, Amethyst ×2 | 60 | 150 |
| Crystal Plate | Gold Bar ×4, Diamond ×2, Ruby ×2 | 65 | 260 |
| Crystal Boots | Gold Bar ×2, Emerald ×2 | 58 | 120 |

**Alchemy (Cauldron)**

| Potion | Ingredients | Lvl | XP | Effect |
|---|---|---|---|---|
| Healing Potion (existing `kItemPotion`) | Berries ×3, Mushroom | 1 | 8 | heal 4 |
| Stamina Tonic | Honey, Carrot ×2 | 5 | 10 | stamina refilled, regen ×2 for 120 s |
| Warming Brew | Mushroom ×2, Honey, Coal | 10 | 14 | Warmth to full, Warmed 600 s |
| Sap Tincture | Sap Flask ×2, Berries ×2 | 12 | 16 | +25 Sap |
| Ironskin Elixir | Copper Ore ×2, Mushroom, Beetroot | 20 | 24 | +4 defense for 180 s |
| Swiftfoot Draught | Sunflower, Cucumber, Honey | 25 | 28 | move ×1.25 for 120 s |
| Night Ward | Eggplant, FishMed, Coal | 30 | 32 | no night spawns for 300 s |
| Glyph Fertilizer | Sap Flask, Honey, Pumpkin | 35 | 36 | used on a glyph plot: 1.5× growth |
| Greater Healing | Healing Potion, Starfruit, Honey | 40 | 45 | heal to full |
| Elixir of Return | Pear, Amethyst, Sap Flask | 55 | 70 | the next knockout drops nothing |
| Philosopher's Sap | Ruby, Diamond, Emerald, Amethyst, Sap Flask ×3 | 75 | 200 | +10 max Sap, permanently (3 uses max) |

---

## Phase 6: Wildcraft magic

Spells aren't learned from books. You grow them.

### 6.1 Sap (mana)

| Rule | Value |
|---|---|
| Max Sap | 20 + 2 per Spiritcraft level above 1, + 10 per Philosopher's Sap (up to 3): 20 at level 1, 248 at level 100 with all bonuses |
| Regen | 1 per 5 s of play (0.2/s); ×2 within 10 tiles of a restored shrine |
| Sap Flask | restores 10. A **Sap Tap** placed next to any tree fills one flask every 420 s of wall-clock time, collected like a Beehive (+5 Spiritcraft XP) |
| Sap Tincture | restores 25 |

### 6.2 Enchanted soil and glyph plots

- **Enchant soil:** pour a Sap Flask onto tilled soil (+3 Spiritcraft XP). The
  tile stays enchanted for good, and harvesting a glyph doesn't clear it.
- **Plant:** a glyph seed goes into enchanted soil. Planting needs that school's
  shrine restored and Spiritcraft at or above the spell's base level (+5 XP).
  Before its shrine is restored, a seed is a curiosity you can carry.
- **Grow:** four stages on `growth_timer.h`. A glyph is mature after
  3 × `secPerStage`, exactly like a crop. **Glyph Fertilizer** (the glyph's
  version of watering) counts elapsed time at 1.5×.
- **Harvest:** a mature glyph is consumed and counts as one harvest of its
  spell.

### 6.3 Ranks

| Rank | Total harvests | Spiritcraft |
|---|---|---|
| 1 (learned) | 1 | the spell's base level |
| 2 | 3 | base + 10 |
| 3 | 8 | base + 25 (capped at 100) |

The Sap cost doesn't change with rank. The power value does.

### 6.4 Spells

"Grows in" is how long the glyph takes to mature (3 × seconds per stage,
unfertilized). Seed chances are per action.

**Bloom (meadow)**

| Spell | Glyph seed source | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Quicken | foraging a wild bloom in Meadow, 5% | 6 | 6 min | 5 | 1/2/3 | crops within that many tiles advance one stage |
| Mend | foraging a bush in Meadow, 3% | 4 | 7.5 min | 8 | 2/3/4 | heal that many HP |
| Thornwall | foraging a bush in Cherry, 4% | 8 | 12 min | 20 | 3/5/7 | a hedge that many tiles long blocks foes for 60 s |
| Verdant Burst | Thornmother (every kill) | 12 | 24 min | 40 | 3/5/7 | that much Bloom damage to all foes within 3 tiles, rooted 2 s |

**Frost (Snowlands)**

| Spell | Glyph seed source | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Frostbolt | fishing in Snow, 6% | 4 | 7.5 min | 20 | 2/3/4 | bolt: that much Frost damage, slows 2 s |
| Ice Bridge | mining a rock in Snow, 4% | 6 | 9 min | 25 | 4/7/10 | freezes that many water tiles ahead, walkable for 120 s |
| Chill Ward | chopping a tree in Snow, 3% | 8 | 15 min | 30 | 180/300/480 | immune to cold for that many seconds |
| Blizzard | Rimefang | 14 | 30 min | 55 | 4/6/8 | that much Frost damage to all foes within 4 tiles, frozen 3 s |

**Ember (the campfire; its shrine is in pine country)**

| Spell | Glyph seed source | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Kindle | cooking any dish, anywhere, 5% | 5 | 6 min | 35 | 120/180/300 | a campfire burns where you stand for that many seconds: heat, light, and a night-spawn ward |
| Hearth Glow | mining a rock in Pine, 4% | 4 | 9 min | 38 | 300/480/720 | Warmth to full, Warmed for that many seconds |
| Fireball | chopping a tree in Pine, 3% | 7 | 15 min | 42 | 3/5/7 | bolt: that much Ember damage, bursting for half within 1 tile |
| Phoenix Ash | Cinderhorn | 18 | 36 min | 65 | 50/75/100 | the next knockout revives you on the spot at that % of HP |

**Hollow (fall / graves)**

| Spell | Glyph seed source | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Shade Step | foraging a mushroom in Fall, 4% | 5 | 7.5 min | 50 | 3/4/5 | dash that many tiles, untouchable while moving |
| Grave Sight | digging a hole in Fall, 5% | 6 | 12 min | 52 | 8/12/16 | ore, treasure and graves within that many tiles glow for 60 s |
| Soul Harvest | killing any night foe, 4% | 10 | 18 min | 56 | 5/8/12 | the next that-many kills drop double |
| Wither | the Hollow King | 12 | 36 min | 75 | 4/6/8 | 1 Hollow damage per second for that many seconds |

Glyph-harvest XP goes by each spell's slot in its school: 20 / 35 / 60 / 120.

---

## Phase 7: Shrines and the endgame

Each school has a ruined shrine in its home biome. You restore it with an
offering. Restoring it unlocks the school, so its seeds can be planted, and
wakes its boss. Restoring also pays 500 Spiritcraft XP, and the shrine's 10-tile
grove doubles Sap regen.

| Shrine | Biome | Spiritcraft | Offering | Wakes |
|---|---|---|---|---|
| Bloom Shrine | Meadow | 5 | Wood ×20, Berries ×10, Honey ×5, Sap Flask ×3 | Thornmother |
| Frost Shrine | Snowlands | 20 | Stone ×30, FishMed ×5, Diamond ×4, Sap Flask ×3 | Rimefang |
| Ember Shrine | Pine | 35 | Coal ×15, Copper Bar ×10, Ruby ×4, Sap Flask ×3 | Cinderhorn |
| Hollow Shrine | Fall | 50 | Mushroom ×10, Gold Bar ×5, Amethyst ×4, Sap Flask ×3 | The Hollow King |

The intended route is Bloom → Frost → Ember → Hollow. The shrine levels enforce
it. The weaknesses point backwards on purpose. Thornmother and Rimefang are
weak to Ember, which you can't cast until the third shrine, so they are
steel-and-armour fights the first time and Ember rematches later (their glyph
seeds keep dropping). Cinderhorn is weak to Frost and the Hollow King to Bloom,
and you already have both by then.

**The Ancient Tree's heart.** The Ancient Tree is the existing tier-3 ancient
giant tree. To awaken its heart you need all three of these at once:

- all four Heart Shards in your bag
- Spiritcraft 75
- at least one rank-2 spell in each school

Awakening spends the shards and summons the **Heartwood Warden**, a four-phase
fight with one school per phase (§4.5). Defeating it is the ending: the tree
blooms, and every shrine grove covers the whole biome. The ending's content
comes later. The rule is done.

### Pacing check

| Milestone | Roughly |
|---|---|
| Bloom Shrine | Spiritcraft 5 is 172 XP: ~25 Sap Flasks tapped plus some soil. An evening |
| Thornmother | Combat 15 with a Stone Sword: ~20 hits (Copper Sword at Combat 20: 15) |
| Frost Shrine, Wool set | needs Diamonds from the deep mine and Combat/Smithing in the 20s |
| Ember, then Hollow | the 35-60 band, alongside gold gear |
| Ancient Heart | Spiritcraft 75 (28,754 XP) with Combat around 75: a long-term goal like the Logging ancient tree (85) and the level-100 Clone Mirror |
