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
#include "core/magic.h"
#include "core/survival.h"
#include "platform/audio.h"
#include "platform/render.h"
#include "scenes/world_scene.h"
#include "scenes/world_scene_internal.h"

namespace scenes {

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

} // namespace scenes
