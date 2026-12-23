#pragma once

// File-private constants and helpers shared by WorldScene's two
// translation units (world_scene.cpp: logic/input; world_scene_draw.cpp:
// sprites/drawing). Everything here is constexpr or inline - scene
// internals, not a public API. Split out when the drawing half moved to
// its own file.
#include <cstdint>

#include "atlas.h"
#include "core/balance.h"
#include "core/item_db.h"
#include "core/rpg_balance.h"
#include "core/spirits.h"
#include "core/tile.h"
#include "platform/render.h"

namespace scenes {


constexpr float kScreenTilePx = 32.0f; // 16px source sprite * 2x on-screen scale
constexpr float kSpriteScale = 2.0f;

// Atlas sprite for an RPG item (world_scene_rpg.cpp), or -1.
int rpgSpriteForItem(core::ItemId item);
// The world view's size follows the window - use platform::topW()/topH().

// How many tiles either side of the camera can show this frame (one spare
// so sprites slide in rather than pop).
inline int32_t visibleTileRadiusX() {
    return static_cast<int32_t>(platform::topW() / 2.0f / kScreenTilePx) + 2;
}
inline int32_t visibleTileRadiusY() {
    return static_cast<int32_t>(platform::topH() / 2.0f / kScreenTilePx) + 2;
}
constexpr float kMoveTilesPerSecond = 4.0f;
constexpr float kPathSpeedMul = 1.4f; // stone paths are worth building

// Wild-animal request bubble: total frames on screen, the leading slice
// spent on the pop-in droplet, and how long the cow lingers on each item
// of its menu (hay/turnip/fruit) before cycling to the next.
constexpr int kReqBubbleFrames = 140;
constexpr int kReqBubblePopFrames = 8;

// The panel (320x240, the 3DS's old bottom screen) is two full-screen tabs (Inventory/Skills)
// cycled with L/R, plus a small header row naming the current one.
constexpr float kBottomW = 320.0f;
constexpr float kBottomH = 240.0f;
// Tall enough to fit the tab name, the clock, AND a real (not
// postage-stamp) weather icon in the top-right corner. The held item's
// name gets its own full-width line right below the bar - Skills tab
// only; Inventory shows the same info folded into its tool bar row below
// instead (see kToolBarH), which is where that vertical space goes.
constexpr float kTabHeaderH = 32.0f;
constexpr float kHeldLineY = kTabHeaderH + 2.0f;
constexpr float kTabContentY = kTabHeaderH + 24.0f; // Skills tab content start (inside its frame)

// Tan dialog-box frame rings around each tab's content (hollow 9-slices
// pre-composed by prep_assets at exact size, drawn at 2x). Inventory's
// spans everything below the header; Skills' starts below the held-item
// line. Borders are 8px on-screen (10px bottom lip) - the tab layouts
// below are inset to clear them.
constexpr float kFrameInvY = kTabHeaderH;
constexpr float kFrameSkillsY = 46.0f;
constexpr float kFrameBorder = 8.0f;

// Inventory tab's tool bar: one fixed slot per tool kind (see
// core::kToolBarOrder), using the same UI-kit slot frames as the general
// grid below, just smaller - sits right under the header, replacing the
// header's held-item line for this tab (the selected slot's white frame
// already shows what's equipped; a held-item name still prints beside the
// slots for non-tool selections and the Hammer's build-ghost info).
constexpr float kToolBarY = kFrameInvY + kFrameBorder;
constexpr float kToolBarH = 28.0f;
constexpr float kToolSlotPx = 26.0f;
constexpr float kToolBarGap = 2.0f;
constexpr float kToolBarX = 12.0f;
constexpr float kToolBarLabelX = kToolBarX + core::kToolSlots * (kToolSlotPx + kToolBarGap) + 6.0f;

// Inventory tab: 3x8 grid, 36px slots (8*36 = 288, centered inside the
// frame ring), starting right below the tool bar.
constexpr float kSlotPx = 36.0f;
constexpr int kInvCols = 8;
constexpr int kInvRows = 3;
constexpr float kInvGridX = 16.0f;
constexpr float kInvGridY = kToolBarY + kToolBarH;
constexpr float kStatusY = kInvGridY + kInvRows * kSlotPx + 2.0f;
// Room for 32px (2x-scaled) button glyphs above the frame's bottom lip.
constexpr float kHintY = 198.0f;

// Drop/Trash buttons act on the currently equipped slot (grid or tool
// bar) - sit between the status line and the bottom hint row.
constexpr float kDropBtnY = kStatusY + 8.0f;
constexpr float kDropBtnH = 18.0f;
constexpr float kDropBtnX = 168.0f;
constexpr float kDropBtnW = 68.0f;
constexpr float kTrashBtnX = 244.0f;
constexpr float kTrashBtnW = 68.0f;

// Skills tab: one row per skill, each with a full-width XP bar (25px
// keeps all seven inside the frame ring below the held-item line).
constexpr float kSkillRowH = 18.0f; // single-line rows: ten skills fit the frame
constexpr float kSkillBarX = 140.0f;
constexpr float kSkillBarW = 128.0f;

// Chest-transfer layout (36px slots so two 3x8 grids fit).
constexpr float kChestSlotPx = 36.0f;
constexpr float kChestGridX = 16.0f;
constexpr float kChestTopY = 16.0f;
constexpr float kChestBotY = 128.0f;

// Pause menu rows, in world-view pixels.
constexpr float kPauseRowH = 26.0f;
constexpr float kPauseTextScale = 0.62f;
// Autosave cadence while playing (plus on sleep, quit and leaving the page).
constexpr float kAutosaveSec = 60.0f;

// Buildables, ordered by the Building level that unlocks them (the X/Y
// cycle only shows what your level can build, so early on the list is
// short and grows as you level - natural progression).
struct Buildable {
    core::ItemId item;
    core::BuildCost cost;
    int level; // required level in `skill`
    core::Skill skill = core::Skill::Building;
    int blueprint = -1; // >= 0: also needs this rpg::Blueprint taught by a spirit
};
// Spread across the whole 1-100 Building ladder. The working farm loop
// (Coop 8, Barn 22, Mine Shaft 30) stays reachable in a normal playthrough;
// luxury, seasonal, and village pieces climb the long tail.
constexpr Buildable kBuildables[] = {
    // Levels 1-6: the starter kit.
    {core::kItemWorkbench, core::kCostWorkbench, 1},
    {core::kItemCamp, core::kCostCamp, 1},
    {core::kItemFence, core::kCostFence, 1},
    {core::kItemPathDirt, core::kCostPathDirt, 1},
    {core::kItemSign, core::kCostSign, 2},
    {core::kItemRug, core::kCostRug, 2},
    {core::kItemGate, core::kCostGate, 4},
    {core::kItemGateRight, core::kCostGateRight, 4},
    {core::kItemCampfire, core::kCostCampfire, 4},
    {core::kItemJackOLantern, core::kCostJackOLantern, 4},
    {core::kItemChest, core::kCostChest, 6},
    {core::kItemChair, core::kCostChair, 6},
    {core::kItemStool, core::kCostStool, 6},
    // 8-18: paths, poultry, house parts.
    {core::kItemPathPlank, core::kCostPathPlank, 8},
    {core::kItemCoop, core::kCostCoop, 8},
    {core::kItemPath, core::kCostPath, 10},
    {core::kItemBeehive, core::kCostBeehive, 10},
    {core::kItemCandle, core::kCostCandle, 10},
    {core::kItemFloor, core::kCostFloor, 12},
    {core::kItemWall, core::kCostWall, 12},
    {core::kItemDoor, core::kCostDoor, 12},
    {core::kItemBed, core::kCostBed, 15},
    {core::kItemWoodTable, core::kCostTable, 15},
    {core::kItemRoof, core::kCostRoof, 18},
    {core::kItemGravestone, core::kCostGravestone, 18},
    {core::kItemBridge, core::kCostBridge, 18},
    {core::kItemMailbox, core::kCostMailbox, 18},
    // 22-35: husbandry and the mine.
    {core::kItemBarn, core::kCostBarn, 22},
    {core::kItemTrough, core::kCostTrough, 22},
    {core::kItemLamp, core::kCostLamp, 26},
    {core::kItemDresser, core::kCostDresser, 26},
    {core::kItemBench, core::kCostBench, 26},
    {core::kItemMineShaft, core::kCostMineShaft, 30},
    {core::kItemHayBale, core::kCostHayBale, 30},
    {core::kItemWaterTray, core::kCostWaterTray, 30},
    {core::kItemBoat, core::kCostBoat, 35},
    {core::kItemPicnic, core::kCostPicnic, 35},
    {core::kItemRugLong, core::kCostRugLong, 35},
    // 40-60: infrastructure and finery.
    {core::kItemWell, core::kCostWell, 40},
    {core::kItemChestSilver, core::kCostChestSilver, 40},
    // The Clone Mirror's helper is mid-game (it also takes 2 of each
    // deep-mine gem - see buildFromMaterials).
    {core::kItemClone, core::kCostClone, 45},
    {core::kItemRail, core::kCostRail, 46},
    {core::kItemSnowman, core::kCostSnowman, 46},
    {core::kItemXmasTree, core::kCostXmasTree, 52},
    {core::kItemPresent, core::kCostPresent, 52},
    {core::kItemChestGold, core::kCostChestGold, 60},
    // The survival RPG's stations open with the skill that needs them, and
    // the two blueprints with a spirit's lesson (docs/design/rpg.md).
    {core::rpg::kRpgSapTap, core::rpg::kCostSapTap, 5, core::Skill::Logging},
    {core::rpg::kRpgForge, core::rpg::kCostForge, 10, core::Skill::Mining},
    {core::rpg::kRpgCauldron, core::rpg::kCostCauldron, 10, core::Skill::Mycology},
    {core::rpg::kRpgSpiritLantern, core::rpg::kCostSpiritLantern, 1, core::Skill::Building,
     static_cast<int>(core::rpg::Blueprint::SpiritLantern)},
    {core::rpg::kRpgHotSpring, core::rpg::kCostHotSpring, 1, core::Skill::Building,
     static_cast<int>(core::rpg::Blueprint::HotSpring)},
    // The village homes: spirits move in, so they come early.
    {core::kItemHut, core::kCostHut, 10},
    {core::kItemCottage, core::kCostCottage, 25},
    {core::kItemManor, core::kCostManor, 45},
};
constexpr int kBuildableCount = static_cast<int>(sizeof(kBuildables) / sizeof(kBuildables[0]));

// "4W 2S +1 Pumpkin" (short) or "4 Wood 2 Stone +1 Pumpkin" (long).
inline void formatBuildCost(const core::BuildCost& c, bool shortForm, char* out, size_t n) {
    int len = 0;
    out[0] = 0;
    auto put = [&](const char* fmt, int v, const char* name) {
        if (len < static_cast<int>(n)) len += snprintf(out + len, n - len, fmt, v, name);
    };
    if (c.wood > 0 || (c.stone == 0 && c.extraCount == 0)) {
        put(shortForm ? "%d%s" : "%d %s", c.wood, shortForm ? "W" : "Wood");
    }
    if (c.stone > 0) put(len ? (shortForm ? " %d%s" : " %d %s") : (shortForm ? "%d%s" : "%d %s"),
                         c.stone, shortForm ? "S" : "Stone");
    if (c.extraCount > 0) put(len ? " +%d %s" : "%d %s", c.extraCount, core::kItemTable[c.extra].name);
}

// Workbench recipes: every tool except the starter Axe is crafted here.
// Stone comes toolless from digging holes (and hammer-bonking rocks), so
// the stone-costing tools are reachable before owning a Pickaxe.
struct Recipe {
    core::ItemId item;
    core::BuildCost cost;
};
constexpr Recipe kRecipes[] = {
    {core::kItemHammer, {4, 0}},      {core::kItemHoe, {3, 0}},
    {core::kItemPickaxe, {3, 2}},     {core::kItemWateringCan, {2, 3}},
    {core::kItemFishingRod, {5, 0}},
    // Leftover art: the Fine Rod, gated on Fishing (core::rodUnlockLevel).
    {core::kItemFishingRod2, core::kCostRod2},
};
constexpr int kRecipeCount = static_cast<int>(sizeof(kRecipes) / sizeof(kRecipes[0]));

// Visual-only hash for ground variety (grass variants, lily pads) -
// deterministic from coords so the world doesn't shimmer, but never stored.
inline uint32_t visHash(int32_t x, int32_t y) {
    uint32_t h = static_cast<uint32_t>(x) * 0x85EBCA6Bu ^ static_cast<uint32_t>(y) * 0xC2B2AE35u;
    h ^= h >> 13;
    h *= 0x27D4EB2Fu;
    h ^= h >> 16;
    return h;
}

inline int clampTier(uint8_t tier) {
    return tier >= core::kNodeTiers ? core::kNodeTiers - 1 : tier;
}

// Wild blooms: a different scatter of flowers appears on pristine grass
// every 3-hour block - a pure function of (tile, time), so nothing is
// stored until one is picked (picking stamps the tile's timestamp, hiding
// that spot until the next cycle). Returns the flower sprite, or -1.
inline int bloomSpriteAt(const core::Tile& tile, int32_t tx, int32_t ty, int64_t now) {
    if (tile.terrain != core::Terrain::Grass || tile.tilled || tile.hasCrop ||
        tile.decoration != core::Decoration::None || tile.placed != core::Placed::None) {
        return -1;
    }
    uint32_t block = static_cast<uint32_t>(now / core::kBloomBlockSec);
    uint32_t h = visHash(tx + static_cast<int32_t>(block) * 131,
                         ty - static_cast<int32_t>(block) * 57);
    if (h % core::kBloomOneIn != 0) return -1;
    if (tile.timestamp >= static_cast<int64_t>(block) * core::kBloomBlockSec) return -1;
    static const int kFlowers[6] = {atlas_flower_0_idx, atlas_flower_1_idx, atlas_flower_2_idx,
                                    atlas_flower_3_idx, atlas_flower_4_idx, atlas_flower_5_idx};
    return kFlowers[(h / 7) % 6];
}


} // namespace scenes
