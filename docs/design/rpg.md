# MyFarm survival RPG: phases 3-7 spec

This is the rulebook for turning MyFarm's farming sandbox into a survival RPG
with a reason to exist: survival (phase 3), gear and bosses (4), new skills,
spirit villagers and every-item-has-a-use (5), Wildcraft magic (6), and
shrines plus the endgame (7).

Every number is also in code. These host-tested modules aren't wired into any
scene yet:

| Module | Covers |
|---|---|
| [`source/core/rpg_balance.h`](../../source/core/rpg_balance.h) | new item, skill and spell IDs; skill milestones; every tunable constant |
| [`source/core/survival.*`](../../source/core/survival.h) | Fullness, Warmth, buffs (Preserve, Distilling, Hearty Meals), food values, knockout, night threats and safe zones |
| [`source/core/gear.*`](../../source/core/gear.h) | weapon and armour tables, damage formulas, bosses, the Warden |
| [`source/core/recipes.*`](../../source/core/recipes.h) | every recipe, the teaching gate, Ember's Stoke, the craft transaction |
| [`source/core/spirits.*`](../../source/core/spirits.h) | spirit villagers: homes, calming, requests, lessons, rewards |
| [`source/core/magic.*`](../../source/core/magic.h) | Sap, glyphs, ranks, casting, Quicken on crops, restored biomes, shrines, bosses, the Clone Mirror, the Ancient Heart |

If this document and the code disagree, the code wins. Fix the document.
[`rpg-integration.md`](rpg-integration.md) says how to wire it in.

## Why: the problem this fixes

A review of today's game found three gaps:

- **Produce goes nowhere.** Crops, eggs, milk, honey, fish and truffles only
  heal in the mine, and ore, coal and truffles have no use at all.
- **Skills only feed themselves.** Every skill only unlocks harder versions of
  its own nodes.
- **The overworld has no risk.**

