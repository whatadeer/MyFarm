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
#include "core/fishing.h"
#include "core/gear.h"
#include "core/growth_timer.h"
#include "core/magic.h"
#include "core/recipes.h"
#include "core/shrine_sites.h"
#include "core/spirits.h"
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
    knockX_ = knockY_ = 0.0f;
    // Whatever felled you loses the trail; a breath of grace on waking.
    for (size_t i = 0; i < night_.size();) {
        if (!night_[i].ghost) night_.erase(night_.begin() + static_cast<long>(i));
        else i++;
    }
    boss_.active = false;
    invulnT_ = 3.0f;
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
        for (int i = 0; i < kRecipeCount && n < kMaxCraftRows; i++) {
            // The Fine Rod shows up once Fishing reaches its level.
            if (state_->skillLevel(core::Skill::Fishing) < core::rodUnlockLevel(kRecipes[i].item)) continue;
            out[n++].legacy = i;
        }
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

bool WorldScene::toolOwned(core::ItemId item) const {
    // The Fine Rod shares the rod's slot, so it's owned only when held exactly.
    if (item == core::kItemFishingRod2) return state_->toolBelt.holdsExactly(item);
    return state_->toolBelt.countOf(item) > 0;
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
        if (toolOwned(r.item)) {
            setStatus("Already have a %s", core::kItemTable[r.item].name);
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        if (!canAffordCost(r.cost)) {
            char cost[48];
            formatBuildCost(r.cost, false, cost, sizeof(cost));
            setStatus("Need %s", cost);
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        if (r.cost.wood > 0) state_->inventory.remove(core::kItemWood, r.cost.wood);
        if (r.cost.stone > 0) state_->inventory.remove(core::kItemStone, r.cost.stone);
        if (r.cost.extraCount > 0) state_->inventory.remove(r.cost.extra, r.cost.extraCount);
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
            bool owned = toolOwned(r.item);
            renderer.drawSpriteFlat(spriteForItem(r.item), 8.0f, y + 3.0f, 1.4f);
            renderer.drawTextFlat(core::kItemTable[r.item].name, 40.0f, y + 2.0f, 0.5f,
                                  owned ? dim : platform::rgba(0xFF, 0xF0, 0xB0, 0xFF));
            char cost[48];
            if (owned) snprintf(cost, sizeof(cost), "Owned");
            else formatBuildCost(r.cost, false, cost, sizeof(cost));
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
    uint32_t hintCol = platform::rgba(0x90, 0x98, 0x80, 0xFF);
    renderer.drawSpriteFlat(atlas_ui_btn_a_idx, 8.0f, 216.0f, 1.5f);
    renderer.drawTextFlat("make", 38.0f, 224.0f, 0.36f, hintCol);
    renderer.drawSpriteFlat(atlas_ui_btn_b_idx, 84.0f, 216.0f, 1.5f);
    renderer.drawTextFlat("close", 114.0f, 224.0f, 0.36f, hintCol);
}

// --- Night: foes, wandering ghosts, housed spirits ------------------------------

namespace {
constexpr float kGhostSpeed = 0.6f;     // tiles/s, an aimless drift
constexpr float kNightDespawnDist = 28.0f;
constexpr float kTalkReach = 1.3f;      // tiles from the faced tile to a spirit/ghost
constexpr float kSwingReach = 1.4f;     // tiles from the swing point to a foe
int cheb(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    int dx = std::abs(ax - bx), dy = std::abs(ay - by);
    return dx > dy ? dx : dy;
}
} // namespace

void WorldScene::scanLights() {
    lights_.clear();
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    const int r = core::rpg::kSpiritLanternSafeRadius + 16;
    for (int32_t y = py - r; y <= py + r; y++) {
        for (int32_t x = px - r; x <= px + r; x++) {
            core::Placed p = state_->world.tileAt(x, y).placed;
            if (p == core::Placed::Campfire || p == core::Placed::Lamp ||
                p == core::Placed::JackOLantern || p == core::Placed::Forge)
                lights_.push_back({x, y, false});
            else if (p == core::Placed::SpiritLantern)
                lights_.push_back({x, y, true});
        }
    }
}

int WorldScene::tilesToLight(float fx, float fy, bool* lantern) const {
    int32_t x = static_cast<int32_t>(std::floor(fx)), y = static_cast<int32_t>(std::floor(fy));
    int best = 9999, bestLantern = 9999;
    for (const LightSpot& l : lights_) {
        int d = cheb(x, y, l.x, l.y);
        if (l.lantern) bestLantern = d < bestLantern ? d : bestLantern;
        else best = d < best ? d : best;
    }
    if (lantern) *lantern = bestLantern < 9999;
    // Callers that care about lanterns ask inSafeLight with both.
    return best < bestLantern ? best : bestLantern;
}

bool WorldScene::foeBlockedAt(float fx, float fy) const {
    int32_t x = static_cast<int32_t>(std::floor(fx)), y = static_cast<int32_t>(std::floor(fy));
    const core::Tile& t = state_->world.tileAt(x, y);
    if (t.terrain == core::Terrain::Water || core::blocksMovement(t, false, core::nowSeconds())) return true;
    // Lit ground and the Camp are safe zones: foes treat them as walls.
    int light = 9999, lantern = 9999;
    for (const LightSpot& l : lights_) {
        int d = cheb(x, y, l.x, l.y);
        if (l.lantern) lantern = d < lantern ? d : lantern;
        else light = d < light ? d : light;
    }
    if (core::rpg::inSafeLight(light, lantern)) return true;
    if (state_->home.set && cheb(x, y, state_->home.x, state_->home.y) <= core::rpg::kNightCampSafeRadius)
        return true;
    return false;
}

void WorldScene::spawnNightActor(bool ghost, uint8_t kind) {
    // Somewhere out at the edge of the light, never inside a safe zone.
    for (int tries = 0; tries < 12; tries++) {
        float ang = static_cast<float>(nextRand() % 628) / 100.0f;
        float dist = 7.0f + static_cast<float>(nextRand() % 30) / 10.0f;
        float x = state_->playerPos.x + std::cos(ang) * dist;
        float y = state_->playerPos.y + std::sin(ang) * dist;
        if (foeBlockedAt(x, y)) continue;
        NightActor a;
        a.ghost = ghost;
        a.kind = kind;
        a.x = x;
        a.y = y;
        if (!ghost) {
            int32_t px = static_cast<int32_t>(std::floor(x)), py = static_cast<int32_t>(std::floor(y));
            int fromSpawn = static_cast<int>(std::sqrt(static_cast<float>(px) * px + static_cast<float>(py) * py));
            auto foe = static_cast<core::rpg::NightFoe>(kind);
            a.hp = core::rpg::nightFoeHp(foe, fromSpawn);
            a.xp = core::rpg::nightFoeXp(foe, fromSpawn);
        }
        night_.push_back(a);
        return;
    }
}

void WorldScene::updateNight(float dt) {
    if (invulnT_ > 0.0f && mineFloor_ == 0) invulnT_ -= dt;
    if (atkT_ > 0.0f && mineFloor_ == 0) atkT_ -= dt;
    if (mineFloor_ > 0 || inInterior()) return; // the night waits outside
    if (!shrinesStamped_) stampShrines();

    int64_t now = core::nowSeconds();
    float dark = core::darkness(now);
    lightScanT_ -= dt;
    if (lightScanT_ <= 0.0f) {
        scanLights();
        lightScanT_ = 1.0f;
    }

    // Dawn: the dead melt away.
    if (core::rpg::nightFoesFlee(dark)) {
        night_.clear();
    }

    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    nightCheckT_ += dt;
    if (nightCheckT_ >= core::rpg::kNightSpawnCheckSec) {
        nightCheckT_ = 0.0f;
        core::rpg::NightSpot spot;
        spot.climate = core::rpg::climateOf(core::biomeAt(state_->worldSeed, px, py));
        spot.biomeRestored = core::rpg::biomeRestored(state_->magic, spot.climate);
        spot.indoors = inInterior();
        spot.tilesFromSpawn = static_cast<int>(std::sqrt(static_cast<float>(px) * px + static_cast<float>(py) * py));
        int light = 9999, lantern = 9999;
        for (const LightSpot& l : lights_) {
            int d = cheb(px, py, l.x, l.y);
            if (l.lantern) lantern = d < lantern ? d : lantern;
            else light = d < light ? d : light;
        }
        spot.tilesToLight = light;
        spot.tilesToLantern = lantern;
        if (state_->home.set) spot.tilesToCamp = cheb(px, py, state_->home.x, state_->home.y);
        int foes = 0;
        for (const NightActor& a : night_)
            if (!a.ghost) foes++;
        int pct = core::rpg::nightSpawnChancePct(state_->survival, spot, dark, foes);
        if (pct > 0) {
            bool nearWater = false;
            for (int dy = -3; dy <= 3 && !nearWater; dy++)
                for (int dx = -3; dx <= 3; dx++)
                    if (state_->world.tileAt(px + dx, py + dy).terrain == core::Terrain::Water) nearWater = true;
            bool hollow = core::rpg::schoolUnlocked(state_->magic, core::rpg::School::Hollow);
            core::rpg::SpiritKind g = core::rpg::rollWanderingSpirit(spot.climate, nearWater, hollow, rngState_);
            if (g != core::rpg::SpiritKind::None) {
                spawnNightActor(true, static_cast<uint8_t>(g));
            } else if (rollPct(pct)) {
                spawnNightActor(false, static_cast<uint8_t>(core::rpg::rollNightFoe(spot.climate, rngState_)));
            }
        }
    }

    for (size_t i = 0; i < night_.size();) {
        NightActor& a = night_[i];
        if (a.hurtT > 0.0f) a.hurtT -= dt;
        float dx = state_->playerPos.x - a.x, dy = state_->playerPos.y - a.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > kNightDespawnDist) {
            night_.erase(night_.begin() + static_cast<long>(i));
            continue;
        }
        float mx = 0.0f, my = 0.0f;
        if (a.ghost) {
            // Ghosts drift aimlessly, unbothered by you or the light.
            a.wanderT -= dt;
            if (a.wanderT <= 0.0f) {
                float ang = static_cast<float>(nextRand() % 628) / 100.0f;
                a.vx = std::cos(ang) * kGhostSpeed;
                a.vy = std::sin(ang) * kGhostSpeed;
                a.wanderT = 2.0f + static_cast<float>(nextRand() % 30) / 10.0f;
            }
            mx = a.vx * dt;
            my = a.vy * dt;
            a.x += mx;
            a.y += my;
        } else {
            const core::rpg::NightFoeDef& def = core::rpg::nightFoeDef(static_cast<core::rpg::NightFoe>(a.kind));
            if (dist > 0.4f) {
                mx = dx / dist * def.speed * dt;
                my = dy / dist * def.speed * dt;
                if (!foeBlockedAt(a.x + mx, a.y)) a.x += mx;
                if (!foeBlockedAt(a.x, a.y + my)) a.y += my;
            }
            if (dist < 0.7f && invulnT_ <= 0.0f && !inInterior()) {
                int defense = core::rpg::totalDefense(state_->armour, state_->survival.ironskinSec > 0.0f);
                state_->survival.warmth -= def.chillOnHit;
                if (state_->survival.warmth < 0.0f) state_->survival.warmth = 0.0f;
                invulnT_ = core::kInvulnSec;
                if (dist > 0.01f) {
                    knockX_ = dx / dist * 6.0f;
                    knockY_ = dy / dist * 6.0f;
                }
                platform::playSfx(platform::Sfx::Hurt);
                damagePlayer(core::rpg::damageTaken(def.contactDmg, defense));
                if (mineFloor_ > 0 || night_.empty()) return; // knocked out: the scene moved on
            }
        }
        if (mx < -0.001f) a.faceLeft = true;
        else if (mx > 0.001f) a.faceLeft = false;
        i++;
    }
    updateBoss(dt);
}

int WorldScene::nightActorNear(int32_t tx, int32_t ty, bool ghost) const {
    float cx = static_cast<float>(tx) + 0.5f, cy = static_cast<float>(ty) + 0.5f;
    float reach = ghost ? kTalkReach : kSwingReach;
    for (size_t i = 0; i < night_.size(); i++) {
        const NightActor& a = night_[i];
        if (a.ghost != ghost) continue;
        if (std::fabs(a.x - cx) <= reach && std::fabs(a.y - cy) <= reach) return static_cast<int>(i);
    }
    return -1;
}

// --- Housed spirits ------------------------------------------------------------

void WorldScene::spiritPos(int index, float* x, float* y) const {
    const core::rpg::Spirit& s = state_->village.spirits[index];
    // Spirits that share a home float side by side on its doorstep,
    // bobbing a little (schedules and wandering come later).
    int slot = 0;
    for (int i = 0; i < index; i++) {
        const core::rpg::Spirit& o = state_->village.spirits[i];
        if (o.homeX == s.homeX && o.homeY == s.homeY) slot++;
    }
    float t = static_cast<float>(animFrame_) * 0.03f + static_cast<float>(s.seed % 7);
    *x = static_cast<float>(s.homeX) + 0.5f + (static_cast<float>(slot) - 1.0f) * 1.1f + std::sin(t) * 0.15f;
    *y = static_cast<float>(s.homeY) + 2.2f + std::cos(t * 0.7f) * 0.1f;
}

int WorldScene::spiritNear(int32_t tx, int32_t ty) const {
    float cx = static_cast<float>(tx) + 0.5f, cy = static_cast<float>(ty) + 0.5f;
    for (size_t i = 0; i < state_->village.spirits.size(); i++) {
        float x, y;
        spiritPos(static_cast<int>(i), &x, &y);
        if (std::fabs(x - cx) <= kTalkReach * 0.8f && std::fabs(y - cy) <= kTalkReach * 0.8f)
            return static_cast<int>(i);
    }
    return -1;
}

int WorldScene::spiritCapacityNow() const {
    int huts = 0, cottages = 0, manors = 0;
    for (const core::Chunk* c : state_->world.dirtyChunks()) {
        for (const core::Tile& t : c->tiles) {
            if (t.placed == core::Placed::Hut) huts++;
            else if (t.placed == core::Placed::Cottage) cottages++;
            else if (t.placed == core::Placed::Manor) manors++;
        }
    }
    return core::rpg::spiritCapacity(huts, cottages, manors);
}

bool WorldScene::homeWithRoom(int32_t* hx, int32_t* hy) const {
    // Nearest home (to the player) with a free slot.
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    int best = -1;
    for (const core::Chunk* c : state_->world.dirtyChunks()) {
        for (int i = 0; i < core::kChunkSize * core::kChunkSize; i++) {
            const core::Tile& t = c->tiles[i];
            int cap = t.placed == core::Placed::Hut       ? core::rpg::kSpiritsPerHut
                      : t.placed == core::Placed::Cottage ? core::rpg::kSpiritsPerCottage
                      : t.placed == core::Placed::Manor   ? core::rpg::kSpiritsPerManor
                                                          : 0;
            if (cap == 0) continue;
            int32_t x = c->coord.cx * core::kChunkSize + i % core::kChunkSize;
            int32_t y = c->coord.cy * core::kChunkSize + i / core::kChunkSize;
            int used = 0;
            for (const core::rpg::Spirit& s : state_->village.spirits)
                if (s.homeX == x && s.homeY == y) used++;
            if (used >= cap) continue;
            int d = cheb(px, py, x, y);
            if (best < 0 || d < best) {
                best = d;
                *hx = x;
                *hy = y;
            }
        }
    }
    return best >= 0;
}

// --- Shrines and bosses -----------------------------------------------------------

void WorldScene::stampShrines() {
    shrinesStamped_ = true;
    for (int s = 0; s < core::rpg::kSchoolCount; s++) {
        core::rpg::ShrineSite site = core::rpg::shrineSite(state_->worldSeed, static_cast<core::rpg::School>(s));
        if (!site.found) continue;
        core::Tile& t = state_->world.tileAt(site.x, site.y);
        if (t.placed == core::Placed::Shrine) continue;
        // A small clearing: nothing grows over the ruin or blocks its step.
        for (int dy = -2; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (dx == 0 && dy == 0) continue;
                core::Tile& n = state_->world.tileAt(site.x + dx, site.y + dy);
                if (n.placed != core::Placed::None || n.decoration == core::Decoration::None) continue;
                n.decoration = core::Decoration::None;
                n.depleted = false;
                state_->world.markDirty(site.x + dx, site.y + dy);
            }
        }
        // The ruin clears its own ground (water becomes dirt).
        if (t.terrain == core::Terrain::Water || t.terrain == core::Terrain::Hole) t.terrain = core::Terrain::Dirt;
        t.decoration = core::Decoration::None;
        t.depleted = false;
        t.hasCrop = false;
        t.tilled = false;
        t.placed = core::Placed::Shrine;
        t.decoTier = static_cast<uint8_t>(s);
        state_->world.markDirty(site.x, site.y);
    }
}

