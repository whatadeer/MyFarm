#pragma once

#include <cstdint>

#include "core/item_db.h"
#include "core/skills.h"

namespace core {

// Every tunable number in one place. Real-time durations are deliberately
// short (minutes, not hours) so the loop is provable in a play session -
// stretch them here once the pacing feels right.

constexpr int kNodeTiers = 3;

// Per resource-node kind, indexed by tier (0..2). Tiers appear farther from
// spawn (see chunk.cpp) and are procedurally recolored variants of the same
// art - visibly "special" versions that need higher skill to harvest.
struct NodeBalance {
    Skill skill;
    int levelReq[kNodeTiers];
    int xp[kNodeTiers];
    int baseYield[kNodeTiers];
    int32_t respawnSec[kNodeTiers];
};

// Gates span the full 1-100 ladder (the curve caps at 100 - skills.cpp).
// The levelReq/xp here are the MEADOW baselines for trees; the per-biome
// variant tables below override them for tiers 0-1.
constexpr NodeBalance kTreeBalance = {
    Skill::Logging, {1, 12, 65}, {10, 30, 120}, {1, 2, 3}, {480, 720, 960}};
constexpr NodeBalance kRockBalance = {
    Skill::Mining, {1, 25, 50}, {12, 40, 80}, {1, 2, 3}, {600, 900, 1200}};
constexpr NodeBalance kBushBalance = {
    Skill::Foraging, {1, 20, 45}, {8, 30, 60}, {1, 2, 3}, {300, 450, 600}};
// Mushrooms train (and gate on) Mycology, not Foraging - fungus is its
// own discipline, split out in save v13.
constexpr NodeBalance kMushroomBalance = {
    Skill::Mycology, {1, 15, 40}, {6, 26, 55}, {1, 2, 3}, {360, 540, 720}};
// Spider nests (Fall biome): toolless Foraging nodes that give Silk. The
// tier is the nest's size - a wisp of web, an egg sac, the big nest.
constexpr NodeBalance kSpiderNestBalance = {
    Skill::Foraging, {1, 12, 30}, {8, 22, 45}, {1, 2, 3}, {480, 720, 960}};

// Each tree VARIATION is its own unlock: the biome ladder (meadow ->
// birch -> cherry -> pine -> snow) climbs with distance from home, and
// the big trees climb it again. Fruit trees top the Logging ladder.
// Indexed by static_cast<int>(Biome); yield/respawn stay per-tier above.
// The Fall biome (index 5) is as far south as the Snowlands are north,
// so its trees sit on the same rung as the snowy ones.
constexpr int kTreeReqByBiome[6] = {1, 8, 16, 24, 32, 32};      // slim (tier 0)
constexpr int kTreeXpByBiome[6] = {10, 18, 26, 36, 48, 48};
constexpr int kTreeBigReqByBiome[6] = {12, 22, 32, 42, 52, 52}; // big (tier 1)
constexpr int kTreeBigXpByBiome[6] = {30, 44, 58, 74, 92, 92};
constexpr int kTreeFruitReq = 65; // fruit tree (tier 2), any biome
constexpr int kTreeFruitXp = 120;
// The ancient giant (tree tier 3): a 3x3-tile monster from the far
// field, the Logging capstone below the level-100 Clone Mirror era.
constexpr int kTreeAncientReq = 85;
constexpr int kTreeAncientXp = 400;
constexpr int kTreeAncientYield = 8;
inline int treeLevelReq(int tier, int biome) {
    if (tier >= 3) return kTreeAncientReq;
    if (tier == 2) return kTreeFruitReq;
    return tier == 1 ? kTreeBigReqByBiome[biome] : kTreeReqByBiome[biome];
}
inline int treeXp(int tier, int biome) {
    if (tier >= 3) return kTreeAncientXp;
    if (tier == 2) return kTreeFruitXp;
    return tier == 1 ? kTreeBigXpByBiome[biome] : kTreeXpByBiome[biome];
}
// Wild pumpkin/sunflower patches (single tier - clumps in the meadow).
constexpr NodeBalance kWildPatchBalance = {
    Skill::Foraging, {1, 1, 1}, {8, 8, 8}, {1, 1, 1}, {600, 600, 600}};
constexpr int kWildPatchSeedChancePct = 30; // foraging one -> its seed
// Wild plants live on a personal staggered clock (see wildStageAt):
// mostly ripe at any moment, with a scattering of sprouts and
// half-growns cycling through. One phase step per this many seconds.
constexpr int32_t kWildGrowSec = 240;

// Bonus-drop chances, in percent.
constexpr int kSaplingChancePct = 25;      // chopping a tree
constexpr int kOreChancePct[kNodeTiers] = {10, 30, 50}; // mining, by tier
constexpr int kBushSeedChancePct = 30;     // foraging a bush -> a crop seed
constexpr int kDigStoneChancePct = 20;     // digging a hole
constexpr int kTillHayChancePct = 30;      // tilling a Grass tile
constexpr int kAppleChancePct = 60;        // chopping a tier-2 fruit tree

// Which crop seeds a bush of each tier can drop - better bushes teach
// better crops.
constexpr ItemId kSeedPoolT0[] = {kItemWheatSeed, kItemTurnipSeed, kItemCarrotSeed,
                                  kItemRadishSeed};
constexpr ItemId kSeedPoolT1[] = {kItemTomatoSeed, kItemLettuceSeed, kItemCucumberSeed,
                                  kItemCauliflowerSeed, kItemCarrotSeed};
constexpr ItemId kSeedPoolT2[] = {kItemPumpkinSeed, kItemEggplantSeed, kItemBeetrootSeed,
                                  kItemStarfruitSeed, kItemCornSeed, kItemTomatoSeed,
                                  kItemSunflowerSeed};
constexpr int kSeedPoolSizes[kNodeTiers] = {4, 5, 7};

// Wild blooms: flowers pop up on pristine grass, a different scatter
// every 3-hour block (pure function of seed/tile/time - nothing stored).
// Foraging one gives berries, sometimes a seed; the spot stays picked
// until the next bloom cycle via the tile's timestamp.
constexpr int32_t kBloomBlockSec = 10800;
constexpr int kBloomOneIn = 150; // chance per pristine grass tile
constexpr int kXpBloom = 4;
constexpr int kBloomSeedChancePct = 30;

// Toolless fruit picking: standing at a ready fruit tree with anything
// but an Axe equipped lets you take one piece of fruit without felling
// it. Cooldown re-uses the tile's timestamp field (meaningless while the
// tree isn't depleted) so it can't be spammed.
constexpr int32_t kFruitPickCooldownSec = 90;
constexpr int kXpFruitPick = 4;

// Farming XP (gathering XP lives in the node tables above).
constexpr int kXpTill = 2;
constexpr int kXpPlant = 3;

// Herding.
constexpr int kXpTame = 30;
constexpr int kXpCollect = 6;
constexpr int32_t kEggIntervalSec = 300;
constexpr int32_t kMilkIntervalSec = 480;
constexpr int32_t kTruffleIntervalSec = 360; // pig: snuffled mushrooms
constexpr int32_t kAlpacaHayIntervalSec = 420; // alpaca: grazed hay
constexpr int kCoopCapacity = 4;  // chickens per coop
constexpr int kBarnCapacity = 3;  // cows/pigs/alpacas per barn, any mix
constexpr int kCampCatCapacity = 2; // cats lounging at the Camp
inline int tameCapacity(int herdingLevel) { return 1 + herdingLevel; } // total animals

// A freshly tamed animal is a baby; it grows up (and starts producing) on
// real time, like everything else.
constexpr int32_t kBabyGrowSec = 600;

// Chickens tame from Herding 1; cows are for proven herders.
constexpr int kTameCowMinHerding = 12;

// Per-color tastes: each animal variant fancies exactly TWO foods. The
// ask bubble rolls ONE of them to show per refusal - the animal keeps
// the rest of its palate secret - and feeding either one tames it.
// Indexed by the wild animal's variant (0 = the classic free-pack look).
struct AnimalTaste {
    ItemId a;
    ItemId b;
};
constexpr AnimalTaste kChickenTastes[5] = {
    {kItemBerries, kItemWheat},
    {kItemWheat, kItemCarrot},
    {kItemBerries, kItemRadish},
    {kItemCarrot, kItemLettuce},
    {kItemRadish, kItemMushroom},
};
constexpr AnimalTaste kCowTastes[5] = {
    {kItemHay, kItemTurnip},
    {kItemTurnip, kItemApple},
    {kItemHay, kItemPumpkin},
    {kItemOrange, kItemCarrot},
    {kItemPear, kItemCorn},
};
constexpr AnimalTaste kPigTastes[5] = {
    {kItemMushroom, kItemTurnip},
    {kItemCarrot, kItemRadish},
    {kItemBerries, kItemPumpkin},
    {kItemRadish, kItemApple},
    {kItemTurnip, kItemLettuce},
};
constexpr AnimalTaste kAlpacaTastes[2] = {
    {kItemLettuce, kItemCarrot},
    {kItemWheat, kItemCauliflower},
};
constexpr AnimalTaste kCatTastes[3] = {
    {kItemFishSmall, kItemShrimp},
    {kItemFishSmall, kItemClownfish},
    {kItemShrimp, kItemFishMed},
};
// How many of the fancied food a tame consumes.
constexpr int kTameFoodChicken = 3;
constexpr int kTameFoodCow = 2;
constexpr int kTameFoodPig = 2;
constexpr int kTameFoodAlpaca = 2;
constexpr int kTameFoodCat = 2;
// Herding gates per species (chickens are level 1).
constexpr int kTameCatMinHerding = 3;
constexpr int kTamePigMinHerding = 6;
constexpr int kTameAlpacaMinHerding = 18;

// Beehive: produces Honey on its own clock, no animal needed. Collecting
// grants Foraging XP.
constexpr int32_t kHoneyIntervalSec = 420;
constexpr int kXpHoney = 5;

// Fishing: cast (A with the rod on water), wait a random bite delay, then
// hit A inside the catch window. Catch tier is weighted by Fishing level:
// weight_small = 100, weight_med = 12 + 6*level, weight_big = 4*level -
// so early levels are nearly all Minnows and a Lunker needs real levels.
constexpr float kBiteMinSec = 2.0f;
constexpr float kBiteMaxSec = 5.5f;
constexpr float kCatchWindowSec = 1.2f;
constexpr int kXpFish[3] = {8, 16, 30}; // small / med / big
inline void fishWeights(int fishingLevel, int* wSmall, int* wMed, int* wBig) {
    *wSmall = 100;
    *wMed = 12 + 6 * fishingLevel;
    *wBig = 4 * fishingLevel;
}

// Yield bonuses: +1 item per this many levels in the relevant skill.
constexpr int kYieldBonusLevels = 8;
inline int yieldBonus(int level) { return level / kYieldBonusLevels; }

// Sapling planted in a hole matures on the tier-0 tree respawn clock.
constexpr int32_t kSaplingGrowSec = 480;

// Bare dirt (un-tilled beds, filled holes, dug-up paths) heals back to
// grass after this long - the land recovers if you leave it alone.
constexpr int32_t kGrassRegrowSec = 1200;

// Build costs (wood, stone), spent directly from inventory when the
// Hammer places a building - see WorldScene::buildFromMaterials.
struct BuildCost {
    int wood;
    int stone;
    // An optional third ingredient (the Halloween pieces: carving a
    // jack-o'-lantern takes a Pumpkin, candles take Honey for the wax).
    ItemId extra = kItemNone;
    int extraCount = 0;
};
constexpr BuildCost kCostWorkbench = {6, 0}; // wood only - buildable bare-handed
constexpr BuildCost kCostFence = {2, 0};
constexpr BuildCost kCostGate = {3, 0};
constexpr BuildCost kCostGateRight = {3, 0};
constexpr BuildCost kCostPath = {0, 1};
constexpr BuildCost kCostPathDirt = {1, 0};
constexpr BuildCost kCostPathPlank = {1, 0};
constexpr BuildCost kCostRail = {1, 1};
constexpr BuildCost kCostBridge = {3, 0};
constexpr BuildCost kCostCamp = {10, 0};
constexpr BuildCost kCostCoop = {15, 0};
constexpr BuildCost kCostBarn = {20, 8};
constexpr BuildCost kCostChest = {8, 0};
constexpr BuildCost kCostWell = {4, 10};
constexpr BuildCost kCostBeehive = {8, 0};
constexpr BuildCost kCostCampfire = {4, 2};
constexpr BuildCost kCostLamp = {4, 2};
// Halloween decor (Sorry pack). The jack-o'-lantern IS the carving: the
// Hammer turns one Pumpkin into a lit lantern on the spot.
constexpr BuildCost kCostJackOLantern = {0, 0, kItemPumpkin, 1};
constexpr BuildCost kCostCandle = {1, 0, kItemHoney, 1};
constexpr BuildCost kCostGravestone = {0, 4};
// Pumpkin Pie: baked at a Campfire with a Pumpkin in hand (+ Wheat).
constexpr int kPieWheat = 1;
constexpr int kXpBakePie = 12;          // Farming
constexpr int kGhostCandyPct = 50;      // mine ghosts drop Candy this often
constexpr BuildCost kCostChair = {3, 0};
constexpr BuildCost kCostRug = {2, 0};
constexpr BuildCost kCostRugLong = {3, 0};
constexpr BuildCost kCostBed = {8, 0};
constexpr BuildCost kCostTable = {5, 0};
constexpr BuildCost kCostDresser = {6, 0};
constexpr BuildCost kCostStool = {2, 0};
constexpr BuildCost kCostBench = {4, 0};
constexpr BuildCost kCostSign = {2, 0};
constexpr BuildCost kCostMailbox = {3, 1};
// Modular house building: cheap floors, walls in bulk, one nice door.
constexpr BuildCost kCostWall = {3, 0};
constexpr BuildCost kCostRoof = {4, 0};
constexpr BuildCost kCostFloor = {1, 0};
constexpr BuildCost kCostDoor = {4, 0};
constexpr BuildCost kCostXmasTree = {8, 4};
// Village homes - grand endgame builds - and a friend made of snow.
constexpr BuildCost kCostCottage = {30, 10};
constexpr BuildCost kCostHut = {20, 5};
constexpr BuildCost kCostManor = {40, 25};
constexpr BuildCost kCostSnowman = {0, 5};
// Homestead update: animal-area furnishings, waterside decor, presents,
// and the chest upgrade tiers.
constexpr BuildCost kCostTrough = {4, 0};
constexpr BuildCost kCostHayBale = {2, 0};
constexpr BuildCost kCostWaterTray = {2, 2};
constexpr BuildCost kCostBoat = {8, 0};
constexpr BuildCost kCostPicnic = {4, 0};
constexpr BuildCost kCostPresent = {2, 0};
constexpr BuildCost kCostChestSilver = {8, 6};
constexpr BuildCost kCostChestGold = {8, 14};

// Home-interior expansion: growing a Cottage/Hut/Manor room by one full
// column (A on an end wall inside) is a serious construction project.
constexpr BuildCost kCostExpand = {100, 50};

// The Clone Mirror: the mid-game automaton (Building 45). On top of the
// raw materials it takes kCloneGemCount of EACH deep-mine gem (ruby/
// diamond/emerald/amethyst) - the "specialty crystals" that power it.
// Only one clone can exist at a time.
constexpr BuildCost kCostClone = {60, 60};
constexpr int kCloneGemCount = 2;
// Clones you can have at once - a city's worth. Measured in the browser
// with the job board (core/job_board.h): 1000 working clones cost about
// 0.2 ms a frame live, and catching up 2 hours away (~80k jobs) about
// 0.2 s on load.
constexpr int kMaxClones = 1000;
// How the clone works: one action per kCloneWorkSec on jobs within
// kCloneWorkRadius tiles of its work spot (where you last gave it
// orders); yields go into the nearest chest within kCloneChestRadius of
// that spot, or onto the ground beside it.
constexpr float kCloneWorkSec = 2.5f;
constexpr int kCloneWorkRadius = 10;
// Rings around its work spot where a clone piles its haul when no chest
// near the spot has room.
constexpr int kCloneHomePileRing = 3;
constexpr int kCloneChestRadius = 12;
// Time away (app closed, paused, in the mine, asleep) is caught up when
// you're back: one action per kCloneWorkSec plus kCloneCatchUpTravelSec
// of walking, for at most kCloneCatchUpMaxSec of absence and
// kCloneCatchUpMaxActions actions (more than a 21x21 patch can hold).
constexpr float kCloneCatchUpTravelSec = 2.5f;
constexpr int64_t kCloneCatchUpMaxSec = 12 * 60 * 60;
constexpr int kCloneCatchUpMaxActions = 500;

// Building XP per unit of material spent placing something - bigger
// builds teach more. Levels gate the buildable list (see kBuildables).
constexpr int kXpBuildPerMaterial = 2;

// Fishing: rare sunken-treasure catch (needs real skill first).
constexpr int kTreasureChancePct = 5;
constexpr int kTreasureMinLevel = 30;
constexpr int kXpTreasure = 25;

// Rain makes fish bite faster (multiplier on the bite delay).
constexpr float kRainBiteMul = 0.55f;

// --- The Mine (Milestone 3) -------------------------------------------------
constexpr BuildCost kCostMineShaft = {10, 5};
constexpr int kMaxHp = 6; // three hearts, two HP each
constexpr float kAttackCooldownSec = 0.4f;
constexpr float kInvulnSec = 1.0f;
constexpr int kXpKillSlime = 8;
constexpr int kXpKillBat = 6;
// Halloween foes (Sorry pack mobs), from floor 3 down: lil spiders in
// four colors, ghosts that drift through rock, and the rare golden spider
// that runs from you and pays out in ore. Mine-gen odds are per-mille-ish
// shares of the slimes/bats they replace (see mine_gen.cpp).
constexpr int kXpKillSpider = 9;
constexpr int kXpKillGhost = 12;
constexpr int kXpKillGoldSpider = 40;
constexpr int kSpiderFromFloor = 3;      // slimes may be spiders from here
constexpr int kSpiderSharePct = 35;      // of slime spawns
constexpr int kGoldSpiderFromFloor = 4;
constexpr int kGoldSpiderSharePct = 6;   // of spider spawns
constexpr int kGhostFromFloor = 5;       // bats may be ghosts from here
constexpr int kGhostSharePct = 40;       // of bat spawns
constexpr int kSpiderSilkPct = 55;       // a spider drops Silk this often
constexpr int kGoldSpiderPotionPct = 35; // else it drops 1 Ore (scene adds 2)
constexpr int kGoldSpiderBonusOre = 2;
// Fall-biome overworld critters (core/critters): share of spawns there.
constexpr int kMouseFallPct = 35;  // harmless field mice, any hour
constexpr int kGhostNightPct = 30; // harmless drifting ghosts, night only

// --- Leftover Sprout Lands art: mine decor (core/mine_decor) ---------------
// Draw-time cosmetic scatter, hashed from (floor, x, y) - no RNG draws, so
// mine layouts stay byte-identical. Deep floors (kMineDeepFloor+) use the
// pack's darker ground and lean toward ore crates.
constexpr int kMineDeepFloor = 5;
constexpr int kMineDeepestFloor = 10; // tier 2: bare pits, heavier gloom
constexpr int kMinePropOneIn = 29; // open floor cell carries a prop
constexpr int kMineBrickDecorOneIn = 12; // brick face: 1 gate + 1 carving per N
constexpr int kMineRockGateOneIn = 40;  // boulder face: a sealed barred gate

// --- Leftover Sprout Lands art: Snowlands winter treats ----------------------
// Foraging a bush in the Snowlands sometimes turns up a Candy Cane; at a
// Campfire, Wheat in hand bakes Gingerbread (+Honey) and Milk in hand
// brews Hot Cocoa (+Honey). All three heal in the mine like other food.
constexpr int kCandyCaneSnowBushPct = 25;
constexpr int kGingerbreadWheat = 2;
constexpr int kGingerbreadHoney = 1;
constexpr int kCocoaHoney = 1;
constexpr int kXpWinterTreat = 10; // Farming
constexpr int kHealCandyCane = 1;
constexpr int kHealGingerbread = 3;
constexpr int kHealCocoa = 3;

// --- Leftover Sprout Lands art: the big pond fish ------------------------
// One ambient-fish spawn in N is a big fish circling in place (Ocean
// Pack "big fish 2 swimming in cirkels") - picked from the SAME RNG draw
// that already chose small vs. medium, so the stream is unchanged.
constexpr int kBigFishOneIn = 12;

// --- Leftover Sprout Lands art: the Fine Rod (fishing_rod_2) -------------
// Crafted at the Workbench once Fishing reaches kRod2FishingLevel; fish
// bite faster on it (the bite delay is scaled by kRod2BiteMul, on top of
// rain's kRainBiteMul). It takes the plain rod's tool-bar slot.
constexpr int kRod2FishingLevel = 20;
constexpr float kRod2BiteMul = 0.6f;
constexpr BuildCost kCostRod2 = {6, 2, kItemOre, 2};

// --- Sprinting & stamina (save v12) -----------------------------------
// Circle Pad pushed to its rim = sprint; the D-Pad always walks. On land
// it trains Athletics (levels grow the pool), in open water it's a fast
// swim that trains Swimming (levels cut the swim drain).
constexpr float kRunStickThreshold = 0.88f; // fraction of full deflection
constexpr float kRunSpeedMul = 1.55f;
constexpr float kSwimSprintMul = 1.7f; // hard swim ~= 3 tiles/s, still slower than walking
constexpr float kStaminaBase = 100.0f;
constexpr float kStaminaPerAthleticsLevel = 8.0f;
constexpr float kRunStaminaPerSec = 10.0f;  // ~10s of sprint at level 1
constexpr float kSwimStaminaPerSec = 14.0f; // water is harder work
constexpr float kSwimDrainCutPerLevel = 0.03f; // per Swimming level above 1...
constexpr float kSwimDrainFloor = 0.4f;        // ...down to this fraction
constexpr float kStaminaRegenPerSec = 14.0f;
constexpr float kStaminaRegenSwimMul = 0.5f; // treading water recovers slower
constexpr float kExhaustRecoverFrac = 0.25f; // winded until refilled to this
constexpr float kSprintXpPerSec = 1.5f;      // Athletics or Swimming trickle

} // namespace core
