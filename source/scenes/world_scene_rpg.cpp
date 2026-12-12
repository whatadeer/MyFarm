// The survival RPG's scene glue (docs/design/rpg.md): HP, Fullness, Warmth,
// buffs and Sap tick here every unpaused frame, and the one knockout rule
// for the mine and the overworld lives here. The rules themselves are the
// host-tested core/rpg modules; this file only gathers what the player is
// standing in and applies the results.
#include <cmath>
#include <cstdio>

#include "atlas.h"
#include "core/chunk.h"
#include "core/clock.h"
#include "core/daylight.h"
#include "core/gear.h"
#include "core/growth_timer.h"
#include "core/magic.h"
#include "core/recipes.h"
#include "core/survival.h"
#include "platform/audio.h"
#include "platform/render.h"
#include "scenes/world_scene.h"
#include "scenes/world_scene_internal.h"

namespace scenes {

// Inventory icons for the RPG items (art/rpg, sliced by tools/rpg_sprites.py).
// Several share a sprite until they get art of their own: the dishes use
// three meal icons, most potions four bottles, and tiers are recolours.
int rpgSpriteForItem(core::ItemId item) {
    using namespace core::rpg;
    if (isGlyphSeed(item)) {
        static const int kSeeds[4] = {atlas_rpg_seed_bloom_idx, atlas_rpg_seed_frost_idx,
                                      atlas_rpg_seed_ember_idx, atlas_rpg_seed_hollow_idx};
        return kSeeds[(static_cast<int>(spellOfSeed(item)) / 4) & 3];
    }
    switch (item) {
        case kRpgCopperBar: return atlas_rpg_bar_copper_idx;
        case kRpgGoldOre: return atlas_rpg_ore_gold_idx;
        case kRpgGoldBar: return atlas_rpg_bar_gold_idx;
        case kRpgWool: return atlas_rpg_warm_scarf_idx;
        case kRpgSapFlask: return atlas_rpg_icon_sap_idx;
        case kRpgHeartShardBloom: return atlas_rpg_ingr_bloom_moss_idx;
        case kRpgHeartShardFrost: return atlas_rpg_ingr_frost_petal_idx;
        case kRpgHeartShardEmber: return atlas_rpg_ingr_ember_ash_idx;
        case kRpgHeartShardHollow: return atlas_rpg_ingr_hollow_dust_idx;
        case kRpgTruffle: return atlas_prop_mushroom3_idx;
        case kRpgGlowcap: return atlas_prop_mushroom2_idx;
        case kRpgSkullcap: return atlas_decal_skull_idx;
        case kRpgWoodSword: return atlas_rpg_weapon_sword_wood_idx;
        case kRpgStoneSword: return atlas_rpg_weapon_sword_stone_idx;
        case kRpgCopperSword: return atlas_rpg_weapon_sword_copper_idx;
        case kRpgGoldSword: return atlas_rpg_weapon_sword_gold_idx;
        case kRpgEmeraldBlade: return atlas_rpg_blade_bloom_idx;
        case kRpgDiamondBlade: return atlas_rpg_blade_frost_idx;
        case kRpgRubyBlade: return atlas_rpg_blade_ember_idx;
        case kRpgAmethystBlade: return atlas_rpg_blade_hollow_idx;
        case kRpgWoolHood: return atlas_rpg_warm_hat_idx;
        case kRpgWoolCoat: return atlas_rpg_warm_coat_idx;
        case kRpgWoolBoots: return atlas_rpg_warm_mittens_idx;
        case kRpgCopperHelm: return atlas_rpg_armor_helmet_copper_idx;
        case kRpgCopperMail: return atlas_rpg_armor_chest_copper_idx;
        case kRpgCopperBoots: return atlas_rpg_armor_boots_copper_idx;
        case kRpgGoldHelm: return atlas_rpg_armor_helmet_gold_idx;
        case kRpgGoldPlate: return atlas_rpg_armor_chest_gold_idx;
        case kRpgGoldBoots: return atlas_rpg_armor_boots_gold_idx;
        case kRpgCrystalHelm: return atlas_rpg_armor_helmet_crystal_idx;
        case kRpgCrystalPlate: return atlas_rpg_armor_chest_crystal_idx;
        case kRpgCrystalBoots: return atlas_rpg_armor_boots_crystal_idx;
        case kRpgRoastMinnow:
        case kRpgToastedMushroom:
        case kRpgFriedEgg:
        case kRpgSeafoodPlatter: return atlas_rpg_food_skewer_idx;
        case kRpgBerryTart:
        case kRpgBread:
        case kRpgPancakes:
        case kRpgStarfruitGlaze:
        case kRpgFruitBowl:
        case kRpgTruffleOmelette: return atlas_rpg_food_pie_idx;
        case kRpgHoneyTea:
        case kRpgVeggieSoup:
        case kRpgFishStew:
        case kRpgGardenSalad:
        case kRpgPumpkinSoup:
        case kRpgCauliflowerGratin:
        case kRpgHearthFeast:
        case kRpgSeaChowder: return atlas_rpg_food_stew_idx;
        case kRpgStaminaTonic:
        case kRpgSwiftfootDraught: return atlas_rpg_potion_spirit_idx;
        case kRpgWarmingBrew:
        case kRpgNightWard: return atlas_rpg_potion_frost_idx;
        case kRpgSapTincture:
        case kRpgPhilosophersSap:
        case kRpgGlyphFertilizer: return atlas_rpg_potion_sap_idx;
        case kRpgIronskinElixir:
        case kRpgGreaterHealing:
        case kRpgElixirOfReturn: return atlas_rpg_potion_health_idx;
        case kRpgForge: return atlas_rpg_station_forge_idx;
        case kRpgCauldron: return atlas_rpg_station_alchemy_idx;
        case kRpgSapTap: return atlas_rpg_icon_sap_idx;
        case kRpgGreenhouse: return atlas_rpg_plant_bloom_3_idx;
        case kRpgSpiritLantern: return atlas_rpg_spirit_wisp_0_idx;
        case kRpgHotSpring: return atlas_rpg_status_burning_idx;
        default: return -1;
    }
}

int WorldScene::maxHp() const {
    return core::rpg::maxHpFor(state_->skillLevel(core::Skill::Combat));
}

void WorldScene::updateSurvival(float dt) {
    core::rpg::Environment env;
    int64_t now = core::nowSeconds();
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    env.inMine = mineFloor_ > 0;
    env.indoors = !env.inMine && inInterior();
    env.darkness = core::darkness(now);
    env.raining = core::weatherAt(state_->worldSeed, now) == core::Weather::Rain;
    env.climate = core::rpg::climateOf(core::biomeAt(state_->worldSeed, px, py));
    env.insulation = core::rpg::totalInsulation(state_->armour);
    env.sprinting = sprintingNow_;
    env.swimming = swimming_ && !env.inMine;
    if (!env.inMine && !env.indoors) {
        // Heat: a Campfire or Hot Spring nearby beats any cold; a lamp
        // takes the edge off.
        const int r = core::rpg::kCampfireHeatRadius + 1;
        for (int dy = -r; dy <= r && !env.nearCampfire; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                core::Placed p = state_->world.tileAt(px + dx, py + dy).placed;
                int d = std::abs(dx) > std::abs(dy) ? std::abs(dx) : std::abs(dy);
                if ((p == core::Placed::Campfire && d <= core::rpg::kCampfireHeatRadius) ||
                    (p == core::Placed::HotSpring && d <= core::rpg::kCampfireHeatRadius + 1)) {
                    env.nearCampfire = true;
                    break;
                }
                if ((p == core::Placed::Lamp || p == core::Placed::JackOLantern ||
                     p == core::Placed::SpiritLantern) &&
                    d <= core::rpg::kLampHeatRadius)
                    env.nearLamp = true;
            }
        }
    }

