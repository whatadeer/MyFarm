// Drawing half of WorldScene: sprite pickers and every draw* method.
// Split from world_scene.cpp purely for navigability - same class, two
// translation units. Shared file-scope constants/helpers live in
// scenes/world_scene_internal.h; logic, input, and executors stay in
// world_scene.cpp.
#include "scenes/world_scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "atlas.h"
#include "core/clone_brain.h"
#include "core/balance.h"
#include "core/clock.h"
#include "core/crop.h"
#include "core/daylight.h"
#include "core/fishing.h"
#include "core/growth_timer.h"
#include "core/house_art.h"
#include "core/interior.h"
#include "core/mine_decor.h"
#include "core/mine_gen.h"
#include "core/wall_autotile.h"
#include "platform/audio.h"
#include "platform/input.h"
#include "scenes/world_scene_internal.h"

namespace scenes {

// --- Sprites ------------------------------------------------------------------

int WorldScene::playerSprite() const {
    static const int kActs[4][2] = {
        {atlas_act_down_0_idx, atlas_act_down_1_idx},
        {atlas_act_up_0_idx, atlas_act_up_1_idx},
        {atlas_act_left_0_idx, atlas_act_left_1_idx},
        {atlas_act_right_0_idx, atlas_act_right_1_idx},
    };
    static const int kWalk[4][4] = {
        {atlas_player_down_0_idx, atlas_player_down_1_idx, atlas_player_down_2_idx, atlas_player_down_3_idx},
        {atlas_player_up_0_idx, atlas_player_up_1_idx, atlas_player_up_2_idx, atlas_player_up_3_idx},
        {atlas_player_left_0_idx, atlas_player_left_1_idx, atlas_player_left_2_idx, atlas_player_left_3_idx},
        {atlas_player_right_0_idx, atlas_player_right_1_idx, atlas_player_right_2_idx, atlas_player_right_3_idx},
    };
    static const int kSwim[4][2] = {
        {atlas_swim_down_0_idx, atlas_swim_down_1_idx},
        {atlas_swim_up_0_idx, atlas_swim_up_1_idx},
        {atlas_swim_left_0_idx, atlas_swim_left_1_idx},
        {atlas_swim_right_0_idx, atlas_swim_right_1_idx},
    };
    // Tool-matched action poses. Hoe/axe/watering are the sheet's baked
    // sets; hammer/pickaxe/rod are prep-time paperdoll composites (tool
    // icon on the toolless base); everything else swings empty-handed.
    // Adding new equipment = one EQUIP_TOOLS line in prep_assets.py plus
    // one case here.
    static const int kActsAxe[4][2] = {
        {atlas_act_axe_down_0_idx, atlas_act_axe_down_1_idx},
        {atlas_act_axe_up_0_idx, atlas_act_axe_up_1_idx},
        {atlas_act_axe_left_0_idx, atlas_act_axe_left_1_idx},
        {atlas_act_axe_right_0_idx, atlas_act_axe_right_1_idx},
    };
    static const int kActsWater[4][2] = {
        {atlas_act_water_down_0_idx, atlas_act_water_down_1_idx},
        {atlas_act_water_up_0_idx, atlas_act_water_up_1_idx},
        {atlas_act_water_left_0_idx, atlas_act_water_left_1_idx},
        {atlas_act_water_right_0_idx, atlas_act_water_right_1_idx},
    };
    static const int kActsBase[4][2] = {
        {atlas_act_base_down_0_idx, atlas_act_base_down_1_idx},
        {atlas_act_base_up_0_idx, atlas_act_base_up_1_idx},
        {atlas_act_base_left_0_idx, atlas_act_base_left_1_idx},
        {atlas_act_base_right_0_idx, atlas_act_base_right_1_idx},
    };
    static const int kActsHammer[4][2] = {
        {atlas_act_hammer_down_0_idx, atlas_act_hammer_down_1_idx},
        {atlas_act_hammer_up_0_idx, atlas_act_hammer_up_1_idx},
        {atlas_act_hammer_left_0_idx, atlas_act_hammer_left_1_idx},
        {atlas_act_hammer_right_0_idx, atlas_act_hammer_right_1_idx},
    };
    static const int kActsPick[4][2] = {
        {atlas_act_pick_down_0_idx, atlas_act_pick_down_1_idx},
        {atlas_act_pick_up_0_idx, atlas_act_pick_up_1_idx},
        {atlas_act_pick_left_0_idx, atlas_act_pick_left_1_idx},
        {atlas_act_pick_right_0_idx, atlas_act_pick_right_1_idx},
    };
    static const int kActsRod[4][2] = {
        {atlas_act_rod_down_0_idx, atlas_act_rod_down_1_idx},
        {atlas_act_rod_up_0_idx, atlas_act_rod_up_1_idx},
        {atlas_act_rod_left_0_idx, atlas_act_rod_left_1_idx},
        {atlas_act_rod_right_0_idx, atlas_act_rod_right_1_idx},
    };
    // Dedicated rod-out waiting pose while the line is in the water
    // (Ocean-pack fishing sheets; the cast swing itself is act_rod).
    static const int kFishWait[4][2] = {
        {atlas_fishwait_down_0_idx, atlas_fishwait_down_1_idx},
        {atlas_fishwait_up_0_idx, atlas_fishwait_up_1_idx},
        {atlas_fishwait_left_0_idx, atlas_fishwait_left_1_idx},
        {atlas_fishwait_right_0_idx, atlas_fishwait_right_1_idx},
    };
    int dir = static_cast<int>(state_->facing);
    if (swimming_ && mineFloor_ == 0) {
        return kSwim[dir][(animFrame_ / 12) % 2];
    }
    if (fishing_.state != 0) {
        return kFishWait[dir][(animFrame_ / 16) % 2];
    }
    if (actionTimer_ > 0) {
        const int(*set)[2];
        switch (selectedStack().item) {
            case core::kItemHoe: set = kActs; break;
            case core::kItemAxe: set = kActsAxe; break;
            case core::kItemPickaxe: set = kActsPick; break;
            case core::kItemHammer: set = kActsHammer; break;
            case core::kItemFishingRod:
            case core::kItemFishingRod2: set = kActsRod; break;
            case core::kItemWateringCan:
            case core::kItemWateringCanFull: set = kActsWater; break;
            default: set = kActsBase; break;
        }
        return set[dir][actionTimer_ > 10 ? 0 : 1];
    }
    if (moving_) {
        return kWalk[dir][2 + (animFrame_ / 8) % 2];
    }
    return kWalk[dir][(animFrame_ / 32) % 2];
}

int WorldScene::spriteForCropStage(uint8_t speciesId, int stage, bool watered) {
    // Watered twins: same art with the soil mound darkened wet (generated
    // by prep_assets.py's wetten(), mirroring the pack's own watered set).
    static const int kStagesW[core::kCropSpeciesCount][4] = {
        {atlas_crop_wheat_0w_idx, atlas_crop_wheat_1w_idx, atlas_crop_wheat_2w_idx, atlas_crop_wheat_3w_idx},
        {atlas_crop_turnip_0w_idx, atlas_crop_turnip_1w_idx, atlas_crop_turnip_2w_idx, atlas_crop_turnip_3w_idx},
        {atlas_crop_carrot_0w_idx, atlas_crop_carrot_1w_idx, atlas_crop_carrot_2w_idx, atlas_crop_carrot_3w_idx},
        {atlas_crop_tomato_0w_idx, atlas_crop_tomato_1w_idx, atlas_crop_tomato_2w_idx, atlas_crop_tomato_3w_idx},
        {atlas_crop_pumpkin_0w_idx, atlas_crop_pumpkin_1w_idx, atlas_crop_pumpkin_2w_idx, atlas_crop_pumpkin_3w_idx},
        {atlas_crop_cauliflower_0w_idx, atlas_crop_cauliflower_1w_idx, atlas_crop_cauliflower_2w_idx, atlas_crop_cauliflower_3w_idx},
        {atlas_crop_eggplant_0w_idx, atlas_crop_eggplant_1w_idx, atlas_crop_eggplant_2w_idx, atlas_crop_eggplant_3w_idx},
        {atlas_crop_lettuce_0w_idx, atlas_crop_lettuce_1w_idx, atlas_crop_lettuce_2w_idx, atlas_crop_lettuce_3w_idx},
        {atlas_crop_radish_0w_idx, atlas_crop_radish_1w_idx, atlas_crop_radish_2w_idx, atlas_crop_radish_3w_idx},
        {atlas_crop_beetroot_0w_idx, atlas_crop_beetroot_1w_idx, atlas_crop_beetroot_2w_idx, atlas_crop_beetroot_3w_idx},
        {atlas_crop_starfruit_0w_idx, atlas_crop_starfruit_1w_idx, atlas_crop_starfruit_2w_idx, atlas_crop_starfruit_3w_idx},
        {atlas_crop_cucumber_0w_idx, atlas_crop_cucumber_1w_idx, atlas_crop_cucumber_2w_idx, atlas_crop_cucumber_3w_idx},
        {atlas_crop_corn_0w_idx, atlas_crop_corn_1w_idx, atlas_crop_corn_2w_idx, atlas_crop_corn_3w_idx},
        {atlas_crop_sunflower_0w_idx, atlas_crop_sunflower_1w_idx, atlas_crop_sunflower_2w_idx, atlas_crop_sunflower_3w_idx},
    };
    static const int kStages[core::kCropSpeciesCount][4] = {
        {atlas_crop_wheat_0_idx, atlas_crop_wheat_1_idx, atlas_crop_wheat_2_idx, atlas_crop_wheat_3_idx},
        {atlas_crop_turnip_0_idx, atlas_crop_turnip_1_idx, atlas_crop_turnip_2_idx, atlas_crop_turnip_3_idx},
        {atlas_crop_carrot_0_idx, atlas_crop_carrot_1_idx, atlas_crop_carrot_2_idx, atlas_crop_carrot_3_idx},
        {atlas_crop_tomato_0_idx, atlas_crop_tomato_1_idx, atlas_crop_tomato_2_idx, atlas_crop_tomato_3_idx},
        {atlas_crop_pumpkin_0_idx, atlas_crop_pumpkin_1_idx, atlas_crop_pumpkin_2_idx, atlas_crop_pumpkin_3_idx},
        {atlas_crop_cauliflower_0_idx, atlas_crop_cauliflower_1_idx, atlas_crop_cauliflower_2_idx, atlas_crop_cauliflower_3_idx},
        {atlas_crop_eggplant_0_idx, atlas_crop_eggplant_1_idx, atlas_crop_eggplant_2_idx, atlas_crop_eggplant_3_idx},
        {atlas_crop_lettuce_0_idx, atlas_crop_lettuce_1_idx, atlas_crop_lettuce_2_idx, atlas_crop_lettuce_3_idx},
        {atlas_crop_radish_0_idx, atlas_crop_radish_1_idx, atlas_crop_radish_2_idx, atlas_crop_radish_3_idx},
        {atlas_crop_beetroot_0_idx, atlas_crop_beetroot_1_idx, atlas_crop_beetroot_2_idx, atlas_crop_beetroot_3_idx},
        {atlas_crop_starfruit_0_idx, atlas_crop_starfruit_1_idx, atlas_crop_starfruit_2_idx, atlas_crop_starfruit_3_idx},
        {atlas_crop_cucumber_0_idx, atlas_crop_cucumber_1_idx, atlas_crop_cucumber_2_idx, atlas_crop_cucumber_3_idx},
        {atlas_crop_corn_0_idx, atlas_crop_corn_1_idx, atlas_crop_corn_2_idx, atlas_crop_corn_3_idx},
        {atlas_crop_sunflower_0_idx, atlas_crop_sunflower_1_idx, atlas_crop_sunflower_2_idx, atlas_crop_sunflower_3_idx},
    };
    if (speciesId >= core::kCropSpeciesCount) speciesId = 0;
    if (stage < 0) stage = 0;
    if (stage > 3) stage = 3;
    return watered ? kStagesW[speciesId][stage] : kStages[speciesId][stage];
}

int WorldScene::spriteForItem(core::ItemId item) {
    switch (item) {
        case core::kItemHoe: return atlas_tool_hoe_idx;
        case core::kItemAxe: return atlas_tool_axe_idx;
        case core::kItemPickaxe: return atlas_tool_pickaxe_idx;
        case core::kItemHammer: return atlas_tool_hammer_idx;
        case core::kItemWateringCan: return atlas_tool_watering_can_idx;
        case core::kItemWateringCanFull: return atlas_tool_watering_can_full_idx;
        case core::kItemFishingRod: return atlas_tool_rod_idx;
        case core::kItemFishingRod2: return atlas_tool_rod2_idx;
        case core::kItemWheatSeed: return atlas_crop_wheat_seed_idx;
        case core::kItemWheat: return atlas_crop_wheat_harvested_idx;
        case core::kItemTurnipSeed: return atlas_crop_turnip_seed_idx;
        case core::kItemTurnip: return atlas_crop_turnip_harvested_idx;
        case core::kItemCarrotSeed: return atlas_crop_carrot_seed_idx;
        case core::kItemCarrot: return atlas_crop_carrot_harvested_idx;
        case core::kItemTomatoSeed: return atlas_crop_tomato_seed_idx;
        case core::kItemTomato: return atlas_crop_tomato_harvested_idx;
        case core::kItemPumpkinSeed: return atlas_crop_pumpkin_seed_idx;
        case core::kItemPumpkin: return atlas_crop_pumpkin_harvested_idx;
        case core::kItemWood: return atlas_item_wood_idx;
        case core::kItemStone: return atlas_item_stone_idx;
        case core::kItemOre: return atlas_item_ore_idx;
        case core::kItemSapling: return atlas_item_sapling_idx;
        case core::kItemBerries: return atlas_item_berries_idx;
        case core::kItemMushroom: return atlas_prop_mushroom_idx;
        case core::kItemHay: return atlas_item_hay_idx;
        case core::kItemApple: return atlas_item_apple_idx;
        case core::kItemEgg: return atlas_item_egg_idx;
        case core::kItemMilk: return atlas_item_milk_idx;
        case core::kItemHoney: return atlas_item_honey_idx;
        case core::kItemFishSmall: return atlas_item_fish_small_idx;
        case core::kItemFishMed: return atlas_item_fish_med_idx;
        case core::kItemFishBig: return atlas_item_fish_big_idx;
        case core::kItemFence: return atlas_at_fence_0_idx;
        case core::kItemRoof: return atlas_roof_m_idx;
        case core::kItemGate: return atlas_place_gate_l_idx;
        case core::kItemGateRight: return atlas_place_gate_r_idx;
        case core::kItemPath: return atlas_tile_path_idx;
        case core::kItemPathDirt: return atlas_at_path_15_idx;
        case core::kItemPathPlank: return atlas_path_planks_idx;
        case core::kItemRail: return atlas_rail_h_idx;
        case core::kItemFloor: return atlas_at_floor_15_idx;
        case core::kItemBridge: return atlas_tile_bridge_idx;
        case core::kItemCamp: return atlas_place_camp_idx;
        case core::kItemCoop: return atlas_place_coop_idx;
        case core::kItemBarn: return atlas_place_barn_idx;
        case core::kItemChest: return atlas_chest_oak_idx;
        case core::kItemWell: return atlas_place_well_idx;
        case core::kItemBeehive: return atlas_place_beehive_idx;
        case core::kItemCampfire: return atlas_place_campfire_idx;
        case core::kItemLamp: return atlas_place_lamp_idx;
        case core::kItemChair: return atlas_chair_0_idx;
        case core::kItemRug: return atlas_rug_s_0_idx;
        case core::kItemRugLong: return atlas_rug_l_0_idx;
        case core::kItemBed: return atlas_bed_0_idx;
        case core::kItemWoodTable: return atlas_table_w0_idx;
        case core::kItemDresser: return atlas_dresser_w0_idx;
        case core::kItemStool: return atlas_stool_w0_idx;
        case core::kItemBench: return atlas_bench_w0_idx;
        case core::kItemWorkbench: return atlas_place_workbench_idx;
        case core::kItemSign: return atlas_place_sign_idx;
        case core::kItemMailbox: return atlas_place_mailbox_idx;
        case core::kItemCoal: return atlas_item_coal_idx;
        case core::kItemRuby: return atlas_item_ruby_idx;
        case core::kItemDiamond: return atlas_item_diamond_idx;
        case core::kItemEmerald: return atlas_item_emerald_idx;
        case core::kItemAmethyst: return atlas_item_amethyst_idx;
        case core::kItemPotion: return atlas_item_potion_idx;
        case core::kItemMineShaft: return atlas_place_mineshaft_idx;
        case core::kItemOrange: return atlas_item_orange_idx;
        case core::kItemPear: return atlas_item_pear_idx;
        case core::kItemPeach: return atlas_item_peach_idx;
        case core::kItemCauliflowerSeed: return atlas_crop_cauliflower_seed_idx;
        case core::kItemCauliflower: return atlas_crop_cauliflower_harvested_idx;
        case core::kItemEggplantSeed: return atlas_crop_eggplant_seed_idx;
        case core::kItemEggplant: return atlas_crop_eggplant_harvested_idx;
        case core::kItemLettuceSeed: return atlas_crop_lettuce_seed_idx;
        case core::kItemLettuce: return atlas_crop_lettuce_harvested_idx;
        case core::kItemRadishSeed: return atlas_crop_radish_seed_idx;
        case core::kItemRadish: return atlas_crop_radish_harvested_idx;
        case core::kItemBeetrootSeed: return atlas_crop_beetroot_seed_idx;
        case core::kItemBeetroot: return atlas_crop_beetroot_harvested_idx;
        case core::kItemStarfruitSeed: return atlas_crop_starfruit_seed_idx;
        case core::kItemStarfruit: return atlas_crop_starfruit_harvested_idx;
        case core::kItemCucumberSeed: return atlas_crop_cucumber_seed_idx;
        case core::kItemCucumber: return atlas_crop_cucumber_harvested_idx;
        case core::kItemCornSeed: return atlas_crop_corn_seed_idx;
        case core::kItemCorn: return atlas_crop_corn_harvested_idx;
        case core::kItemShrimp: return atlas_item_shrimp_idx;
        case core::kItemClownfish: return atlas_item_clownfish_idx;
        case core::kItemSnail: return atlas_item_snail_idx;
        case core::kItemCrab: return atlas_item_crab_idx;
        case core::kItemSeahorse: return atlas_item_seahorse_idx;
        case core::kItemOctopus: return atlas_item_octopus_idx;
        case core::kItemLobster: return atlas_item_lobster_idx;
        case core::kItemRay: return atlas_item_ray_idx;
        case core::kItemTurtle: return atlas_item_turtle_idx;
        case core::kItemCottage: return atlas_place_cottage_idx;
        case core::kItemHut: return atlas_place_hut_idx;
        case core::kItemManor: return atlas_place_manor_idx;
        case core::kItemSnowman: return atlas_place_snowman_idx;
        case core::kItemTrough: return atlas_place_trough_idx;
        case core::kItemHayBale: return atlas_place_haybale_idx;
        case core::kItemWaterTray: return atlas_watertray_2_idx;
        case core::kItemBoat: return atlas_place_boat_idx;
        case core::kItemPicnic: return atlas_place_picnic_idx;
        case core::kItemPresent: return atlas_place_present_0_idx;
        case core::kItemChestSilver: return atlas_chest_silver_idx;
        case core::kItemChestGold: return atlas_chest_gold_idx;
        case core::kItemClone: return atlas_player_down_0_idx;
        case core::kItemSunflowerSeed: return atlas_crop_sunflower_seed_idx;
        case core::kItemSunflower: return atlas_crop_sunflower_harvested_idx;
        case core::kItemSilk: return atlas_item_silk_idx;
        case core::kItemJackOLantern: return atlas_jack_icon_idx;
        case core::kItemCandle: return atlas_candle_1_idx;
        case core::kItemGravestone: return atlas_grave_0_idx;
        case core::kItemCandy: return atlas_treat_candy_idx;
        case core::kItemPumpkinPie: return atlas_treat_pie_idx;
        case core::kItemCandyCane: return atlas_item_candycane_idx;
        case core::kItemGingerbread: return atlas_item_gingerbread_idx;
        case core::kItemCocoa: return atlas_item_cocoa_idx;
        default: {
            int rpg = rpgSpriteForItem(item);
            return rpg >= 0 ? rpg : atlas_tile_grass_0_idx;
        }
    }
}

float WorldScene::iconScaleForItem(core::ItemId item) {
    switch (item) {
        case core::kItemCamp:
        case core::kItemCoop:
        case core::kItemBarn:
            return 0.8f; // 48px source in a 40px slot
        case core::kItemChest:
        case core::kItemRugLong:
        case core::kItemWell:
        case core::kItemBeehive:
        case core::kItemMailbox: // 16x32 - scale by its tall side
        case core::kItemWall:
        case core::kItemDoor:
        case core::kItemRoof:
        case core::kItemChair:
        case core::kItemBed:
        case core::kItemWoodTable:
        case core::kItemDresser:
        case core::kItemStool:
        case core::kItemBench:
        case core::kItemWorkbench:
        case core::kItemMineShaft:
            return 1.2f; // 32px source
        case core::kItemXmasTree:
            return 0.6f; // 48x64 source
        case core::kItemChestSilver:
        case core::kItemChestGold:
            return 1.2f; // 32px source
        case core::kItemWaterTray:
            return 1.2f; // 32x16 - scale by its wide side
        case core::kItemBoat:
        case core::kItemPicnic:
            return 0.8f; // 48px-wide sources
        case core::kItemCottage:
        case core::kItemHut:
            return 0.55f; // 64x64 source
        case core::kItemManor:
            return 0.4f; // 96x80 source
        case core::kItemSnowman:
            return 1.1f; // 16x32 source
        case core::kItemClone:
            return 1.5f; // 24x24 player frame
        default:
            return 2.0f; // 16px source
    }
}

void WorldScene::footprintOffsetForItem(core::ItemId item, float* offX, float* offY) {
    switch (item) {
        case core::kItemCamp:
        case core::kItemCoop:
        case core::kItemBarn:
            *offX = -32.0f;
            *offY = -64.0f;
            break;
        case core::kItemChest:
        case core::kItemChestSilver:
        case core::kItemChestGold:
        case core::kItemWell:
        case core::kItemBeehive:
        case core::kItemMineShaft:
            *offX = -16.0f;
            *offY = -32.0f;
            break;
        case core::kItemBoat:
            // 48x16 canvas, bottom-centered on the anchor tile.
            *offX = -32.0f;
            *offY = 0.0f;
            break;
        case core::kItemPicnic:
            // 48x32 spread, anchor tile at its south-center.
            *offX = -32.0f;
            *offY = -32.0f;
            break;
        case core::kItemWaterTray:
            // 32x16 - sits flush, spilling onto the east tile.
            *offX = 0.0f;
            *offY = 0.0f;
            break;
        case core::kItemMailbox:
        case core::kItemWall:
        case core::kItemDoor:
        case core::kItemRoof:
        case core::kItemChair:
        case core::kItemBed:
        case core::kItemWoodTable:
        case core::kItemDresser:
        case core::kItemStool:
        case core::kItemBench:
        case core::kItemWorkbench:
            *offX = 0.0f;
            *offY = -32.0f;
            break;
        case core::kItemXmasTree:
            *offX = -32.0f;
            *offY = -96.0f;
            break;
        // Village houses (step 7e): the door-less bodies are cropped to
        // their opaque box; these put them where the placed house draws.
        case core::kItemCottage:
            *offX = -40.0f;
            *offY = -92.0f;
            break;
        case core::kItemHut:
            *offX = -40.0f;
            *offY = -74.0f;
            break;
        case core::kItemManor:
            *offX = -68.0f;
            *offY = -112.0f;
            break;
        case core::kItemSnowman:
            *offX = 0.0f;
            *offY = -32.0f;
            break;
        default:
            *offX = 0.0f;
            *offY = 0.0f;
            break;
    }
}

// --- Drawing ------------------------------------------------------------------

void WorldScene::draw(const platform::Renderer& renderer) const {
    if (!state_) return;

    if (paused_) {
        drawPauseMenu(renderer);
        return;
    }

    char aLbl[24], bLbl[24];
    contextPrompts(aLbl, sizeof(aLbl), bLbl, sizeof(bLbl));
    for (int eye = 0; eye < renderer.eyeCount(); eye++) {
        if (mineFloor_ > 0) {
            renderer.beginTop(eye, platform::rgba(0x14, 0x0e, 0x0c, 0xFF));
            drawMine(renderer, eye);
            drawStaminaBar(renderer, eye, drawVitals(renderer, eye, true));
        } else {
            renderer.beginTop(eye, platform::rgba(0x30, 0x40, 0x20, 0xFF));
            drawWorld(renderer, eye);
            drawNight(renderer, eye);
            if (buildModeActive()) drawBuildGhost(renderer, eye);
            else drawSeedGhost(renderer, eye);
            drawPromptBar(renderer, eye, aLbl, bLbl);
            drawStaminaBar(renderer, eye, drawVitals(renderer, eye, boss_.active || !night_.empty()));
            if (chestOpen_) drawChestPeek(renderer, eye);
        }
    }
    if (chestOpen_) {
        drawChestUi(renderer);
    } else if (craftOpen_) {
        drawCraftUi(renderer);
    } else {
        drawHud(renderer);
    }
}

namespace {

// core/wall_autotile's view of the mine grid: open = not a wall kind
// (1 = boulder, 6 = brick); out of bounds reads as solid rock, so the map
// border draws as thick mountain exactly as before.
struct WallOpenCtx {
    const uint8_t* cells;
    int32_t w, h;
};
bool wallOpenAt(const void* ctxp, int32_t x, int32_t y) {
    const WallOpenCtx* c = static_cast<const WallOpenCtx*>(ctxp);
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return false;
    uint8_t k = c->cells[y * c->w + x];
    return k != 1 && k != 6;
}

// Role -> atlas sprite for either kit. The brick kit is the boulder layout
// ten sheet rows up (see tools/prep_assets.py), so every role has a twin.
int wallSpriteFor(core::wallauto::Role role, bool brick) {
    using Role = core::wallauto::Role;
    static const int kDWall[16] = {
        atlas_at_dwall_0_idx,  atlas_at_dwall_1_idx,  atlas_at_dwall_2_idx,
        atlas_at_dwall_3_idx,  atlas_at_dwall_4_idx,  atlas_at_dwall_5_idx,
        atlas_at_dwall_6_idx,  atlas_at_dwall_7_idx,  atlas_at_dwall_8_idx,
        atlas_at_dwall_9_idx,  atlas_at_dwall_10_idx, atlas_at_dwall_11_idx,
        atlas_at_dwall_12_idx, atlas_at_dwall_13_idx, atlas_at_dwall_14_idx,
        atlas_at_dwall_15_idx};
    static const int kBWall[16] = {
        atlas_at_bwall_0_idx,  atlas_at_bwall_1_idx,  atlas_at_bwall_2_idx,
        atlas_at_bwall_3_idx,  atlas_at_bwall_4_idx,  atlas_at_bwall_5_idx,
        atlas_at_bwall_6_idx,  atlas_at_bwall_7_idx,  atlas_at_bwall_8_idx,
        atlas_at_bwall_9_idx,  atlas_at_bwall_10_idx, atlas_at_bwall_11_idx,
        atlas_at_bwall_12_idx, atlas_at_bwall_13_idx, atlas_at_bwall_14_idx,
        atlas_at_bwall_15_idx};
    if (role <= Role::W15) return (brick ? kBWall : kDWall)[static_cast<int>(role)];
    switch (role) {
        case Role::R0: return brick ? atlas_btop_s_idx : atlas_dtop_s_idx;
        case Role::R1: return brick ? atlas_bcap_m_idx : atlas_dcap_m_idx;
        case Role::R2: return brick ? atlas_btop_se_idx : atlas_dtop_se_idx;
        case Role::R2W: return brick ? atlas_btop_se_w_idx : atlas_dtop_se_w_idx;
        case Role::R3: return brick ? atlas_bcap_e_idx : atlas_dcap_e_idx;
        case Role::R8: return brick ? atlas_btop_sw_idx : atlas_dtop_sw_idx;
        case Role::R8J: return brick ? atlas_btop_sw_j_idx : atlas_dtop_sw_j_idx;
        case Role::R9: return brick ? atlas_bcap_w_idx : atlas_dcap_w_idx;
        case Role::RcapL: return brick ? atlas_bcap_l_idx : atlas_dcap_l_idx;
        case Role::RcapM: return brick ? atlas_bcap_m_idx : atlas_dcap_m_idx;
        case Role::RcapR: return brick ? atlas_bcap_r_idx : atlas_dcap_r_idx;
        case Role::Fcl: return brick ? atlas_bface_cl_idx : atlas_dface_cl_idx;
        case Role::Fcr: return brick ? atlas_bface_cr_idx : atlas_dface_cr_idx;
        case Role::FaceBoth: return brick ? atlas_bface_cb_idx : atlas_dface_cb_idx;
        // ccne/kse and ccnw/ksw are the same tile under two names (corner cap
        // vs bottom corner), exactly as in the lab's mapping.
        case Role::Ccne: case Role::Kse:
            return brick ? atlas_bcorner_se_idx : atlas_dcorner_se_idx;
        case Role::Ccnw: case Role::Ksw:
            return brick ? atlas_bcorner_sw_idx : atlas_dcorner_sw_idx;
        case Role::Ccne2: return brick ? atlas_btop_se2_idx : atlas_dtop_se2_idx;
        case Role::Ccnw2: return brick ? atlas_btop_sw2_idx : atlas_dtop_sw2_idx;
        case Role::CapBoth: case Role::Ks2:
            return brick ? atlas_bcorner_s2_idx : atlas_dcorner_s2_idx;
        case Role::Knw: return brick ? atlas_bcorner_nw_idx : atlas_dcorner_nw_idx;
        case Role::Kne: return brick ? atlas_bcorner_ne_idx : atlas_dcorner_ne_idx;
        case Role::Kn2: return brick ? atlas_bcorner_n2_idx : atlas_dcorner_n2_idx;
        case Role::Knw2: return brick ? atlas_bcorner_nw2_idx : atlas_dcorner_nw2_idx;
        case Role::Kne2: return brick ? atlas_bcorner_ne2_idx : atlas_dcorner_ne2_idx;
        case Role::CapE2: return brick ? atlas_bcap_e2_idx : atlas_dcap_e2_idx;
        case Role::CapW2: return brick ? atlas_bcap_w2_idx : atlas_dcap_w2_idx;
        case Role::RimE2: return brick ? atlas_brim_e2_idx : atlas_drim_e2_idx;
        case Role::RimW2: return brick ? atlas_brim_w2_idx : atlas_drim_w2_idx;
        default: return brick ? atlas_at_bwall_0_idx : atlas_at_dwall_0_idx;
    }
}

} // namespace

void WorldScene::drawMine(const platform::Renderer& renderer, int eye) const {
    float camX = minePos_.x;
    float camY = minePos_.y;
    // Clamp the camera to the room so the void never shows.
    float halfW = platform::topW() / 2.0f / kScreenTilePx;
    float halfH = platform::topH() / 2.0f / kScreenTilePx;
    if (camX < halfW) camX = halfW;
    if (camX > kMineW - halfW) camX = kMineW - halfW;
    if (camY < halfH) camY = halfH;
    if (camY > kMineH - halfH) camY = kMineH - halfH;

    static const int kFloorVariantsL[4] = {atlas_mine_floor_0_idx, atlas_mine_floor_1_idx,
                                           atlas_mine_floor_2_idx, atlas_mine_floor_3_idx};
    static const int kFloorVariantsD[4] = {atlas_mine_floor_d0_idx, atlas_mine_floor_d1_idx,
                                           atlas_mine_floor_d2_idx, atlas_mine_floor_d3_idx};
    // Dungeon-ground blob set: floor cells autotile against the walls so
    // rooms and corridors read as carved out of the rock. Deep floors
    // (5+) switch to the pack's darker ground recolor.
    static const int kAtMineL[16] = {
        atlas_at_mine_0_idx,  atlas_at_mine_1_idx,  atlas_at_mine_2_idx,  atlas_at_mine_3_idx,
        atlas_at_mine_4_idx,  atlas_at_mine_5_idx,  atlas_at_mine_6_idx,  atlas_at_mine_7_idx,
        atlas_at_mine_8_idx,  atlas_at_mine_9_idx,  atlas_at_mine_10_idx, atlas_at_mine_11_idx,
        atlas_at_mine_12_idx, atlas_at_mine_13_idx, atlas_at_mine_14_idx, atlas_at_mine_15_idx};
    static const int kAtMineD[16] = {
        atlas_at_mined_0_idx,  atlas_at_mined_1_idx,  atlas_at_mined_2_idx,  atlas_at_mined_3_idx,
        atlas_at_mined_4_idx,  atlas_at_mined_5_idx,  atlas_at_mined_6_idx,  atlas_at_mined_7_idx,
        atlas_at_mined_8_idx,  atlas_at_mined_9_idx,  atlas_at_mined_10_idx, atlas_at_mined_11_idx,
        atlas_at_mined_12_idx, atlas_at_mined_13_idx, atlas_at_mined_14_idx, atlas_at_mined_15_idx};
    // Depth tier (core::mineFloorTier): 1+ = the pack's darker ground.
    const int tier = core::mineFloorTier(mineFloor_);
    bool deep = tier >= 1;
    const int* kFloorVariants = deep ? kFloorVariantsD : kFloorVariantsL;
    const int* kAtMine = deep ? kAtMineD : kAtMineL;
    static const int kNodeSprites[8] = {atlas_node_stone_idx, atlas_node_coal_idx,
                                        atlas_node_copper_idx, atlas_node_gold_idx,
                                        atlas_node_ruby_idx, atlas_node_diamond_idx,
                                        atlas_node_emerald_idx, atlas_node_amethyst_idx};

    int32_t tileMinX = static_cast<int32_t>(std::floor(camX)) - visibleTileRadiusX();
    int32_t tileMaxX = static_cast<int32_t>(std::floor(camX)) + visibleTileRadiusX();
    int32_t tileMinY = static_cast<int32_t>(std::floor(camY)) - visibleTileRadiusY();
    int32_t tileMaxY = static_cast<int32_t>(std::floor(camY)) + visibleTileRadiusY();

    // Ground + walls + rails. Out-of-bounds tiles render as solid rock,
    // so the map border reads as thick mountain (dark tops above the
    // border faces, corners wrapping) instead of raw void.
    for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
        for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
            bool oob = tx < 0 || ty < 0 || tx >= kMineW || ty >= kMineH;
            float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            uint8_t k = oob ? 1 : mine_[ty][tx];
            auto openCell = [&](int32_t x, int32_t y) {
                return x >= 0 && y >= 0 && x < kMineW && y < kMineH && mine_[y][x] != 1 &&
                       mine_[y][x] != 6;
            };
            if (k == 1 || k == 6) {
                // Walls, both materials, ONE code path. The geometry -> role
                // decision lives in core/wall_autotile: the round-4 walk-
                // behind rule, derived in tools/wall_lab from the user's
                // per-cell corrections and pinned to the lab's output by
                // tests/test_wall_autotile (3078 cells, exact match). This
                // branch only maps roles to atlas sprites and rolls the
                // cosmetic face/decal hashes.
                bool brick = k == 6;
                using core::wallauto::Role;
                const WallOpenCtx octx{&mine_[0][0], kMineW, kMineH};
                // Floor under the wall first: rim, corner, and cap tiles have
                // transparent edges the ground shows through. Complement
                // rule - the floor autotile indexed by the WALL-side bits -
                // matching the lab render the user accepted.
                renderer.drawSprite(
                    kAtMine[15 - core::wallauto::baseMask(wallOpenAt, &octx, tx, ty)], sx, sy,
                    0.0f, eye, kSpriteScale);
                const core::wallauto::Cell cell =
                    core::wallauto::computeWallCell(wallOpenAt, &octx, tx, ty);
                Role role = core::wallauto::wbRoleForCell(wallOpenAt, &octx, tx, ty, cell);
                int spr = wallSpriteFor(role, brick);
                // Faces (em 4, and em 5 which renders as a face) roll the
                // occasional variant so long runs don't read as a flat tile
                // grid: sprout/pocked boulders, window/moss/crack bricks.
                if (role == Role::W4 && !cell.isCap && !cell.isCorner) {
                    // Leftover art: barred gates and carved keystones
                    // (core::mineWallDecorAt, pure hash) win over the
                    // older face variants below.
                    core::MineWallDecor wd = core::mineWallDecorAt(mineFloor_, tx, ty, brick);
                    if (wd == core::MineWallDecor::Gate) {
                        spr = brick ? atlas_bface_gate_idx : atlas_dface_gate_idx;
                    } else if (wd == core::MineWallDecor::Carving) {
                        spr = atlas_bface_carved_idx;
                    } else if (brick) {
                        uint32_t fh = visHash(tx * 3 + 1, ty * 7 + mineFloor_) % 20;
                        if (fh == 0) spr = atlas_bface_window_idx;
                        else if (fh == 1) spr = atlas_bface_moss_idx;
                        else if (fh == 2) spr = atlas_bface_crack_idx;
                    } else {
                        static const int kDFaces[4] = {atlas_dface1_idx, atlas_dface2_idx,
                                                       atlas_dface3_idx, atlas_dface4_idx};
                        uint32_t fh = visHash(tx * 5 + 2, ty * 11 + mineFloor_) % 24;
                        if (fh < 4) spr = kDFaces[fh];
                    }
                }
                renderer.drawSprite(spr, sx, sy, 0.0f, eye, kSpriteScale);
                // Crowns and walk-behind ridges/rims are NOT drawn here
                // anymore: their entire point is occluding the player, so
                // they render in the sorted entity pass below, anchored at
                // the casting wall's base row.
                if (cell.em == 0 && !cell.isCap && !cell.isCorner) {
                    uint32_t bh = visHash(tx * 9 + 4, ty * 7 + mineFloor_);
                    if (bh % 11 == 0) {
                        static const int kDecals[6] = {
                            atlas_decal_bone_idx,   atlas_decal_bone2_idx,
                            atlas_decal_skull_idx,  atlas_decal_spark_idx,
                            atlas_decal_spark2_idx, atlas_decal_pebbles_idx};
                        renderer.drawSprite(kDecals[(bh / 11) % 6], sx, sy, 0.01f, eye,
                                            kSpriteScale);
                    }
                }
                continue;
            }
            // Floor cells autotile against walls (and the room border);
            // diagonal-only wall contacts get inner-corner notches so
            // wall clusters and crossings read rounded all the way around.
            static const int kAtMineNL[16] = {
                atlas_at_mine_15_idx,  atlas_at_mine_n1_idx,  atlas_at_mine_n2_idx,
                atlas_at_mine_n3_idx,  atlas_at_mine_n4_idx,  atlas_at_mine_n5_idx,
                atlas_at_mine_n6_idx,  atlas_at_mine_n7_idx,  atlas_at_mine_n8_idx,
                atlas_at_mine_n9_idx,  atlas_at_mine_n10_idx, atlas_at_mine_n11_idx,
                atlas_at_mine_n12_idx, atlas_at_mine_n13_idx, atlas_at_mine_n14_idx,
                atlas_at_mine_n15_idx};
            static const int kAtMineND[16] = {
                atlas_at_mined_15_idx,  atlas_at_mined_n1_idx,  atlas_at_mined_n2_idx,
                atlas_at_mined_n3_idx,  atlas_at_mined_n4_idx,  atlas_at_mined_n5_idx,
                atlas_at_mined_n6_idx,  atlas_at_mined_n7_idx,  atlas_at_mined_n8_idx,
                atlas_at_mined_n9_idx,  atlas_at_mined_n10_idx, atlas_at_mined_n11_idx,
                atlas_at_mined_n12_idx, atlas_at_mined_n13_idx, atlas_at_mined_n14_idx,
                atlas_at_mined_n15_idx};
            const int* kAtMineN = deep ? kAtMineND : kAtMineNL;
            int m = (openCell(tx, ty - 1) ? 1 : 0) | (openCell(tx + 1, ty) ? 2 : 0) |
                    (openCell(tx, ty + 1) ? 4 : 0) | (openCell(tx - 1, ty) ? 8 : 0);
            if (m == 15) {
                int nm = (!openCell(tx - 1, ty - 1) ? 1 : 0) | (!openCell(tx + 1, ty - 1) ? 2 : 0) |
                         (!openCell(tx - 1, ty + 1) ? 4 : 0) | (!openCell(tx + 1, ty + 1) ? 8 : 0);
                if (nm) {
                    renderer.drawSprite(kAtMineN[nm], sx, sy, 0.0f, eye, kSpriteScale);
                } else {
                    uint32_t h = visHash(tx * 7 + 3, ty * 13 + mineFloor_) % 100;
                    renderer.drawSprite(h < 70 ? kFloorVariants[0] : kFloorVariants[1 + h % 3],
                                        sx, sy, 0.0f, eye, kSpriteScale);
                }
            } else {
                renderer.drawSprite(kAtMine[m], sx, sy, 0.0f, eye, kSpriteScale);
            }
            if (k == 2) {
                // The way down: orange ladder hole up top, the darker-ground
                // ladder hole on deep floors, a bare pit on the deepest.
                int hole = tier == 0 ? atlas_mine_hole_idx
                           : tier == 1 ? atlas_mine_hole_d_idx
                                       : atlas_mine_hole_d2_idx;
                renderer.drawSprite(hole, sx, sy, 0.05f, eye, kSpriteScale);
            }
            // Brick-room doorway: a dark passage through the 2-row south
            // wall, with the lantern-topped arch frame on the OUTER face
            // cell only (the arch pieces have transparent interiors).
            if (k == 7) {
                renderer.drawSprite(atlas_at_bwall_0_idx, sx, sy, 0.05f, eye, kSpriteScale);
                bool outer = ty + 1 >= kMineH || mine_[ty + 1][tx] != 7;
                if (outer) {
                    renderer.drawSprite(atlas_bface_arch2_idx, sx, sy, 0.06f, eye,
                                        kSpriteScale);
                }
            }
            // Abandoned-delving flavor (Dungeon_probs sheet): crates, ore
            // heaps, pots and jars on open floor. Purely visual - which
            // prop sits where is core::mineFloorPropAt's pure hash of
            // (floor, x, y), so mine layouts never change.
            if (k == 0) {
                core::MineProp prop = core::mineFloorPropAt(mineFloor_, tx, ty);
                // Tall props skip spots directly north of a wall - their
                // art would dangle over the wall band.
                bool wallBelow = ty + 1 < kMineH &&
                                 (mine_[ty + 1][tx] == 1 || mine_[ty + 1][tx] == 6);
                if (prop != core::MineProp::None && !(wallBelow && core::minePropIsTall(prop))) {
                    // Sprite + its atlas-px size; drawn bottom-centered
                    // on the cell.
                    struct PropArt {
                        int sprite;
                        int w, h;
                    };
                    static const PropArt kMinePropArt[] = {
                        {-1, 0, 0},
                        {atlas_prop_crate_idx, 32, 32},
                        {atlas_prop_sack_idx, 16, 16},
                        {atlas_prop_pot_idx, 16, 32},
                        {atlas_prop_orecrate_idx, 24, 26},
                        {atlas_prop_orebox_idx, 16, 15},
                        {atlas_prop_smallcrate_idx, 12, 14},
                        {atlas_prop_jar_idx, 10, 13},
                        {atlas_prop_jars_idx, 18, 22},
                        {atlas_prop_bigpot_idx, 14, 16},
                    };
                    const PropArt& art = kMinePropArt[static_cast<int>(prop)];
                    float px = sx + (16.0f - static_cast<float>(art.w)) * kSpriteScale / 2.0f;
                    float py = sy + (16.0f - static_cast<float>(art.h)) * kSpriteScale;
                    renderer.drawSprite(art.sprite, px, py, 0.06f, eye, kSpriteScale);
                }
            }
            if (k == 4 || k == 5) {
                // Connection-aware track: straights along the run, quarter
                // turns at bends (the cart cell counts as track so rails
                // continue underneath it).
                auto railAt = [&](int32_t x, int32_t y) {
                    return x >= 0 && y >= 0 && x < kMineW && y < kMineH &&
                           (mine_[y][x] == 4 || mine_[y][x] == 5);
                };
                int rm = (railAt(tx, ty - 1) ? 1 : 0) | (railAt(tx + 1, ty) ? 2 : 0) |
                         (railAt(tx, ty + 1) ? 4 : 0) | (railAt(tx - 1, ty) ? 8 : 0);
                switch (rm) {
                    case 5:
                        renderer.drawSprite(atlas_rail_v_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 4: // run starts here, heading south
                        renderer.drawSprite(atlas_rail_v_t_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 1: // run ends here, coming from the north
                        renderer.drawSprite(atlas_rail_v_b_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 2: // run starts here, heading east
                        renderer.drawSprite(atlas_rail_h_l_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 8: // run ends here, coming from the west
                        renderer.drawSprite(atlas_rail_h_r_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 3:
                        renderer.drawSprite(atlas_rail_c_ne_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 9:
                        renderer.drawSprite(atlas_rail_c_nw_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 6:
                        renderer.drawSprite(atlas_rail_c_se_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 12:
                        renderer.drawSprite(atlas_rail_c_sw_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                    case 7: case 11: case 13: case 14: case 15:
                        // T/cross junction - no dedicated piece in the
                        // pack, so overlay both straights as a crossing.
                        renderer.drawSprite(atlas_rail_h_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        renderer.drawSprite(atlas_rail_v_idx, sx, sy, 0.06f, eye, kSpriteScale);
                        break;
                    default: // 0, 10: lone or horizontal mid
                        renderer.drawSprite(atlas_rail_h_idx, sx, sy, 0.05f, eye, kSpriteScale);
                        break;
                }
            }
        }
    }

    // Sorted entities: portal, cart, nodes, foes, player - and the walls'
    // walk-behind overlays (crowns, ridge strips, peeled rims), which sort
    // against the player like any other tall thing whose base is below it.
    struct Drawable {
        float anchorY;
        float x, y;
        int sprite;
        float depth;
        bool flip = false;
    };
    constexpr int kMaxDrawables = 1200; // sized for the largest world view (kMaxTopW x kMaxTopH, 640x480)
    Drawable items[kMaxDrawables];
    int count = 0;
    for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
        for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
            if (tx < 0 || ty < 0 || tx >= kMineW || ty >= kMineH) continue;
            if (count >= kMaxDrawables - 2) break;
            float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            float baseY = static_cast<float>(ty) + 1.0f;
            uint8_t k = mine_[ty][tx];
            if (k != 1 && k != 6) {
                // The overlay the wall SOUTH of this floor cell lifts onto
                // it (crown / ridge strip / peeled walk-behind rim). Its
                // anchor is that wall's BASE row - one below the wall - so a
                // player standing on this very cell sorts behind it. This is
                // the walk-behind: the wall top covers the player.
                const WallOpenCtx octx{&mine_[0][0], kMineW, kMineH};
                core::wallauto::Role ov =
                    core::wallauto::overlayRole(wallOpenAt, &octx, tx, ty);
                if (ov != core::wallauto::Role::None) {
                    bool brickBelow = ty + 1 < kMineH && mine_[ty + 1][tx] == 6;
                    items[count++] = {static_cast<float>(ty) + 2.0f, sx, sy,
                                      wallSpriteFor(ov, brickBelow), 0.02f};
                }
            }
            if (k == 3) {
                items[count++] = {baseY, sx - 16.0f, sy - 32.0f, atlas_place_mineshaft_idx, 0.6f};
            } else if (k == 5) {
                // Parked cart: side view on east-west track, front view
                // on north-south track (the run can bend now).
                bool ns = (ty > 0 && (mine_[ty - 1][tx] == 4 || mine_[ty - 1][tx] == 5)) ||
                          (ty < kMineH - 1 && (mine_[ty + 1][tx] == 4 || mine_[ty + 1][tx] == 5));
                items[count++] = {baseY, sx, sy - 16.0f, ns ? atlas_cart_ns_idx : atlas_cart_ew_idx,
                                  0.55f};
            } else if (k >= 10) {
                items[count++] = {baseY, sx, sy, kNodeSprites[k - 10], 0.55f};
            }
        }
    }
    for (const MineEnemy& e : foes_) {
        if (e.hurtT > 0.0f && (animFrame_ % 4) < 2) continue; // hit flash
        float cx = (e.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float feetY = (e.y - camY) * kScreenTilePx + platform::topH() / 2.0f + 12.0f;
        if (count >= kMaxDrawables - 2) break;
        if (e.kind == 0) {
            int f = e.hopping ? 2 : (animFrame_ / 16) % 2;
            static const int kSlime[3] = {atlas_slime_0_idx, atlas_slime_1_idx, atlas_slime_2_idx};
            items[count++] = {e.y + 0.4f, cx - 16.0f, feetY - 32.0f, kSlime[f], 0.6f, e.vx < -0.05f};
        } else if (e.kind == 3 || e.kind == 5) {
            // Lil spiders: four colors, and the rare golden one (row 4).
            static const int kSpider[5][5] = {
                {atlas_spider0_0_idx, atlas_spider0_1_idx, atlas_spider0_2_idx, atlas_spider0_3_idx,
                 atlas_spider0_4_idx},
                {atlas_spider1_0_idx, atlas_spider1_1_idx, atlas_spider1_2_idx, atlas_spider1_3_idx,
                 atlas_spider1_4_idx},
                {atlas_spider2_0_idx, atlas_spider2_1_idx, atlas_spider2_2_idx, atlas_spider2_3_idx,
                 atlas_spider2_4_idx},
                {atlas_spider3_0_idx, atlas_spider3_1_idx, atlas_spider3_2_idx, atlas_spider3_3_idx,
                 atlas_spider3_4_idx},
                {atlas_spider4_0_idx, atlas_spider4_1_idx, atlas_spider4_2_idx, atlas_spider4_3_idx,
                 atlas_spider4_4_idx}};
            int c = e.kind == 5 ? 4 : e.variant % 4;
            int f = (animFrame_ / (e.hopping ? 3 : 8)) % 5;
            items[count++] = {e.y + 0.4f, cx - 16.0f, feetY - 32.0f, kSpider[c][f], 0.6f,
                              e.vx < -0.05f};
        } else if (e.kind == 4) {
            static const int kGhost[5] = {atlas_ghost_0_idx, atlas_ghost_1_idx, atlas_ghost_2_idx,
                                          atlas_ghost_3_idx, atlas_ghost_4_idx};
            float bob = std::sin(e.aiT * 3.0f) * 4.0f;
            items[count++] = {e.y + 0.4f, cx - 16.0f, feetY - 48.0f + bob,
                              kGhost[(animFrame_ / 8) % 5], 0.7f, e.vx < -0.05f};
        } else {
            float bob = std::sin(e.aiT * 6.0f) * 4.0f;
            int f = (animFrame_ / (e.kind == 2 ? 4 : 6)) % 2;
            int sprite = e.kind == 2 ? (f ? atlas_smallbat_1_idx : atlas_smallbat_0_idx)
                                     : (f ? atlas_bat_1_idx : atlas_bat_0_idx);
            items[count++] = {e.y + 0.4f, cx - 32.0f, feetY - 56.0f + bob, sprite, 0.7f};
        }
    }
    // Player (blinks while invulnerable).
    if (invulnT_ <= 0.0f || (animFrame_ % 6) < 3) {
        float cx = (minePos_.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float feetY = (minePos_.y - camY) * kScreenTilePx + platform::topH() / 2.0f + 16.0f;
        bool acting = actionTimer_ > 0;
        float half = acting ? 32.0f : 24.0f;
        float height = acting ? 64.0f : 48.0f;
        items[count++] = {minePos_.y + 0.5f, cx - half, feetY - height, playerSprite(), 0.8f};
        if (riding_ && count < kMaxDrawables - 2) {
            bool ew = state_->facing == core::Facing::Left || state_->facing == core::Facing::Right;
            items[count++] = {minePos_.y + 0.505f, cx - 16.0f, feetY - 40.0f,
                              ew ? atlas_cart_ew_idx : atlas_cart_ns_idx, 0.82f};
        }
    }
    std::sort(items, items + count, [](const Drawable& a, const Drawable& b) {
        if (a.anchorY != b.anchorY) return a.anchorY < b.anchorY;
        if (a.x != b.x) return a.x < b.x;
        return a.sprite < b.sprite;
    });
    for (int i = 0; i < count; i++) {
        if (items[i].flip) {
            renderer.drawSpriteFlipped(items[i].sprite, items[i].x, items[i].y, items[i].depth,
                                       eye, kSpriteScale);
        } else {
            renderer.drawSprite(items[i].sprite, items[i].x, items[i].y, items[i].depth, eye,
                                kSpriteScale);
        }
    }

    // It's dark down here - a heavy tint, pushed back by your torchlight
    // and the exit lantern.
    renderer.fillRect(0.0f, 0.0f, platform::topW(), platform::topH(),
                      platform::rgba(6, 4, 12, tier >= 2 ? 150 : 120));
    float pcx = (minePos_.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
    float pcy = (minePos_.y - camY) * kScreenTilePx + platform::topH() / 2.0f;
    renderer.fillCircle(pcx, pcy, 78.0f, platform::rgba(255, 200, 110, 26));
    renderer.fillCircle(pcx, pcy, 44.0f, platform::rgba(255, 214, 128, 30));
    for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
        for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
            if (tx < 0 || ty < 0 || tx >= kMineW || ty >= kMineH) continue;
            if (mine_[ty][tx] != 3) continue;
            float gx = (static_cast<float>(tx) + 0.5f - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float gy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            renderer.fillCircle(gx, gy, 40.0f, platform::rgba(255, 190, 96, 34));
        }
    }

    // Contextual prompts, bottom-left.
    {
        char aLbl[24] = {0}, bLbl[24] = "Attack";
        if (riding_) {
            snprintf(aLbl, sizeof(aLbl), "Hop out");
            bLbl[0] = 0;
        } else {
            core::Vec2f off = facingOffset();
            int fx = static_cast<int>(std::floor(minePos_.x + off.x));
            int fy = static_cast<int>(std::floor(minePos_.y + off.y));
            int px = static_cast<int>(std::floor(minePos_.x));
            int py = static_cast<int>(std::floor(minePos_.y));
            uint8_t cell = (fx >= 0 && fy >= 0 && fx < kMineW && fy < kMineH) ? mine_[fy][fx] : 1;
            if (cell == 3) {
                snprintf(aLbl, sizeof(aLbl), mineFloor_ <= 1 ? "Leave" : "Climb up");
            } else if (cell == 2) {
                snprintf(aLbl, sizeof(aLbl), "Descend");
            } else if (cell >= 10) {
                snprintf(aLbl, sizeof(aLbl), "Mine");
            } else if (px >= 0 && py >= 0 && px < kMineW && py < kMineH &&
                       (mine_[py][px] == 4 || mine_[py][px] == 5)) {
                snprintf(aLbl, sizeof(aLbl), "Ride");
            }
        }
        drawPromptBar(renderer, eye, aLbl, bLbl);
    }

    // Floor depth top-right (hearts and meters: drawVitals, after this).
    char depth[24];
    snprintf(depth, sizeof(depth), "Floor %d", mineFloor_);
    renderer.drawText(depth, platform::topW() - 70.0f, 8.0f, 0.95f, eye, 0.55f, platform::rgba(0xE8, 0xD8, 0xA0, 0xFF));
}

void WorldScene::drawWorld(const platform::Renderer& renderer, int eye) const {
    float camX = state_->playerPos.x;
    float camY = state_->playerPos.y;
    int64_t now = core::nowSeconds();

    int32_t tileMinX = static_cast<int32_t>(std::floor(camX)) - visibleTileRadiusX();
    int32_t tileMaxX = static_cast<int32_t>(std::floor(camX)) + visibleTileRadiusX();
    int32_t tileMinY = static_cast<int32_t>(std::floor(camY)) - visibleTileRadiusY();
    int32_t tileMaxY = static_cast<int32_t>(std::floor(camY)) + visibleTileRadiusY();

    static const int kGrassVariants[6] = {atlas_tile_grass_1_idx, atlas_tile_grass_2_idx,
                                          atlas_tile_grass_3_idx, atlas_tile_grass_4_idx,
                                          atlas_tile_grass_5_idx, atlas_tile_grass_6_idx};
    static const int kWaterFrames[4] = {atlas_tile_water_0_idx, atlas_tile_water_1_idx,
                                        atlas_tile_water_2_idx, atlas_tile_water_3_idx};

    // Snow flats: the original four, then the leftover-art set from
    // "snow tiles 2" (tufts, frosted sprigs, blooms, berries, leaves).
    static const int kSnowVariants[10] = {
        atlas_tile_snow_1_idx, atlas_tile_snow_2_idx, atlas_tile_snow_3_idx,
        atlas_tile_snow_4_idx, atlas_tile_snow_5_idx, atlas_tile_snow_6_idx,
        atlas_tile_snow_7_idx, atlas_tile_snow_8_idx, atlas_tile_snow_9_idx,
        atlas_tile_snow_10_idx};
    static const int kIceVariants[4] = {atlas_tile_ice_0_idx, atlas_tile_ice_1_idx,
                                        atlas_tile_ice_2_idx, atlas_tile_ice_3_idx};

    // Autotile sets - indexed by the 4-bit cardinal same-material mask
    // (N=1 E=2 S=4 W=8), sliced from the packs' standard blob tilesets by
    // prep_assets.py. This is what gives paths corners and turns, tilled
    // beds rounded edges, the snow line a real melt border, and grass a
    // proper overhanging shoreline against water and dug pits.
    static const int kAtGrass[16] = {
        atlas_at_grass_0_idx,  atlas_at_grass_1_idx,  atlas_at_grass_2_idx,  atlas_at_grass_3_idx,
        atlas_at_grass_4_idx,  atlas_at_grass_5_idx,  atlas_at_grass_6_idx,  atlas_at_grass_7_idx,
        atlas_at_grass_8_idx,  atlas_at_grass_9_idx,  atlas_at_grass_10_idx, atlas_at_grass_11_idx,
        atlas_at_grass_12_idx, atlas_at_grass_13_idx, atlas_at_grass_14_idx, atlas_at_grass_15_idx};
    static const int kAtSnow[16] = {
        atlas_at_snow_0_idx,  atlas_at_snow_1_idx,  atlas_at_snow_2_idx,  atlas_at_snow_3_idx,
        atlas_at_snow_4_idx,  atlas_at_snow_5_idx,  atlas_at_snow_6_idx,  atlas_at_snow_7_idx,
        atlas_at_snow_8_idx,  atlas_at_snow_9_idx,  atlas_at_snow_10_idx, atlas_at_snow_11_idx,
        atlas_at_snow_12_idx, atlas_at_snow_13_idx, atlas_at_snow_14_idx, atlas_at_snow_15_idx};
    static const int kAtPath[16] = {
        atlas_at_path_0_idx,  atlas_at_path_1_idx,  atlas_at_path_2_idx,  atlas_at_path_3_idx,
        atlas_at_path_4_idx,  atlas_at_path_5_idx,  atlas_at_path_6_idx,  atlas_at_path_7_idx,
        atlas_at_path_8_idx,  atlas_at_path_9_idx,  atlas_at_path_10_idx, atlas_at_path_11_idx,
        atlas_at_path_12_idx, atlas_at_path_13_idx, atlas_at_path_14_idx, atlas_at_path_15_idx};
    // Raw dirt speckled flats, mixed in by visHash like the grass flats.
    static const int kDirtVariants[4] = {atlas_dirt_v1_idx, atlas_dirt_v2_idx, atlas_dirt_v3_idx,
                                         atlas_dirt_v4_idx};
    static const int kAtPStone[16] = {
        atlas_at_pstone_0_idx,  atlas_at_pstone_1_idx,  atlas_at_pstone_2_idx,
        atlas_at_pstone_3_idx,  atlas_at_pstone_4_idx,  atlas_at_pstone_5_idx,
        atlas_at_pstone_6_idx,  atlas_at_pstone_7_idx,  atlas_at_pstone_8_idx,
        atlas_at_pstone_9_idx,  atlas_at_pstone_10_idx, atlas_at_pstone_11_idx,
        atlas_at_pstone_12_idx, atlas_at_pstone_13_idx, atlas_at_pstone_14_idx,
        atlas_at_pstone_15_idx};
    static const int kAtTill[16] = {
        atlas_at_till_0_idx,  atlas_at_till_1_idx,  atlas_at_till_2_idx,  atlas_at_till_3_idx,
        atlas_at_till_4_idx,  atlas_at_till_5_idx,  atlas_at_till_6_idx,  atlas_at_till_7_idx,
        atlas_at_till_8_idx,  atlas_at_till_9_idx,  atlas_at_till_10_idx, atlas_at_till_11_idx,
        atlas_at_till_12_idx, atlas_at_till_13_idx, atlas_at_till_14_idx, atlas_at_till_15_idx};
    static const int kAtFloor[16] = {
        atlas_at_floor_0_idx,  atlas_at_floor_1_idx,  atlas_at_floor_2_idx,  atlas_at_floor_3_idx,
        atlas_at_floor_4_idx,  atlas_at_floor_5_idx,  atlas_at_floor_6_idx,  atlas_at_floor_7_idx,
        atlas_at_floor_8_idx,  atlas_at_floor_9_idx,  atlas_at_floor_10_idx, atlas_at_floor_11_idx,
        atlas_at_floor_12_idx, atlas_at_floor_13_idx, atlas_at_floor_14_idx, atlas_at_floor_15_idx};

    // Inner-corner ("notch") variants: interior tiles whose cardinals all
    // match but one or more DIAGONALS don't - crossings and concave
    // junctions - indexed by NW=1 NE=2 SW=4 SE=8 missing-diagonal bits
    // ([0] is the plain interior).
#define MYFARM_NOTCH_SET(mat)                                                                     \
    {atlas_##mat##_15_idx,  atlas_##mat##_n1_idx,  atlas_##mat##_n2_idx,  atlas_##mat##_n3_idx,   \
     atlas_##mat##_n4_idx,  atlas_##mat##_n5_idx,  atlas_##mat##_n6_idx,  atlas_##mat##_n7_idx,   \
     atlas_##mat##_n8_idx,  atlas_##mat##_n9_idx,  atlas_##mat##_n10_idx, atlas_##mat##_n11_idx,  \
     atlas_##mat##_n12_idx, atlas_##mat##_n13_idx, atlas_##mat##_n14_idx, atlas_##mat##_n15_idx}
    static const int kAtGrassN[16] = MYFARM_NOTCH_SET(at_grass);
    static const int kAtSnowN[16] = MYFARM_NOTCH_SET(at_snow);
    static const int kAtPathN[16] = MYFARM_NOTCH_SET(at_path);
    static const int kAtPStoneN[16] = MYFARM_NOTCH_SET(at_pstone);
    static const int kAtTillN[16] = MYFARM_NOTCH_SET(at_till);
    static const int kAtHillN[16] = MYFARM_NOTCH_SET(at_hill);
    static const int kAtHedgeN[16] = MYFARM_NOTCH_SET(at_hedge);
    // Fall biome (far south): its own grass blob, flats and decals.
    static const int kAtFall[16] = {
        atlas_at_fall_0_idx,  atlas_at_fall_1_idx,  atlas_at_fall_2_idx,  atlas_at_fall_3_idx,
        atlas_at_fall_4_idx,  atlas_at_fall_5_idx,  atlas_at_fall_6_idx,  atlas_at_fall_7_idx,
        atlas_at_fall_8_idx,  atlas_at_fall_9_idx,  atlas_at_fall_10_idx, atlas_at_fall_11_idx,
        atlas_at_fall_12_idx, atlas_at_fall_13_idx, atlas_at_fall_14_idx, atlas_at_fall_15_idx};
    static const int kAtFallN[16] = MYFARM_NOTCH_SET(at_fall);
    static const int kFallVariants[8] = {atlas_tile_fall_1_idx, atlas_tile_fall_2_idx,
                                         atlas_tile_fall_3_idx, atlas_tile_fall_4_idx,
                                         atlas_tile_fall_5_idx, atlas_tile_fall_6_idx,
                                         atlas_tile_fall_7_idx, atlas_tile_fall_8_idx};
    static const int kFallLeaves[8] = {atlas_leaves_fall_0_idx, atlas_leaves_fall_1_idx,
                                       atlas_leaves_fall_2_idx, atlas_leaves_fall_3_idx,
                                       atlas_leaves_fall_4_idx, atlas_leaves_fall_5_idx,
                                       atlas_leaves_fall_6_idx, atlas_leaves_fall_7_idx};
    static const int kWebGround[9] = {atlas_web_0_idx, atlas_web_1_idx, atlas_web_2_idx,
                                      atlas_web_3_idx, atlas_web_4_idx, atlas_web_5_idx,
                                      atlas_web_6_idx, atlas_web_7_idx, atlas_web_8_idx};
#undef MYFARM_NOTCH_SET
    // Hedge-maze walls (premium bush blob).
    static const int kAtHedge[16] = {
        atlas_at_hedge_0_idx,  atlas_at_hedge_1_idx,  atlas_at_hedge_2_idx,
        atlas_at_hedge_3_idx,  atlas_at_hedge_4_idx,  atlas_at_hedge_5_idx,
        atlas_at_hedge_6_idx,  atlas_at_hedge_7_idx,  atlas_at_hedge_8_idx,
        atlas_at_hedge_9_idx,  atlas_at_hedge_10_idx, atlas_at_hedge_11_idx,
        atlas_at_hedge_12_idx, atlas_at_hedge_13_idx, atlas_at_hedge_14_idx,
        atlas_at_hedge_15_idx};
    // Hill-plateau rims (premium hill tileset; interiors are plain grass
    // so only edge masks ever draw).
    static const int kAtHill[16] = {
        atlas_at_hill_0_idx,  atlas_at_hill_1_idx,  atlas_at_hill_2_idx,  atlas_at_hill_3_idx,
        atlas_at_hill_4_idx,  atlas_at_hill_5_idx,  atlas_at_hill_6_idx,  atlas_at_hill_7_idx,
        atlas_at_hill_8_idx,  atlas_at_hill_9_idx,  atlas_at_hill_10_idx, atlas_at_hill_11_idx,
        atlas_at_hill_12_idx, atlas_at_hill_13_idx, atlas_at_hill_14_idx, atlas_at_hill_15_idx};

    // Ground pass.
    for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
        for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
            const core::Tile& tile = state_->world.tileAt(tx, ty);
            float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            // Interior band: anything outside a stamped room is void.
            if (ty > kInteriorViewY && tile.terrain != core::Terrain::Floor) {
                renderer.fillRect(sx, sy, kScreenTilePx, kScreenTilePx,
                                  platform::rgba(16, 13, 18, 255));
                continue;
            }
            core::Biome hereBiome = core::biomeAt(state_->worldSeed, tx, ty);
            bool snowHere = hereBiome == core::Biome::Snow;
            bool fallHere = hereBiome == core::Biome::Fall;

            // Cardinal-neighbor mask for the blob sets above.
            auto maskOf = [&](auto&& pred) {
                int m = 0;
                if (pred(tx, ty - 1)) m |= 1;
                if (pred(tx + 1, ty)) m |= 2;
                if (pred(tx, ty + 1)) m |= 4;
                if (pred(tx - 1, ty)) m |= 8;
                return m;
            };
            // Missing-diagonal mask for interior tiles (mask == 15): which
            // corners need an inner-corner notch.
            auto notchOf = [&](auto&& pred) {
                int n = 0;
                if (!pred(tx - 1, ty - 1)) n |= 1;
                if (!pred(tx + 1, ty - 1)) n |= 2;
                if (!pred(tx - 1, ty + 1)) n |= 4;
                if (!pred(tx + 1, ty + 1)) n |= 8;
                return n;
            };
            // "Solid ground" - what grass/snow visually connect to. Only
            // water and dug pits break the turf.
            auto grassy = [&](int32_t x, int32_t y) {
                core::Terrain t = state_->world.tileAt(x, y).terrain;
                return t != core::Terrain::Water && t != core::Terrain::Hole;
            };
            // A blob edge's rounded corner exposes whatever is underneath:
            // water (ice up north) beside a shoreline, otherwise a pit.
            auto edgeBase = [&]() {
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (state_->world.tileAt(tx + dx, ty + dy).terrain == core::Terrain::Water) {
                            return snowHere ? kIceVariants[visHash(tx, ty) % 4]
                                            : kWaterFrames[(animFrame_ / 16) % 4];
                        }
                    }
                }
                return atlas_tile_hole_idx;
            };
            uint32_t h = visHash(tx, ty) % 100;
            int flatBiome = snowHere ? (h < 74 ? atlas_tile_snow_0_idx : kSnowVariants[(h - 74) % 10])
                            : fallHere ? (h < 64 ? atlas_tile_fall_0_idx : kFallVariants[(h - 64) % 8])
                                     : (h < 72 ? atlas_tile_grass_0_idx : kGrassVariants[(h - 72) % 6]);

            if (tile.tilled) {
                auto tilledAt = [&](int32_t x, int32_t y) { return state_->world.tileAt(x, y).tilled; };
                int m = maskOf(tilledAt);
                int nm = m == 15 ? notchOf(tilledAt) : 0;
                if (m != 15 || nm) renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                // Watered soil = the SAME sprite, tinted darker at draw
                // time - a separate wet sprite set made hard seams
                // wherever wet met dry (or the field's own edge trim).
                int tillSpr = nm ? kAtTillN[nm] : kAtTill[m];
                if (tile.watered) {
                    renderer.drawSpriteTinted(tillSpr, sx, sy, 0.01f, eye, kSpriteScale,
                                              platform::rgba(0x4a, 0x3e, 0x34, 0xFF), 0.4f);
                } else {
                    renderer.drawSprite(tillSpr, sx, sy, 0.01f, eye, kSpriteScale);
                }
            } else {
                switch (tile.terrain) {
                    case core::Terrain::Water:
                        // Snowlands water is frozen solid (and walkable).
                        renderer.drawSprite(snowHere ? kIceVariants[visHash(tx, ty) % 4]
                                                     : kWaterFrames[(animFrame_ / 16) % 4],
                                            sx, sy, 0.0f, eye, kSpriteScale);
                        break;
                    case core::Terrain::Dirt: {
                        // Bare soil (filled holes, un-tilled beds, dug-up
                        // paths) draws flat - its rounded edges live on the
                        // NEIGHBORING grass tiles via the dirt-skirt pass
                        // below, because the basic pack authors its dirt
                        // blob as bleed-over skirts, not in-tile edges.
                        int dv = static_cast<int>(visHash(tx, ty) % 100);
                        renderer.drawSprite(dv < 72 ? atlas_tile_dirt_idx
                                                    : kDirtVariants[(dv - 72) % 4],
                                            sx, sy, 0.0f, eye, kSpriteScale);
                        break;
                    }
                    case core::Terrain::Hole:
                        renderer.drawSprite(atlas_tile_hole_idx, sx, sy, 0.0f, eye, kSpriteScale);
                        break;
                    case core::Terrain::Floor: {
                        // Wooden decks autotile too (procedural blob - see
                        // prep_assets.py): rounded plank edges with a
                        // shadowed rim, ground showing beneath.
                        int m = maskOf([&](int32_t x, int32_t y) {
                            return state_->world.tileAt(x, y).terrain == core::Terrain::Floor;
                        });
                        if (m != 15) renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                        renderer.drawSprite(kAtFloor[m], sx, sy, 0.01f, eye, kSpriteScale);
                        break;
                    }
                    case core::Terrain::Path:
                    case core::Terrain::PathDirt:
                    case core::Terrain::PathPlank: {
                        // The whole path family connects for mask purposes
                        // (rails included) so different path types butt
                        // together without edge trims between them.
                        auto pathy = [&](int32_t x, int32_t y) {
                            return core::isPathTerrain(state_->world.tileAt(x, y).terrain);
                        };
                        int m = maskOf(pathy);
                        int nm = m == 15 ? notchOf(pathy) : 0;
                        if (m != 15 || nm) {
                            renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                        }
                        bool stone = tile.terrain == core::Terrain::Path;
                        renderer.drawSprite(nm ? (stone ? kAtPStoneN : kAtPathN)[nm]
                                               : (stone ? kAtPStone : kAtPath)[m],
                                            sx, sy, 0.01f, eye, kSpriteScale);
                        // Interior texture overlays: scatter stones on the
                        // stone path, laid planks on the plank path (kept
                        // off notched junction tiles to avoid overhang).
                        if (m == 15 && nm == 0 && stone) {
                            renderer.drawSprite(atlas_tile_path_idx, sx, sy, 0.02f, eye, kSpriteScale);
                        } else if (m == 15 && nm == 0 && tile.terrain == core::Terrain::PathPlank) {
                            renderer.drawSprite(atlas_path_planks_idx, sx, sy, 0.02f, eye, kSpriteScale);
                        }
                        break;
                    }
                    case core::Terrain::Rail: {
                        // Rails: a special kind of path - grass base with
                        // connection-aware track on top (same pieces as
                        // the Mine's cart tracks).
                        renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                        auto railAt = [&](int32_t x, int32_t y) {
                            return state_->world.tileAt(x, y).terrain == core::Terrain::Rail;
                        };
                        int rm = (railAt(tx, ty - 1) ? 1 : 0) | (railAt(tx + 1, ty) ? 2 : 0) |
                                 (railAt(tx, ty + 1) ? 4 : 0) | (railAt(tx - 1, ty) ? 8 : 0);
                        switch (rm) {
                            case 5:
                                renderer.drawSprite(atlas_rail_v_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 4:
                                renderer.drawSprite(atlas_rail_v_t_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 1:
                                renderer.drawSprite(atlas_rail_v_b_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 2:
                                renderer.drawSprite(atlas_rail_h_l_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 8:
                                renderer.drawSprite(atlas_rail_h_r_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 3:
                                renderer.drawSprite(atlas_rail_c_ne_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 9:
                                renderer.drawSprite(atlas_rail_c_nw_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 6:
                                renderer.drawSprite(atlas_rail_c_se_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 12:
                                renderer.drawSprite(atlas_rail_c_sw_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                            case 7: case 11: case 13: case 14: case 15:
                                renderer.drawSprite(atlas_rail_h_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                renderer.drawSprite(atlas_rail_v_idx, sx, sy, 0.03f, eye, kSpriteScale);
                                break;
                            default:
                                renderer.drawSprite(atlas_rail_h_idx, sx, sy, 0.02f, eye, kSpriteScale);
                                break;
                        }
                        break;
                    }
                    default: {
                        if (snowHere || fallHere) {
                            // Snow (and autumn grass) connects to its own
                            // biome's ground only, so the biome boundary
                            // gets a real melt line / leaf-litter edge.
                            const int* blob = snowHere ? kAtSnow : kAtFall;
                            const int* blobN = snowHere ? kAtSnowN : kAtFallN;
                            auto snowy = [&](int32_t x, int32_t y) {
                                return grassy(x, y) &&
                                       core::biomeAt(state_->worldSeed, x, y) == hereBiome;
                            };
                            int m = maskOf(snowy);
                            int nm = m == 15 ? notchOf(snowy) : 0;
                            if (m == 15 && nm == 0) {
                                renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                            } else {
                                bool meadowNeighbor = maskOf([&](int32_t x, int32_t y) {
                                    return grassy(x, y) &&
                                           core::biomeAt(state_->worldSeed, x, y) != hereBiome;
                                }) != 0;
                                renderer.drawSprite(meadowNeighbor ? atlas_tile_grass_0_idx : edgeBase(),
                                                    sx, sy, 0.0f, eye, kSpriteScale);
                                renderer.drawSprite(nm ? blobN[nm] : blob[m], sx, sy, 0.01f, eye,
                                                    kSpriteScale);
                            }
                        } else {
                            int m = maskOf(grassy);
                            int nm = m == 15 ? notchOf(grassy) : 0;
                            if (m == 15 && nm == 0) {
                                renderer.drawSprite(flatBiome, sx, sy, 0.0f, eye, kSpriteScale);
                            } else {
                                renderer.drawSprite(edgeBase(), sx, sy, 0.0f, eye, kSpriteScale);
                                renderer.drawSprite(nm ? kAtGrassN[nm] : kAtGrass[m], sx, sy, 0.01f,
                                                    eye, kSpriteScale);
                            }
                        }
                        break;
                    }
                }

                // Second ground layer: raw-dirt skirts. The basic pack
                // authors its dirt blob as overlays - the patch's rounded
                // lip bleeds ONTO the surrounding turf tiles instead of
                // living inside the dirt tile's own bounds - so grass
                // bordering dirt composites the matching skirt pieces over
                // its turf. Cardinal skirts span the whole shared edge;
                // diagonal nubs only fill corners no cardinal skirt
                // already covers.
                if (tile.terrain == core::Terrain::Grass) {
                    auto dirtAt = [&](int32_t x, int32_t y) {
                        return state_->world.tileAt(x, y).terrain == core::Terrain::Dirt;
                    };
                    bool dN = dirtAt(tx, ty - 1), dE = dirtAt(tx + 1, ty);
                    bool dS = dirtAt(tx, ty + 1), dW = dirtAt(tx - 1, ty);
                    if (dN) renderer.drawSprite(atlas_dirt_skirt_n_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (dE) renderer.drawSprite(atlas_dirt_skirt_e_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (dS) renderer.drawSprite(atlas_dirt_skirt_s_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (dW) renderer.drawSprite(atlas_dirt_skirt_w_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (!dN && !dE && dirtAt(tx + 1, ty - 1))
                        renderer.drawSprite(atlas_dirt_nub_ne_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (!dN && !dW && dirtAt(tx - 1, ty - 1))
                        renderer.drawSprite(atlas_dirt_nub_nw_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (!dS && !dE && dirtAt(tx + 1, ty + 1))
                        renderer.drawSprite(atlas_dirt_nub_se_idx, sx, sy, 0.015f, eye, kSpriteScale);
                    if (!dS && !dW && dirtAt(tx - 1, ty + 1))
                        renderer.drawSprite(atlas_dirt_nub_sw_idx, sx, sy, 0.015f, eye, kSpriteScale);
                }
                // Fall-biome ground details on open turf: graveyard walks,
                // webbed ground around a live spider nest (the 3x3 patch
                // centered on it), and scattered leaf piles.
                if (fallHere && tile.terrain == core::Terrain::Grass && !tile.tilled &&
                    tile.placed == core::Placed::None) {
                    int yard = core::graveyardAt(state_->worldSeed, tx, ty);
                    int yardSpr = yard == core::kYardWalkLeft    ? atlas_yard_walk_l_idx
                                  : yard == core::kYardWalk      ? atlas_yard_walk_m_idx
                                  : yard == core::kYardWalkRight ? atlas_yard_walk_r_idx
                                  : yard == core::kYardDirtPath  ? atlas_yard_dirt_v_idx
                                                                 : -1;
                    if (yardSpr >= 0) {
                        renderer.drawSprite(yardSpr, sx, sy, 0.02f, eye, kSpriteScale);
                    } else {
                        // Neighboring nests' patches overlap: composite
                        // every one that reaches this tile.
                        bool webbed = false;
                        for (int dy = -1; dy <= 1; dy++) {
                            for (int dx = -1; dx <= 1; dx++) {
                                const core::Tile& nt = state_->world.tileAt(tx + dx, ty + dy);
                                if (nt.decoration == core::Decoration::SpiderNest && !nt.depleted) {
                                    renderer.drawSprite(kWebGround[(1 - dy) * 3 + (1 - dx)], sx, sy,
                                                        0.02f, eye, kSpriteScale);
                                    webbed = true;
                                }
                            }
                        }
                        if (webbed) {
                        } else if (tile.decoration == core::Decoration::None && h >= 92) {
                            renderer.drawSprite(kFallLeaves[(visHash(tx, ty) >> 8) % 8], sx, sy,
                                                0.02f, eye, kSpriteScale);
                        }
                    }
                }
            }

            // Elevation: plateau rims and their stair ramps, layered over
            // whatever land terrain is up there. Interior plateau tiles
            // (mask 15, no notch) draw nothing - the top IS plain ground.
            if (tile.terrain != core::Terrain::Water && tile.terrain != core::Terrain::Floor &&
                core::elevAt(state_->worldSeed, tx, ty)) {
                auto raised = [&](int32_t x, int32_t y) {
                    return core::elevAt(state_->worldSeed, x, y);
                };
                int hm = maskOf(raised);
                if (hm != 15) {
                    // Stone-step ramp down a straight south-facing rim
                    // (mask 11 = only the south side is lower; the only
                    // place a cliff edge can be crossed - see
                    // cliffBlocked). The opening is a GAP in the ledge:
                    // the rim piece is skipped entirely so the stairs
                    // render on bare grass, and the art's jamb-rock arcs
                    // terminate the neighbors' lip instead.
                    if (hm == 11 && core::rampAt(state_->worldSeed, tx, ty)) {
                        renderer.drawSprite(atlas_hill_steps_idx, sx - 16.0f, sy, 0.04f, eye,
                                            kSpriteScale);
                    } else {
                        renderer.drawSprite(kAtHill[hm], sx, sy, 0.03f, eye, kSpriteScale);
                    }
                } else {
                    int hn = notchOf(raised);
                    if (hn) renderer.drawSprite(kAtHillN[hn], sx, sy, 0.03f, eye, kSpriteScale);
                }
            }

            // Hedge-maze walls: connection-drawn bush blob over the
            // grass, notches included so junctions read solid.
            if (tile.decoration == core::Decoration::Hedge) {
                auto hedgy = [&](int32_t x, int32_t y) {
                    return state_->world.tileAt(x, y).decoration == core::Decoration::Hedge;
                };
                int hgm = maskOf(hedgy);
                if (hgm == 15) {
                    int hgn = notchOf(hedgy);
                    renderer.drawSprite(hgn ? kAtHedgeN[hgn] : kAtHedge[15], sx, sy, 0.3f, eye,
                                        kSpriteScale);
                } else {
                    renderer.drawSprite(kAtHedge[hgm], sx, sy, 0.3f, eye, kSpriteScale);
                }
            }

            // Flat overlays that live at ground level. Open water gets a
            // hash-scattered mix of pads, rocks, and reeds (premium Water
            // Objects sheet) so big ponds aren't a flat blue field.
            if (tile.terrain == core::Terrain::Water && !snowHere &&
                tile.placed != core::Placed::Bridge) {
                uint32_t wh = visHash(tx, ty);
                static const int kWaterDecor[6] = {atlas_prop_lily_idx, atlas_wlily_0_idx,
                                                   atlas_wlily_1_idx,   atlas_wrock_0_idx,
                                                   atlas_wrock_1_idx,   atlas_wreed_0_idx};
                if (wh % 13 == 0) {
                    renderer.drawSprite(kWaterDecor[(wh / 13) % 6], sx, sy, 0.05f, eye,
                                        kSpriteScale);
                }
            }
            if (tile.placed == core::Placed::Bridge) {
                renderer.drawSprite(atlas_tile_bridge_idx, sx, sy, 0.05f, eye, kSpriteScale);
            } else if (tile.placed == core::Placed::Rug) {
                static const int kRugS[3] = {atlas_rug_s_0_idx, atlas_rug_s_1_idx, atlas_rug_s_2_idx};
                renderer.drawSprite(kRugS[tile.decoTier % 3], sx, sy, 0.05f, eye, kSpriteScale);
            } else if (tile.placed == core::Placed::RugLong) {
                static const int kRugL[3] = {atlas_rug_l_0_idx, atlas_rug_l_1_idx, atlas_rug_l_2_idx};
                renderer.drawSprite(kRugL[tile.decoTier % 3], sx, sy, 0.05f, eye, kSpriteScale);
            }
        }
    }

    // Sorted entity pass: crops, nodes, buildings, animals, the player -
    // back-to-front by the world Y of each thing's visual base, so the
    // player walks behind tall things whose base is below them.
    struct Drawable {
        float anchorY;
        float x, y;
        int sprite;
        float depth;
        bool flip = false;  // horizontally mirrored (creatures facing left)
        uint32_t tint = 0;  // nonzero = drawSpriteTinted (the crystal clone)
    };
    // Queue convention: the FIRST push for a tile/entity is unguarded
    // (the visible area can't overflow the queue on singles); every
    // SECOND push guards on kQueueMax - 1, and two-part sprites guard on
    // kQueueMax - 2 so both halves land or neither.
    constexpr int kQueueMax = 1200; // sized for the largest world view (kMaxTopW x kMaxTopH, 640x480)
    Drawable items[kQueueMax];
    int count = 0;

    // Tier 2 trees are the premium fruit trees, hash-picked per tile so an
    // orchard-y mix of apple/orange/pear/peach appears in the far bands.
    static const int kFruitTrees[4] = {atlas_prop_tree_fruit_0_idx, atlas_prop_tree_fruit_1_idx,
                                       atlas_prop_tree_fruit_2_idx, atlas_prop_tree_fruit_3_idx};
    // Premium fence set, indexed by the same 4-bit connection mask as the
    // ground blobs - but as a LINE tileset it has true junctions: corners,
    // T-pieces, and a 4-way cross.
    static const int kAtFence[16] = {
        atlas_at_fence_0_idx,  atlas_at_fence_1_idx,  atlas_at_fence_2_idx,  atlas_at_fence_3_idx,
        atlas_at_fence_4_idx,  atlas_at_fence_5_idx,  atlas_at_fence_6_idx,  atlas_at_fence_7_idx,
        atlas_at_fence_8_idx,  atlas_at_fence_9_idx,  atlas_at_fence_10_idx, atlas_at_fence_11_idx,
        atlas_at_fence_12_idx, atlas_at_fence_13_idx, atlas_at_fence_14_idx, atlas_at_fence_15_idx};
    static const int kBushByTier[3] = {atlas_prop_bush_idx, atlas_prop_bush2_idx, atlas_prop_bush3_idx};
    static const int kMushByTier[3] = {atlas_prop_mushroom_idx, atlas_prop_mushroom2_idx, atlas_prop_mushroom3_idx};

    for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
        for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
            const core::Tile& tile = state_->world.tileAt(tx, ty);
            // Void tiles in the interior band draw nothing.
            if (ty > kInteriorViewY && tile.terrain != core::Terrain::Floor) continue;
            float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            float baseY = static_cast<float>(ty) + 1.0f;

            if (tile.hasCrop) {
                int stage = core::cropStageOf(tile, now);
                // Corn and sunflower late stages are 16x32 - a tile taller.
                bool tall = (tile.cropSpeciesId == core::kCropCorn ||
                             tile.cropSpeciesId == core::kCropSunflower) &&
                            stage >= 2;
                items[count++] = {baseY, sx, tall ? sy - 32.0f : sy,
                                  spriteForCropStage(tile.cropSpeciesId, stage, tile.watered),
                                  0.5f};
            } else if (tile.decoration == core::Decoration::None &&
                       tile.placed == core::Placed::None) {
                int bloom = bloomSpriteAt(tile, tx, ty, now);
                if (bloom >= 0) items[count++] = {baseY, sx, sy, bloom, 0.5f};
            }
            if (!tile.hasCrop && tile.decoration != core::Decoration::None) {
                bool ready = core::nodeReady(tile, now);
                int tier = clampTier(tile.decoTier);
                switch (tile.decoration) {
                    case core::Decoration::Tree: {
                        // Which biome's tree art this region uses (visual
                        // only - Meadow keeps the classic free-pack trees;
                        // birch/cherry/pine/snow come from the Sorry pack).
                        core::Biome biome = core::biomeAt(state_->worldSeed, tx, ty);
                        static const int kSlimByBiome[5] = {atlas_prop_tree_idx, atlas_tree_birch_idx,
                                                            atlas_tree_cherry_idx, atlas_tree_pine_idx,
                                                            atlas_tree_snow_idx};
                        static const int kBigByBiome[5] = {atlas_prop_tree_big_idx, atlas_tree_birch_big_idx,
                                                           atlas_tree_cherry_big_idx, atlas_tree_pine_big_idx,
                                                           atlas_tree_snow_big_idx};
                        static const int kStumpByBiome[5] = {atlas_prop_stump_idx, atlas_stump_birch_idx,
                                                             atlas_stump_cherry_idx, atlas_stump_pine_idx,
                                                             atlas_stump_pine_idx};
                        // Fall biome trees: three autumn tones (slim and
                        // big), with the odd bare dead tree among the big.
                        static const int kFallSlim[3] = {atlas_tree_fall_0_idx, atlas_tree_fall_1_idx,
                                                         atlas_tree_fall_2_idx};
                        static const int kFallBig[3] = {atlas_tree_fall_big_0_idx,
                                                        atlas_tree_fall_big_1_idx,
                                                        atlas_tree_fall_big_2_idx};
                        bool fallBiome = biome == core::Biome::Fall;
                        int b = static_cast<int>(biome);
                        bool snowBiome = biome == core::Biome::Snow;
                        int rawTier = tile.decoTier; // 3 = the ancient giant
                        if (!ready) {
                            // Tier 0 regrows as a sprout (also covers the
                            // player-planted sapling, which is tier 0);
                            // chopped big trees show a stump first, then a
                            // sprout for the back half of the regrow time.
                            bool sprouting =
                                tier == 0 ||
                                core::elapsedSeconds(tile.timestamp, now) * 2 >=
                                    core::kTreeBalance.respawnSec[tier];
                            if (trunkFallPlaying(tx, ty)) {
                                // The fall animation draws this stump.
                            } else if (sprouting) {
                                items[count++] = {baseY, sx, sy, atlas_prop_sapling_idx, 0.5f};
                            } else if (rawTier >= 3) {
                                // A giant leaves a giant's stump: the grand
                                // rooted cut (32x16-normalized).
                                items[count++] = {baseY, sx - 16.0f, sy, atlas_stump_grand_idx,
                                                  0.5f};
                            } else if (tier == 2) {
                                // Fruit trees leave the broad root-stump.
                                items[count++] = {baseY, sx - 16.0f, sy, atlas_stump_broad_idx,
                                                  0.5f};
                            } else if (b == 0) {
                                // Meadow stumps come in three cuts, hash-
                                // picked per tile (the classic 24x16 one
                                // plus the sheet's two 16x16 variants).
                                switch (visHash(tx, ty) % 3) {
                                    case 0:
                                        items[count++] = {baseY, sx - 8.0f, sy, kStumpByBiome[0],
                                                          0.5f};
                                        break;
                                    case 1:
                                        items[count++] = {baseY, sx, sy, atlas_stump_v1_idx, 0.5f};
                                        break;
                                    default:
                                        items[count++] = {baseY, sx, sy, atlas_stump_v2_idx, 0.5f};
                                        break;
                                }
                            } else if (fallBiome) {
                                items[count++] = {baseY, sx - 16.0f, sy, atlas_stump_fall_idx, 0.5f};
                            } else {
                                items[count++] = {baseY, sx, sy, kStumpByBiome[b], 0.5f};
                            }
                        } else if (rawTier >= 3) {
                            // The ancient giant: 48x48 art, a full three
                            // tiles wide and tall, trunk rooted here.
                            items[count++] = {baseY, sx - 32.0f, sy - 64.0f, atlas_tree_ancient_idx,
                                              0.7f};
                        } else if (fallBiome) {
                            uint32_t v = visHash(tx, ty);
                            if (tier == 0) {
                                items[count++] = {baseY, sx - 16.0f, sy - 40.0f, kFallSlim[v % 3], 0.7f};
                            } else if (v % 7 == 0) {
                                items[count++] = {baseY, sx - 16.0f, sy - 64.0f,
                                                  atlas_tree_fall_dead_0_idx, 0.7f};
                            } else if (v % 7 == 1) {
                                items[count++] = {baseY, sx - 32.0f, sy - 64.0f,
                                                  atlas_tree_fall_dead_1_idx, 0.7f};
                            } else {
                                items[count++] = {baseY, sx - 32.0f, sy - 64.0f, kFallBig[v % 3], 0.7f};
                            }
                        } else if (tier == 0) {
                            items[count++] = {baseY, sx, sy - 32.0f, kSlimByBiome[b], 0.7f};
                        } else if (snowBiome) {
                            // Snowy big tree is 40x48-normalized - a full
                            // three tiles wide on screen (tiers 1+2).
                            items[count++] = {baseY, sx - 24.0f, sy - 64.0f, kBigByBiome[4], 0.7f};
                        } else if (tier == 1) {
                            // Big trees sway in the wind (Sorry pack idle
                            // rows), each on its own phase so a forest
                            // doesn't wave in lockstep.
                            static const int kSway[4][12] = {
                                {atlas_treesway_oak_0_idx, atlas_treesway_oak_1_idx, atlas_treesway_oak_2_idx,
                                 atlas_treesway_oak_3_idx, atlas_treesway_oak_4_idx, atlas_treesway_oak_5_idx,
                                 atlas_treesway_oak_6_idx, atlas_treesway_oak_7_idx, atlas_treesway_oak_8_idx,
                                 atlas_treesway_oak_9_idx, atlas_treesway_oak_10_idx, atlas_treesway_oak_11_idx},
                                {atlas_treesway_birch_0_idx, atlas_treesway_birch_1_idx, atlas_treesway_birch_2_idx,
                                 atlas_treesway_birch_3_idx, atlas_treesway_birch_4_idx, atlas_treesway_birch_5_idx,
                                 atlas_treesway_birch_6_idx, atlas_treesway_birch_7_idx},
                                {atlas_treesway_cherry_0_idx, atlas_treesway_cherry_1_idx, atlas_treesway_cherry_2_idx,
                                 atlas_treesway_cherry_3_idx, atlas_treesway_cherry_4_idx, atlas_treesway_cherry_5_idx,
                                 atlas_treesway_cherry_6_idx, atlas_treesway_cherry_7_idx},
                                {atlas_treesway_pine_0_idx, atlas_treesway_pine_1_idx, atlas_treesway_pine_2_idx,
                                 atlas_treesway_pine_3_idx, atlas_treesway_pine_4_idx, atlas_treesway_pine_5_idx,
                                 atlas_treesway_pine_6_idx, atlas_treesway_pine_7_idx}};
                            static const int kSwayLen[4] = {12, 8, 8, 8};
                            int sprite = kBigByBiome[b];
                            if (b < 4) {
                                uint32_t phase = static_cast<uint32_t>(animFrame_ / 9) + visHash(tx, ty);
                                sprite = kSway[b][phase % static_cast<uint32_t>(kSwayLen[b])];
                            }
                            items[count++] = {baseY, sx - 16.0f, sy - 32.0f, sprite, 0.7f};
                        } else {
                            items[count++] = {baseY, sx - 16.0f, sy - 32.0f,
                                              kFruitTrees[visHash(tx, ty) % 4], 0.7f};
                        }
                        break;
                    }
                    case core::Decoration::Rock:
                        if (!ready) {
                            items[count++] = {baseY, sx, sy, atlas_prop_pebble_idx, 0.6f};
                        } else if (tier == 0) {
                            items[count++] = {baseY, sx, sy, atlas_prop_rock_idx, 0.6f};
                        } else if (tier == 1) {
                            // 32x24-normalized boulder cluster.
                            items[count++] = {baseY, sx - 16.0f, sy - 16.0f, atlas_prop_rock2_idx, 0.6f};
                        } else {
                            // 40x40-normalized mossy boulder.
                            items[count++] = {baseY, sx - 24.0f, sy - 48.0f, atlas_prop_rock3_idx, 0.65f};
                        }
                        break;
                    case core::Decoration::Bush:
                        items[count++] = {baseY, sx, sy, ready ? kBushByTier[tier] : atlas_prop_bush_empty_idx, 0.6f};
                        break;
                    case core::Decoration::Mushroom:
                        if (!ready) {
                            items[count++] = {baseY, sx, sy, atlas_prop_sapling_idx, 0.6f};
                        } else if (tier == 2) {
                            // 32x16-normalized skull mushroom.
                            items[count++] = {baseY, sx - 16.0f, sy, kMushByTier[2], 0.6f};
                        } else {
                            items[count++] = {baseY, sx, sy, kMushByTier[tier], 0.6f};
                        }
                        break;
                    case core::Decoration::Pebble:
                        items[count++] = {baseY, sx, sy, atlas_prop_pebble_idx, 0.5f};
                        break;
                    case core::Decoration::Grave: {
                        static const int kGraves[core::kGraveVariants] = {
                            atlas_grave_0_idx, atlas_grave_1_idx, atlas_grave_2_idx, atlas_grave_3_idx,
                            atlas_grave_4_idx, atlas_grave_5_idx, atlas_grave_6_idx, atlas_grave_7_idx};
                        int g = tile.decoTier % core::kGraveVariants;
                        // The last two are tall crosses (16x32).
                        items[count++] = {baseY, sx, g >= 6 ? sy - 32.0f : sy, kGraves[g], 0.6f};
                        break;
                    }
                    case core::Decoration::SpiderNest:
                        if (!ready) {
                            items[count++] = {baseY, sx, sy, atlas_nest_spent_idx, 0.5f};
                        } else if (tier == 2) {
                            items[count++] = {baseY, sx - 32.0f, sy - 52.0f, atlas_nest_2_idx, 0.6f};
                        } else {
                            items[count++] = {baseY, sx - 16.0f, sy - (tier ? 28.0f : 32.0f),
                                              tier ? atlas_nest_1_idx : atlas_nest_0_idx, 0.6f};
                        }
                        break;
                    case core::Decoration::FallenLog: {
                        // Deadfall, hash-picked: plain log (16px), the
                        // sprouting log, or the mossy shroomy one (32px).
                        switch (visHash(tx, ty) % 3) {
                            case 0:
                                items[count++] = {baseY, sx, sy, atlas_log_small_idx, 0.5f};
                                break;
                            case 1:
                                items[count++] = {baseY, sx - 16.0f, sy, atlas_log_sprout_idx, 0.5f};
                                break;
                            default:
                                items[count++] = {baseY, sx - 16.0f, sy, atlas_log_shroom_idx, 0.5f};
                                break;
                        }
                        break;
                    }
                    case core::Decoration::WildPumpkin: {
                        // Wild plants show their own lifecycle: sprouts,
                        // half-growns, and ripe ones mixed through the
                        // patch (wildStageAt staggers them per tile).
                        static const int kWP[3] = {atlas_crop_pumpkin_1_idx,
                                                   atlas_crop_pumpkin_2_idx,
                                                   atlas_crop_pumpkin_3_idx};
                        items[count++] = {baseY, sx, sy, kWP[wildStageAt(tile, tx, ty, now) - 1],
                                          0.6f};
                        break;
                    }
                    case core::Decoration::WildSunflower: {
                        int ws = wildStageAt(tile, tx, ty, now);
                        if (ws == 1) {
                            items[count++] = {baseY, sx, sy, atlas_crop_sunflower_1_idx, 0.6f};
                        } else {
                            // Stages 2-3 are 16x32 - a tile taller.
                            items[count++] = {baseY, sx, sy - 32.0f,
                                              ws == 2 ? atlas_crop_sunflower_2_idx
                                                      : atlas_crop_sunflower_3_idx,
                                              0.6f};
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            switch (tile.placed) {
                case core::Placed::Fence: {
                    // Full 16-piece premium fence: rails also connect into
                    // gate leaves so a gate in a run keeps its rails.
                    auto fenceAt = [&](int32_t x, int32_t y) {
                        core::Placed p = state_->world.tileAt(x, y).placed;
                        return p == core::Placed::Fence || p == core::Placed::Gate ||
                               p == core::Placed::GateRight;
                    };
                    int m = (fenceAt(tx, ty - 1) ? 1 : 0) | (fenceAt(tx + 1, ty) ? 2 : 0) |
                            (fenceAt(tx, ty + 1) ? 4 : 0) | (fenceAt(tx - 1, ty) ? 8 : 0);
                    items[count++] = {baseY, sx, sy, kAtFence[m], 0.55f};
                    break;
                }
                case core::Placed::Camp: {
                    float ox, oy;
                    footprintOffsetForItem(core::kItemCamp, &ox, &oy);
                    items[count++] = {baseY, sx + ox, sy + oy, atlas_place_camp_idx, 0.7f};
                    break;
                }
                case core::Placed::Coop: {
                    float ox, oy;
                    footprintOffsetForItem(core::kItemCoop, &ox, &oy);
                    items[count++] = {baseY, sx + ox, sy + oy, atlas_place_coop_idx, 0.7f};
                    break;
                }
                case core::Placed::Barn: {
                    float ox, oy;
                    footprintOffsetForItem(core::kItemBarn, &ox, &oy);
                    items[count++] = {baseY, sx + ox, sy + oy, atlas_place_barn_idx, 0.7f};
                    break;
                }
                case core::Placed::Chest: {
                    // Chests take the wood of the biome they're placed in
                    // (Sorry-pack wood-typed chests): oak in the Meadow,
                    // birch/cherry/pine in their forests, pine up north.
                    // The crafted upgrade tiers override via decoTier
                    // (4 = silver, 5 = gold).
                    static const int kChestC[6] = {atlas_chest_oak_idx, atlas_chest_birch_idx,
                                                   atlas_chest_cherry_idx, atlas_chest_pine_idx,
                                                   atlas_chest_silver_idx, atlas_chest_gold_idx};
                    static const int kChestO[6] = {atlas_chest_oak_open_idx, atlas_chest_birch_open_idx,
                                                   atlas_chest_cherry_open_idx, atlas_chest_pine_open_idx,
                                                   atlas_chest_silver_open_idx, atlas_chest_gold_open_idx};
                    int wood;
                    if (tile.decoTier >= 4 && tile.decoTier <= 5) {
                        wood = tile.decoTier;
                    } else {
                        switch (core::biomeAt(state_->worldSeed, tx, ty)) {
                            case core::Biome::Birch: wood = 1; break;
                            case core::Biome::Cherry: wood = 2; break;
                            case core::Biome::Pine:
                            case core::Biome::Snow: wood = 3; break;
                            default: wood = 0; break;
                        }
                    }
                    float ox, oy;
                    footprintOffsetForItem(core::kItemChest, &ox, &oy);
                    bool open = chestOpen_ && chestX_ == tx && chestY_ == ty;
                    items[count++] = {baseY, sx + ox, sy + oy, open ? kChestO[wood] : kChestC[wood],
                                      0.6f};
                    break;
                }
                case core::Placed::Lamp: {
                    static const int kLamps[3] = {atlas_place_lamp_idx, atlas_lamp_1_idx,
                                                  atlas_lamp_2_idx};
                    items[count++] = {baseY, sx, sy, kLamps[tile.decoTier % 3], 0.6f};
                    break;
                }
                case core::Placed::JackOLantern: {
                    // Unlit by day; after dusk the carved face flickers
                    // through the sheet's three glow frames.
                    static const int kJack[4] = {atlas_jack_0_idx, atlas_jack_1_idx, atlas_jack_2_idx,
                                                 atlas_jack_3_idx};
                    int f = 0;
                    if (core::darkness(now) > 0.2f) {
                        f = 1 + static_cast<int>((animFrame_ / 10 + visHash(tx, ty)) % 3);
                    }
                    items[count++] = {baseY, sx, sy, kJack[f], 0.6f};
                    break;
                }
                case core::Placed::Candle: {
                    static const int kCandles[3] = {atlas_candle_0_idx, atlas_candle_1_idx,
                                                    atlas_candle_2_idx};
                    items[count++] = {baseY, sx, sy, kCandles[tile.decoTier % 3], 0.6f};
                    break;
                }
                case core::Placed::Gravestone: {
                    static const int kStones[core::kGraveVariants] = {
                        atlas_grave_0_idx, atlas_grave_1_idx, atlas_grave_2_idx, atlas_grave_3_idx,
                        atlas_grave_4_idx, atlas_grave_5_idx, atlas_grave_6_idx, atlas_grave_7_idx};
                    int g = tile.decoTier % core::kGraveVariants;
                    items[count++] = {baseY, sx, g >= 6 ? sy - 32.0f : sy, kStones[g], 0.6f};
                    break;
                }
                case core::Placed::Chair: {
                    // decoTier = facing (right/left/back/front), cycled
                    // by pressing A on the placed chair.
                    static const int kChairs[4] = {atlas_chair_0_idx, atlas_chair_1_idx,
                                                   atlas_chair_2_idx, atlas_chair_3_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kChairs[tile.decoTier % 4], 0.6f};
                    break;
                }
                case core::Placed::Bed: {
                    static const int kBeds[3] = {atlas_bed_0_idx, atlas_bed_1_idx, atlas_bed_2_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kBeds[tile.decoTier % 3], 0.6f};
                    break;
                }
                case core::Placed::Table: {
                    // decoTier = wood type (oak/birch/cherry/pine).
                    static const int kTables[4] = {atlas_table_w0_idx, atlas_table_w1_idx,
                                                   atlas_table_w2_idx, atlas_table_w3_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kTables[tile.decoTier % 4], 0.6f};
                    break;
                }
                case core::Placed::Dresser: {
                    static const int kDressers[4] = {atlas_dresser_w0_idx, atlas_dresser_w1_idx,
                                                     atlas_dresser_w2_idx, atlas_dresser_w3_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kDressers[tile.decoTier % 4], 0.6f};
                    break;
                }
                case core::Placed::Stool: {
                    static const int kStools[4] = {atlas_stool_w0_idx, atlas_stool_w1_idx,
                                                   atlas_stool_w2_idx, atlas_stool_w3_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kStools[tile.decoTier % 4], 0.6f};
                    break;
                }
                case core::Placed::Bench: {
                    static const int kBenches[4] = {atlas_bench_w0_idx, atlas_bench_w1_idx,
                                                    atlas_bench_w2_idx, atlas_bench_w3_idx};
                    items[count++] = {baseY, sx, sy - 32.0f, kBenches[tile.decoTier % 4], 0.6f};
                    break;
                }
                case core::Placed::Workbench:
                    items[count++] = {baseY, sx, sy - 32.0f, atlas_place_workbench_idx, 0.6f};
                    break;
                case core::Placed::Gate:
                case core::Placed::GateRight: {
                    // Gate leaves swing open when you're close. Each leaf
                    // is its own single-tile placeable now - pair a Gate
                    // (left) with a GateRight on the next tile for the
                    // classic double gate, or use one alone.
                    float gdx = state_->playerPos.x - (static_cast<float>(tx) + 0.5f);
                    float gdy = state_->playerPos.y - (static_cast<float>(ty) + 0.5f);
                    bool open = gdx * gdx + gdy * gdy < 1.8f;
                    int spr = tile.placed == core::Placed::Gate
                                  ? (open ? atlas_place_gate_l_open_idx : atlas_place_gate_l_idx)
                                  : (open ? atlas_place_gate_r_open_idx : atlas_place_gate_r_idx);
                    items[count++] = {baseY, sx, sy, spr, 0.55f};
                    break;
                }
                case core::Placed::Well:
                    items[count++] = {baseY, sx - 16.0f, sy - 32.0f, atlas_place_well_idx, 0.65f};
                    break;
                case core::Placed::Beehive: {
                    items[count++] = {baseY, sx - 16.0f, sy - 32.0f, atlas_place_beehive_idx, 0.65f};
                    // A worker bee circles every placed hive.
                    float t = static_cast<float>(animFrame_) * 0.06f + visHash(tx, ty) % 7;
                    float bx = sx + std::cos(t) * 22.0f;
                    float by = sy - 34.0f + std::sin(t * 1.7f) * 10.0f;
                    if (count < kQueueMax - 1) {
                        items[count++] = {baseY + 0.01f, bx, by,
                                          (animFrame_ / 6) % 2 ? atlas_bee_1_idx : atlas_bee_0_idx, 0.85f};
                    }
                    break;
                }
                // The survival RPG's stations and shrines (art/rpg).
                case core::Placed::Forge:
                    items[count++] = {baseY, sx, sy, atlas_rpg_station_forge_idx, 0.55f};
                    break;
                case core::Placed::Cauldron:
                    items[count++] = {baseY, sx - 8.0f, sy, atlas_rpg_station_alchemy_idx, 0.55f};
                    break;
                case core::Placed::SapTap:
                    items[count++] = {baseY, sx, sy, atlas_rpg_icon_sap_idx, 0.55f};
                    break;
                case core::Placed::Greenhouse:
                    items[count++] = {baseY, sx, sy, atlas_rpg_plant_bloom_3_idx, 0.55f};
                    break;
                case core::Placed::SpiritLantern: {
                    static const int kWisp[4] = {atlas_rpg_spirit_wisp_0_idx, atlas_rpg_spirit_wisp_1_idx,
                                                 atlas_rpg_spirit_wisp_2_idx, atlas_rpg_spirit_wisp_3_idx};
                    items[count++] = {baseY, sx, sy - 8.0f, kWisp[(animFrame_ / 10) % 4], 0.6f};
                    break;
                }
                case core::Placed::HotSpring:
                    items[count++] = {baseY, sx, sy, atlas_rpg_status_burning_idx, 0.55f};
                    break;
                case core::Placed::Shrine: {
                    static const int kRuined[4] = {atlas_rpg_shrine_bloom_ruined_idx, atlas_rpg_shrine_frost_ruined_idx,
                                                   atlas_rpg_shrine_ember_ruined_idx, atlas_rpg_shrine_hollow_ruined_idx};
                    static const int kLit[4] = {atlas_rpg_shrine_bloom_restored_idx, atlas_rpg_shrine_frost_restored_idx,
                                                atlas_rpg_shrine_ember_restored_idx, atlas_rpg_shrine_hollow_restored_idx};
                    int school = tile.decoTier & 3;
                    bool lit = (state_->magic.schoolsUnlocked >> school) & 1;
                    items[count++] = {baseY, sx - 16.0f, sy - 32.0f, lit ? kLit[school] : kRuined[school], 0.65f};
                    break;
                }
                case core::Placed::Campfire: {
                    items[count++] = {baseY, sx, sy, atlas_place_campfire_idx, 0.55f};
                    static const int kFire[4] = {atlas_fire_0_idx, atlas_fire_1_idx,
                                                 atlas_fire_2_idx, atlas_fire_3_idx};
                    if (count < kQueueMax - 1) {
                        items[count++] = {baseY + 0.01f, sx, sy - 14.0f,
                                          kFire[(animFrame_ / 8) % 4], 0.6f};
                    }
                    break;
                }
                case core::Placed::Sign:
                    items[count++] = {baseY, sx, sy, atlas_place_sign_idx, 0.55f};
                    break;
                case core::Placed::Mailbox:
                    items[count++] = {baseY, sx, sy - 32.0f, atlas_place_mailbox_idx, 0.6f};
                    break;
                case core::Placed::MineShaft:
                    items[count++] = {baseY, sx - 16.0f, sy - 32.0f, atlas_place_mineshaft_idx, 0.65f};
                    break;
                case core::Placed::Wall: {
                    if (ty > kInteriorViewY || tile.decoTier % 2 == 1) {
                        // Interior ring: the pack's 9-slice room kit -
                        // dark band north, thin frame strips east/west,
                        // light band south (corners built in). Free-
                        // standing dividers inside use the dark band.
                        auto voidAt = [&](int32_t x, int32_t y) {
                            return state_->world.tileAt(x, y).terrain != core::Terrain::Floor;
                        };
                        bool vN = voidAt(tx, ty - 1), vS = voidAt(tx, ty + 1);
                        bool vW = voidAt(tx - 1, ty), vE = voidAt(tx + 1, ty);
                        int spr = vS ? (vW ? atlas_iw_sw_idx
                                        : vE ? atlas_iw_se_idx
                                             : atlas_iw_s_idx)
                                  : vN ? (vW ? atlas_iw_nw_idx
                                          : vE ? atlas_iw_ne_idx
                                               : atlas_iw_n_idx)
                                       : (vW ? atlas_iw_w_idx
                                          : vE ? atlas_iw_e_idx
                                               : atlas_iw_n_idx);
                        items[count++] = {baseY, sx, sy, spr, 0.55f};
                        break;
                    }
                    // Horizontal runs get the framed trim columns at their
                    // ends; mids, lone walls, and vertical runs all use
                    // the plain panel piece. (The facade's center column
                    // is interior floor art, not wall - see prep_assets.)
                    auto wallAt = [&](int32_t x, int32_t y) {
                        core::Placed p = state_->world.tileAt(x, y).placed;
                        return p == core::Placed::Wall || p == core::Placed::Door;
                    };
                    bool w = wallAt(tx - 1, ty), e = wallAt(tx + 1, ty);
                    int spr = atlas_place_wall_idx;
                    if (e && !w) spr = atlas_wall_l_idx;
                    else if (w && !e) spr = atlas_wall_r_idx;
                    items[count++] = {baseY, sx, sy - 32.0f, spr, 0.6f};
                    break;
                }
                case core::Placed::Roof: {
                    // Roofs are 2D areas: the column (E/W neighbors) picks
                    // the left/mid/right trim, and the row position from
                    // the top picks the art - scalloped ridge for the top
                    // row, the band one row down, shingle fill deeper.
                    // Each 16x32 piece overhangs the tile above; southern
                    // rows Y-sort over northern ones, so the composite
                    // stacks into one continuous roof.
                    auto roofAt = [&](int32_t x, int32_t y) {
                        return state_->world.tileAt(x, y).placed == core::Placed::Roof;
                    };
                    static const int kRoofTop[4] = {atlas_rooftop_l_idx, atlas_rooftop_m_idx,
                                                    atlas_rooftop_m2_idx, atlas_rooftop_r_idx};
                    static const int kRoofBand[4] = {atlas_roof_l_idx, atlas_roof_m_idx,
                                                     atlas_roof_m2_idx, atlas_roof_r_idx};
                    static const int kRoofFill[4] = {atlas_rooffill_l_idx, atlas_rooffill_m_idx,
                                                     atlas_rooffill_m2_idx, atlas_rooffill_r_idx};
                    bool w = roofAt(tx - 1, ty), e = roofAt(tx + 1, ty);
                    int col = (w && e) ? ((tx & 1) ? 2 : 1) : (e ? 0 : (w ? 3 : 0));
                    const int* row = !roofAt(tx, ty - 1)       ? kRoofTop
                                     : !roofAt(tx, ty - 2)     ? kRoofBand
                                                               : kRoofFill;
                    items[count++] = {baseY, sx, sy - 32.0f, row[col], 0.6f};
                    break;
                }
                case core::Placed::Door: {
                    float ddx = state_->playerPos.x - (static_cast<float>(tx) + 0.5f);
                    float ddy = state_->playerPos.y - (static_cast<float>(ty) + 0.5f);
                    bool open = ddx * ddx + ddy * ddy < 1.8f;
                    if (ty > kInteriorViewY) {
                        // Interior exit: bare door leaf on the south band.
                        items[count++] = {baseY, sx, sy, atlas_iw_s_idx, 0.55f};
                        if (count < kQueueMax - 1) {
                            items[count++] = {baseY + 0.004f, sx, sy,
                                              open ? atlas_door_leaf_open_idx
                                                   : atlas_door_leaf_idx,
                                              0.56f};
                        }
                        break;
                    }
                    // The door is just the door - one tile, like the
                    // gates. Set into a wall run, the run's plank band
                    // continues above it, drawn from the same band sprite
                    // the wall facade uses - backdrop belongs to the wall,
                    // not the door item.
                    bool inRun =
                        state_->world.tileAt(tx - 1, ty).placed == core::Placed::Wall ||
                        state_->world.tileAt(tx + 1, ty).placed == core::Placed::Wall;
                    if (inRun) {
                        items[count++] = {baseY, sx, sy - 32.0f, atlas_wall_band_idx, 0.6f};
                    }
                    if (count < kQueueMax - 1) {
                        items[count++] = {baseY + 0.004f, sx, sy,
                                          open ? atlas_place_door_open_idx : atlas_place_door_idx,
                                          0.6f};
                    }
                    break;
                }
                // ---- Village houses (step 7e) ----------------------------
                // Drawn from parts (see prep_assets "Village houses"): a
                // ground shadow, the door-less body (decoTier = Cottage
                // style), a grass skirt on grass, and the wooden door -
                // animated for the house the player is walking up to.
                // Offsets are source px within the pack's house cell (64px
                // small house/hut, 96x80 brick), placed at 2x so the house
                // stands where the old single-sprite version did.
                case core::Placed::Cottage:
                case core::Placed::Hut:
                case core::Placed::Manor: {
                    static const int kCottage[core::kCottageStyles] = {
                        atlas_place_cottage_idx, atlas_place_cottage_v1_idx,
                        atlas_place_cottage_v2_idx, atlas_place_cottage_v3_idx};
                    static const int kDoor[core::kDoorFrames] = {
                        atlas_house_door_0_idx, atlas_house_door_1_idx, atlas_house_door_2_idx,
                        atlas_house_door_3_idx, atlas_house_door_4_idx, atlas_house_door_5_idx,
                        atlas_house_door_6_idx, atlas_house_door_7_idx};
                    struct Part {
                        int sprite;
                        float ox, oy;
                    };
                    bool manor = tile.placed == core::Placed::Manor;
                    float cx = sx + (manor ? -78.0f : -48.0f); // cell origin
                    float cy = sy + (manor ? -122.0f : -92.0f);
                    int style = core::houseStyle(tile.placed, tile.decoTier);
                    Part body, grass, shadow, door;
                    if (tile.placed == core::Placed::Cottage) {
                        body = {kCottage[style], 4, 0};
                        grass = {style ? atlas_house_grass_cottage_light_idx
                                       : atlas_house_grass_cottage_idx,
                                 4, 53};
                        shadow = {atlas_house_shadow_small_idx, 5, 51};
                        door = {0, 30, 39};
                    } else if (tile.placed == core::Placed::Hut) {
                        body = {atlas_place_hut_idx, 4, 9};
                        grass = {atlas_house_grass_hut_idx, 7, 53};
                        shadow = {atlas_house_shadow_hut_idx, 6, 52};
                        door = {0, 30, 39};
                    } else {
                        body = {atlas_place_manor_idx, 5, 5};
                        grass = {atlas_house_grass_manor_idx, 8, 70};
                        shadow = {atlas_house_shadow_manor_idx, 9, 61};
                        door = {0, 38, 54};
                    }
                    int frame = 0;
                    if (houseDoor_.valid && houseDoor_.tx == tx && houseDoor_.ty == ty) {
                        frame = core::doorFrame(houseDoor_.anim);
                    }
                    door.sprite = kDoor[frame];
                    items[count++] = {baseY, cx + body.ox * 2.0f, cy + body.oy * 2.0f, body.sprite,
                                      0.7f};
                    if (count < kQueueMax - 3) {
                        // The shadow sorts just ahead of the house's row so
                        // whatever stands on or south of it draws over it.
                        items[count++] = {baseY - 0.5f, cx + shadow.ox * 2.0f,
                                          cy + shadow.oy * 2.0f, shadow.sprite, 0.7f};
                        if (core::houseGrassSkirt(tile.terrain,
                                                  core::biomeAt(state_->worldSeed, tx, ty))) {
                            items[count++] = {baseY + 0.002f, cx + grass.ox * 2.0f,
                                              cy + grass.oy * 2.0f, grass.sprite, 0.7f};
                        }
                        items[count++] = {baseY + 0.004f, cx + door.ox * 2.0f, cy + door.oy * 2.0f,
                                          door.sprite, 0.7f};
                    }
                    break;
                }
                // ---- end village houses (step 7e) ------------------------
                case core::Placed::Snowman:
                    items[count++] = {baseY, sx, sy - 32.0f, atlas_place_snowman_idx, 0.6f};
                    break;
                case core::Placed::Trough:
                    items[count++] = {baseY, sx, sy,
                                      tile.decoTier ? atlas_place_trough_full_idx
                                                    : atlas_place_trough_idx,
                                      0.6f};
                    break;
                case core::Placed::HayBale:
                    // decoTier: 0 = single bale, 1 = the long double bale
                    // (32px art spills onto the east tile).
                    items[count++] = {baseY, sx, sy,
                                      tile.decoTier ? atlas_place_haybale_l_idx
                                                    : atlas_place_haybale_idx,
                                      0.6f};
                    break;
                case core::Placed::WaterTray: {
                    // decoTier = fill level: 0 full, 1 half, 2 empty. A
                    // full watering can tops it up; it dries over time.
                    static const int kTray[3] = {atlas_watertray_0_idx, atlas_watertray_1_idx,
                                                 atlas_watertray_2_idx};
                    items[count++] = {baseY, sx, sy, kTray[tile.decoTier % 3], 0.6f};
                    break;
                }
                case core::Placed::Boat: {
                    // Moored rowboat, bobbing gently on the water.
                    float bob = std::sin(static_cast<float>(animFrame_) * 0.05f +
                                         static_cast<float>(visHash(tx, ty) % 7)) * 2.0f;
                    items[count++] = {baseY, sx - 32.0f, sy + bob, atlas_place_boat_idx, 0.6f};
                    break;
                }
                case core::Placed::Picnic:
                    items[count++] = {baseY, sx - 32.0f, sy - 32.0f, atlas_place_picnic_idx, 0.6f};
                    break;
                case core::Placed::Present: {
                    static const int kPresents[5] = {atlas_place_present_0_idx, atlas_place_present_1_idx,
                                                     atlas_place_present_2_idx, atlas_place_present_3_idx,
                                                     atlas_place_present_4_idx};
                    items[count++] = {baseY, sx, sy, kPresents[tile.decoTier % 5], 0.6f};
                    break;
                }
                case core::Placed::XmasTree:
                    items[count++] = {baseY, sx - 32.0f, sy - 96.0f,
                                      (animFrame_ / 16) % 2 ? atlas_place_xmas_1_idx
                                                            : atlas_place_xmas_0_idx,
                                      0.7f};
                    break;
                default:
                    break;
            }
        }
    }

    // Tamed animals idle around their building; a product icon floats up
    // when there's something to collect.
    static const float kHomeOffsets[4][2] = {{1.3f, 0.6f}, {-1.2f, 0.9f}, {0.4f, 1.4f}, {-0.5f, 1.7f}};
    for (size_t ai = 0; ai < state_->animals.size(); ai++) {
        const core::TamedAnimal& a = state_->animals[ai];
        // Slot around the building by how many earlier list entries share
        // this home - stable regardless of taming order.
        int perHome = 0;
        for (size_t j = 0; j < ai; j++) {
            if (state_->animals[j].homeX == a.homeX && state_->animals[j].homeY == a.homeY) perHome++;
        }
        const float* off = kHomeOffsets[perHome % 4];
        float wx = static_cast<float>(a.homeX) + 0.5f + off[0];
        float wy = static_cast<float>(a.homeY) + 1.0f + off[1];
        // Inside their coop/barn, the flock idles around the room instead
        // of around the building (same offsets, remapped to the room's
        // center - so walking in shows everyone at home).
        if (inInterior()) {
            core::InteriorData* room = state_->interiorAt(a.homeX, a.homeY);
            if (!room) continue;
            int32_t ax, ay;
            core::interiorAnchor(a.homeX, a.homeY, &ax, &ay);
            wx = static_cast<float>(ax) + 0.5f + off[0];
            wy = static_cast<float>(ay + room->h / 2) + off[1];
        }
        if (wx < tileMinX || wx > tileMaxX + 1 || wy < tileMinY || wy > tileMaxY + 1) continue;

        // Color-variant sprite tables: [variant][frame]. Variant 0 is the
        // classic free-pack art; 1-4 are the premium recolors. Babies use
        // the premium chick/calf sheets (all five colors).
        static const int kChickIdle[5][2] = {
            {atlas_chicken_0_idx, atlas_chicken_1_idx}, {atlas_chicken1_0_idx, atlas_chicken1_1_idx},
            {atlas_chicken2_0_idx, atlas_chicken2_1_idx}, {atlas_chicken3_0_idx, atlas_chicken3_1_idx},
            {atlas_chicken4_0_idx, atlas_chicken4_1_idx}};
        static const int kCowIdle[5][2] = {
            {atlas_cow_0_idx, atlas_cow_1_idx}, {atlas_cow1_0_idx, atlas_cow1_1_idx},
            {atlas_cow2_0_idx, atlas_cow2_1_idx}, {atlas_cow3_0_idx, atlas_cow3_1_idx},
            {atlas_cow4_0_idx, atlas_cow4_1_idx}};
        static const int kChickBaby[5][2] = {
            {atlas_chick0_0_idx, atlas_chick0_1_idx}, {atlas_chick1_0_idx, atlas_chick1_1_idx},
            {atlas_chick2_0_idx, atlas_chick2_1_idx}, {atlas_chick3_0_idx, atlas_chick3_1_idx},
            {atlas_chick4_0_idx, atlas_chick4_1_idx}};
        static const int kCowBaby[5][2] = {
            {atlas_calf0_0_idx, atlas_calf0_1_idx}, {atlas_calf1_0_idx, atlas_calf1_1_idx},
            {atlas_calf2_0_idx, atlas_calf2_1_idx}, {atlas_calf3_0_idx, atlas_calf3_1_idx},
            {atlas_calf4_0_idx, atlas_calf4_1_idx}};
        static const int kPigIdle[5][2] = {
            {atlas_pig_0_idx, atlas_pig_1_idx}, {atlas_pig1_0_idx, atlas_pig1_1_idx},
            {atlas_pig2_0_idx, atlas_pig2_1_idx}, {atlas_pig3_0_idx, atlas_pig3_1_idx},
            {atlas_pig4_0_idx, atlas_pig4_1_idx}};
        static const int kPigBaby[5][2] = {
            {atlas_piglet0_0_idx, atlas_piglet0_1_idx}, {atlas_piglet1_0_idx, atlas_piglet1_1_idx},
            {atlas_piglet2_0_idx, atlas_piglet2_1_idx}, {atlas_piglet3_0_idx, atlas_piglet3_1_idx},
            {atlas_piglet4_0_idx, atlas_piglet4_1_idx}};
        static const int kAlpacaIdle[2][2] = {{atlas_alpaca_0_idx, atlas_alpaca_1_idx},
                                              {atlas_alpaca1_0_idx, atlas_alpaca1_1_idx}};
        static const int kCatIdle[3][2] = {{atlas_cat_0_idx, atlas_cat_1_idx},
                                           {atlas_cat1_0_idx, atlas_cat1_1_idx},
                                           {atlas_cat2_0_idx, atlas_cat2_1_idx}};

        float cx = (wx - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float feetY = (wy - camY) * kScreenTilePx + platform::topH() / 2.0f;
        bool chicken = a.species == core::AnimalSpecies::Chicken;
        bool cow = a.species == core::AnimalSpecies::Cow;
        bool grown = core::elapsedAtLeast(a.tamedAt, now, core::kBabyGrowSec);
        int v = a.variant % 5;
        int frame = (animFrame_ / 24) % 2;
        if (count < kQueueMax - 2) {
            bool faceL = (perHome % 2) == 1; // alternate facing around the pen
            if (chicken) {
                // The first minute after taming, the chick is still an egg
                // (it wobbles, then hatches into the baby).
                bool egg = core::elapsedSeconds(a.tamedAt, now) < 60;
                const int* set = grown ? kChickIdle[v] : kChickBaby[v];
                int sprite = egg ? ((animFrame_ / 20) % 2 ? atlas_egg_1_idx : atlas_egg_0_idx)
                                 : set[frame];
                items[count++] = {wy, cx - 16.0f, feetY - 32.0f, sprite, 0.65f, !egg && faceL};
            } else if (a.species == core::AnimalSpecies::Pig) {
                const int* set = grown ? kPigIdle[v] : kPigBaby[v];
                items[count++] = {wy, cx - 16.0f, feetY - 32.0f, set[frame], 0.65f, faceL};
            } else if (a.species == core::AnimalSpecies::Alpaca) {
                // No dedicated cria art - the fluff arrives fully fluffed.
                items[count++] = {wy, cx - 16.0f, feetY - 32.0f, kAlpacaIdle[a.variant % 2][frame],
                                  0.65f, faceL};
            } else if (a.species == core::AnimalSpecies::Cat) {
                items[count++] = {wy, cx - 16.0f, feetY - 32.0f, kCatIdle[a.variant % 3][frame],
                                  0.65f, faceL};
            } else {
                const int* set = grown ? kCowIdle[v] : kCowBaby[v];
                items[count++] = {wy, cx - 32.0f, feetY - 64.0f, set[frame], 0.65f, faceL};
            }
            // Produce-ready icon per species (cats produce only company).
            if (a.species != core::AnimalSpecies::Cat) {
                int32_t interval = chicken ? core::kEggIntervalSec
                                   : cow   ? core::kMilkIntervalSec
                                   : a.species == core::AnimalSpecies::Pig
                                       ? core::kTruffleIntervalSec
                                       : core::kAlpacaHayIntervalSec;
                int icon = chicken ? atlas_item_egg_idx
                           : cow   ? atlas_item_milk_idx
                           : a.species == core::AnimalSpecies::Pig ? atlas_prop_mushroom_idx
                                                                   : atlas_item_hay_idx;
                if (grown && core::elapsedAtLeast(a.lastCollectedAt, now, interval)) {
                    float bob = std::sin(static_cast<float>(animFrame_) / 12.0f) * 2.0f;
                    items[count++] = {wy + 0.01f, cx - 16.0f, feetY - (cow ? 96.0f : 64.0f) + bob,
                                      icon, 0.9f};
                }
            }
        }
    }

    // Dropped item stacks sitting on the ground.
    for (const core::GroundItem& g : state_->groundItems) {
        if (g.x < tileMinX || g.x > tileMaxX || g.y < tileMinY || g.y > tileMaxY) continue;
        if (count >= kQueueMax - 1) break;
        float sx = (static_cast<float>(g.x) - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float sy = (static_cast<float>(g.y) - camY) * kScreenTilePx + platform::topH() / 2.0f;
        items[count++] = {static_cast<float>(g.y) + 1.0f, sx, sy, spriteForItem(g.item), 0.52f};
    }

    // Wild animals (chickens/cows in five colors, plus frogs near water).
    {
        static const int kChickWild[5][4] = {
            // idle0, idle1, walk0, walk1 per variant
            {atlas_chicken_0_idx, atlas_chicken_1_idx, atlas_chicken_w0_idx, atlas_chicken_w1_idx},
            {atlas_chicken1_0_idx, atlas_chicken1_1_idx, atlas_chicken1_w0_idx, atlas_chicken1_w1_idx},
            {atlas_chicken2_0_idx, atlas_chicken2_1_idx, atlas_chicken2_w0_idx, atlas_chicken2_w1_idx},
            {atlas_chicken3_0_idx, atlas_chicken3_1_idx, atlas_chicken3_w0_idx, atlas_chicken3_w1_idx},
            {atlas_chicken4_0_idx, atlas_chicken4_1_idx, atlas_chicken4_w0_idx, atlas_chicken4_w1_idx}};
        static const int kCowWild[5][4] = {
            {atlas_cow_0_idx, atlas_cow_1_idx, atlas_cow_w0_idx, atlas_cow_w1_idx},
            {atlas_cow1_0_idx, atlas_cow1_1_idx, atlas_cow1_w0_idx, atlas_cow1_w1_idx},
            {atlas_cow2_0_idx, atlas_cow2_1_idx, atlas_cow2_w0_idx, atlas_cow2_w1_idx},
            {atlas_cow3_0_idx, atlas_cow3_1_idx, atlas_cow3_w0_idx, atlas_cow3_w1_idx},
            {atlas_cow4_0_idx, atlas_cow4_1_idx, atlas_cow4_w0_idx, atlas_cow4_w1_idx}};
        // The authored critters (prep_assets emits idle0/idle1/walk0/walk1).
        static const int kPigWild[5][4] = {
            {atlas_pig_0_idx, atlas_pig_1_idx, atlas_pig_w0_idx, atlas_pig_w1_idx},
            {atlas_pig1_0_idx, atlas_pig1_1_idx, atlas_pig1_w0_idx, atlas_pig1_w1_idx},
            {atlas_pig2_0_idx, atlas_pig2_1_idx, atlas_pig2_w0_idx, atlas_pig2_w1_idx},
            {atlas_pig3_0_idx, atlas_pig3_1_idx, atlas_pig3_w0_idx, atlas_pig3_w1_idx},
            {atlas_pig4_0_idx, atlas_pig4_1_idx, atlas_pig4_w0_idx, atlas_pig4_w1_idx}};
        static const int kFoxWild[2][4] = {
            {atlas_fox_0_idx, atlas_fox_1_idx, atlas_fox_w0_idx, atlas_fox_w1_idx},
            {atlas_fox_snow_0_idx, atlas_fox_snow_1_idx, atlas_fox_snow_w0_idx,
             atlas_fox_snow_w1_idx}};
        static const int kWolfWild[2][4] = {
            {atlas_wolf_0_idx, atlas_wolf_1_idx, atlas_wolf_w0_idx, atlas_wolf_w1_idx},
            {atlas_wolf_black_0_idx, atlas_wolf_black_1_idx, atlas_wolf_black_w0_idx,
             atlas_wolf_black_w1_idx}};
        static const int kAlpacaWild[2][4] = {
            {atlas_alpaca_0_idx, atlas_alpaca_1_idx, atlas_alpaca_w0_idx, atlas_alpaca_w1_idx},
            {atlas_alpaca1_0_idx, atlas_alpaca1_1_idx, atlas_alpaca1_w0_idx, atlas_alpaca1_w1_idx}};
        static const int kCatWild[3][4] = {
            {atlas_cat_0_idx, atlas_cat_1_idx, atlas_cat_w0_idx, atlas_cat_w1_idx},
            {atlas_cat1_0_idx, atlas_cat1_1_idx, atlas_cat1_w0_idx, atlas_cat1_w1_idx},
            {atlas_cat2_0_idx, atlas_cat2_1_idx, atlas_cat2_w0_idx, atlas_cat2_w1_idx}};
        static const int kShroomWild[2][4] = {
            {atlas_shroomling_0_idx, atlas_shroomling_1_idx, atlas_shroomling_w0_idx,
             atlas_shroomling_w1_idx},
            {atlas_shroomling1_0_idx, atlas_shroomling1_1_idx, atlas_shroomling1_w0_idx,
             atlas_shroomling1_w1_idx}};

        for (const WildAnimal& w : wild_) {
            if (w.x < tileMinX || w.x > tileMaxX + 1 || w.y < tileMinY || w.y > tileMaxY + 1) continue;
            float cx = (w.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float feetY = (w.y - camY) * kScreenTilePx + platform::topH() / 2.0f;
            bool movingNow = std::fabs(w.tx - w.x) + std::fabs(w.ty - w.y) > 0.05f;
            int fastFrame = (animFrame_ / 8) % 2;
            int slowFrame = (animFrame_ / 24) % 2;
            if (count >= kQueueMax - 1) break;
            int v = w.variant % 5;
            // The walk art faces right; mirror it when heading left so
            // nobody moonwalks (idle frames are symmetric enough that the
            // flip carries through harmlessly).
            if (core::isBigFish(w)) {
                // Leftover art: the rare big fish, a shadow circling under
                // the surface (15-frame loop, drawn low in the stack).
                static const int kBigFish[15] = {
                    atlas_bigfish_0_idx,  atlas_bigfish_1_idx,  atlas_bigfish_2_idx,
                    atlas_bigfish_3_idx,  atlas_bigfish_4_idx,  atlas_bigfish_5_idx,
                    atlas_bigfish_6_idx,  atlas_bigfish_7_idx,  atlas_bigfish_8_idx,
                    atlas_bigfish_9_idx,  atlas_bigfish_10_idx, atlas_bigfish_11_idx,
                    atlas_bigfish_12_idx, atlas_bigfish_13_idx, atlas_bigfish_14_idx};
                items[count++] = {w.y - 0.3f, cx - 16.0f, feetY - 16.0f,
                                  kBigFish[(animFrame_ / 6) % 15], 0.5f, false};
            } else if (w.kind == 3) { // ambient fish, half-submerged in the pond
                int f = movingNow ? fastFrame : slowFrame;
                int sprite = (w.variant % 2) ? (f ? atlas_fishamb_s1_idx : atlas_fishamb_s0_idx)
                                             : (f ? atlas_fishamb_1_idx : atlas_fishamb_0_idx);
                items[count++] = {w.y, cx - 16.0f, feetY - 24.0f, sprite, 0.55f, w.faceLeft};
            } else if (w.kind == 2) { // frogs come in two colors (variant parity)
                int f = movingNow ? fastFrame : slowFrame;
                int sprite = (w.variant % 2) ? (f ? atlas_frog2_1_idx : atlas_frog2_0_idx)
                                             : (f ? atlas_frog_1_idx : atlas_frog_0_idx);
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f, sprite, 0.65f, w.faceLeft};
            } else if (w.kind == 0) {
                int sprite = movingNow ? kChickWild[v][2 + fastFrame] : kChickWild[v][slowFrame];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f, sprite, 0.65f, w.faceLeft};
            } else if (w.kind == 4) { // pig
                int sprite = movingNow ? kPigWild[v][2 + fastFrame] : kPigWild[v][slowFrame];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f, sprite, 0.65f, w.faceLeft};
            } else if (w.kind == 5) { // fox
                const int* set = kFoxWild[w.variant % 2];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 6) { // wolf
                const int* set = kWolfWild[w.variant % 2];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 7) { // alpaca
                const int* set = kAlpacaWild[w.variant % 2];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 8) { // cat
                const int* set = kCatWild[w.variant % 3];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 9) { // wild slime, hopping free
                // Its own overworld art (wslime_*): round, then mid-hop
                // squash - centered on the tile, in five flavors.
                static const int kSlimeWild[5][2] = {
                    {atlas_wslime_0_idx, atlas_wslime_1_idx},
                    {atlas_wslime1_0_idx, atlas_wslime1_1_idx},
                    {atlas_wslime2_0_idx, atlas_wslime2_1_idx},
                    {atlas_wslime3_0_idx, atlas_wslime3_1_idx},
                    {atlas_wslime4_0_idx, atlas_wslime4_1_idx}};
                const int* set = kSlimeWild[v];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  set[(movingNow ? fastFrame : slowFrame) ? 1 : 0], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 10) { // shroomling out for a stroll
                const int* set = kShroomWild[w.variant % 2];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else if (w.kind == 12) { // field mouse: black, grey or white coat
                static const int kMouse[3][5] = {
                    {atlas_mouse0_0_idx, atlas_mouse0_1_idx, atlas_mouse0_2_idx, atlas_mouse0_3_idx,
                     atlas_mouse0_4_idx},
                    {atlas_mouse1_0_idx, atlas_mouse1_1_idx, atlas_mouse1_2_idx, atlas_mouse1_3_idx,
                     atlas_mouse1_4_idx},
                    {atlas_mouse2_0_idx, atlas_mouse2_1_idx, atlas_mouse2_2_idx, atlas_mouse2_3_idx,
                     atlas_mouse2_4_idx}};
                const int* set = kMouse[w.variant % 3];
                int sprite = movingNow ? set[(animFrame_ / 5) % 4] : set[4];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f, sprite, 0.65f, w.faceLeft};
            } else if (w.kind == 13) { // ghost: floats above the ground, bobbing
                static const int kGhostW[5] = {atlas_ghost_0_idx, atlas_ghost_1_idx,
                                               atlas_ghost_2_idx, atlas_ghost_3_idx,
                                               atlas_ghost_4_idx};
                float bob = std::sin(static_cast<float>(animFrame_) / 14.0f) * 4.0f;
                items[count++] = {w.y, cx - 16.0f, feetY - 44.0f + bob, kGhostW[(animFrame_ / 8) % 5],
                                  0.7f, w.faceLeft};
            } else if (w.kind == 11) { // deer (pale up in the snow)
                static const int kDeerWild[2][4] = {
                    {atlas_deer_0_idx, atlas_deer_1_idx, atlas_deer_w0_idx, atlas_deer_w1_idx},
                    {atlas_deer1_0_idx, atlas_deer1_1_idx, atlas_deer1_w0_idx,
                     atlas_deer1_w1_idx}};
                const int* set = kDeerWild[w.variant % 2];
                items[count++] = {w.y, cx - 16.0f, feetY - 32.0f,
                                  movingNow ? set[2 + fastFrame] : set[slowFrame], 0.65f,
                                  w.faceLeft};
            } else {
                int sprite = movingNow ? kCowWild[v][2 + fastFrame] : kCowWild[v][slowFrame];
                items[count++] = {w.y, cx - 32.0f, feetY - 64.0f, sprite, 0.65f, w.faceLeft};
            }
            // Tame-refusal speech bubble: a quick droplet pop, then the
            // small bubble with the ONE taste this individual rolled for
            // this ask (each color fancies two foods - see kChickenTastes/
            // kCowTastes - but only ever shows one at a time). The tail
            // tip rests just above the head; bobs with the produce icons.
            bool tameable = w.kind <= 1 || w.kind == 4 || w.kind == 7 || w.kind == 8;
            if (w.reqT > 0 && tameable && count < kQueueMax - 2) {
                float bob = std::sin(static_cast<float>(animFrame_) / 12.0f) * 2.0f;
                float headTop = feetY - (w.kind == 1 ? 64.0f : 32.0f);
                if (w.reqT > kReqBubbleFrames - kReqBubblePopFrames) {
                    items[count++] = {w.y + 0.01f, cx - 18.0f, headTop - 46.0f + bob,
                                      atlas_req_bubble_0_idx, 0.9f};
                } else {
                    items[count++] = {w.y + 0.01f, cx - 31.0f, headTop - 66.0f + bob,
                                      atlas_req_bubble_1_idx, 0.9f};
                    core::ItemId fallback = core::kCowTastes[v].a;
                    if (w.kind == 0) fallback = core::kChickenTastes[v].a;
                    if (w.kind == 4) fallback = core::kPigTastes[v].a;
                    if (w.kind == 7) fallback = core::kAlpacaTastes[w.variant % 2].a;
                    if (w.kind == 8) fallback = core::kCatTastes[w.variant % 3].a;
                    core::ItemId shown = w.reqFood != core::kItemNone ? w.reqFood : fallback;
                    items[count++] = {w.y + 0.011f, cx - 16.0f, headTop - 56.0f + bob,
                                      spriteForItem(shown), 0.92f};
                }
            }
        }
    }

    // Player (24x24-normalized frames; action poses are 32x32).
    {
        float cx = (state_->playerPos.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float feetY = (state_->playerPos.y - camY) * kScreenTilePx + platform::topH() / 2.0f + 16.0f;
        bool acting = actionTimer_ > 0 && !swimming_;
        float half = acting ? 32.0f : 24.0f;
        float height = acting ? 64.0f : 48.0f;
        items[count++] = {state_->playerPos.y + 0.5f, cx - half, feetY - height, playerSprite(), 0.8f};
        // Riding: the minecart draws just in front of the player so it
        // covers their legs - side view on E/W track, back view on N/S.
        if (riding_ && count < kQueueMax - 1) {
            bool ew = state_->facing == core::Facing::Left || state_->facing == core::Facing::Right;
            items[count++] = {state_->playerPos.y + 0.505f, cx - 16.0f, feetY - 40.0f,
                              ew ? atlas_cart_ew_idx : atlas_cart_ns_idx, 0.82f};
        }
        // Emote bubble floating over the player's head (plus the skill
        // icon on level-ups).
        if (emote_.t > 0 && count < kQueueMax - 1) {
            float bob = std::sin(static_cast<float>(animFrame_) / 9.0f) * 2.0f;
            if (emote_.sprite == atlas_emote_cheer_idx && count < 277) {
                // Level-up cheers get a real speech bubble (tail pointing
                // at the player's head); the widened variant fits the
                // skill's signature icon beside the cheer.
                bool wide = emote_.extra >= 0;
                items[count++] = {state_->playerPos.y + 0.509f, cx - (wide ? 38.0f : 21.0f),
                                  feetY - height - 46.0f + bob,
                                  wide ? atlas_emote_bubble_wide_idx : atlas_emote_bubble_idx,
                                  1.0f};
                items[count++] = {state_->playerPos.y + 0.51f, cx - (wide ? 33.0f : 15.0f),
                                  feetY - height - 41.0f + bob, emote_.sprite, 0.92f};
                if (wide) {
                    items[count++] = {state_->playerPos.y + 0.512f, cx + 3.0f,
                                      feetY - height - 41.0f + bob, emote_.extra, 0.93f};
                }
            } else {
                items[count++] = {state_->playerPos.y + 0.51f, cx - 16.0f,
                                  feetY - height - 34.0f + bob, emote_.sprite, 0.92f};
                if (emote_.extra >= 0 && count < kQueueMax - 1) {
                    items[count++] = {state_->playerPos.y + 0.512f, cx + 18.0f,
                                      feetY - height - 30.0f + bob, emote_.extra, 0.93f};
                }
            }
        }
    }

    // The crystal clones: your own walk frames with a gem-blue tint, plus
    // a bobbing tool icon showing each one's orders.
    static const int kCloneWalk[4][4] = {
        {atlas_player_down_0_idx, atlas_player_down_1_idx, atlas_player_down_2_idx,
         atlas_player_down_3_idx},
        {atlas_player_up_0_idx, atlas_player_up_1_idx, atlas_player_up_2_idx,
         atlas_player_up_3_idx},
        {atlas_player_left_0_idx, atlas_player_left_1_idx, atlas_player_left_2_idx,
         atlas_player_left_3_idx},
        {atlas_player_right_0_idx, atlas_player_right_1_idx, atlas_player_right_2_idx,
         atlas_player_right_3_idx},
    };
    static const int kTaskIcons[core::kCloneTaskCount] = {
        -1, atlas_tool_axe_idx, atlas_tool_pickaxe_idx, atlas_item_berries_idx,
        atlas_crop_wheat_seed_idx, atlas_item_egg_idx, atlas_tool_rod_idx,
        atlas_chest_oak_idx};
    for (size_t ci = 0; ci < state_->clones.size() && count < kQueueMax - 2; ci++) {
        const core::CloneData& cl = state_->clones[ci];
        if (!(cl.pos.x > tileMinX && cl.pos.x < tileMaxX + 1 && cl.pos.y > tileMinY &&
              cl.pos.y < tileMaxY + 1)) {
            continue;
        }
        bool moving = ci < cloneWork_.size() && cloneWork_[ci].moving;
        int dir = ci < cloneWork_.size() ? cloneWork_[ci].dir : 0;
        // Each clone's idle/walk cycle is offset a little so a crew
        // doesn't bob in lockstep.
        int frame = animFrame_ + static_cast<int>(ci) * 7;
        int spr = moving ? kCloneWalk[dir][2 + (frame / 8) % 2] : kCloneWalk[dir][(frame / 32) % 2];
        float ccx = (cl.pos.x - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float cFeetY = (cl.pos.y - camY) * kScreenTilePx + platform::topH() / 2.0f + 16.0f;
        items[count++] = {cl.pos.y + 0.5f, ccx - 24.0f, cFeetY - 48.0f, spr, 0.8f, false,
                          platform::rgba(140, 220, 255, 255)};
        if (cl.task != 0) {
            float ibob = std::sin(static_cast<float>(frame) / 10.0f) * 2.0f;
            items[count++] = {cl.pos.y + 0.51f, ccx - 16.0f, cFeetY - 84.0f + ibob,
                              kTaskIcons[cl.task], 0.9f};
        }
    }

    // Tree-chop falls (13-frame animations per species and cut - see
    // makeTreePoof - plus the premium classic; 64x48 art whose
    // standing tree's trunk base sits at (40,44) in frame space, so the
    // frame lands trunk-on-tile).
    {
#define MYFARM_FALL(sp)                                                                              {atlas_treefall##sp##0_idx,  atlas_treefall##sp##1_idx,  atlas_treefall##sp##2_idx,              atlas_treefall##sp##3_idx,  atlas_treefall##sp##4_idx,  atlas_treefall##sp##5_idx,              atlas_treefall##sp##6_idx,  atlas_treefall##sp##7_idx,  atlas_treefall##sp##8_idx,              atlas_treefall##sp##9_idx,  atlas_treefall##sp##10_idx, atlas_treefall##sp##11_idx,             atlas_treefall##sp##12_idx}
        // [trunk cut][species]: 0 oak, 1 birch, 2 cherry, 3 pine, 4 classic.
        static const int kPoof[2][5][13] = {
            {MYFARM_FALL(_oak_), MYFARM_FALL(_birch_), MYFARM_FALL(_cherry_), MYFARM_FALL(_pine_),
             MYFARM_FALL(_)},
            {MYFARM_FALL(_oak_trunk_), MYFARM_FALL(_birch_trunk_), MYFARM_FALL(_cherry_trunk_),
             MYFARM_FALL(_pine_trunk_), MYFARM_FALL(_)}};
#undef MYFARM_FALL
        for (const TreePoof& p : poofs_) {
            int f = static_cast<int>(p.t / 0.06f);
            if (f > 12 || count >= kQueueMax - 1) continue;
            float psx = (static_cast<float>(p.tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
            float psy = (static_cast<float>(p.ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;
            // Frames are cut 11px down from the sheet's 64x48 cell (see
            // TREEFALL_BOX in prep_assets.py), hence -56 + 11*2.
            items[count++] = {static_cast<float>(p.ty) + 1.01f, psx - 64.0f, psy - 34.0f,
                              kPoof[p.trunk ? 1 : 0][p.species > 4 ? 4 : p.species][f], 0.75f};
        }
    }

    // Fishing bobber on the faced water tile: gentle bobbing while the
    // line is out, a churning splash during the bite window.
    if (fishing_.state != 0 && count < kQueueMax - 1) {
        core::Vec2f foff = facingOffset();
        int32_t bx = static_cast<int32_t>(std::floor(state_->playerPos.x + foff.x));
        int32_t by = static_cast<int32_t>(std::floor(state_->playerPos.y + foff.y));
        float bsx = (static_cast<float>(bx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
        float bsy = (static_cast<float>(by) - camY) * kScreenTilePx + platform::topH() / 2.0f;
        static const int kBob[4] = {atlas_bob_0_idx, atlas_bob_1_idx, atlas_bob_2_idx,
                                    atlas_bob_3_idx};
        int spr = fishing_.state == 2 ? ((animFrame_ / 6) % 2 ? atlas_bite_1_idx : atlas_bite_0_idx)
                                  : kBob[(animFrame_ / 10) % 4];
        // 16x32 stack (bobber cell over splash cell) - the lower half
        // lands on the faced water tile.
        items[count++] = {static_cast<float>(by) + 1.02f, bsx, bsy - 32.0f, spr, 0.9f};
    }

    // Tie-break equal anchors by X (then sprite) so entities in the same
    // row keep a FIXED draw order no matter how the visible window shifts
    // - std::sort on equal keys otherwise reshuffles overlapping trees as
    // the camera moves.
    std::sort(items, items + count, [](const Drawable& a, const Drawable& b) {
        if (a.anchorY != b.anchorY) return a.anchorY < b.anchorY;
        if (a.x != b.x) return a.x < b.x;
        return a.sprite < b.sprite;
    });

    for (int i = 0; i < count; i++) {
        if (items[i].tint) {
            renderer.drawSpriteTinted(items[i].sprite, items[i].x, items[i].y, items[i].depth,
                                      eye, kSpriteScale, items[i].tint, 0.35f);
        } else if (items[i].flip) {
            renderer.drawSpriteFlipped(items[i].sprite, items[i].x, items[i].y, items[i].depth,
                                       eye, kSpriteScale);
        } else {
            renderer.drawSprite(items[i].sprite, items[i].x, items[i].y, items[i].depth, eye,
                                kSpriteScale);
        }
    }

    // --- Atmosphere: night tint, warm light glows, weather ------------------
    float dark = core::darkness(now);
    if (dark > 0.01f) {
        renderer.fillRect(0.0f, 0.0f, platform::topW(), platform::topH(),
                          platform::rgba(10, 14, 38, static_cast<uint8_t>(dark * 150.0f)));
        // Lamps, campfires, and Christmas trees push back the dark.
        for (int32_t ty = tileMinY; ty <= tileMaxY; ty++) {
            for (int32_t tx = tileMinX; tx <= tileMaxX; tx++) {
                const core::Tile& tile = state_->world.tileAt(tx, ty);
                bool small = tile.placed == core::Placed::Candle;
                if (tile.placed != core::Placed::Lamp && tile.placed != core::Placed::Campfire &&
                    tile.placed != core::Placed::XmasTree &&
                    tile.placed != core::Placed::JackOLantern &&
                    tile.placed != core::Placed::SpiritLantern && tile.placed != core::Placed::Forge &&
                    tile.placed != core::Placed::HotSpring && !small) {
                    continue;
                }
                float gx = (static_cast<float>(tx) + 0.5f - camX) * kScreenTilePx + platform::topW() / 2.0f;
                float gy = (static_cast<float>(ty) + 0.5f - camY) * kScreenTilePx + platform::topH() / 2.0f;
                bool flame = tile.placed == core::Placed::Campfire ||
                             tile.placed == core::Placed::JackOLantern ||
                             tile.placed == core::Placed::Forge || small;
                float flicker = flame ? 3.0f * std::sin(static_cast<float>(animFrame_) * 0.31f +
                                                        static_cast<float>(tx * 7 + ty))
                                      : 0.0f;
                uint8_t a1 = static_cast<uint8_t>(dark * 42.0f);
                uint8_t a2 = static_cast<uint8_t>(dark * 60.0f);
                // Candles cast a smaller pool; the jack-o'-lantern glows
                // a deeper orange and sits lower (it's on the ground).
                float r1 = small ? 26.0f : 46.0f, r2 = small ? 14.0f : 26.0f;
                float lift = small || tile.placed == core::Placed::JackOLantern ? 4.0f : 16.0f;
                uint8_t g1 = tile.placed == core::Placed::JackOLantern ? 150 : 190;
                renderer.fillCircle(gx, gy - lift, r1 + flicker, platform::rgba(255, g1, 96, a1));
                renderer.fillCircle(gx, gy - lift, r2 + flicker, platform::rgba(255, 214, 128, a2));
                // Flames are their own light: redraw lanterns and candles
                // over the night tint so the carved face actually glows.
                float tsx = gx - kScreenTilePx / 2.0f, tsy = gy - kScreenTilePx / 2.0f;
                if (tile.placed == core::Placed::JackOLantern && dark > 0.2f) {
                    static const int kLit[3] = {atlas_jack_1_idx, atlas_jack_2_idx, atlas_jack_3_idx};
                    renderer.drawSprite(kLit[(animFrame_ / 10 + visHash(tx, ty)) % 3], tsx, tsy, 0.62f,
                                        eye, kSpriteScale);
                } else if (small) {
                    static const int kCandleLit[3] = {atlas_candle_0_idx, atlas_candle_1_idx,
                                                      atlas_candle_2_idx};
                    renderer.drawSprite(kCandleLit[tile.decoTier % 3], tsx, tsy, 0.62f, eye,
                                        kSpriteScale);
                }
            }
        }
    }

    if (!inInterior() && core::weatherAt(state_->worldSeed, now) == core::Weather::Rain) {
        bool snowfall = core::biomeAt(state_->worldSeed,
                                      static_cast<int32_t>(std::floor(camX)),
                                      static_cast<int32_t>(std::floor(camY))) == core::Biome::Snow;
        // 44 drops per 400x240 of view, spread over the whole view.
        const float vw = platform::topW(), vh = platform::topH();
        const int drops = static_cast<int>(44.0f * vw * vh / (400.0f * 240.0f));
        for (int i = 0; i < drops; i++) {
            uint32_t h = visHash(i * 31 + 7, 991);
            float fall = snowfall ? 0.9f : 5.5f;
            float x0 = static_cast<float>(h % static_cast<uint32_t>(vw));
            float y = std::fmod(static_cast<float>(h / 7 % static_cast<uint32_t>(vh)) +
                                    static_cast<float>(animFrame_) * fall,
                                vh + 20.0f) -
                      10.0f;
            float x = x0 + (snowfall
                                ? std::sin((static_cast<float>(animFrame_) + h) * 0.04f) * 7.0f
                                : -y * 0.05f);
            x += platform::stereoShift(0.9f, eye);
            if (snowfall) {
                // Real snowflake sprites (winter pack), three shapes.
                static const int kFlakes[3] = {atlas_snowflake_0_idx, atlas_snowflake_1_idx,
                                               atlas_snowflake_2_idx};
                renderer.drawSprite(kFlakes[h % 3], x, y, 0.95f, eye, 1.0f);
            } else {
                renderer.fillRect(x, y, 1.5f, 7.0f, platform::rgba(150, 180, 235, 150));
            }
        }
    }
}

void WorldScene::drawBuildGhost(const platform::Renderer& renderer, int eye) const {
    core::Vec2f offset = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + offset.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + offset.y));
    core::ItemId item = kBuildables[buildGhostIdx_].item;
    bool valid = canPlaceTerrain(item, tx, ty) && canAffordCost(kBuildables[buildGhostIdx_].cost);

    float camX = state_->playerPos.x, camY = state_->playerPos.y;
    float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
    float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;

    uint32_t rectColor = valid ? platform::rgba(0x50, 0xE0, 0x50, 0x60) : platform::rgba(0xE0, 0x50, 0x50, 0x60);
    renderer.fillRect(sx + platform::stereoShift(0.02f, eye), sy, kScreenTilePx, kScreenTilePx, rectColor);

    float offX, offY;
    footprintOffsetForItem(item, &offX, &offY);
    uint32_t tint = valid ? platform::rgba(0x60, 0xFF, 0x60, 0xFF) : platform::rgba(0xFF, 0x60, 0x60, 0xFF);
    renderer.drawSpriteTinted(spriteForItem(item), sx + offX, sy + offY, 0.65f, eye, kSpriteScale, tint, 0.4f);
}

void WorldScene::drawPromptBar(const platform::Renderer& renderer, int eye, const char* aLbl,
                               const char* bLbl) const {
    // Bottom-left of the world view: [A] label   [B] label, each on a dark
    // pill so it reads over bright grass and snow alike.
    constexpr float kGlyph = 2.0f;        // 16px glyph art -> 32px
    constexpr float kTextScale = 0.6f;
    float x = 6.0f;
    const float y = platform::topH() - 38.0f;
    const uint32_t col = platform::rgba(0xFF, 0xFF, 0xEE, 0xFF);
    const uint32_t pill = platform::rgba(0x10, 0x14, 0x0c, 0xB0);
    auto prompt = [&](int glyph, const char* label) {
        float w = renderer.textWidth(label, kTextScale);
        renderer.fillRect(x, y, 34.0f + w + 10.0f, 32.0f, pill);
        renderer.drawSprite(glyph, x, y, 0.0f, eye, kGlyph);
        renderer.drawText(label, x + 34.0f, y + 8.0f, 0.0f, eye, kTextScale, col);
        x += 34.0f + w + 18.0f;
    };
    if (aLbl[0]) prompt(atlas_ui_btn_a_idx, aLbl);
    if (bLbl[0]) prompt(atlas_ui_btn_b_idx, bLbl);
}

void WorldScene::drawSeedGhost(const platform::Renderer& renderer, int eye) const {
    // Same language as the build ghost: with a seed in hand, a tinted
    // stage-0 sprout previews on the faced tile - green where it can be
    // planted (tilled, empty soil), red where it can't. Saplings preview
    // over holes the same way.
    const core::ItemStack& held = selectedStack();
    core::Vec2f offset = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + offset.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + offset.y));
    const core::Tile& tile = state_->world.tileAt(tx, ty);

    // Wood in hand previews the Workbench (the hammerless bootstrap
    // build) with the same green/red legality tint.
    if (held.item == core::kItemWood) {
        float camX0 = state_->playerPos.x, camY0 = state_->playerPos.y;
        float gx = (static_cast<float>(tx) - camX0) * kScreenTilePx + platform::topW() / 2.0f;
        float gy = (static_cast<float>(ty) - camY0) * kScreenTilePx + platform::topH() / 2.0f;
        bool ok = canPlaceTerrain(core::kItemWorkbench, tx, ty) &&
                  canAffordCost(core::kCostWorkbench);
        uint32_t rc = ok ? platform::rgba(0x50, 0xE0, 0x50, 0x50) : platform::rgba(0xE0, 0x50, 0x50, 0x50);
        renderer.fillRect(gx + platform::stereoShift(0.02f, eye), gy, kScreenTilePx,
                          kScreenTilePx, rc);
        uint32_t tc = ok ? platform::rgba(0x60, 0xFF, 0x60, 0xFF) : platform::rgba(0xFF, 0x60, 0x60, 0xFF);
        renderer.drawSpriteTinted(atlas_place_workbench_idx, gx, gy - 32.0f, 0.65f, eye,
                                  kSpriteScale, tc, 0.4f);
        return;
    }

    int spr = -1;
    bool valid = false;
    if (held.item == core::kItemSapling) {
        spr = atlas_prop_sapling_idx;
        valid = tile.terrain == core::Terrain::Hole && tile.placed == core::Placed::None &&
                tile.decoration == core::Decoration::None;
    } else {
        for (int i = 0; i < core::kCropSpeciesCount; i++) {
            if (held.item == core::kCropSpeciesTable[i].seedItem) {
                spr = spriteForCropStage(static_cast<uint8_t>(i), 0);
                valid = core::canPlant(tile);
                break;
            }
        }
    }
    if (spr < 0) return;

    float camX = state_->playerPos.x, camY = state_->playerPos.y;
    float sx = (static_cast<float>(tx) - camX) * kScreenTilePx + platform::topW() / 2.0f;
    float sy = (static_cast<float>(ty) - camY) * kScreenTilePx + platform::topH() / 2.0f;

    uint32_t rectColor = valid ? platform::rgba(0x50, 0xE0, 0x50, 0x50) : platform::rgba(0xE0, 0x50, 0x50, 0x50);
    renderer.fillRect(sx + platform::stereoShift(0.02f, eye), sy, kScreenTilePx, kScreenTilePx, rectColor);
    uint32_t tint = valid ? platform::rgba(0x60, 0xFF, 0x60, 0xFF) : platform::rgba(0xFF, 0x60, 0x60, 0xFF);
    renderer.drawSpriteTinted(spr, sx, sy, 0.65f, eye, kSpriteScale, tint, 0.4f);
}

void WorldScene::drawTabHeader(const platform::Renderer& renderer) const {
    renderer.fillRect(0.0f, 0.0f, kBottomW, kTabHeaderH, platform::rgba(0x14, 0x1a, 0x0e, 0xFF));
    const char* name = hudTab_ == HudTab::Inventory ? "INVENTORY" : "SKILLS";
    char label[32];
    // Real button glyphs (Vryell pack) flanking the tab name: L < name > R.
    // 16px source at 2x scale = 32px, exactly filling the header's height.
    renderer.drawSpriteFlat(atlas_ui_btn_l_idx, 0.0f, 0.0f, 2.0f);
    renderer.drawTextFlat(name, 36.0f, 10.0f, 0.42f, platform::rgba(0xE8, 0xE8, 0xC0, 0xFF));
    renderer.drawSpriteFlat(atlas_ui_btn_r_idx, 100.0f, 0.0f, 2.0f);

    // What's currently equipped/selected - its own full-width line right
    // under the bar, sized to actually read. With the Hammer equipped it
    // shows what X/Y is cycled to and its cost instead - that's the
    // entire build UI now, no separate tab. Skills tab only: Inventory
    // folds this same info into its tool bar row instead (drawInventoryTab).
    if (hudTab_ == HudTab::Skills) {
        char heldBuf[80];
        if (buildModeActive()) {
            const Buildable& b = kBuildables[buildGhostIdx_];
            char costBuf[40];
            formatBuildCost(b.cost, false, costBuf, sizeof(costBuf));
            snprintf(heldBuf, sizeof(heldBuf), "Build: %s (%s)", core::kItemTable[b.item].name,
                     costBuf);
        } else {
            const core::ItemStack& held = selectedStack();
            snprintf(heldBuf, sizeof(heldBuf), "%s",
                     held.item != core::kItemNone ? core::kItemTable[held.item].name : "-empty hands-");
        }
        renderer.drawTextFlat(heldBuf, 4.0f, kHeldLineY, 0.45f, platform::rgba(0xFF, 0xF0, 0xB0, 0xFF));
    }

    // In-game clock + a real weather icon (sun/moon/rain/snow), sized to
    // actually read at a glance and pinned to the top-right corner.
    int64_t now = core::nowSeconds();
    float h = core::dayHour(now);
    int hh = static_cast<int>(h);
    int mm = static_cast<int>((h - static_cast<float>(hh)) * 60.0f);
    bool rain = core::weatherAt(state_->worldSeed, now) == core::Weather::Rain;
    bool isNight = h < 6.0f || h >= 20.0f;
    bool inSnow = core::biomeAt(state_->worldSeed,
                                static_cast<int32_t>(std::floor(state_->playerPos.x)),
                                static_cast<int32_t>(std::floor(state_->playerPos.y))) ==
                  core::Biome::Snow;
    int weatherSprite = rain ? (inSnow ? atlas_weather_snow_idx : atlas_weather_rain_idx)
                             : (isNight ? atlas_weather_moon_idx : atlas_weather_sun_idx);
    snprintf(label, sizeof(label), "%02d:%02d", hh, mm);
    renderer.drawTextFlat(label, 206.0f, 9.0f, 0.42f, platform::rgba(0xC8, 0xC8, 0xA8, 0xFF));
    // 32px source; scale .85 -> ~27px, pinned to the top-right corner.
    renderer.drawSpriteFlat(weatherSprite, kBottomW - 30.0f, 2.0f, 0.85f);
}

void WorldScene::drawHud(const platform::Renderer& renderer) const {
    renderer.beginBottom(platform::rgba(0x20, 0x28, 0x18, 0xFF));
    drawTabHeader(renderer);
    switch (hudTab_) {
        case HudTab::Inventory: drawInventoryTab(renderer); break;
        case HudTab::Skills: drawSkillsTab(renderer); break;
    }
}

void WorldScene::drawInventoryTab(const platform::Renderer& renderer) const {
    // Tan dialog-box frame ring around the whole tab body (160x104
    // pre-composed hollow 9-slice, at 2x -> 320x208 spanning y32..240).
    renderer.drawSpriteFlat(atlas_ui_frame_inv_idx, 0.0f, kFrameInvY, 2.0f);

    // Tool bar: one fixed slot per tool kind, same UI-kit slot frames as
    // the general grid below, just smaller. Empty slots (not crafted yet)
    // still show the frame, same convention as the grid.
    for (int i = 0; i < core::kToolSlots; i++) {
        const core::ItemStack& stack = state_->toolBelt.slot(i);
        float x = kToolBarX + static_cast<float>(i) * (kToolSlotPx + kToolBarGap);
        float y = kToolBarY + 1.0f;

        renderer.drawSpriteFlat(i == selectedTool_ ? atlas_ui_slot_sel_idx : atlas_ui_slot_idx,
                                x - 1.0f, y - 1.0f, kToolSlotPx / 28.0f);
        if (stack.item == core::kItemNone) continue;

        float scale = iconScaleForItem(stack.item) * (kToolSlotPx / kSlotPx);
        float size = 16.0f * scale;
        renderer.drawSpriteFlat(spriteForItem(stack.item), x + (kToolSlotPx - size) / 2.0f - 1.0f,
                                y + (kToolSlotPx - size) / 2.0f - 1.0f, scale);
    }

    // What's currently equipped, beside the tool bar - the Hammer's build
    // ghost + cost when it's the one selected (the whole build UI, no
    // separate tab), otherwise just the held item's name. A tool's own
    // highlighted slot already shows which one is equipped, so this reads
    // mostly for non-tool selections (seeds, sapling, produce to plant).
    char heldBuf[80];
    if (buildModeActive()) {
        const Buildable& b = kBuildables[buildGhostIdx_];
        char costBuf[40];
        formatBuildCost(b.cost, true, costBuf, sizeof(costBuf));
        snprintf(heldBuf, sizeof(heldBuf), "Build: %s (%s)", core::kItemTable[b.item].name,
                 costBuf);
    } else {
        const core::ItemStack& held = selectedStack();
        snprintf(heldBuf, sizeof(heldBuf), "%s",
                 held.item != core::kItemNone ? core::kItemTable[held.item].name : "-empty hands-");
    }
    renderer.drawTextFlat(heldBuf, kToolBarLabelX, kToolBarY + 8.0f, 0.36f,
                          platform::rgba(0xFF, 0xF0, 0xB0, 0xFF));

    for (int i = 0; i < core::Inventory::slotCount(); i++) {
        const core::ItemStack& stack = state_->inventory.slot(i);
        int col = i % kInvCols;
        int row = i / kInvCols;
        float x = kInvGridX + col * kSlotPx;
        float y = kInvGridY + row * kSlotPx;

        // Real Sprout Lands UI slot frames: raised white = selected.
        renderer.drawSpriteFlat(i == selectedSlot_ ? atlas_ui_slot_sel_idx : atlas_ui_slot_idx,
                                x - 1.0f, y - 1.0f, kSlotPx / 28.0f);
        if (stack.item == core::kItemNone) continue;

        float scale = iconScaleForItem(stack.item);
        float size = 16.0f * scale;
        renderer.drawSpriteFlat(spriteForItem(stack.item), x + (kSlotPx - size) / 2.0f - 1.0f,
                                y + (kSlotPx - size) / 2.0f - 1.0f, scale);

        if (stack.count > 1) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%u", stack.count);
            renderer.drawTextFlat(buf, x + 18.0f, y + 18.0f, 0.45f, platform::rgba(0xFF, 0xFF, 0xFF, 0xFF));
        }
    }

    if (statusFrames_ > 0) {
        renderer.drawTextFlat(statusMsg_, 12.0f, kStatusY, 0.5f, platform::rgba(0xFF, 0xE8, 0x80, 0xFF));
    }

    // Drop/Trash act on the equipped slot; both dim when hands are empty.
    bool hasHeld = selectedStack().item != core::kItemNone;
    uint32_t btnBg = hasHeld ? platform::rgba(0x3a, 0x44, 0x28, 0xFF) : platform::rgba(0x24, 0x28, 0x1c, 0xFF);
    uint32_t btnText = hasHeld ? platform::rgba(0xE8, 0xE8, 0xD0, 0xFF) : platform::rgba(0x70, 0x74, 0x64, 0xFF);
    renderer.fillRect(kDropBtnX, kDropBtnY, kDropBtnW, kDropBtnH, btnBg);
    renderer.fillRect(kTrashBtnX, kDropBtnY, kTrashBtnW, kDropBtnH, btnBg);
    renderer.drawTextFlat("DROP", kDropBtnX + 14.0f, kDropBtnY + 5.0f, 0.4f, btnText);
    renderer.drawTextFlat("TRASH", kTrashBtnX + 8.0f, kDropBtnY + 5.0f, 0.4f, btnText);

    // Control hints with real button glyphs - 32px (2x scale) so they're
    // actually legible, text vertically centered against them.
    uint32_t hintCol = platform::rgba(0x90, 0x98, 0x80, 0xFF);
    if (buildModeActive()) {
        renderer.drawSpriteFlat(atlas_ui_btn_x_idx, 12.0f, kHintY, 2.0f);
        renderer.drawSpriteFlat(atlas_ui_btn_y_idx, 48.0f, kHintY, 2.0f);
        renderer.drawTextFlat("cycle", 86.0f, kHintY + 11.0f, 0.34f, hintCol);
        renderer.drawSpriteFlat(atlas_ui_btn_a_idx, 128.0f, kHintY, 2.0f);
        renderer.drawTextFlat("place", 166.0f, kHintY + 11.0f, 0.34f, hintCol);
        renderer.drawSpriteFlat(atlas_ui_btn_b_idx, 214.0f, kHintY, 2.0f);
        renderer.drawTextFlat("demolish", 252.0f, kHintY + 11.0f, 0.34f, hintCol);
    } else {
        renderer.drawSpriteFlat(atlas_ui_btn_a_idx, 12.0f, kHintY, 2.0f);
        renderer.drawTextFlat("use", 50.0f, kHintY + 11.0f, 0.36f, hintCol);
        renderer.drawSpriteFlat(atlas_ui_btn_b_idx, 88.0f, kHintY, 2.0f);
        renderer.drawTextFlat("dig", 126.0f, kHintY + 11.0f, 0.36f, hintCol);
        renderer.drawTextFlat(platform::lastInputDevice() == platform::InputDevice::Keyboard
                                  ? "1-6 / wheel: equip"
                                  : "Tap slot again: unequip",
                              158.0f, kHintY + 11.0f, 0.36f, hintCol);
    }
}

void WorldScene::drawSkillsTab(const platform::Renderer& renderer) const {
    // Tan dialog-box frame ring around the skill list (160x97 hollow
    // 9-slice at 2x -> 320x194 spanning y46..240, below the held line).
    renderer.drawSpriteFlat(atlas_ui_frame_skills_idx, 0.0f, kFrameSkillsY, 2.0f);

    // Ten rows fill the frame; with more discovered (up to 15) the rows
    // pack tighter instead of spilling out of it.
    int discovered = 0;
    for (int i = 0; i < core::kSkillCount; i++)
        if (state_->skillXp[i] > 0) discovered++;
    float rowH = discovered > 10 ? kSkillRowH * 10.0f / static_cast<float>(discovered) : kSkillRowH;
    int row = 0;
    for (int i = 0; i < core::kSkillCount; i++) {
        uint32_t xp = state_->skillXp[i];
        // Undiscovered skills don't get a row at all - not even a teaser -
        // so the list is exactly what the player has actually done, and
        // rows compact upward as things get found.
        if (xp == 0) continue;
        float y = kTabContentY + row++ * rowH;
        int level = core::levelForXp(xp);
        int into, span;
        core::xpProgress(xp, &into, &span);

        // One line per skill: name | Lv | XP bar (progress text inside) |
        // mastery stars. Ten discovered skills fill the frame exactly.
        char label[40];
        snprintf(label, sizeof(label), "%s", core::kSkillNames[i]);
        renderer.drawTextFlat(label, 12.0f, y + 2.0f, 0.34f, platform::rgba(0xD8, 0xE8, 0xC0, 0xFF));
        snprintf(label, sizeof(label), "Lv %d", level);
        renderer.drawTextFlat(label, 96.0f, y + 2.0f, 0.34f, platform::rgba(0xFF, 0xFF, 0xFF, 0xFF));

        float barH = rowH - 3.0f < 10.0f ? rowH - 3.0f : 10.0f;
        renderer.fillRect(kSkillBarX, y + 3.0f, kSkillBarW, barH, platform::rgba(0x14, 0x18, 0x10, 0xFF));
        float fill = span > 0 ? static_cast<float>(into) / static_cast<float>(span) : 0.0f;
        renderer.fillRect(kSkillBarX, y + 3.0f, kSkillBarW * fill, barH, platform::rgba(0x88, 0xC8, 0x40, 0xFF));
        snprintf(label, sizeof(label), "%d / %d", into, span);
        renderer.drawTextFlat(label, kSkillBarX + 6.0f, y + 4.0f, 0.26f, platform::rgba(0xE8, 0xF0, 0xD8, 0xFF));

        // A gold star every 5 levels, a half star at +2 or more toward
        // the next (premium UI star icons) - glanceable mastery.
        int stars = level / 5;
        bool half = (level % 5) >= 2;
        for (int s = 0; s < 3; s++) {
            int spr = s < stars ? atlas_ui_star_idx
                      : (s == stars && half) ? atlas_ui_star_half_idx
                                             : atlas_ui_star_empty_idx;
            renderer.drawSpriteFlat(spr, 276.0f + s * 13.0f, y + 2.0f, 0.72f);
        }
    }
}

void WorldScene::drawChestUi(const platform::Renderer& renderer) const {
    renderer.beginBottom(platform::rgba(0x1a, 0x16, 0x0e, 0xFF));

    const core::ChestData* chest = nullptr;
    for (const core::ChestData& c : state_->chests) {
        if (c.x == chestX_ && c.y == chestY_) {
            chest = &c;
            break;
        }
    }
    if (!chest) return;

    renderer.drawTextFlat("Chest (tap to move, B: close)", 16.0f, 2.0f, 0.42f,
                          platform::rgba(0xE8, 0xD8, 0xA0, 0xFF));

    auto drawGrid = [&](const core::Inventory& inv, float startY, bool highlightSelected) {
        for (int i = 0; i < core::Inventory::slotCount(); i++) {
            int col = i % kInvCols;
            int row = i / kInvCols;
            float x = kChestGridX + col * kChestSlotPx;
            float y = startY + row * kChestSlotPx;
            renderer.drawSpriteFlat((highlightSelected && i == selectedSlot_)
                                        ? atlas_ui_slot_sel_idx
                                        : atlas_ui_slot_idx,
                                    x - 1.0f, y - 1.0f, kChestSlotPx / 28.0f);
            const core::ItemStack& s = inv.slot(i);
            if (s.item == core::kItemNone) continue;
            float scale = iconScaleForItem(s.item) * 0.9f;
            float size = 16.0f * scale;
            renderer.drawSpriteFlat(spriteForItem(s.item), x + (kChestSlotPx - size) / 2.0f - 1.0f,
                                    y + (kChestSlotPx - size) / 2.0f - 1.0f, scale);
            if (s.count > 1) {
                char buf[8];
                snprintf(buf, sizeof(buf), "%u", s.count);
                renderer.drawTextFlat(buf, x + 19.0f, y + 19.0f, 0.42f, platform::rgba(0xFF, 0xFF, 0xFF, 0xFF));
            }
        }
    };
    drawGrid(chest->items, kChestTopY, false);
    drawGrid(state_->inventory, kChestBotY, true);
}

void WorldScene::drawPauseMenu(const platform::Renderer& renderer) const {
    PauseItem rows[kMaxPauseRows];
    int n = pauseRows(rows);
    int visible = pauseVisibleRows() < n ? pauseVisibleRows() : n;
    const float boxW = pausePage_ == PausePage::Controls ? 300.0f : 240.0f;
    const float left = std::floor(platform::topW() * 0.5f - boxW * 0.5f);
    const float valueX = left + (pausePage_ == PausePage::Controls ? 170.0f : 130.0f);
    const float top = pauseRowsTop(visible);
    const char* title = pausePage_ == PausePage::Main       ? "Paused"
                        : pausePage_ == PausePage::Settings ? "Settings"
                                                            : "Controls";
    const uint32_t kPick = platform::rgba(0xFF, 0xE8, 0x80, 0xFF);
    const uint32_t kIdle = platform::rgba(0xFF, 0xFF, 0xFF, 0xFF);
    const uint32_t kValue = platform::rgba(0xB8, 0xC8, 0xE8, 0xFF);
    for (int eye = 0; eye < renderer.eyeCount(); eye++) {
        renderer.beginTop(eye, platform::rgba(0x10, 0x10, 0x18, 0xFF));
        renderer.drawText(title, left, top - 34.0f, 0.0f, eye, 0.8f, platform::rgba(0xE8, 0xD8, 0xA0, 0xFF));
        if (pauseScroll_ > 0) renderer.drawText("^", left + boxW - 6.0f, top - 18.0f, 0.0f, eye, 0.5f, kValue);
        if (pauseScroll_ + visible < n)
            renderer.drawText("v", left + boxW - 6.0f, top + visible * kPauseRowH - 4.0f, 0.0f, eye, 0.5f, kValue);
        char label[48], value[32];
        for (int v = 0; v < visible; v++) {
            int i = pauseScroll_ + v;
            float y = top + v * kPauseRowH;
            bool sel = i == pauseSelection_;
            if (sel) {
                renderer.fillRect(left - 8.0f, y, boxW + 16.0f, kPauseRowH - 4.0f,
                                  platform::rgba(0x2e, 0x30, 0x40, 0xFF));
            }
            pauseRowText(rows[i], label, sizeof(label), value, sizeof(value));
            renderer.drawText(label, left, y + 3.0f, 0.0f, eye, kPauseTextScale, sel ? kPick : kIdle);
            if (value[0]) renderer.drawText(value, valueX, y + 3.0f, 0.0f, eye, kPauseTextScale, sel ? kPick : kValue);
        }
        if (statusFrames_ > 0) {
            renderer.drawText(statusMsg_, left, top + visible * kPauseRowH + 10.0f, 0.0f, eye, 0.5f, kPick);
        }
    }
    renderer.beginBottom(platform::rgba(0x10, 0x10, 0x18, 0xFF));
}

void WorldScene::drawChestPeek(const platform::Renderer& renderer, int eye) const {
    // "What's in here again?" - the open chest's contents, mirrored on
    // the main screen so you can eye the loot without looking down. The
    // bottom screen still owns the touch interaction.
    const core::ChestData* chest = nullptr;
    for (const core::ChestData& c : state_->chests) {
        if (c.x == chestX_ && c.y == chestY_) {
            chest = &c;
            break;
        }
    }
    if (!chest) return;
    constexpr float kCell = 22.0f;
    constexpr int kCols = 8;
    constexpr int kRows = core::kInventorySlots / kCols;
    float panelW = kCols * kCell + 12.0f;
    float panelH = kRows * kCell + 12.0f;
    float x0 = (platform::topW() - panelW) / 2.0f;
    float y0 = 6.0f;
    // Tan pixel frame around a dark well, echoing the HUD dialog boxes.
    renderer.fillRect(x0 - 3.0f, y0 - 3.0f, panelW + 6.0f, panelH + 6.0f,
                      platform::rgba(0xE8, 0xD8, 0xA0, 0xFF), 0.88f);
    renderer.fillRect(x0, y0, panelW, panelH, platform::rgba(0x2a, 0x22, 0x14, 0xF0), 0.885f);
    for (int i = 0; i < core::Inventory::slotCount(); i++) {
        int colI = i % kCols;
        int rowI = i / kCols;
        float x = x0 + 6.0f + colI * kCell;
        float y = y0 + 6.0f + rowI * kCell;
        renderer.drawSprite(atlas_ui_slot_idx, x, y, 0.89f, eye, kCell / 28.0f);
        const core::ItemStack& s = chest->items.slot(i);
        if (s.item == core::kItemNone) continue;
        float scale = iconScaleForItem(s.item) * 0.8f;
        float size = 16.0f * scale;
        renderer.drawSprite(spriteForItem(s.item), x + (kCell - size) / 2.0f,
                            y + (kCell - size) / 2.0f, 0.9f, eye, scale);
        if (s.count > 1) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%u", s.count);
            renderer.drawText(buf, x + kCell - 8.0f, y + kCell - 10.0f, 0.91f, eye, 0.38f,
                              platform::rgba(0xFF, 0xFF, 0xFF, 0xFF));
        }
    }
}

void WorldScene::drawStaminaBar(const platform::Renderer& renderer, int eye, float y) const {
    (void)renderer;
    (void)eye; // zero-parallax rects sit on the screen plane, like the HUD
    float maxSt = maxStamina();
    if (state_->stamina >= maxSt - 0.5f) return; // full = hidden, clean HUD
    float frac = state_->stamina / maxSt;
    if (frac < 0.0f) frac = 0.0f;
    renderer.fillRect(7.0f, y - 1.0f, 58.0f, 7.0f, platform::rgba(0x14, 0x18, 0x10, 0xFF), 0.9f);
    // Green while usable, angry red while winded.
    renderer.fillRect(8.0f, y, 56.0f * frac, 5.0f,
                      exhausted_ ? platform::rgba(0xC8, 0x50, 0x38, 0xFF)
                                 : platform::rgba(0x88, 0xC8, 0x40, 0xFF), 0.91f);
}

} // namespace scenes