void WorldScene::updateBoss(float dt) {
    if (!boss_.active) return;
    BossFight& b = boss_;
    const core::rpg::BossDef& def = core::rpg::bossDef(static_cast<core::rpg::Boss>(b.boss));
    if (b.hurtT > 0.0f) b.hurtT -= dt;
    float dx = state_->playerPos.x - b.x, dy = state_->playerPos.y - b.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    // Wander off and it returns to its shrine, healed.
    if (dist > 18.0f) {
        b.active = false;
        setStatus("%s retreats to its shrine.", def.name);
        return;
    }
    // A slow stalk, then a windup and a charge along a locked heading.
    b.atkT -= dt;
    float speed = 1.2f;
    if (b.charging) {
        speed = 6.0f;
        if (b.atkT <= 0.0f) {
            b.charging = false;
            b.atkT = 2.2f;
        }
    } else if (b.atkT <= 0.0f && dist < 7.0f) {
        b.charging = true;
        b.atkT = 0.6f;
        b.cx = dist > 0.01f ? dx / dist : 0.0f;
        b.cy = dist > 0.01f ? dy / dist : 0.0f;
        platform::playSfx(platform::Sfx::Hit);
    }
    float hx = b.charging ? b.cx : (dist > 0.01f ? dx / dist : 0.0f);
    float hy = b.charging ? b.cy : (dist > 0.01f ? dy / dist : 0.0f);
    float nx = b.x + hx * speed * dt, ny = b.y + hy * speed * dt;
    const core::Tile& t = state_->world.tileAt(static_cast<int32_t>(std::floor(nx)), static_cast<int32_t>(std::floor(ny)));
    if (t.terrain != core::Terrain::Water && !core::blocksMovement(t, false, core::nowSeconds())) {
        b.x = nx;
        b.y = ny;
    } else if (b.charging) {
        b.charging = false; // ran into something: stunned a moment
        b.atkT = 1.6f;
    }
    if (dist < 1.0f && invulnT_ <= 0.0f) {
        int defense = core::rpg::totalDefense(state_->armour, state_->survival.ironskinSec > 0.0f);
        invulnT_ = core::kInvulnSec;
        // The hit throws you clear, and it gathers itself before the next.
        if (dist > 0.01f) {
            knockX_ = dx / dist * 9.0f;
            knockY_ = dy / dist * 9.0f;
        }
        b.charging = false;
        b.atkT = 1.8f;
        platform::playSfx(platform::Sfx::Hurt);
        damagePlayer(core::rpg::damageTaken(def.contactDmg, defense));
        if (state_->hp == 0 || mineFloor_ > 0) b.active = false;
    }
}