    survivalTick_ = core::rpg::tickSurvival(state_->survival, env, dt);
    if (survivalTick_.hpDelta > 0) {
        int hp = state_->hp + survivalTick_.hpDelta;
        state_->hp = static_cast<uint8_t>(hp > maxHp() ? maxHp() : hp);
    } else if (survivalTick_.hpDelta < 0) {
        damagePlayer(-survivalTick_.hpDelta);
    }
    // A new Combat heart, or an old save: keep HP inside the current max.
    if (state_->hp > maxHp()) state_->hp = static_cast<uint8_t>(maxHp());

    core::rpg::regenSap(state_->magic, state_->skillLevel(core::Skill::Spiritcraft), dt, false);
}

void WorldScene::damagePlayer(int amount) {
    if (amount <= 0) return;
    int hp = state_->hp - amount;
    if (hp <= 0) {
        state_->hp = 0;
        knockOutPlayer();
        return;
    }
    state_->hp = static_cast<uint8_t>(hp);
}

void WorldScene::knockOutPlayer() {
    core::rpg::KnockoutResult r = core::rpg::knockOut(state_->survival, maxHp(), state_->inventory);
    state_->hp = static_cast<uint8_t>(r.hpAfter);
    if (r.revivedInPlace) {
        setStatus("Phoenix Ash flares - you rise again!");
        platform::playSfx(platform::Sfx::LevelUp);
        return;
    }
    fishing_.state = 0;
    riding_ = false;
    if (mineFloor_ > 0) {
        // Down the mine, what you dropped waits on this floor.
        if (!r.dropped.empty()) {
            core::MineSatchel* sa = nullptr;
            for (core::MineSatchel& s : state_->mineSatchels)
                if (s.floor == mineFloor_) sa = &s;
            if (!sa) {
                core::MineSatchel s;
                s.floor = static_cast<uint16_t>(mineFloor_);
                s.x = static_cast<uint8_t>(minePos_.x);
                s.y = static_cast<uint8_t>(minePos_.y);
                state_->mineSatchels.push_back(s);
                sa = &state_->mineSatchels.back();
            }
            for (const core::ItemStack& d : r.dropped) sa->items.add(d.item, d.count);
        }
        exitMine("You blacked out... and woke at the shaft.");
        return;
    }
    // Overworld: what you dropped lies where you fell; you wake at Camp.
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    for (const core::ItemStack& d : r.dropped) dropNear(px, py, d.item, d.count);
    state_->hasLastFieldPos = false;
    if (state_->home.set) {
        state_->playerPos = {static_cast<float>(state_->home.x) + 0.5f,
                             static_cast<float>(state_->home.y) + 1.5f};
    } else {
        state_->playerPos = {0.5f, 0.5f};
    }
    velX_ = velY_ = 0.0f;
    setStatus("You blacked out... and woke at camp.");
    platform::playSfx(platform::Sfx::Hurt);
}