This spec gives every item a job (see the [item-use table](#every-item-has-a-use)),
gives every skill milestones that open new activities (§5.2), and makes the
far country dangerous at night (§3.6).

## The premise: the land is fading

The four shrines have gone dark and the land is fading with them:

- Colours are washed out.
- Rare things have stopped appearing.
- The restless dead wander at night.
- The **fall biome is the land halfway to death**: the furthest gone, and where
  the dead are thickest.

Each biome belongs to one shrine:

| Biome | School |
|---|---|
| Meadow, Birch, Cherry (the heartland) | Bloom |
| Snowlands | Frost |
| Pine | Ember |
| Fall | Hollow |

**Restoring a biome's shrine brings that biome back:**

- full colour (a renderer saturation flag)
- rare spawns ×2 (`rareSpawnPct`: rare node variants, blooms, sea life)
- half the night spawns
- its magic school wakes

Healing all four, and then the Ancient Tree at the heart of everything, is the
long-term goal. There are no NPCs, only the spirits you calm and house
yourself.

### Three loops

| Loop | Time | Shape |
|---|---|---|
| **Short** | minutes | gather → cook or craft → stay fed and warm → push a little further before dark |
| **Medium** | an evening | a spirit's request → grow, cook, brew or forge it → it teaches a recipe, blueprint or glyph → that opens a new dish, a safer night, a new spell, a new area |
| **Long** | weeks | four shrines → four bosses → four Heart Shards → heal the Ancient Tree |

## 0. Ground rules

The design follows the game's existing pacing and conventions:

- **The world keeps going while you're away, but your body doesn't.**
  - Wall-clock time (`growth_timer.h`): crops, regrowth, animals, glyph plots,
    Sap Taps, spirit request cooldowns, boss rematches.
  - Play time (`dt`): Fullness, Warmth, buffs, Sap regen.
  - Nobody returns from a week away starved, and nothing in the world waits
    for you.
- **One day is 48 real minutes** (`kDayLengthSec`). There are 14 h of daylight
  and roughly 20 real minutes of real dark. Night rules key off
  `core::darkness()`.
- **No spoilage.** Food never rots. Frost's *Preserve* stretches what food
  *does* rather than fighting a decay system nobody asked for. Spoilage would
  punish the offline world clock, which rule one exists to protect.
- **Levels use the existing curve** (`skills.cpp`, base 40 XP, ×1.05 per level,
  cap 100). Total XP needed to reach each level:

  | Level | 5 | 10 | 15 | 20 | 30 | 40 | 50 | 60 | 75 | 100 |
  |---|---|---|---|---|---|---|---|---|---|---|
  | Total XP | 172 | 439 | 780 | 1,216 | 2,484 | 4,550 | 7,919 | 13,407 | 28,754 | 99,347 |

- **HP is in half-hearts.** `kMaxHp = 6` (three hearts). Foes hit for 1-2 and
  bosses for 2-4.
- **Nothing is handed out.** Every item comes from the world, a station, a
  spirit or a boss.

---

## Phase 3: Survival

### 3.1 Fullness (hunger)

| Rule | Value |
|---|---|
| Max / new game | 100 / 100 |
| Drain | 100 per 2,400 s of play (40 min, just under a day), so two or three meals a day |
| Sprinting | drain ×1.5 |
| Hard swimming | drain ×1.25 |
| Chilled | drain ×1.25 |
| Hungry (< 25) | stamina regen ×0.5 |
| Fed (≥ 50) | +1 HP every 60 s |
| Well fed (≥ 80) | +1 HP every 20 s, stamina regen ×1.25 (unless chilled) |
| Starving (0) | −1 HP every 30 s; no regen |
| Bed | −20 Fullness (the night is fast-forwarded), Warmth to full |

**Food values.** Raw food heals exactly what `mine_combat.cpp`'s `healValueOf`
heals today, plus a little Fullness. Cooked dishes (§5.4) are where the real
Fullness is.

| Raw food | Fullness | Heal |
|---|---|---|
| Berries | 6 | 1 |
| Mushroom | 4 | 1 |
| Truffle | 6 | 1 |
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
| Minnow | 8 | 2 |
| Shrimp, Clownfish | 6 | 2 |
| Snail | 4 | 2 |
| FishMed, Octopus | 12 | 3 |
| Crab | 10 | 3 |
| Seahorse | 8 | 3 |
| FishBig | 18 | 4 |
| Lobster, Turtle | 16 | 4 |
| Ray | 14 | 4 |

Wheat and Sunflower aren't eaten raw.

### 3.2 Warmth

| Rule | Value |
|---|---|
| Max / new game | 100 / 100 |
| Chilled (< 30) | stamina regen ×0.5, hunger ×1.25 |
| Freezing (0) | −1 HP every 20 s, move speed ×0.8, no regen |
| Recovery | +0.5/s wherever the air isn't cold |

Ambient cold per second is interpolated between the day and night values by
`darkness()`:

| Climate | Day | Night | Unprotected |
|---|---|---|---|
| Meadow / Birch / Cherry | 0 | 0.06 | a 20-min night costs ~72: chilled, never frozen |
| Pine | 0 | 0.10 | ~17 min of night to empty |
| Fall | 0.02 | 0.10 | ~17 min of night |
| Snow | 0.15 | 0.30 | 11 min by day, ~5.5 min at night |
| rain front | +0.05 | +0.05 | |
| snowfall (a rain front in Snow) | +0.10 | +0.10 | |
| wet (60 s after swimming) | +0.10 | +0.10 | |
| indoors, or the mine | 0 | 0 | steady temperature |

**Warmth sources** add heat per second; net = heat − cold:

| Source | Heat/s | Range |
|---|---|---|
| Lit Campfire | +2.0 | 3 tiles |
| *Kindle* fire | +2.0 | 3 tiles |
| Hot Spring (blueprint) | +3.0 | 4 tiles |
| Lamp | +0.15 | 2 tiles |
| Indoors | +0.5 | plus no cold at all |
| Bed | Warmth to 100 | on sleep |

**Cold reducers** multiply the cold before it is applied:

| Reducer | Effect |
|---|---|
| Armour insulation | cold × (1 − Σ insulation), capped at 80%. A full wool set gives 60% |
| *Warmed* buff (warm dishes, Honey Tea, Warming Brew) | cold ×0.5 |
| *Chill Ward* | cold ×0 |

### 3.3 Buffs

Buffs gained from food and potions are stretched by two things, which
multiply together:

- **Distilling** (Alchemy 40): potion buffs ×1.5.
- **Preserve** (Frost): for 10 minutes after casting, every buff you gain lasts
  150/175/200% as long, by rank.

| Buff | Base duration | Effect |
|---|---|---|
| Warmed | per dish (300-900 s), Warming Brew 600 s | cold ×0.5 |
| Stamina Tonic | 120 s | stamina refilled, regen ×2 |
| Ironskin | 180 s | +4 defense |
| Swiftfoot | 120 s | move ×1.25 |
| Night Ward | 300 s | no night spawns near you |
| Elixir of Return | until used | the next knockout drops nothing |
| Phoenix Ash (spell) | until used | the next knockout revives you on the spot |

### 3.4 Hearts

You start with three hearts and gain one more for every 15 Combat levels, up
to 9 hearts (18 HP) at Combat 90 or higher. HP now persists in the save.

### 3.5 Knockout: one rule everywhere, mine included

When HP reaches 0:

1. **Phoenix Ash armed:** you revive on the spot at its rank's % of max HP. The
   charge is used up.
2. **Otherwise** you wake at your Camp (or at spawn if you have no Camp), or at
   the mine shaft if you fell underground. You wake with:
   - 50% of max HP
   - Fullness at least 30
   - Warmth at least 50
3. **Item loss.** Half of every carried stack, rounded up, is left in a
   **satchel** where you fell. A stack of 1 goes into the satchel whole. In
   the overworld the satchel is ground items on that tile. In the mine it is
   kept per floor and lies at the spot you fell next time you reach that floor.
   Satchels never expire, so you can walk back for them.
4. **Never lost:** tools, weapons, armour and Heart Shards.
5. **Elixir of Return active:** you still go home, but nothing drops.

### 3.6 Night threats and safe zones

The outer biomes are dangerous after dark. A lit home is always safe.

| Rule | Value |
|---|---|
| Spawn checks | every 15 s while `darkness ≥ 0.6` |
| **Safe zones** (nothing spawns, and night foes won't step inside) | within 8 tiles of a lit Campfire, Lamp or *Kindle* fire · within 14 tiles of a Spirit Lantern · within 12 tiles of the Camp · indoors · while Night Ward is active |
| Quiet heartland | no spawns in Meadow/Birch/Cherry within 150 tiles of spawn. Pine, Snow and Fall are dangerous from their first tile |
| Restored biome | half the spawn chance |
| Cap | 4 at once |
| Chance per check | 20% + 1% per 20 tiles from spawn, max 60% |
| Despawn | at `darkness < 0.3` (dawn) |
| Distance scaling | +1 HP per 100 tiles from spawn (max +6); XP +2 per bonus HP |

| Foe | Where | HP | Touch damage | Speed (tiles/s) | Combat XP | Special |
|---|---|---|---|---|---|---|
| Wisp | Meadow/Birch/Cherry (75%) | 4 | 1 | 1.5 | 10 | |
| Shade | Pine; 25% of heartland spawns | 6 | 1 | 1.8 | 12 | |
| Frostling | Snow | 8 | 2 | 1.4 | 14 | each touch also removes 10 Warmth |
| Gravewalker | Fall | 10 | 2 | 1.1 | 18 | |

A spawn check can produce a wandering ghost instead (§5.1).

---

## Phase 4: Gear and bosses

### 4.1 Materials

| Material | Source |
|---|---|
| Copper Ore | the existing `kItemOre`, renamed. Tier-0/1 rocks, which already show copper art |
| Gold Ore | tier-2 rocks (gold art), and mine floors 8+ |
| Copper Bar | Forge: 3 Copper Ore + 1 Coal |
| Gold Bar | Forge: 3 Gold Ore + 2 Coal |
| Coal | the mine (as now), or **Charcoal** (Logging 30): 4 Wood at the Forge |
| Wool | **Shearing** (Herding 30): grown alpacas give Wool alongside their hay |
| Truffle | **Truffle Hunting** (Herding 6): pigs give Truffles instead of plain Mushrooms |
| Glowcap / Skullcap | Mycology 15 / 40: tier-1 / tier-2 mushroom nodes |
| Gems | Ruby, Diamond, Emerald and Amethyst from the deep mine. **Geodes** (Mining 40): tier-2 rocks drop one 5% of the time |
| Sap Flask | a Sap Tap (§6.1) |

### 4.2 Weapons

The swing point sits at `reach` tiles in front of the player. Combat level
gates wielding and Smithing level gates crafting.

| Weapon | Damage | Cooldown (s) | Reach | Combat req | School |
|---|---|---|---|---|---|
| Bare hands / any non-weapon | 1 | 0.40 | 0.9 | 1 | |
| Axe, Pickaxe | 2 | 0.40 | 0.9 | 1 | |
| Wood Sword | 2 | 0.38 | 0.9 | 1 | |
| Stone Sword | 3 | 0.42 | 0.9 | 8 | |
| Copper Sword | 4 | 0.38 | 1.0 | 20 | |
| Gold Sword | 5 | 0.34 | 1.0 | 40 | |
| Emerald / Diamond / Ruby / Amethyst Blade | 7 | 0.30 | 1.2 | 60 | Bloom / Frost / Ember / Hollow |

Combat milestones add **Charged Swing** (Combat 10: hold 0.6 s for double
damage) and **Parry** (Combat 30: attack within 0.2 s of a touch to take no
damage and stun the foe for 1 s).

### 4.3 Armour

There are three slots: Helm, Body and Boots. Defense adds up across slots, and
so does insulation (capped at 80%).

| Piece | Slot | Defense | Insulation | Combat req | Made with |
|---|---|---|---|---|---|
| Wool Hood | Helm | 1 | 15% | 1 | Herding 30 |
| Wool Coat | Body | 2 | 30% | 1 | Herding 33 |
| Wool Boots | Boots | 1 | 15% | 1 | Herding 31 |
| Copper Helm | Helm | 2 | 5% | 15 | Smithing 18 |
| Copper Mail | Body | 3 | 10% | 15 | Smithing 22 |
| Copper Boots | Boots | 2 | 5% | 15 | Smithing 16 |
| Gold Helm | Helm | 3 | 5% | 35 | Smithing 38 |
| Gold Plate | Body | 4 | 10% | 35 | Smithing 42 |
| Gold Boots | Boots | 3 | 5% | 35 | Smithing 36 |
| Crystal Helm | Helm | 4 | 10% | 55 | Smithing 60 (taught) |
| Crystal Plate | Body | 6 | 15% | 55 | Smithing 65 (taught) |
| Crystal Boots | Boots | 4 | 10% | 55 | Smithing 58 (taught) |

Set totals:

| Set | Defense | Insulation |
|---|---|---|
| Wool | 4 | 60% |
| Copper | 7 | 20% |
| Gold | 10 | 20% |
| Crystal | 14 | 35% |

Wool is the Snowlands kit and metal is the fighting kit.

### 4.4 Damage formulas

| Formula | Rule |
|---|---|
| Damage taken | `max(1, round(raw × 10 / (10 + defense)))` |
| Hit on a boss | `max(1, raw − bossDefense)`, then ×2 for the boss's weakness school, or ÷2 (min 1) for its own school |
| Hit on an ordinary foe | the weapon's damage |

### 4.5 Bosses

A boss wakes when its shrine is restored and is fought there. Its **first kill
drops the school's Heart Shard**, and **every kill drops the school's
strongest spell**, its capstone glyph seed. You can rematch a boss once per
real day-cycle.

| Boss | Home | School | Weak to | HP | Touch | Defense | Suggested Combat | XP | Drops |
|---|---|---|---|---|---|---|---|---|---|
| Thornmother | Meadow | Bloom | Ember | 60 | 2 | 0 | 15 | 300 | Verdant Burst |
| Rimefang | Snow | Frost | Ember | 90 | 3 | 2 | 30 | 450 | Blizzard |
| Cinderhorn | Pine | Ember | Frost | 120 | 3 | 3 | 45 | 600 | Phoenix Ash |
| The Hollow King | Fall | Hollow | Bloom | 160 | 4 | 4 | 60 | 800 | Mirror Bind |
| Heartwood Warden | Ancient Tree | — | — | 4 × 60 | 4 | 0 | 75 | 2,000 | the ending |

**Heartwood Warden.** The Warden fights in four 60-HP phases, Bloom → Frost →
Ember → Hollow. Only damage of the current phase's school lands: spells of
that school, or the matching gem blade. A single hit can't carry over into the
next phase.

---

## Phase 5: Skills, spirits and uses

### 5.1 Spirit villagers (the central system)

The fading land's dead wander at night. Spiritcraft calms them into **spirit
villagers**, who move into the homes you build. Huts, Cottages and Manors are
decoration today; here they become the village. Spirits are where the farm's
output goes.

**Homes and capacity.**

| Home | Spirits | Gate |
|---|---|---|
| Hut | 1 | Building 10 |
| Cottage | 2 | Building 25 |
| Manor | 3 | Building 45 |

Capacity is the sum over every home you've built. More homes means more
spirits. These gates replace today's Building 70/80/90 (`kBuildables`).

**Meeting spirits.** On each night spawn check outside a safe zone, there is a
3% chance of a **wandering ghost** instead of a foe. The kind depends on the
place:

| Kind | Haunts | Calm at Spiritcraft |
|---|---|---|
| Farmer | Meadow | 1 |
| Herder | Birch, Cherry | 5 |
| Angler | any shore (50% of beside-water rolls) | 8 |
| Cook | Pine | 12 |
| Herbalist | Fall | 18 |
| Smith | Snowlands | 25 |
| Elder | Fall, only after the Hollow Shrine is restored (1 in 3) | 50 |

**Calming.** Press A on the ghost. It costs 5 Sap, pays +20 Spiritcraft XP and
needs a free home slot. The spirit moves into a home and has its first request
ready at once.

**Requests.**

- **One open request per spirit.** Requests never expire.
- **Each request is deterministic** from the spirit's seed and its trust, so it
  asks the same thing until answered, across saves.
- **Tiers.** The request tier is `min(2, trust / 3)`, so a spirit asks for
  harder things as trust grows.
- **Cooldown.** After you answer, the spirit rests 15 minutes of wall-clock
  time before the next request, which keeps the world clock honest.

Request pools, in `spirits.cpp`:

| Kind | Tier 0 | Tier 1 | Tier 2 |
|---|---|---|---|
| Farmer | Wheat 5, Carrot 4, Turnip 3, Radish 4 | Tomato 3, Lettuce 3, Cucumber 3, Cauliflower 2, Beetroot 3, Corn 3 | Pumpkin 2, Eggplant 2, Starfruit 1, Sunflower 3 |
| Herder | Egg 3, Milk 2, Hay 6 | Honey 3, Truffle 2, Fried Egg 2 | Wool 4, Pancakes 1, Wool Boots 1 |
| Angler | Minnow 3, Shrimp 2, Snail 3 | FishMed 2, Clownfish 2, Crab 2, Seahorse 1 | FishBig 1, Octopus 1, Lobster 1, Ray 1, Turtle 1 (to set free) |
| Cook | Roast Minnow 2, Toasted Mushroom 2, Bread 2 | Berry Tart 2, Veggie Soup 2, Honey Tea 2 | Fish Stew, Garden Salad, Pumpkin Soup, Truffle Omelette (1 each) |
| Herbalist | Berries 8, Mushroom 4, Apple 3 | Healing Potion 2, Stamina Tonic, Warming Brew, Glowcap 2, Orange 3 | Sap Tincture, Skullcap, Pear 3, Peach 3 |
| Smith | Stone 20, Wood 20, Copper Ore 6, Coal 5 | Copper Bar 4, Stone Sword, Copper Helm | Gold Bar 3, Ruby, Emerald |
| Elder | Diamond, Amethyst, Sap Flask 3 | Gold Sword, Greater Healing, Night Ward | Starfruit Glaze, Hearth Feast, Sea Chowder |

**Rewards.** Every answered request pays:

- +1 trust
- Spiritcraft XP: 15 + 10 per tier
- **a lesson:** the kind's next recipe or blueprint, shared by every spirit of
  that kind

Once a kind has taught everything, each request gives a **glyph seed** of an
unlocked school instead (never a capstone, which only bosses drop), or 2 Sap
Flasks if no school is lit yet.

| Kind | Lessons, in order |
|---|---|
| Farmer | **Spirit Lantern** (blueprint), Garden Salad, Pumpkin Soup, Cauliflower Gratin |
| Herder | Pancakes, Truffle Omelette, Fruit Bowl |
| Angler | Fish Stew, Sea Chowder, Seafood Platter |
| Cook | Starfruit Glaze, Hearth Feast |
| Herbalist | Ironskin Elixir, Swiftfoot Draught, Night Ward, Glyph Fertilizer, Greater Healing |
| Smith | **Hot Spring** (blueprint), Crystal Helm, Crystal Boots, Crystal Plate, Emerald, Diamond, Ruby and Amethyst Blades |
| Elder | Elixir of Return, Philosopher's Sap |

All 25 recipes marked "taught" in §5.4 have exactly one teacher
(`test_spirits` checks this).

The two blueprints:

| Blueprint | Cost (wood/stone) | Effect |
|---|---|---|
| Spirit Lantern | 6 / 6 | a 14-tile night safe zone |
| Hot Spring | 0 / 30 | +3 Warmth/s within 4 tiles, in any biome |

### 5.2 Skill milestones: every skill opens something new

Every skill now opens new activities as it climbs (`kMilestones`, at least two
per skill), not just harder nodes.

| Skill | Milestones |
|---|---|
| Farming | 10 **Seed Saving** (harvests return a seed 20%) · 20 **Greenhouse** (build one: crops inside grow 1.25× in any biome, even the Snowlands) · 50 **Bumper Crops** (5% of harvests yield triple) |
| Logging | 5 **Sap Tap** (Sap Flasks; the way into Spiritcraft) · 30 **Charcoal** (Wood → Coal at the Forge) |
| Mining | 10 **Forge** (build it: smelting, weapons, armour) · 40 **Geodes** (tier-2 rocks drop a gem 5%) |
| Foraging | 15 **Glyph Sense** (glyph seeds ×1.5 while foraging) · 30 **Wild Honey** (tier-1+ bushes give Honey 15%) |
| Mycology | 10 **Cauldron** (build it: Alchemy) · 15 **Glowcaps** · 40 **Skullcaps**. Alchemy's reagents come from Mycology |
| Herding | 6 **Truffle Hunting** · 30 **Shearing** (Wool) and **Warm Clothes** (sew the wool set at the Workbench) |
| Fishing | 20 **Ice Fishing** (fish through Snowlands ice) · 40 **Spearfishing** (dive in deep water for crab, octopus, lobster) |
| Building | 10 **Hut** · 25 **Cottage** · 45 **Manor** (spirit homes) · 100 **Clone Mirror** (needs Mirror Bind, §6.4) |
| Athletics | 20 **Dodge Roll** (15 stamina, 1.5 tiles, 0.3 s invulnerable) · 45 **Long Stride** (sprint costs 25% less) |
| Swimming | 15 **Hold Breath** (dive under for 6 s) · 35 **Treasure Diving** (sunken chests glint in deep water) |
| Cooking | 1 **Campfire Cooking** · 40 **Hearty Meals** (dishes fill 25% more) |
| Smithing | 1 **Smelting** · 45 **Reforging** (melt gear for half its bars) |
| Alchemy | 1 **Brewing** · 40 **Distilling** (potion buffs ×1.5) |
| Combat | 10 **Charged Swing** · 30 **Parry** |
| Spiritcraft | 1 **Calm Spirits** and **Enchant Soil** · 5/20/35/50 shrines · 75 the Ancient Heart · spell levels in §6.4 |

Crafting skills also share a perk: stackable outputs have a `level/4`% chance,
capped at 25%, to come out doubled.

### 5.3 XP sources for the new skills

| Skill | XP from |
|---|---|
| Cooking | each dish, per recipe (5-90) |
| Smithing | each smelt or forge, per recipe (5-260) |
| Alchemy | each brew, per recipe (8-200) |
| Combat | night foes 10/12/14/18 (+2 per bonus HP); bosses 300/450/600/800/2,000. **The mine's slime/bat kills (8/6) move here from Mining** |
| Spiritcraft | Sap Flask tapped 5 · enchanting soil 3 · planting a glyph 5 · harvesting 20/35/60/120 · casting = Sap spent · calming a spirit 20 · answering a request 15/25/35 · restoring a shrine 500 |

### 5.4 Recipes

All crafting is instant. Columns:

- **T:** taught by a spirit (§5.1); everything else is known from the start.
- **W:** the dish grants the *Warmed* buff for that many seconds.

**Cooking (Campfire)**

| Dish | Ingredients | Lvl | XP | Fullness | Heal | W | T |
|---|---|---|---|---|---|---|---|
| Roast Minnow | Minnow | 1 | 6 | 25 | 2 | | |
| Toasted Mushroom | Mushroom ×2 | 1 | 5 | 20 | 1 | | |
| Fried Egg | Egg | 2 | 6 | 20 | 1 | | |
| Berry Tart | Berries ×3, Wheat | 5 | 10 | 35 | 2 | | |
| Bread | Wheat ×3 | 6 | 10 | 40 | 1 | | |
| Honey Tea | Honey, Berries | 8 | 8 | 15 | 1 | 480 | |
| Veggie Soup | Carrot, Turnip, Radish | 10 | 14 | 45 | 2 | 300 | |
| Fish Stew | FishMed, Carrot, Milk | 15 | 20 | 60 | 3 | 300 | Angler |
| Pancakes | Wheat ×2, Egg, Milk | 18 | 18 | 55 | 2 | | Herder |
| Truffle Omelette | Egg ×2, Truffle, Milk | 20 | 22 | 50 | 3 | | Herder |
| Garden Salad | Lettuce, Cucumber, Tomato | 22 | 22 | 50 | 3 | | Farmer |
| Pumpkin Soup | Pumpkin, Milk | 25 | 26 | 60 | 3 | 420 | Farmer |
| Cauliflower Gratin | Cauliflower, Milk, Wheat | 28 | 24 | 55 | 3 | | Farmer |
| Fruit Bowl | Apple, Orange, Pear, Peach | 30 | 30 | 60 | 3 | | Herder |
| Sea Chowder | Octopus, Snail, Clownfish, Milk | 32 | 34 | 70 | 4 | 300 | Angler |
| Seafood Platter | Crab, Shrimp, Lobster | 35 | 40 | 80 | 4 | | Angler |
| Starfruit Glaze | Starfruit, Honey | 50 | 60 | 70 | 5 | | Cook |
| Hearth Feast | Corn, Beetroot, Eggplant, FishBig | 65 | 90 | 100 | 6 | 900 | Cook |

**Smithing (Forge, unless marked Workbench)**, plus the two recipes owned by
older skills

| Item | Ingredients | Skill / Lvl | XP | T |
|---|---|---|---|---|
| Copper Bar | Copper Ore ×3, Coal | Smithing 1 | 8 | |
| Gold Bar | Gold Ore ×3, Coal ×2 | Smithing 30 | 20 | |
| Coal (Charcoal) | Wood ×4 | **Logging** 30 | 6 | |
| Wood Sword *(Workbench)* | Wood ×5 | Smithing 1 | 5 | |
| Stone Sword *(Workbench)* | Wood ×2, Stone ×6 | Smithing 5 | 10 | |
| Copper Sword | Wood, Copper Bar ×4 | Smithing 15 | 30 | |
| Gold Sword | Copper Bar ×2, Gold Bar ×4 | Smithing 35 | 60 | |
| Emerald / Diamond / Ruby / Amethyst Blade | Gold Bar ×3, that gem ×3, Sap Flask ×2 | Smithing 55 | 120 | Smith |
| Wool Hood *(Workbench)* | Wool ×4 | **Herding** 30 | 8 | |
| Wool Boots *(Workbench)* | Wool ×3, Hay | **Herding** 31 | 7 | |
| Wool Coat *(Workbench)* | Wool ×8 | **Herding** 33 | 14 | |
| Copper Helm / Mail / Boots | Copper Bar ×3 / ×6 / ×2 | Smithing 18 / 22 / 16 | 30 / 55 / 22 | |
| Gold Helm | Gold Bar ×3, Copper Bar | Smithing 38 | 70 | |
| Gold Plate | Gold Bar ×6, Copper Bar ×2 | Smithing 42 | 130 | |
| Gold Boots | Gold Bar ×2, Copper Bar | Smithing 36 | 50 | |
| Crystal Helm | Gold Bar ×2, Amethyst ×2 | Smithing 60 | 150 | Smith |
| Crystal Plate | Gold Bar ×4, Diamond ×2, Ruby ×2 | Smithing 65 | 260 | Smith |
| Crystal Boots | Gold Bar ×2, Emerald ×2 | Smithing 58 | 120 | Smith |

**Ember fuels the forge.** *Stoke* (§6.4) gives charges. While you have
charges, a Forge recipe needs no Coal, and each recipe that would have used
Coal spends one charge. The Forge, the bars and every other ingredient are
still needed.

**Alchemy (Cauldron)**, where Mycology's mushrooms are the reagents

| Potion | Ingredients | Lvl | XP | Effect | T |
|---|---|---|---|---|---|
| Healing Potion (existing) | Berries ×3, Mushroom | 1 | 8 | heal 4 | |
| Stamina Tonic | Honey, Carrot ×2 | 5 | 10 | stamina refilled, regen ×2 for 120 s | |
| Warming Brew | Mushroom ×2, Honey, Coal | 10 | 14 | Warmth to full, Warmed 600 s | |
| Sap Tincture | Sap Flask ×2, Berries ×2 | 12 | 16 | +25 Sap | |
| Ironskin Elixir | Copper Ore ×2, Truffle, Beetroot | 20 | 24 | +4 defense for 180 s | Herbalist |
| Swiftfoot Draught | Sunflower, Cucumber, Honey | 25 | 28 | move ×1.25 for 120 s | Herbalist |
| Night Ward | Glowcap ×2, Eggplant, Coal | 30 | 32 | no night spawns for 300 s | Herbalist |
| Glyph Fertilizer | Sap Flask, Hay ×2, Pumpkin | 35 | 36 | used on a glyph plot: 1.5× growth | Herbalist |
| Greater Healing | Healing Potion, Starfruit, Glowcap | 40 | 45 | heal to full | Herbalist |
| Elixir of Return | Pear, Skullcap, Sap Flask | 55 | 70 | the next knockout drops nothing | Elder |
| Philosopher's Sap | Ruby, Diamond, Emerald, Amethyst, Skullcap ×2 | 75 | 200 | +10 max Sap, permanently (3 uses max) | Elder |

### Every item has a use

Every existing item, and the new raw materials, has at least one recipe,
offering or request. `test_spirits` pins the request half.

| Item | Recipes / offerings | Spirit requests |
|---|---|---|
| Wheat | Berry Tart, Bread, Pancakes, Cauliflower Gratin | Farmer |
| Turnip | Veggie Soup | Farmer |
| Carrot | Veggie Soup, Fish Stew, Stamina Tonic | Farmer |
| Tomato | Garden Salad | Farmer |
| Pumpkin | Pumpkin Soup, Glyph Fertilizer | Farmer |
| Cauliflower | Cauliflower Gratin | Farmer |
| Eggplant | Hearth Feast, Night Ward | Farmer |
| Lettuce | Garden Salad | Farmer |
| Radish | Veggie Soup | Farmer |
| Beetroot | Hearth Feast, Ironskin Elixir | Farmer |
| Starfruit | Starfruit Glaze, Greater Healing | Farmer |
| Cucumber | Garden Salad, Swiftfoot Draught | Farmer |
| Corn | Hearth Feast | Farmer |
| Sunflower | Swiftfoot Draught | Farmer |
| Egg | Fried Egg, Pancakes, Truffle Omelette | Herder |
| Milk | Fish Stew, Pancakes, Truffle Omelette, Pumpkin Soup, Cauliflower Gratin, Sea Chowder | Herder |
| Honey | Honey Tea, Starfruit Glaze, Stamina Tonic, Warming Brew, Swiftfoot; Bloom Shrine | Herder |
| Truffle (pigs) | Truffle Omelette, Ironskin Elixir | Herder |
| Hay | Wool Boots, Glyph Fertilizer | Herder |
| Wool | the wool set | Herder |
| Berries | Berry Tart, Honey Tea, Healing Potion, Sap Tincture; Bloom Shrine | Herbalist |
| Mushroom | Toasted Mushroom, Healing Potion, Warming Brew; Hollow Shrine | Herbalist |
| Glowcap / Skullcap | Night Ward, Greater Healing / Elixir of Return, Philosopher's Sap | Herbalist |
| Apple, Orange, Peach | Fruit Bowl | Herbalist |
| Pear | Fruit Bowl, Elixir of Return | Herbalist |
| Minnow (FishSmall) | Roast Minnow | Angler |
| FishMed | Fish Stew; Frost Shrine | Angler |
| FishBig | Hearth Feast | Angler |
| Shrimp, Crab, Lobster | Seafood Platter | Angler |
| Clownfish, Snail, Octopus | Sea Chowder | Angler |
| Seahorse, Ray, Turtle | (raw food) | Angler |
| Wood | swords, Charcoal, every build; Bloom Shrine | Smith |
| Stone | Stone Sword, builds; Frost Shrine | Smith |
| Copper Ore (`kItemOre`) | Copper Bar, Ironskin Elixir | Smith |
| Coal | smelting, Warming Brew, Night Ward; Ember Shrine | Smith |
| Ruby | Ruby Blade, Crystal Plate, Philosopher's Sap; Ember Shrine | Smith |
| Emerald | Emerald Blade, Crystal Boots, Philosopher's Sap | Smith |
| Diamond | Diamond Blade, Crystal Plate, Philosopher's Sap; Frost Shrine | Elder |
| Amethyst | Amethyst Blade, Crystal Helm, Philosopher's Sap; Hollow Shrine | Elder |
| Healing Potion | Greater Healing | Herbalist |
| Seeds, Sapling | planting (as today) | |

---

## Phase 6: Wildcraft magic

Spells aren't learned from books. You grow them.

### 6.1 Sap (mana)

| Rule | Value |
|---|---|
| Max Sap | 20 + 2 per Spiritcraft level above 1, + 10 per Philosopher's Sap (up to 3): 20 at level 1, 248 at level 100 with every bonus |
| Regen | 1 per 5 s of play; ×2 within 10 tiles of a restored shrine |
| Sap Flask | restores 10. A **Sap Tap** (Logging 5) beside a tree fills one every 420 s of wall-clock time, collected like a Beehive |
| Sap Tincture | restores 25 |

### 6.2 Enchanted soil and glyph plots

- **Enchant:** pour a Sap Flask onto tilled soil. It stays enchanted until
  un-tilled.
- **Plant:** a glyph seed goes into enchanted soil. Planting needs its school's
  shrine restored and Spiritcraft at or above the spell's base level.
- **Grow:** four stages on `growth_timer.h`, mature after 3 × `secPerStage`.
  Glyph Fertilizer makes it 1.5×. Quicken doesn't work on glyphs.
- **Harvest:** a mature glyph is consumed and counts as one harvest of its
  spell.

### 6.3 Ranks

| Rank | Total harvests | Spiritcraft |
|---|---|---|
| 1 (learned) | 1 | the spell's base level |
| 2 | 3 | base + 10 |
| 3 | 8 | base + 25 (capped at 100) |

The Sap cost is the same at every rank. The power value grows.

### 6.4 Spells

**Where glyph seeds come from:**

1. **Restoring a shrine gives that school's first glyph seed.**
2. The middle two spells drop from activities in the school's biome, or come
   from spirits as rewards.
3. **The school's boss drops its strongest spell.**

"Grows in" is how long the glyph takes to mature, unfertilized.

**Bloom (the heartland).** Bloom speeds growth. It never ripens anything
instantly.

| Spell | Seed | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Quicken | **Bloom Shrine**; also wild blooms in Meadow, 5% | 6 | 6 min | 5 | radius 1/2/3 | each **seedling** (stage 0) in range grows **2×** for the rest of its life. Once per crop |
| Mend | Meadow bushes, 3% | 4 | 7.5 min | 8 | 2/3/4 | heal that many HP |
| Thornwall | Cherry bushes, 4% | 8 | 12 min | 20 | 3/5/7 | a hedge that many tiles long blocks foes for 60 s |
| Verdant Burst | **Thornmother** | 12 | 24 min | 40 | 3/5/7 | that much Bloom damage within 3 tiles, rooted 2 s |

Quicken and watering stack additively. Growth rate is 100%, +50% watered,
+100% quickened:

| Watered | Quickened | Growth |
|---|---|---|
| no | no | 1× |
| yes | no | 1.5× (today's rule) |
| no | yes | 2× |
| yes | yes | 2.5× |

Why it can never ripen a crop on the spot: Quicken only takes on stage-0 crops,
which have less than one stage of elapsed time. Even 2.5× of that lands at
stage 2 at most, and ripe is stage 3. `test_magic` checks the worst case for
every crop speed.

**Frost (Snowlands)**

| Spell | Seed | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Frostbolt | **Frost Shrine**; also fishing in Snow, 6% | 4 | 7.5 min | 20 | 2/3/4 | bolt: that much Frost damage, slows 2 s |
| Preserve | mining in Snow, 4% | 6 | 9 min | 25 | 150/175/200% | for 10 minutes, every food or potion buff you gain lasts that % as long |
| Chill Ward | chopping in Snow, 3% | 8 | 15 min | 30 | 180/300/480 s | immune to cold |
| Blizzard | **Rimefang** | 14 | 30 min | 55 | 4/6/8 | that much Frost damage within 4 tiles, frozen 3 s |

**Ember (the campfire; its shrine is in pine country)**

| Spell | Seed | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Kindle | **Ember Shrine**; also cooking anywhere, 5% | 5 | 6 min | 35 | 120/180/300 s | a campfire where you stand: heat, light, a safe zone |
| Stoke | mining in Pine, 4% | 4 | 9 min | 38 | 3/6/10 | the next that-many Forge crafts need no Coal |
| Fireball | chopping in Pine, 3% | 7 | 15 min | 42 | 3/5/7 | bolt: that much Ember damage, half again within 1 tile |
| Phoenix Ash | **Cinderhorn** | 18 | 36 min | 65 | 50/75/100% | the next knockout revives you on the spot at that % HP |

**Hollow (fall / graves).** The school of the half-dead land. Its top spell is
the Clone Mirror.

| Spell | Seed | Sap | Grows in | Base lvl | Power by rank | Effect |
|---|---|---|---|---|---|---|
| Shade Step | **Hollow Shrine**; also Fall mushrooms, 4% | 5 | 7.5 min | 50 | 2/3/4 | dash 4 tiles, untouchable, dealing that much Hollow damage to foes you pass through |
| Grave Sight | digging in Fall, 5% | 6 | 12 min | 52 | 8/12/16 tiles | ore, treasure and graves in range glow for 60 s |
| Hollow Helper | killing any night foe, 4% | 10 | 18 min | 56 | 120/240/480 s | a shade double works ONE task (chop, mine, forage or farm) within 4 tiles. It's the weaker early form of the Clone |
| Mirror Bind | **the Hollow King** | 20 | 36 min | 75 | radius 6/8/10 | binds a spirit into the **Clone Mirror**: needed to build it (with Building 100), and its rank sets the clone's work radius. Rank 3 is today's 10. Casting calls the clone to your side |

The Clone Mirror keeps its current build cost (150 wood, 150 stone, 5 of each
gem) and behaviour (`clone_brain`). It now sits at the top of the Hollow
ladder instead of at the end of Building.

Glyph-harvest XP goes by slot in school: 20 / 35 / 60 / 120.

---

## Phase 7: Shrines and the endgame

Each school has a ruined shrine in its home biome. Offering the items below
restores it, which:

- restores the biome (colour, rare spawns ×2, half the night spawns)
- unlocks the school and hands over its **first glyph seed**
- wakes its **boss**
- pays 500 Spiritcraft XP
- makes a 10-tile grove that doubles Sap regen

| Shrine | Biome | Spiritcraft | Offering | Gives | Wakes |
|---|---|---|---|---|---|
| Bloom Shrine | Meadow | 5 | Wood ×20, Berries ×10, Honey ×5, Sap Flask ×3 | Quicken seed | Thornmother |
| Frost Shrine | Snowlands | 20 | Stone ×30, FishMed ×5, Diamond ×4, Sap Flask ×3 | Frostbolt seed | Rimefang |
| Ember Shrine | Pine | 35 | Coal ×15, Copper Bar ×10, Ruby ×4, Sap Flask ×3 | Kindle seed | Cinderhorn |
| Hollow Shrine | Fall | 50 | Mushroom ×10, Gold Bar ×5, Amethyst ×4, Sap Flask ×3 | Shade Step seed | The Hollow King |

**The route** is Bloom → Frost → Ember → Hollow. The shrine levels enforce it.
The boss weaknesses point backwards on purpose:

- Thornmother and Rimefang are weak to Ember, which you can't cast until the
  third shrine. They are steel-and-armour fights the first time and Ember
  rematches later (their glyph seeds keep dropping).
- Cinderhorn is weak to Frost and the Hollow King to Bloom, and you already
  have both by then.

**Healing the Ancient Tree.** The Ancient Tree is the existing tier-3 ancient
giant. To awaken its heart you need all three of these at once:

- all four Heart Shards in your bag
- Spiritcraft 75
- at least one rank-2 spell in every school

Awakening spends the shards and wakes the **Heartwood Warden** (§4.5). Beating
it heals the tree. The heartland's restored state spreads to every biome, and
the ending plays. The ending's content is still to be designed. The rule is
done.

### Pacing check

| Milestone | Roughly |
|---|---|
| First spirit | Logging 5 → a Sap Tap → a Hut (Building 10) → a Meadow night outside the quiet core. The first evening or two |
| Bloom Shrine | Spiritcraft 5 (172 XP): tapping, a spirit or two, some soil. An evening |
| Thornmother | Combat 15, Stone Sword: ~20 hits |
| Frost Shrine | Diamonds from the deep mine, Smithing in the 20s, Herding 30 wool for the Snowlands |
| Ember, then Hollow | the 35-60 band, gold gear, a village of 5-10 spirits |
| Ancient Heart | Spiritcraft 75 (28,754 XP) with Combat around 75: a long-term goal beside the Logging ancient tree (85) and Building 100 |