void WorldScene::overworldAttack() {
    if (atkT_ > 0.0f) return;
    const core::ItemStack& sel = selectedStack();
    core::ItemId held = core::rpg::canWield(sel.item, state_->skillLevel(core::Skill::Combat))
                            ? sel.item
                            : static_cast<core::ItemId>(core::kItemNone);
    const core::rpg::WeaponDef& w = core::rpg::weaponDef(held);
    atkT_ = w.cooldownSec;
    actionTimer_ = 14;
    platform::playSfx(platform::Sfx::Hit);
    core::Vec2f off = facingOffset();
    float cx = state_->playerPos.x + off.x * w.reach;
    float cy = state_->playerPos.y + off.y * w.reach;

    if (boss_.active && std::fabs(boss_.x - cx) <= kSwingReach && std::fabs(boss_.y - cy) <= kSwingReach) {
        auto b = static_cast<core::rpg::Boss>(boss_.boss);
        const core::rpg::BossDef& def = core::rpg::bossDef(b);
        boss_.hp -= core::rpg::damageToBoss(b, w.damage, w.school);
        boss_.hurtT = 0.2f;
        boss_.x += off.x * 0.6f;
        boss_.y += off.y * 0.6f;
        if (boss_.hp <= 0) {
            boss_.active = false;
            int64_t now = core::nowSeconds();
            bool first = core::rpg::recordBossKill(state_->magic, boss_.boss, now);
            int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
            int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
            if (first && def.shard != core::kItemNone) {
                if (state_->inventory.add(def.shard, 1) == 0) dropNear(px, py, def.shard, 1);
            }
            if (def.glyphSeed != core::kItemNone && state_->inventory.add(def.glyphSeed, 1) == 0)
                dropNear(px, py, def.glyphSeed, 1);
            awardXp(core::Skill::Combat, def.xp);
            setStatus(first ? "%s falls. Something warm pulses in your bag." : "%s falls again.", def.name);
            platform::playSfx(platform::Sfx::Kill);
        }
        return;
    }
    for (size_t i = 0; i < night_.size(); i++) {
        NightActor& a = night_[i];
        if (a.ghost) continue;
        if (std::fabs(a.x - cx) > kSwingReach || std::fabs(a.y - cy) > kSwingReach) continue;
        a.hp -= w.damage;
        a.hurtT = 0.2f;
        if (!foeBlockedAt(a.x + off.x * 0.8f, a.y + off.y * 0.8f)) {
            a.x += off.x * 0.8f;
            a.y += off.y * 0.8f;
        }
        if (a.hp <= 0) {
            awardXp(core::Skill::Combat, a.xp);
            platform::playSfx(platform::Sfx::Kill);
            night_.erase(night_.begin() + static_cast<long>(i));
        }
        return; // one foe per swing
    }
}