bool WorldScene::canEatSelected() const {
    if (!state_) return false;
    const core::ItemStack& sel = selectedStack();
    if (sel.item == core::kItemNone || sel.count == 0) return false;
    const core::rpg::Consumable* c = core::rpg::consumableOf(sel.item);
    if (!c) return false;
    // Anything with a lasting effect is always worth it; plain food only
    // when it would fill you up or heal.
    bool lasting = c->warmedSec > 0 || c->warmthRefill || c->staminaRefill || c->sapRestore > 0 ||
                   c->ironskin || c->swiftfoot || c->nightWard || c->staminaTonic ||
                   c->returnCharm || c->maxSapBonus;
    bool hungry = state_->survival.fullness < core::rpg::kFullnessMax - 0.5f;
    bool hurt = state_->hp < maxHp() && c->heal != 0;
    return lasting || hungry || hurt;
}

bool WorldScene::tryEat() {
    if (!canEatSelected()) return false;
    const core::ItemStack& sel = selectedStack();
    core::ItemId item = sel.item;
    core::rpg::ConsumeMods mods;
    mods.heartyMeals = state_->skillLevel(core::Skill::Cooking) >= 40;
    mods.distilling = state_->skillLevel(core::Skill::Alchemy) >= 40;
    if (!state_->inventory.remove(item, 1)) return false;
    core::rpg::ConsumeResult r = core::rpg::consume(state_->survival, item, maxHp(), mods);
    if (!r.ok) {
        state_->inventory.add(item, 1);
        return false;
    }
    int hp = state_->hp + r.heal;
    state_->hp = static_cast<uint8_t>(hp > maxHp() ? maxHp() : hp);
    if (r.staminaRefill) state_->stamina = maxStamina();
    int spirit = state_->skillLevel(core::Skill::Spiritcraft);
    if (r.sapRestore > 0) core::rpg::restoreSap(state_->magic, spirit, static_cast<float>(r.sapRestore));
    if (r.maxSapBonus) core::rpg::drinkPhilosophersSap(state_->magic);
    setStatus("%s", core::kItemTable[item].name);
    platform::playSfx(platform::Sfx::Eat);
    return true;
}

void WorldScene::dropNear(int32_t x, int32_t y, core::ItemId item, int count) {
    int64_t now = core::nowSeconds();
    // Spiral out from (x, y): a free walkable tile, or a pile of the same.
    for (int r = 0; r <= 6 && count > 0; r++) {
        for (int dy = -r; dy <= r && count > 0; dy++) {
            for (int dx = -r; dx <= r && count > 0; dx++) {
                if (std::abs(dx) != r && std::abs(dy) != r) continue;
                int32_t tx = x + dx, ty = y + dy;
                core::GroundItem* g = state_->groundItemAt(tx, ty);
                if (g) {
                    if (g->item != item) continue;
                    g->count = static_cast<uint16_t>(g->count + count);
                    count = 0;
                    break;
                }
                const core::Tile& t = state_->world.tileAt(tx, ty);
                if (t.terrain == core::Terrain::Water || core::blocksMovement(t, false, now)) continue;
                core::GroundItem n;
                n.x = tx;
                n.y = ty;
                n.item = item;
                n.count = static_cast<uint16_t>(count);
                state_->groundItems.push_back(n);
                count = 0;
            }
        }
    }
}

float WorldScene::drawVitals(const platform::Renderer& renderer, int eye, bool always) const {
    // Hearts show in the mine, and outside whenever you're hurt. The
    // Fullness and Warmth bars only appear once they've dropped, like the
    // stamina bar: a full belly and a warm coat are a clean HUD.
    int mhp = maxHp();
    float y = 8.0f;
    if (always || state_->hp < mhp) {
        int hearts = (mhp + 1) / 2;
        for (int i = 0; i < hearts; i++) {
            int hp = state_->hp;
            int spr = hp >= (i + 1) * 2 ? atlas_heart_full_idx
                                        : (hp == i * 2 + 1 ? atlas_heart_half_idx : atlas_heart_empty_idx);
            renderer.drawSprite(spr, 8.0f + i * 34.0f, y, 0.95f, eye, kSpriteScale);
        }
        y += 34.0f;
    }
    auto bar = [&](float frac, uint32_t col) {
        if (frac < 0.0f) frac = 0.0f;
        renderer.fillRect(7.0f, y - 1.0f, 58.0f, 7.0f, platform::rgba(0x14, 0x18, 0x10, 0xFF), 0.9f);
        renderer.fillRect(8.0f, y, 56.0f * frac, 5.0f, col, 0.91f);
        y += 9.0f;
    };
    const core::rpg::SurvivalState& s = state_->survival;
    if (s.fullness < core::rpg::kFullnessMax - 0.5f)
        bar(s.fullness / core::rpg::kFullnessMax,
            survivalTick_.starving ? platform::rgba(0xC8, 0x50, 0x38, 0xFF)
                                   : platform::rgba(0xE0, 0x98, 0x38, 0xFF));
    if (s.warmth < core::rpg::kWarmthMax - 0.5f)
        bar(s.warmth / core::rpg::kWarmthMax,
            survivalTick_.freezing ? platform::rgba(0xD8, 0xF0, 0xFF, 0xFF)
                                   : platform::rgba(0x58, 0x98, 0xE0, 0xFF));
    return y;
}

bool WorldScene::buildableUnlocked(const Buildable& b) const {
    if (!state_) return b.level <= 1 && b.blueprint < 0;
    if (state_->skillLevel(b.skill) < b.level) return false;
    if (b.blueprint >= 0 && !((state_->village.blueprints >> b.blueprint) & 1)) return false;
    return true;
}