void WorldScene::spiritAction(core::ActionA a, int32_t tx, int32_t ty, int64_t now) {
    int spirit = state_->skillLevel(core::Skill::Spiritcraft);
    switch (a) {
        case core::ActionA::CalmSpirit: {
            int gi = nightActorNear(tx, ty, true);
            if (gi < 0) return;
            auto kind = static_cast<core::rpg::SpiritKind>(night_[gi].kind);
            const char* name = core::rpg::spiritKindDef(kind).name;
            int32_t hx = 0, hy = 0;
            int cap = spiritCapacityNow();
            core::rpg::CalmResult r = core::rpg::canCalm(state_->village, kind, spirit, state_->magic.sap, cap);
            if (r == core::rpg::CalmResult::Ok && !homeWithRoom(&hx, &hy)) r = core::rpg::CalmResult::NoRoom;
            switch (r) {
                case core::rpg::CalmResult::LevelTooLow:
                    setStatus("The %s spirit shies away from you.", name);
                    break;
                case core::rpg::CalmResult::NoSap:
                    setStatus("You have no Sap left to give it.");
                    break;
                case core::rpg::CalmResult::NoRoom:
                    setStatus("The %s spirit has nowhere to live.", name);
                    break;
                case core::rpg::CalmResult::Ok: {
                    core::rpg::calmSpirit(state_->village, kind, spirit, state_->magic.sap, cap, nextRand(), hx,
                                          hy, now);
                    night_.erase(night_.begin() + gi);
                    awardXp(core::Skill::Spiritcraft, core::rpg::kXpCalmSpirit);
                    setStatus("The %s spirit settles into its new home.", name);
                    platform::playSfx(platform::Sfx::LevelUp);
                    return;
                }
            }
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        case core::ActionA::TalkSpirit: {
            int si = spiritNear(tx, ty);
            if (si < 0) return;
            core::rpg::Spirit& sp = state_->village.spirits[si];
            const char* name = core::rpg::spiritKindDef(sp.kind).name;
            core::rpg::SpiritRequest q = core::rpg::currentRequest(sp, now);
            if (!q.ready) {
                setStatus("The %s spirit hums contentedly.", name);
                return;
            }
            if (state_->inventory.countOf(q.item) < q.count) {
                setStatus("The %s spirit wants %d %s.", name, q.count, core::kItemTable[q.item].name);
                return;
            }
            core::rpg::RequestReward rw = core::rpg::answerRequest(state_->village, sp, state_->inventory, now,
                                                                   state_->magic.schoolsUnlocked, rngState_);
            if (!rw.ok) return;
            if (rw.overflow > 0) {
                int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
                int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
                dropNear(px, py, rw.gift, rw.overflow);
            }
            awardXp(core::Skill::Spiritcraft, rw.xp);
            if (rw.taught) {
                setStatus(rw.lesson.type == core::rpg::LessonType::Blueprint
                              ? "The %s spirit shows you how to build a %s."
                              : "The %s spirit teaches you %s.",
                          name, core::kItemTable[rw.lesson.item].name);
            } else if (rw.gift != core::kItemNone) {
                setStatus("The %s spirit gives you %d %s.", name, rw.giftCount, core::kItemTable[rw.gift].name);
            }
            platform::playSfx(platform::Sfx::LevelUp);
            return;
        }
        case core::ActionA::OfferShrine: {
            const core::Tile& t = state_->world.tileAt(tx, ty);
            auto school = static_cast<core::rpg::School>(t.decoTier & 3);
            const core::rpg::ShrineDef& d = core::rpg::shrineDef(school);
            int overflow = 0;
            core::rpg::RestoreResult r = core::rpg::restoreShrine(state_->magic, school, state_->inventory, spirit, &overflow);
            if (r == core::rpg::RestoreResult::Ok) {
                if (overflow > 0) {
                    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
                    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
                    dropNear(px, py, core::rpg::glyphSeedFor(core::rpg::firstSpellOf(school)), overflow);
                }
                awardXp(core::Skill::Spiritcraft, core::rpg::kXpShrineRestore);
                setStatus("The %s wakes. The land breathes again.", d.name);
                platform::playSfx(platform::Sfx::LevelUp);
                return;
            }
            if (r == core::rpg::RestoreResult::LevelTooLow) {
                setStatus("The %s is cold to your touch.", d.name);
            } else {
                // The ruin shows what it was built from: its offering, item by item.
                char want[96] = "";
                size_t len = 0;
                for (int i = 0; i < d.costCount && len < sizeof(want); i++) {
                    len += static_cast<size_t>(snprintf(want + len, sizeof(want) - len, "%s%d %s",
                                                        i ? ", " : "", d.cost[i].count,
                                                        core::kItemTable[d.cost[i].item].name));
                }
                setStatus("Carved on the stone: %s", want);
            }
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        case core::ActionA::SummonBoss: {
            const core::Tile& t = state_->world.tileAt(tx, ty);
            int school = t.decoTier & 3;
            if (boss_.active || !core::rpg::canSummonBoss(state_->magic, school, now)) return;
            const core::rpg::BossDef& def = core::rpg::bossDef(static_cast<core::rpg::Boss>(school));
            boss_ = BossFight{};
            boss_.active = true;
            boss_.boss = school;
            boss_.homeX = static_cast<float>(tx) + 0.5f;
            boss_.homeY = static_cast<float>(ty) + 0.5f;
            // It steps out beside the ruin, a few paces from you.
            boss_.x = boss_.homeX + 3.0f;
            boss_.y = boss_.homeY + 0.5f;
            boss_.hp = def.hp;
            boss_.atkT = 2.0f;
            setStatus("%s rises from the shrine!", def.name);
            platform::playSfx(platform::Sfx::Descend);
            return;
        }
        default:
            return;
    }
}

void WorldScene::drawNight(const platform::Renderer& renderer, int eye) const {
    float camX = state_->playerPos.x, camY = state_->playerPos.y;
    auto toScreen = [&](float x, float y, float* sx, float* sy) {
        *sx = (x - camX) * kScreenTilePx + platform::topW() / 2.0f;
        *sy = (y - camY) * kScreenTilePx + platform::topH() / 2.0f;
    };
    // Housed spirits on their doorsteps; a waiting request shows as the
    // item it wants, floating over its head.
    int64_t now = core::nowSeconds();
    static const int kVillager[3][2] = {{atlas_rpg_spirit_villager_a_0_idx, atlas_rpg_spirit_villager_a_1_idx},
                                        {atlas_rpg_spirit_villager_b_0_idx, atlas_rpg_spirit_villager_b_1_idx},
                                        {atlas_rpg_spirit_villager_c_0_idx, atlas_rpg_spirit_villager_c_1_idx}};
    for (size_t i = 0; i < state_->village.spirits.size(); i++) {
        const core::rpg::Spirit& s = state_->village.spirits[i];
        float x, y, sx, sy;
        spiritPos(static_cast<int>(i), &x, &y);
        toScreen(x, y, &sx, &sy);
        if (sx < -40.0f || sy < -40.0f || sx > platform::topW() + 40.0f || sy > platform::topH() + 40.0f) continue;
        int look = static_cast<int>(s.kind) % 3;
        renderer.drawSprite(kVillager[look][(animFrame_ / 20) % 2], sx - 16.0f, sy - 32.0f, 0.7f, eye, kSpriteScale);
        core::rpg::SpiritRequest q = core::rpg::currentRequest(s, now);
        if (q.ready && q.item != core::kItemNone) {
            renderer.drawSprite(spriteForItem(q.item), sx - 8.0f, sy - 52.0f, 0.75f, eye, 1.0f);
        }
    }
    static const int kGhost[5] = {atlas_ghost_0_idx, atlas_ghost_1_idx, atlas_ghost_2_idx, atlas_ghost_3_idx,
                                  atlas_ghost_4_idx};
    static const int kWisp[4] = {atlas_rpg_spirit_wisp_0_idx, atlas_rpg_spirit_wisp_1_idx,
                                 atlas_rpg_spirit_wisp_2_idx, atlas_rpg_spirit_wisp_3_idx};
    static const int kShade[4] = {atlas_rpg_ghost_wild_0_idx, atlas_rpg_ghost_wild_1_idx,
                                  atlas_rpg_ghost_wild_2_idx, atlas_rpg_ghost_wild_3_idx};
    for (const NightActor& a : night_) {
        float sx, sy;
        toScreen(a.x, a.y, &sx, &sy);
        if (sx < -40.0f || sy < -40.0f || sx > platform::topW() + 40.0f || sy > platform::topH() + 40.0f) continue;
        float bob = std::sin(static_cast<float>(animFrame_) * 0.08f + a.x) * 3.0f;
        if (a.ghost) {
            renderer.drawSpriteTinted(kGhost[(animFrame_ / 10) % 5], sx - 16.0f, sy - 32.0f + bob, 0.7f, eye,
                                      kSpriteScale, platform::rgba(0xFF, 0xFF, 0xFF, 0xC0), 0.0f);
            continue;
        }
        int sprite;
        uint32_t tint = platform::rgba(0xFF, 0xFF, 0xFF, 0xFF);
        float blend = 0.0f;
        switch (static_cast<core::rpg::NightFoe>(a.kind)) {
            case core::rpg::NightFoe::Wisp: sprite = kWisp[(animFrame_ / 8) % 4]; break;
            case core::rpg::NightFoe::Shade: sprite = kShade[(animFrame_ / 10) % 4]; break;
            case core::rpg::NightFoe::Frostling:
                sprite = (animFrame_ / 12) % 2 ? atlas_slime_1_idx : atlas_slime_0_idx;
                tint = platform::rgba(0xB0, 0xE8, 0xFF, 0xFF);
                blend = 0.6f;
                break;
            default:
                sprite = kShade[(animFrame_ / 10) % 4];
                tint = platform::rgba(0xE0, 0x90, 0x40, 0xFF);
                blend = 0.45f;
                break;
        }
        if (a.hurtT > 0.0f) {
            tint = platform::rgba(0xFF, 0xFF, 0xFF, 0xFF);
            blend = 0.8f;
        }
        renderer.drawSpriteTinted(sprite, sx - 16.0f, sy - 32.0f + bob, 0.7f, eye, kSpriteScale, tint, blend);
    }
    if (boss_.active) {
        static const int kIdle[4][2] = {
            {atlas_rpg_boss_meadow_idle_0_idx, atlas_rpg_boss_meadow_idle_1_idx},
            {atlas_rpg_boss_snow_idle_0_idx, atlas_rpg_boss_snow_idle_1_idx},
            {atlas_rpg_boss_ember_idle_0_idx, atlas_rpg_boss_ember_idle_1_idx},
            {atlas_rpg_boss_hollow_idle_0_idx, atlas_rpg_boss_hollow_idle_1_idx}};
        static const int kMove[4][2] = {
            {atlas_rpg_boss_meadow_move_0_idx, atlas_rpg_boss_meadow_move_1_idx},
            {atlas_rpg_boss_snow_move_0_idx, atlas_rpg_boss_snow_move_1_idx},
            {atlas_rpg_boss_ember_move_0_idx, atlas_rpg_boss_ember_move_1_idx},
            {atlas_rpg_boss_hollow_move_0_idx, atlas_rpg_boss_hollow_move_1_idx}};
        static const int kHurt[4] = {atlas_rpg_boss_meadow_hurt_idx, atlas_rpg_boss_snow_hurt_idx,
                                     atlas_rpg_boss_ember_hurt_idx, atlas_rpg_boss_hollow_hurt_idx};
        int b = boss_.boss & 3;
        float sx, sy;
        toScreen(boss_.x, boss_.y, &sx, &sy);
        int sprite = boss_.hurtT > 0.0f ? kHurt[b]
                     : boss_.charging   ? kMove[b][(animFrame_ / 4) % 2]
                                        : kIdle[b][(animFrame_ / 16) % 2];
        renderer.drawSprite(sprite, sx - 32.0f, sy - 56.0f, 0.75f, eye, kSpriteScale);
        // Its strength as a plain bar over its head.
        const core::rpg::BossDef& def = core::rpg::bossDef(static_cast<core::rpg::Boss>(boss_.boss));
        float frac = static_cast<float>(boss_.hp) / static_cast<float>(def.hp);
        renderer.fillRect(sx - 30.0f, sy - 64.0f, 60.0f, 6.0f, platform::rgba(0x14, 0x10, 0x10, 0xFF), 0.9f);
        renderer.fillRect(sx - 29.0f, sy - 63.0f, 58.0f * frac, 4.0f, platform::rgba(0xD0, 0x50, 0x40, 0xFF), 0.91f);
    }
}

} // namespace scenes