void WorldScene::collectSap(int32_t tx, int32_t ty, int64_t now) {
    for (core::SapTapData& tap : state_->sapTaps) {
        if (tap.x != tx || tap.y != ty) continue;
        if (!core::elapsedAtLeast(tap.lastCollectedAt, now, core::rpg::kSapTapIntervalSec)) {
            setStatus("The tap is still filling.");
            return;
        }
        int got = state_->inventory.add(core::rpg::kRpgSapFlask, 1);
        if (got == 0) {
            setStatus("No room for the flask.");
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        tap.lastCollectedAt = now;
        awardXp(core::Skill::Spiritcraft, core::rpg::kXpTapSap);
        setStatus("+1 Sap Flask");
        platform::playSfx(platform::Sfx::Harvest);
        actionTimer_ = 20;
        return;
    }
}

// --- Station menus -----------------------------------------------------------

int WorldScene::craftRows(CraftRow* out) const {
    int n = 0;
    if (craftStation_ == core::rpg::Station::Workbench) {
        for (int i = 0; i < kRecipeCount && n < kMaxCraftRows; i++) out[n++].legacy = i;
    }
    int count = 0;
    const core::rpg::Recipe* table = core::rpg::recipeTable(&count);
    for (int i = 0; i < count && n < kMaxCraftRows; i++) {
        const core::rpg::Recipe& r = table[i];
        if (r.station != craftStation_) continue;
        // Only what you know and can make: recipes appear as you learn
        // them and level up, never as a list of things still locked.
        if (!core::rpg::recipeKnown(r, state_->village.taughtRecipes)) continue;
        if (state_->skillLevel(static_cast<core::Skill>(r.skill)) < r.levelReq) continue;
        out[n++].rpg = &r;
    }
    return n;
}

void WorldScene::openStation(core::rpg::Station s) {
    craftStation_ = s;
    craftOpen_ = true;
    craftSel_ = 0;
    craftScroll_ = 0;
    platform::playSfx(platform::Sfx::Ui);
}

void WorldScene::handleCraftInput(const platform::InputState& input) {
    if (input.cancelPressed || input.menuPressed) {
        craftOpen_ = false;
        return;
    }
    CraftRow rows[kMaxCraftRows];
    int n = craftRows(rows);
    if (n == 0) {
        if (input.confirmPressed) craftOpen_ = false;
        return;
    }
    if (craftSel_ >= n) craftSel_ = n - 1;
    if (input.upPressed) craftSel_ = (craftSel_ + n - 1) % n;
    if (input.downPressed) craftSel_ = (craftSel_ + 1) % n;
    if (craftSel_ < craftScroll_) craftScroll_ = craftSel_;
    if (craftSel_ >= craftScroll_ + 5) craftScroll_ = craftSel_ - 4;
    if (!input.confirmPressed) return;

    const CraftRow& row = rows[craftSel_];
    if (row.legacy >= 0) {
        const Recipe& r = kRecipes[row.legacy];
        if (state_->toolBelt.countOf(r.item) > 0) {
            setStatus("Already have a %s", core::kItemTable[r.item].name);
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        if (!canAffordCost(r.cost)) {
            if (r.cost.stone > 0) setStatus("Need %d Wood %d Stone", r.cost.wood, r.cost.stone);
            else setStatus("Need %d Wood", r.cost.wood);
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        if (r.cost.wood > 0) state_->inventory.remove(core::kItemWood, r.cost.wood);
        if (r.cost.stone > 0) state_->inventory.remove(core::kItemStone, r.cost.stone);
        state_->toolBelt.add(r.item); // its own fixed slot: never out of room
        setStatus("Crafted %s!", core::kItemTable[r.item].name);
        platform::playSfx(platform::Sfx::Harvest);
        return;
    }

    const core::rpg::Recipe& r = *row.rpg;
    core::Skill skill = static_cast<core::Skill>(r.skill);
    int charges = state_->magic.stokeCharges;
    core::rpg::CraftOutcome o = core::rpg::craft(r, state_->inventory, state_->skillLevel(skill),
                                                 state_->village.taughtRecipes, rngState_, &charges);
    state_->magic.stokeCharges = static_cast<int16_t>(charges);
    if (o.result != core::rpg::CraftResult::Ok) {
        setStatus("Missing ingredients");
        platform::playSfx(platform::Sfx::Deny);
        return;
    }
    if (o.overflow > 0) {
        int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
        dropNear(px, py, r.out, o.overflow);
    }
    awardXp(skill, o.xp);
    if (o.made > r.outCount) setStatus("%s x%d - a lucky double!", core::kItemTable[r.out].name, o.made);
    else setStatus("Made %s", core::kItemTable[r.out].name);
    platform::playSfx(platform::Sfx::Harvest);
}

void WorldScene::drawCraftUi(const platform::Renderer& renderer) const {
    static const char* kTitles[] = {"WORKBENCH", "CAMPFIRE", "FORGE", "CAULDRON"};
    renderer.beginBottom(platform::rgba(0x20, 0x28, 0x18, 0xFF));
    renderer.fillRect(0.0f, 0.0f, kBottomW, 24.0f, platform::rgba(0x14, 0x1a, 0x0e, 0xFF));
    renderer.drawTextFlat(kTitles[static_cast<int>(craftStation_) & 3], 8.0f, 5.0f, 0.5f,
                          platform::rgba(0xE8, 0xE8, 0xC0, 0xFF));

    CraftRow rows[kMaxCraftRows];
    int n = craftRows(rows);
    const float rowH = 34.0f, top = 28.0f;
    const int visible = 5;
    int sel = craftSel_ < n ? craftSel_ : n - 1;
    // Keep the selection on screen (draw is const: derive the window).
    int first = craftScroll_;
    if (sel < first) first = sel;
    if (sel >= first + visible) first = sel - visible + 1;
    if (first < 0) first = 0;

    const uint32_t ok = platform::rgba(0xB8, 0xE0, 0x90, 0xFF);
    const uint32_t short_ = platform::rgba(0xC8, 0x70, 0x70, 0xFF);
    const uint32_t dim = platform::rgba(0x80, 0x88, 0x70, 0xFF);
    for (int i = first; i < n && i < first + visible; i++) {
        float y = top + static_cast<float>(i - first) * rowH;
        if (i == sel)
            renderer.fillRect(2.0f, y - 2.0f, kBottomW - 4.0f, rowH - 2.0f, platform::rgba(0x50, 0x60, 0x30, 0xFF));
        const CraftRow& row = rows[i];
        if (row.legacy >= 0) {
            const Recipe& r = kRecipes[row.legacy];
            bool owned = state_->toolBelt.countOf(r.item) > 0;
            renderer.drawSpriteFlat(spriteForItem(r.item), 8.0f, y + 3.0f, 1.4f);
            renderer.drawTextFlat(core::kItemTable[r.item].name, 40.0f, y + 2.0f, 0.5f,
                                  owned ? dim : platform::rgba(0xFF, 0xF0, 0xB0, 0xFF));
            char cost[32];
            if (owned) snprintf(cost, sizeof(cost), "Owned");
            else if (r.cost.stone > 0) snprintf(cost, sizeof(cost), "%d Wood  %d Stone", r.cost.wood, r.cost.stone);
            else snprintf(cost, sizeof(cost), "%d Wood", r.cost.wood);
            renderer.drawTextFlat(cost, 40.0f, y + 17.0f, 0.36f, owned ? dim : canAffordCost(r.cost) ? ok : short_);
            continue;
        }
        const core::rpg::Recipe& r = *row.rpg;
        renderer.drawSpriteFlat(spriteForItem(r.out), 8.0f, y + 3.0f, 1.4f);
        char name[40];
        if (r.outCount > 1) snprintf(name, sizeof(name), "%s x%d", core::kItemTable[r.out].name, r.outCount);
        else snprintf(name, sizeof(name), "%s", core::kItemTable[r.out].name);
        renderer.drawTextFlat(name, 40.0f, y + 2.0f, 0.5f, platform::rgba(0xFF, 0xF0, 0xB0, 0xFF));
        // Ingredients as icons with have/need, red when short.
        float x = 40.0f;
        for (int k = 0; k < r.inCount; k++) {
            const core::rpg::Ingredient& in = r.in[k];
            int have = state_->inventory.countOf(in.item);
            renderer.drawSpriteFlat(spriteForItem(in.item), x, y + 15.0f, 0.9f);
            char cnt[16];
            snprintf(cnt, sizeof(cnt), "%d/%d", have, in.count);
            renderer.drawTextFlat(cnt, x + 16.0f, y + 18.0f, 0.32f, have >= in.count ? ok : short_);
            x += 54.0f;
        }
    }
    if (n == 0) {
        renderer.drawTextFlat("Nothing you know how to make here yet.", 8.0f, top + 4.0f, 0.4f, dim);
    }
    if (statusFrames_ > 0) {
        renderer.drawTextFlat(statusMsg_, 8.0f, 206.0f, 0.4f, platform::rgba(0xFF, 0xE8, 0x80, 0xFF));
    }
    renderer.drawTextFlat("UP/DOWN choose   A make   B close", 8.0f, 224.0f, 0.38f,
                          platform::rgba(0x90, 0x98, 0x80, 0xFF));
}

} // namespace scenes
