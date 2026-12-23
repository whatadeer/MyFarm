#include "scenes/world_scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "atlas.h"
#include "core/balance.h"
#include "core/clock.h"
#include "core/clone_brain.h"
#include "core/crop.h"
#include "core/daylight.h"
#include "core/fishing.h"
#include "core/gathering.h"
#include "core/growth_timer.h"
#include "core/interior.h"
#include "core/mine_gen.h"
#include "core/wall_autotile.h"
#include "platform/audio.h"
#include "platform/log.h"
#include "platform/save_io.h"
#include "platform/screenshot.h"
#include "platform/system.h"
#include "scenes/world_scene_internal.h"

namespace scenes {

void WorldScene::onEnter() {
    sDev_ = this;
    selectedSlot_ = -1;
    selectedTool_ = 0; // defaults to the tool bar's first slot (the Axe)
    paused_ = false;
    pauseSelection_ = 0;
    pausePage_ = PausePage::Main;
    pauseScroll_ = 0;
    quitRequested_ = false;
    autosaveTimer_ = 0.0f;
    // A Quit to Title from the mine or mid-cast must not carry over.
    mineFloor_ = 0;
    riding_ = false;
    foes_.clear();
    craftOpen_ = false;
    fishing_.state = 0;
    chestOpen_ = false;
    hudTab_ = HudTab::Inventory;
    buildGhostIdx_ = 0;
    statusFrames_ = 0;
    actionTimer_ = 0;
    wild_.clear();
    spawnTimer_ = 2.0f;
    rngState_ = static_cast<uint32_t>(core::nowSeconds()) ^ 0x9E3779B9u;
    if (rngState_ == 0) rngState_ = 1;
    platform::setMusicMood(core::darkness(core::nowSeconds()) > 0.5f ? core::Mood::Spooky
                                                                      : core::Mood::Calm);
    if (state_) updateAmbience();
    LOG("world onEnter: player=(%.1f,%.1f)", state_ ? state_->playerPos.x : -1.0f,
        state_ ? state_->playerPos.y : -1.0f);
}

void WorldScene::onExit() {
    core::AmbienceState quiet;
    quiet.silent = true;
    platform::setAmbience(quiet);
}

uint32_t WorldScene::nextRand() {
    // xorshift32 - gameplay drops only; worldgen stays on its own
    // deterministic hash.
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 17;
    rngState_ ^= rngState_ << 5;
    return rngState_;
}

bool WorldScene::rollPct(int pct) {
    return static_cast<int>(nextRand() % 100) < pct;
}

void WorldScene::setStatus(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(statusMsg_, sizeof(statusMsg_), fmt, args);
    va_end(args);
    statusFrames_ = 150;
}

void WorldScene::awardXp(core::Skill skill, int amount) {
    uint32_t& xp = state_->skillXp[static_cast<int>(skill)];
    bool firstEver = xp == 0;
    int before = core::levelForXp(xp);
    xp += static_cast<uint32_t>(amount);
    int after = core::levelForXp(xp);
    if (firstEver) {
        // Skills stay hidden (no Skills-tab row at all) until first used.
        setStatus("New skill discovered: %s!", core::kSkillNames[static_cast<int>(skill)]);
        platform::playSfx(platform::Sfx::LevelUp);
        emote_.sprite = atlas_emote_cheer_idx;
        emote_.extra = -1;
        emote_.t = 110;
        return;
    }
    if (after > before) {
        setStatus("%s Lv %d!", core::kSkillNames[static_cast<int>(skill)], after);
        for (const Buildable& b : kBuildables) {
            if (b.skill == skill && b.level > before && b.level <= after && b.blueprint < 0) {
                setStatus("%s Lv %d - new blueprints!", core::kSkillNames[static_cast<int>(skill)],
                          after);
                break;
            }
        }
        platform::playSfx(platform::Sfx::LevelUp);
        emote_.sprite = atlas_emote_cheer_idx;
        // The skill's signature tool/item pops up next to the cheer so you
        // can tell WHAT leveled without reading the status line. Athletics
        // and Swimming have no tool - they pop the farmer mid-stride/swim.
        static const core::ItemId kSkillIcon[core::kSkillCount] = {
            core::kItemHoe,     core::kItemAxe, core::kItemPickaxe,  core::kItemBerries,
            core::kItemEgg,     core::kItemFishingRod, core::kItemHammer,
            core::kItemNone /*Athletics*/, core::kItemNone /*Swimming*/,
            core::kItemMushroom};
        if (skill == core::Skill::Athletics) {
            emote_.extra = atlas_player_right_1_idx;
        } else if (skill == core::Skill::Swimming) {
            emote_.extra = atlas_swim_right_0_idx;
        } else if (static_cast<int>(skill) >= static_cast<int>(core::Skill::Cooking)) {
            static const int kRpgSkillIcon[5] = {atlas_rpg_skill_cooking_idx, atlas_rpg_skill_smithing_idx,
                                                 atlas_rpg_skill_alchemy_idx, atlas_rpg_skill_combat_idx,
                                                 atlas_rpg_skill_spiritcraft_idx};
            emote_.extra = kRpgSkillIcon[static_cast<int>(skill) - static_cast<int>(core::Skill::Cooking)];
        } else {
            emote_.extra = spriteForItem(kSkillIcon[static_cast<int>(skill)]);
        }
        emote_.t = 110;
    }
}

float WorldScene::maxStamina() const {
    int athletics = state_->skillLevel(core::Skill::Athletics);
    return core::kStaminaBase +
           core::kStaminaPerAthleticsLevel * static_cast<float>(athletics - 1);
}

bool WorldScene::sprintReady(const platform::InputState& input) const {
    return input.move != platform::MoveDir::None &&
           input.moveMag >= core::kRunStickThreshold && !exhausted_ &&
           state_->stamina > 0.0f;
}

void WorldScene::sprintTick(bool active, bool inWater, float dt) {
    sprintingNow_ = active;
    float maxSt = maxStamina();
    if (active) {
        float drain = core::kRunStaminaPerSec;
        if (inWater) {
            // Swimming levels shave the swim drain (never below the floor).
            float cut = 1.0f - core::kSwimDrainCutPerLevel *
                                   static_cast<float>(state_->skillLevel(core::Skill::Swimming) - 1);
            if (cut < core::kSwimDrainFloor) cut = core::kSwimDrainFloor;
            drain = core::kSwimStaminaPerSec * cut;
        }
        state_->stamina -= drain * dt;
        if (state_->stamina <= 0.0f) {
            state_->stamina = 0.0f;
            if (!exhausted_) platform::playSfx(platform::Sfx::Deny); // winded gasp
            exhausted_ = true;
        }
        sprintXpAcc_ += core::kSprintXpPerSec * dt;
        int whole = static_cast<int>(sprintXpAcc_);
        if (whole > 0) {
            sprintXpAcc_ -= static_cast<float>(whole);
            awardXp(inWater ? core::Skill::Swimming : core::Skill::Athletics, whole);
        }
    } else {
        float regen = core::kStaminaRegenPerSec * (inWater ? core::kStaminaRegenSwimMul : 1.0f) *
                      survivalTick_.staminaRegenMul; // chilled, hungry or tonic'd
        state_->stamina += regen * dt;
        if (exhausted_ && state_->stamina >= maxSt * core::kExhaustRecoverFrac) {
            exhausted_ = false;
        }
    }
    if (state_->stamina > maxSt) state_->stamina = maxSt;
}

void WorldScene::selectItem(core::ItemId item) {
    if (core::isToolItem(item)) {
        int idx = core::toolBarIndexFor(item);
        if (idx < 0) return;
        selectedTool_ = idx;
        selectedSlot_ = -1;
        return;
    }
    for (int i = 0; i < core::Inventory::slotCount(); i++) {
        if (state_->inventory.slot(i).item == item) {
            selectedSlot_ = i;
            selectedTool_ = -1;
            return;
        }
    }
}

const core::ItemStack& WorldScene::selectedStack() const {
    static const core::ItemStack kEmpty{};
    if (selectedTool_ >= 0) return state_->toolBelt.slot(selectedTool_);
    if (selectedSlot_ < 0) return kEmpty;
    return state_->inventory.slot(selectedSlot_);
}

void WorldScene::dropSelected() {
    const core::ItemStack& s = selectedStack();
    if (s.item == core::kItemNone) {
        setStatus("Nothing equipped to drop.");
        return;
    }
    core::Vec2f off = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + off.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + off.y));
    core::GroundItem* spot = state_->groundItemAt(tx, ty);
    if (spot && spot->item != s.item) {
        // Faced tile already holds something else - try the tile you're
        // standing on instead before giving up.
        tx = static_cast<int32_t>(std::floor(state_->playerPos.x));
        ty = static_cast<int32_t>(std::floor(state_->playerPos.y));
        spot = state_->groundItemAt(tx, ty);
        if (spot && spot->item != s.item) {
            setStatus("No room to drop that here.");
            return;
        }
    }
    if (selectedTool_ >= 0) {
        if (!state_->toolBelt.remove(s.item)) return;
    } else if (!state_->inventory.remove(s.item, 1)) {
        return;
    }
    if (spot) {
        spot->count++;
    } else {
        core::GroundItem g;
        g.x = tx;
        g.y = ty;
        g.item = s.item;
        g.count = 1;
        state_->groundItems.push_back(g);
    }
    setStatus("Dropped %s", core::kItemTable[s.item].name);
    platform::playSfx(platform::Sfx::Place);
}

void WorldScene::trashSelected() {
    const core::ItemStack& s = selectedStack();
    if (s.item == core::kItemNone) {
        setStatus("Nothing equipped to trash.");
        return;
    }
    if (selectedTool_ >= 0) {
        state_->toolBelt.remove(s.item);
    } else {
        state_->inventory.remove(s.item, 1);
    }
    setStatus("Trashed %s", core::kItemTable[s.item].name);
    platform::playSfx(platform::Sfx::Demolish);
}

bool WorldScene::buildModeActive() const {
    return selectedStack().item == core::kItemHammer;
}

void WorldScene::cycleHudTab(int dir) {
    int t = (static_cast<int>(hudTab_) + dir + 2) % 2;
    hudTab_ = static_cast<HudTab>(t);
}

void WorldScene::cycleBuildGhost(int dir) {
    // Skip anything above the player's Building level - locked buildables
    // simply don't appear in the cycle until the level is earned.
    for (int i = 0; i < kBuildableCount; i++) {
        buildGhostIdx_ = (buildGhostIdx_ + dir + kBuildableCount) % kBuildableCount;
        if (buildableUnlocked(kBuildables[buildGhostIdx_])) return;
    }
    buildGhostIdx_ = 0; // list starts with level-1 entries, always legal
}

void WorldScene::update(float dt, const platform::InputState& rawInput) {
    if (!state_) return;

    // A mouse click on the world turns the farmer toward the cursor and
    // acts like A (left) or B (right) on the tile in front of them.
    platform::InputState input = rawInput;
    if (input.worldClick != 0 && !paused_ && !chestOpen_ && !craftOpen_) {
        if (fishing_.state == 0 && !riding_) {
            float px = platform::topW() * 0.5f, py = platform::topH() * 0.5f;
            if (mineFloor_ > 0) {
                // The mine camera stops at the room's edges (see drawMine).
                float halfW = platform::topW() / 2.0f / kScreenTilePx;
                float halfH = platform::topH() / 2.0f / kScreenTilePx;
                float camX = std::clamp(minePos_.x, halfW, kMineW - halfW);
                float camY = std::clamp(minePos_.y, halfH, kMineH - halfH);
                px += (minePos_.x - camX) * kScreenTilePx;
                py += (minePos_.y - camY) * kScreenTilePx;
            }
            float dx = input.worldX - px, dy = input.worldY - py;
            if (std::fabs(dx) > std::fabs(dy)) {
                state_->facing = dx > 0 ? core::Facing::Right : core::Facing::Left;
            } else {
                state_->facing = dy > 0 ? core::Facing::Down : core::Facing::Up;
            }
        }
        if (input.worldClick == 1) {
            input.actionPressed = true;
            input.confirmPressed = true;
        } else {
            input.cancelPressed = true;
        }
    }

    animFrame_++;

    // Ambient music mood follows day/night - checked a couple of times a
    // second rather than every frame; setMusicMood() itself only takes
    // effect at the next bar boundary, so this doesn't need to be precise.
    if (animFrame_ % 30 == 0) {
        platform::setMusicMood(core::darkness(core::nowSeconds()) > 0.5f ? core::Mood::Spooky
                                                                          : core::Mood::Calm);
        updateAmbience();
    }
    if (statusFrames_ > 0) statusFrames_--;
    if (actionTimer_ > 0) actionTimer_--;
    if (emote_.t > 0) emote_.t--;
    // Age the tree-chop leaf-poofs; drop finished ones.
    for (size_t i = 0; i < poofs_.size();) {
        poofs_[i].t += dt;
        if (poofs_[i].t > 0.80f) {
            poofs_.erase(poofs_.begin() + static_cast<long>(i));
        } else {
            i++;
        }
    }

    updateHouseDoor(dt);

    // Grass regrowth sweep (every ~half second): bare dirt near the
    // player heals back to grass once its clock (stamped when the dirt
    // was bared) runs out. Old saves' unstamped dirt just stays dirt.
    if (animFrame_ % 32 == 0 && mineFloor_ == 0 && !inInterior()) {
        int64_t now = core::nowSeconds();
        int32_t pcx = static_cast<int32_t>(std::floor(state_->playerPos.x));
        int32_t pcy = static_cast<int32_t>(std::floor(state_->playerPos.y));
        for (int32_t ty = pcy - 8; ty <= pcy + 8; ty++) {
            for (int32_t tx = pcx - 10; tx <= pcx + 10; tx++) {
                core::Tile& t = state_->world.tileAt(tx, ty);
                if (t.terrain == core::Terrain::Dirt && !t.tilled && !t.hasCrop &&
                    t.decoration == core::Decoration::None && t.placed == core::Placed::None &&
                    t.timestamp != 0 &&
                    core::elapsedAtLeast(t.timestamp, now, core::kGrassRegrowSec)) {
                    t.terrain = core::Terrain::Grass;
                    t.timestamp = 0;
                    state_->world.markDirty(tx, ty);
                }
            }
        }
        // Occasional-spawn sweep: since mined rocks are gone for good,
        // the land makes new ones - a pebble fairly often, a fresh rock
        // now and then, on open ground just outside the camera.
        uint32_t spawnRoll = nextRand() % 128;
        if (spawnRoll < 10) {
            bool rock = spawnRoll == 0; // 1/128 rock, 9/128 pebble per sweep
            float ang = static_cast<float>(nextRand() % 628) / 100.0f;
            float dist = 8.0f + static_cast<float>(nextRand() % 60) / 10.0f;
            int32_t sxp = static_cast<int32_t>(std::floor(state_->playerPos.x + std::cos(ang) * dist));
            int32_t syp = static_cast<int32_t>(std::floor(state_->playerPos.y + std::sin(ang) * dist));
            core::Tile& t = state_->world.tileAt(sxp, syp);
            if ((t.terrain == core::Terrain::Grass || t.terrain == core::Terrain::Dirt) &&
                !t.tilled && !t.hasCrop && t.decoration == core::Decoration::None &&
                t.placed == core::Placed::None &&
                core::mazeAt(state_->worldSeed, sxp, syp) == 0) {
                t.decoration = rock ? core::Decoration::Rock : core::Decoration::Pebble;
                t.decoTier = 0;
                t.depleted = false;
                state_->world.markDirty(sxp, syp);
            }
        }
    }

    // A save picked in Settings > Import save has replaced save.dat: back
    // to the title (without saving over it) so Continue loads it.
    if (platform::importedSaveReady()) {
        quitRequested_ = true;
        quitSaves_ = false;
        return;
    }
    if (platform::importedSaveRejected()) setStatus("That file isn't a MyFarm save.");

    autosaveTimer_ += dt;
    if (autosaveTimer_ >= kAutosaveSec) {
        autosaveTimer_ = 0.0f;
        platform::saveToDisk(*state_);
    }

    // SELECT: screenshot, anywhere - overworld, mine, even paused. The
    // framebuffer still holds the last presented frame at this point.
    if (input.selectPressed) {
        bool stereo = false;
        bool ok = platform::saveScreenshot(&stereo);
        setStatus(ok ? (stereo ? "3D screenshot saved!" : "Screenshot saved!")
                     : "Screenshot failed");
        platform::playSfx(ok ? platform::Sfx::Ui : platform::Sfx::Deny);
    }

    if (paused_) {
        handlePauseInput(input);
        return;
    }
    if (chestOpen_) {
        handleChestInput(input);
        return;
    }
    if (craftOpen_) {
        handleCraftInput(input);
        return;
    }

    if (input.menuPressed) {
        paused_ = true;
        pauseSelection_ = 0;
        fishing_.state = 0;
        return;
    }

    updateSurvival(dt);
    updateNight(dt);

    if (mineFloor_ > 0) {
        updateMine(dt, input);
        return;
    }

    if (fishing_.state != 0) {
        updateFishing(dt, input);
        updateWildAnimals(dt);
        updateClones(dt);
        return;
    }

    handleFieldInput(dt, input);
    updateWildAnimals(dt);
    updateClones(dt);
}

void WorldScene::updateFishing(float dt, const platform::InputState& input) {
    // (The dedicated rod-out waiting pose draws whenever fishing_.state != 0 -
    // see playerSpriteIndex - so no actionTimer_ hold is needed here.)

    if (input.move != platform::MoveDir::None || input.cancelPressed) {
        fishing_.state = 0;
        actionTimer_ = 0;
        setStatus("Reeled in.");
        return;
    }

    fishing_.timer -= dt;
    if (input.actionPressed) {
        if (fishing_.state == 2) {
            resolveCatch();
        } else {
            fishing_.state = 0;
            actionTimer_ = 0;
            setStatus("Too soon - it fled!");
            platform::playSfx(platform::Sfx::Deny);
        }
        return;
    }
    if (fishing_.state == 1 && fishing_.timer <= 0.0f) {
        fishing_.state = 2;
        fishing_.timer = core::kCatchWindowSec;
        setStatus("!!! Press A !!!");
        platform::playSfx(platform::Sfx::Bite);
    } else if (fishing_.state == 2 && fishing_.timer <= 0.0f) {
        fishing_.state = 0;
        actionTimer_ = 0;
        setStatus("It got away...");
        platform::playSfx(platform::Sfx::Deny);
    }
}

void WorldScene::resolveCatch() {
    fishing_.state = 0;
    actionTimer_ = 20;

    // What's on the hook - species pools, level weights, treasure - is
    // core/fishing's call (host-tested); this end handles the pockets
    // and the fanfare.
    core::CatchRoll c = core::rollCatch(state_->skillLevel(core::Skill::Fishing), rngState_);
    state_->inventory.add(c.item, 1);
    awardXp(core::Skill::Fishing, c.xp);
    if (c.treasure) {
        setStatus("Sunken treasure! +1 %s", core::kItemTable[c.item].name);
        platform::playSfx(platform::Sfx::LevelUp);
    } else {
        setStatus("+1 %s!", core::kItemTable[c.item].name);
        platform::playSfx(platform::Sfx::Splash);
    }
}

void WorldScene::handleFieldInput(float dt, const platform::InputState& input) {
    // Riding a minecart: the track drives, the player just hangs on.
    // A or B hops out; at each tile center the cart continues straight if
    // it can, follows a corner if it must, and stops at the end of the
    // line. Placed rails snap movement to tile centers so turns are crisp.
    if (riding_) {
        if (input.actionPressed || input.cancelPressed) {
            riding_ = false;
            setStatus("Hopped out");
            return;
        }
        // ONE track follower for the overworld and the mine (core/cart);
        // this end answers "is that a rail" and owns facing and messages.
        struct RailCtx {
            core::GameState* st;
        } rc{state_};
        core::RailFn railAt = [](const void* pv, int32_t x, int32_t y) -> bool {
            return static_cast<const RailCtx*>(pv)->st->world.tileAt(x, y).terrain ==
                   core::Terrain::Rail;
        };
        core::Vec2f& p = state_->playerPos;
        switch (core::cartFollow(ride_, &p.x, &p.y, dt, railAt, &rc)) {
            case core::CartStep::Ended:
                riding_ = false;
                setStatus("End of the line!");
                break;
            case core::CartStep::Crossed:
                state_->facing = ride_.dirX > 0   ? core::Facing::Right
                                 : ride_.dirX < 0 ? core::Facing::Left
                                 : ride_.dirY < 0 ? core::Facing::Up
                                                  : core::Facing::Down;
                break;
            case core::CartStep::Rolling:
                break;
        }
        moving_ = true;
        // Tab/build controls still work from the cart seat.
        if (input.lPressed) cycleHudTab(-1);
        if (input.rPressed) cycleHudTab(1);
        applyHotbarInput(input);
        return;
    }

    core::Vec2f delta{0.0f, 0.0f};
    switch (input.move) {
        case platform::MoveDir::Up:
            delta = {0.0f, -1.0f};
            state_->facing = core::Facing::Up;
            break;
        case platform::MoveDir::Down:
            delta = {0.0f, 1.0f};
            state_->facing = core::Facing::Down;
            break;
        case platform::MoveDir::Left:
            delta = {-1.0f, 0.0f};
            state_->facing = core::Facing::Left;
            break;
        case platform::MoveDir::Right:
            delta = {1.0f, 0.0f};
            state_->facing = core::Facing::Right;
            break;
        case platform::MoveDir::None:
            break;
    }

    int32_t underX = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t underY = static_cast<int32_t>(std::floor(state_->playerPos.y));
    const core::Tile& under = state_->world.tileAt(underX, underY);
    bool snowUnder = core::biomeAt(state_->worldSeed, underX, underY) == core::Biome::Snow;
    bool onIce = under.terrain == core::Terrain::Water && snowUnder;
    // Open water (not frozen, not bridged) = swimming: slower, no work.
    bool wasSwimming = swimming_;
    swimming_ = under.terrain == core::Terrain::Water && !snowUnder &&
                under.placed != core::Placed::Bridge;
    if (swimming_ && !wasSwimming) platform::playSfx(platform::Sfx::Splash);
    float speed = kMoveTilesPerSecond;
    if (core::isPathTerrain(under.terrain)) speed *= kPathSpeedMul;
    if (swimming_) speed = 1.8f;
    // Sprint: Circle Pad at its rim with fuel to burn. Land trains
    // Athletics, open water trains Swimming. Ice is exempt - momentum
    // already outruns walking there, and cleats haven't been invented.
    bool sprinting = !onIce && sprintReady(input);
    if (sprinting) speed *= swimming_ ? core::kSwimSprintMul : core::kRunSpeedMul;
    speed *= survivalTick_.speedMul; // freezing slows you, Swiftfoot speeds you

    if (onIce) {
        // Slippery: input only steers, momentum carries, letting go glides.
        constexpr float kIceAccel = 6.0f;
        constexpr float kIceFriction = 0.7f; // fraction of velocity lost per second
        velX_ += delta.x * kIceAccel * dt;
        velY_ += delta.y * kIceAccel * dt;
        if (delta.x == 0.0f && delta.y == 0.0f) {
            float f = 1.0f - kIceFriction * dt;
            velX_ *= f;
            velY_ *= f;
        }
        float mag = std::sqrt(velX_ * velX_ + velY_ * velY_);
        float vmax = speed * 1.35f; // a running start on ice outruns walking
        if (mag > vmax) {
            velX_ *= vmax / mag;
            velY_ *= vmax / mag;
        }
    } else {
        velX_ = delta.x * speed;
        velY_ = delta.y * speed;
    }

    // Per-axis movement: blocked on one axis slides along the other (and
    // on ice, hitting a wall kills that component of the glide). Water
    // never blocks the PLAYER anymore - stepping in means swimming (the
    // waterFrozen=true call makes water walkable while every other
    // obstacle still blocks).
    int64_t moveNow = core::nowSeconds();
    auto tryMove = [&](float dx, float dy) {
        core::Vec2f np{state_->playerPos.x + dx, state_->playerPos.y + dy};
        int32_t fx = static_cast<int32_t>(std::floor(state_->playerPos.x));
        int32_t fy = static_cast<int32_t>(std::floor(state_->playerPos.y));
        int32_t tx2 = static_cast<int32_t>(std::floor(np.x));
        int32_t ty2 = static_cast<int32_t>(std::floor(np.y));
        // The tile you already stand in can never block you - so if a
        // tree or plant regrows underfoot you simply step out of it.
        bool sameTile = tx2 == fx && ty2 == fy;
        if ((sameTile ||
             !core::blocksMovement(state_->world.tileAt(tx2, ty2), true, moveNow)) &&
            !core::cliffBlocked(state_->worldSeed, fx, fy, tx2, ty2)) {
            state_->playerPos = np;
            return true;
        }
        return false;
    };
    if (velX_ != 0.0f && !tryMove(velX_ * dt, 0.0f)) velX_ = 0.0f;
    if (velY_ != 0.0f && !tryMove(0.0f, velY_ * dt)) velY_ = 0.0f;
    // A hit's shove (night foes, bosses), fading fast.
    if (knockX_ != 0.0f || knockY_ != 0.0f) {
        if (!tryMove(knockX_ * dt, 0.0f)) knockX_ = 0.0f;
        if (!tryMove(0.0f, knockY_ * dt)) knockY_ = 0.0f;
        float f = 1.0f - 6.0f * dt;
        knockX_ = f > 0.0f ? knockX_ * f : 0.0f;
        knockY_ = f > 0.0f ? knockY_ * f : 0.0f;
        if (std::fabs(knockX_) + std::fabs(knockY_) < 0.2f) knockX_ = knockY_ = 0.0f;
    }
    moving_ = std::fabs(velX_) + std::fabs(velY_) > 0.3f;
    // Drain only when the sprint actually moves you (shoving a wall at
    // full tilt is free); regen whenever not sprinting.
    sprintTick(sprinting && moving_, swimming_, dt);

    // Stepping onto a door inside a building warps back out to just
    // south of it (any door in the room works - the stamped one or one
    // the player added).
    if (inInterior()) {
        int32_t dpx = static_cast<int32_t>(std::floor(state_->playerPos.x));
        int32_t dpy = static_cast<int32_t>(std::floor(state_->playerPos.y));
        if (state_->world.tileAt(dpx, dpy).placed == core::Placed::Door) {
            if (core::InteriorData* room = roomContaining(dpx, dpy)) {
                float ox = static_cast<float>(room->bx) + 0.5f;
                float oy = static_cast<float>(room->by) + 1.5f;
                // If something now blocks the doorstep, pop out beside it.
                if (core::blocksMovement(
                        state_->world.tileAt(room->bx, room->by + 1), true)) {
                    if (!core::blocksMovement(
                            state_->world.tileAt(room->bx + 1, room->by + 1), true)) {
                        ox += 1.0f;
                    } else if (!core::blocksMovement(
                                   state_->world.tileAt(room->bx - 1, room->by + 1), true)) {
                        ox -= 1.0f;
                    }
                }
                state_->playerPos = {ox, oy};
                state_->facing = core::Facing::Down;
                velX_ = velY_ = 0.0f;
                platform::playSfx(platform::Sfx::Chime);
            }
        }
    }

    // L/R always cycles the bottom-screen tab; X/Y cycles the Hammer's
    // loaded building (there's no separate Build tab - the ghost preview
    // on the tile you're facing IS the build UI).
    if (input.lPressed) cycleHudTab(-1);
    if (input.rPressed) cycleHudTab(1);
    applyHotbarInput(input);
    if (input.dropPressed) dropSelected();
    if (buildModeActive()) {
        if (input.xPressed) cycleBuildGhost(-1);
        if (input.yPressed) cycleBuildGhost(1);
    }

    if (input.touchTapped) {
        switch (hudTab_) {
            case HudTab::Inventory: handleInventoryTap(input.touchX, input.touchY); break;
            case HudTab::Skills: break; // no interactive elements
        }
    }

    if (input.actionPressed) {
        if (swimming_) {
            setStatus("Can't work while swimming!");
        } else {
            doContextualAction();
        }
    }
    if (input.cancelPressed) {
        if (swimming_) {
            setStatus("Can't dig while swimming!");
        } else {
            doDigAction();
        }
    }
}

void WorldScene::handleInventoryTap(float x, float y) {
    // Drop/Trash buttons, below the grid+status area.
    if (y >= kDropBtnY && y < kDropBtnY + kDropBtnH) {
        if (x >= kDropBtnX && x < kDropBtnX + kDropBtnW) {
            dropSelected();
            return;
        }
        if (x >= kTrashBtnX && x < kTrashBtnX + kTrashBtnW) {
            trashSelected();
            return;
        }
    }

    // Tool bar, right under the header.
    if (y >= kToolBarY && y < kToolBarY + kToolBarH) {
        int idx = static_cast<int>((x - kToolBarX) / (kToolSlotPx + kToolBarGap));
        if (idx >= 0 && idx < core::kToolSlots) {
            if (idx == selectedTool_ || state_->toolBelt.slot(idx).item == core::kItemNone) {
                // Tapping the equipped tool again, or any empty tool slot,
                // unequips outright (matches the grid's same convention
                // below) rather than just clearing the tool-bar half.
                selectedTool_ = -1;
                selectedSlot_ = -1;
            } else {
                selectedTool_ = idx;
                selectedSlot_ = -1;
            }
        }
        return;
    }

    if (y < kInvGridY || y >= kInvGridY + kInvRows * kSlotPx) return;
    if (x < kInvGridX) return;
    int col = static_cast<int>((x - kInvGridX) / kSlotPx);
    int row = static_cast<int>((y - kInvGridY) / kSlotPx);
    int idx = row * kInvCols + col;
    if (col < 0 || col >= kInvCols || idx < 0 || idx >= core::Inventory::slotCount()) return;

    if (idx == selectedSlot_ || state_->inventory.slot(idx).item == core::kItemNone) {
        // Tapping the already-equipped slot again, or any empty slot,
        // unequips - "empty hands" for toolless work (till/harvest/forage
        // all already work with nothing selected).
        selectedSlot_ = -1;
        selectedTool_ = -1;
    } else {
        selectedSlot_ = idx;
        selectedTool_ = -1;
    }
}

int WorldScene::pauseRows(PauseItem* out) const {
    int n = 0;
    switch (pausePage_) {
        case PausePage::Main:
            out[n++] = {PauseRow::Resume};
            out[n++] = {PauseRow::Save};
            out[n++] = {PauseRow::TeleportHome};
            out[n++] = {PauseRow::Settings};
            out[n++] = {PauseRow::QuitToTitle};
            break;
        case PausePage::Settings:
            out[n++] = {PauseRow::Music};
            out[n++] = {PauseRow::Sound};
            if (platform::fullscreenSupported()) out[n++] = {PauseRow::Fullscreen};
            out[n++] = {PauseRow::Controls};
            if (platform::saveTransferSupported()) {
                out[n++] = {PauseRow::ExportSave};
                out[n++] = {PauseRow::ImportSave};
            }
            out[n++] = {PauseRow::Back};
            break;
        case PausePage::Controls:
            for (int a = 0; a < static_cast<int>(platform::Action::Count); a++) out[n++] = {PauseRow::Bind, a};
            out[n++] = {PauseRow::ResetKeys};
            out[n++] = {PauseRow::Back};
            break;
    }
    return n;
}

void WorldScene::pauseRowText(const PauseItem& item, char* label, size_t llen, char* value, size_t vlen) const {
    value[0] = 0;
    auto pct = [](float v) { return static_cast<int>(v * 100.0f + 0.5f); };
    switch (item.row) {
        case PauseRow::Resume: snprintf(label, llen, "Resume"); break;
        case PauseRow::Save: snprintf(label, llen, "Save"); break;
        case PauseRow::TeleportHome: snprintf(label, llen, "Teleport Home"); break;
        case PauseRow::Settings: snprintf(label, llen, "Settings"); break;
        case PauseRow::QuitToTitle: snprintf(label, llen, "Save & Quit to Title"); break;
        case PauseRow::Music:
            snprintf(label, llen, "Music");
            snprintf(value, vlen, "< %d%% >", pct(platform::musicVolume()));
            break;
        case PauseRow::Sound:
            snprintf(label, llen, "Sound");
            snprintf(value, vlen, "< %d%% >", pct(platform::sfxVolume()));
            break;
        case PauseRow::Fullscreen:
            snprintf(label, llen, "Fullscreen");
            snprintf(value, vlen, "%s", platform::isFullscreen() ? "On" : "Off");
            break;
        case PauseRow::Controls: snprintf(label, llen, "Controls"); break;
        case PauseRow::ExportSave: snprintf(label, llen, "Download save file"); break;
        case PauseRow::ImportSave: snprintf(label, llen, "Load save file..."); break;
        case PauseRow::Back: snprintf(label, llen, "Back"); break;
        case PauseRow::Bind: {
            auto a = static_cast<platform::Action>(item.arg);
            snprintf(label, llen, "%s", platform::actionName(a));
            bool waiting = platform::rebindActive() && pauseSelection_ >= 0 &&
                           pauseSelection_ == item.arg; // Bind rows come first
            snprintf(value, vlen, "%s", waiting ? "press a key..." : platform::actionKeyLabel(a));
            break;
        }
        case PauseRow::ResetKeys: snprintf(label, llen, "Reset to defaults"); break;
    }
}

int WorldScene::pauseVisibleRows() const {
    int fit = static_cast<int>((platform::topH() - 84.0f) / kPauseRowH);
    return fit < 3 ? 3 : fit;
}

float WorldScene::pauseRowsTop(int visible) const {
    return std::floor((platform::topH() - visible * kPauseRowH) * 0.5f + 12.0f);
}

void WorldScene::openPausePage(PausePage page, int selection) {
    pausePage_ = page;
    pauseSelection_ = selection;
    pauseScroll_ = 0;
}

void WorldScene::handlePauseInput(const platform::InputState& input) {
    if (platform::rebindActive()) return; // the platform is waiting for a key
    if (rebindShown_) { // the key arrived (or Esc): drop the prompt
        rebindShown_ = false;
        statusFrames_ = 0;
    }

    PauseItem rows[kMaxPauseRows];
    int n = pauseRows(rows);
    if (pauseSelection_ >= n) pauseSelection_ = 0;

    if (input.upPressed) {
        pauseSelection_ = (pauseSelection_ + n - 1) % n;
    } else if (input.downPressed) {
        pauseSelection_ = (pauseSelection_ + 1) % n;
    }

    // Keep the selection on screen (Controls scrolls).
    int visible = pauseVisibleRows() < n ? pauseVisibleRows() : n;
    if (pauseSelection_ < pauseScroll_) pauseScroll_ = pauseSelection_;
    if (pauseSelection_ >= pauseScroll_ + visible) pauseScroll_ = pauseSelection_ - visible + 1;

    if (input.cancelPressed || input.menuPressed) {
        if (pausePage_ == PausePage::Controls) {
            openPausePage(PausePage::Settings, 3);
        } else if (pausePage_ == PausePage::Settings) {
            openPausePage(PausePage::Main, 3); // back on "Settings"
        } else {
            paused_ = false;
        }
        return;
    }

    bool activate = input.confirmPressed;
    int adjust = input.leftPressed ? -1 : (input.rightPressed ? 1 : 0);
    if (input.viewTapped) {
        float top = pauseRowsTop(visible);
        int row = static_cast<int>(std::floor((input.viewY - top) / kPauseRowH));
        if (row >= 0 && row < visible) {
            pauseSelection_ = pauseScroll_ + row;
            activate = true;
        }
    }
    if (input.hotbarStep != 0 && n > visible) { // the wheel scrolls long pages
        pauseSelection_ = std::clamp(pauseSelection_ + input.hotbarStep, 0, n - 1);
    }
    if (!activate && adjust == 0) return;

    // Volume rows: left/right step by a quarter; A/tap steps down and
    // wraps from off back to full.
    auto stepVolume = [&](float v) {
        float step = adjust != 0 ? 0.25f * static_cast<float>(adjust) : -0.25f;
        float nv = v + step;
        if (adjust == 0 && v <= 0.001f) nv = 1.0f;
        return nv < 0.0f ? 0.0f : (nv > 1.0f ? 1.0f : nv);
    };

    const PauseItem& item = rows[pauseSelection_];
    if (adjust != 0 && item.row != PauseRow::Music && item.row != PauseRow::Sound) return;
    switch (item.row) {
        case PauseRow::Resume:
            paused_ = false;
            break;
        case PauseRow::Save:
            platform::saveToDisk(*state_);
            autosaveTimer_ = 0.0f;
            setStatus("Saved");
            paused_ = false;
            break;
        case PauseRow::TeleportHome:
            teleportHome();
            paused_ = false;
            break;
        case PauseRow::Settings:
            openPausePage(PausePage::Settings, 0);
            break;
        case PauseRow::QuitToTitle:
            paused_ = false;
            quitRequested_ = true;
            quitSaves_ = true;
            break;
        case PauseRow::Music:
            platform::setMusicVolume(stepVolume(platform::musicVolume()));
            platform::saveSettings();
            break;
        case PauseRow::Sound:
            platform::setSfxVolume(stepVolume(platform::sfxVolume()));
            platform::saveSettings();
            platform::playSfx(platform::Sfx::Ui);
            break;
        case PauseRow::Fullscreen:
            platform::toggleFullscreen();
            break;
        case PauseRow::Controls:
            openPausePage(PausePage::Controls, 0);
            break;
        case PauseRow::ExportSave:
            platform::saveToDisk(*state_);
            autosaveTimer_ = 0.0f;
            setStatus(platform::exportSave() ? "Save file downloaded" : "Couldn't download the save");
            break;
        case PauseRow::ImportSave:
            // Replaces this farm (it's kept as the backup) once a valid
            // file is picked - see update().
            platform::beginImportSave();
            break;
        case PauseRow::Back:
            if (pausePage_ == PausePage::Controls) openPausePage(PausePage::Settings, 3);
            else openPausePage(PausePage::Main, 3);
            break;
        case PauseRow::Bind:
            platform::beginRebind(static_cast<platform::Action>(item.arg));
            setStatus("Press a key for %s (Esc cancels)", platform::actionName(static_cast<platform::Action>(item.arg)));
            rebindShown_ = true;
            break;
        case PauseRow::ResetKeys:
            platform::resetBindings();
            setStatus("Controls reset");
            break;
    }
}

void WorldScene::applyHotbarInput(const platform::InputState& input) {
    if (input.hotbarSlot >= core::kToolSlots) {
        // 7/8/9/0: the bag's first four slots (seeds, saplings, food...).
        int idx = input.hotbarSlot - core::kToolSlots;
        if (idx < core::Inventory::slotCount()) {
            if (idx == selectedSlot_ || state_->inventory.slot(idx).item == core::kItemNone) {
                selectedSlot_ = -1;
                selectedTool_ = -1;
            } else {
                selectedSlot_ = idx;
                selectedTool_ = -1;
            }
            platform::playSfx(platform::Sfx::Ui);
        }
    } else if (input.hotbarSlot >= 0) {
        int idx = input.hotbarSlot;
        if (idx == selectedTool_ || state_->toolBelt.slot(idx).item == core::kItemNone) {
            selectedTool_ = -1; // same convention as tapping the slot again
            selectedSlot_ = -1;
        } else {
            selectedTool_ = idx;
            selectedSlot_ = -1;
        }
        platform::playSfx(platform::Sfx::Ui);
    }
    if (input.hotbarStep != 0) {
        // One ring over everything you could hold: tools, then the bag.
        const int total = core::kToolSlots + core::Inventory::slotCount();
        int cur = selectedTool_ >= 0 ? selectedTool_
                  : selectedSlot_ >= 0 ? core::kToolSlots + selectedSlot_
                                       : (input.hotbarStep > 0 ? total - 1 : 0);
        for (int i = 1; i <= total; i++) {
            int k = ((cur + input.hotbarStep * i) % total + total) % total;
            bool filled = k < core::kToolSlots
                              ? state_->toolBelt.slot(k).item != core::kItemNone
                              : state_->inventory.slot(k - core::kToolSlots).item != core::kItemNone;
            if (!filled) continue;
            if (k < core::kToolSlots) {
                selectedTool_ = k;
                selectedSlot_ = -1;
            } else {
                selectedSlot_ = k - core::kToolSlots;
                selectedTool_ = -1;
            }
            break;
        }
    }
}

void WorldScene::handleChestInput(const platform::InputState& input) {
    if (input.cancelPressed || input.menuPressed) {
        chestOpen_ = false;
        return;
    }
    if (!input.touchTapped) return;

    core::ChestData* chest = state_->chestAt(chestX_, chestY_);
    if (!chest) { // demolished out from under us somehow
        chestOpen_ = false;
        return;
    }

    int col = static_cast<int>((input.touchX - kChestGridX) / kChestSlotPx);
    if (col < 0 || col >= kInvCols) return;

    auto rowAt = [&](float startY) {
        float rel = input.touchY - startY;
        if (rel < 0 || rel >= kInvRows * kChestSlotPx) return -1;
        return static_cast<int>(rel / kChestSlotPx);
    };

    int chestRow = rowAt(kChestTopY);
    int invRow = rowAt(kChestBotY);
    if (chestRow >= 0) {
        int idx = chestRow * kInvCols + col;
        const core::ItemStack& s = chest->items.slot(idx);
        if (s.item == core::kItemNone) return;
        int moved = state_->inventory.add(s.item, s.count);
        chest->items.setSlot(idx, moved == s.count ? core::ItemId{core::kItemNone} : s.item,
                             static_cast<uint16_t>(s.count - moved));
    } else if (invRow >= 0) {
        int idx = invRow * kInvCols + col;
        const core::ItemStack& s = state_->inventory.slot(idx);
        if (s.item == core::kItemNone) return;
        int moved = chest->items.add(s.item, s.count);
        state_->inventory.setSlot(idx, moved == s.count ? core::ItemId{core::kItemNone} : s.item,
                                  static_cast<uint16_t>(s.count - moved));
    }
}

void WorldScene::teleportHome() {
    if (mineFloor_ > 0) exitMine("Climbed out of the mine.");
    if (state_->hasLastFieldPos) {
        state_->playerPos = state_->lastFieldPos;
        state_->hasLastFieldPos = false;
        return;
    }

    state_->lastFieldPos = state_->playerPos;
    state_->hasLastFieldPos = true;

    if (state_->home.set) {
        // Arrive on the tile *below* the Camp - the camp itself blocks.
        state_->playerPos = {static_cast<float>(state_->home.x) + 0.5f,
                             static_cast<float>(state_->home.y) + 1.5f};
    } else {
        state_->playerPos = {0.5f, 0.5f}; // spawn - no Camp placed yet
    }
}

core::Vec2f WorldScene::facingOffset() const {
    switch (state_->facing) {
        case core::Facing::Up: return {0.0f, -1.0f};
        case core::Facing::Down: return {0.0f, 1.0f};
        case core::Facing::Left: return {-1.0f, 0.0f};
        case core::Facing::Right: return {1.0f, 0.0f};
    }
    return {0.0f, 0.0f};
}

// --- The contextual A-button chain -----------------------------------------

void WorldScene::gatherAt(core::Tile& tile, int32_t tx, int32_t ty, core::Decoration kind,
                          const core::NodeBalance& bal, int64_t now) {
    int tier = clampTier(tile.decoTier);
    int level = state_->skillLevel(bal.skill);
    // Trees gate (and pay) per VARIATION: the biome ladder climbs with
    // distance from home, so each small/big tree is its own unlock.
    int biome = static_cast<int>(core::biomeAt(state_->worldSeed, tx, ty));
    bool isTree = kind == core::Decoration::Tree;
    // Trees use the RAW decoTier: 3 is the ancient giant, which clampTier
    // (sized for the shared NodeBalance arrays) would fold into tier 2.
    int req = isTree ? core::treeLevelReq(tile.decoTier, biome) : bal.levelReq[tier];
    core::GatherResult result = core::gatherNode(tile, kind, level, req, now);
    switch (result) {
        case core::GatherResult::NotANode:
            return;
        case core::GatherResult::Regrowing:
            setStatus("Still regrowing...");
            return;
        case core::GatherResult::LevelTooLow:
            setStatus("Need %s Lv %d", core::kSkillNames[static_cast<int>(bal.skill)], req);
            platform::playSfx(platform::Sfx::Deny);
            return;
        case core::GatherResult::Ok:
            break;
    }

    state_->world.markDirty(tx, ty);
    actionTimer_ = 20;
    // The base take (and the rock's ore side-roll / vanish rule) comes
    // from the same core/gathering table the clone deposits from; the
    // player's skill bonus and exclusive bonus rolls layer on top here.
    core::GatherYield take = core::rollGatherYield(kind, tile.decoTier, rngState_);
    int yield = take.count + core::yieldBonus(level);
    state_->inventory.add(take.item, yield);
    char extra[32] = {0};
    if (take.bonus != core::kItemNone) {
        state_->inventory.add(take.bonus, 1);
        snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[take.bonus].name);
    }

    switch (kind) {
        case core::Decoration::Tree:
            if (tier == 2 && rollPct(core::kAppleChancePct)) {
                // Fruit trees shake loose THEIR fruit when chopped - the
                // same per-tile hash that picked the tree art picks the
                // drop (apple/orange/pear/peach).
                static const core::ItemId kFruit[4] = {core::kItemApple, core::kItemOrange,
                                                       core::kItemPear, core::kItemPeach};
                core::ItemId fruit = kFruit[visHash(tx, ty) % 4];
                state_->inventory.add(fruit, 1);
                snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[fruit].name);
            } else if (rollPct(core::kSaplingChancePct)) {
                state_->inventory.add(core::kItemSapling, 1);
                snprintf(extra, sizeof(extra), " +1 Sapling");
            }
            platform::playSfx(platform::Sfx::Chop);
            // The felled tree tips over and bursts into leaves.
            poofs_.push_back(makeTreePoof(tx, ty, tile.decoTier));
            break;
        case core::Decoration::Rock:
            platform::playSfx(platform::Sfx::Mine);
            break;
        case core::Decoration::Bush:
            if (rollPct(core::kBushSeedChancePct)) {
                // Higher-tier bushes teach the better crops (see the seed
                // pools in balance.h - 12 species total).
                static const core::ItemId* kPools[3] = {core::kSeedPoolT0, core::kSeedPoolT1,
                                                        core::kSeedPoolT2};
                core::ItemId seed =
                    kPools[tier][nextRand() % static_cast<uint32_t>(core::kSeedPoolSizes[tier])];
                state_->inventory.add(seed, 1);
                snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[seed].name);
            } else if (biome == static_cast<int>(core::Biome::Snow) &&
                       rollPct(core::kCandyCaneSnowBushPct)) {
                // Leftover art: snowy bushes hide Candy Canes (Snowlands
                // only, so nowhere else's RNG stream changes).
                state_->inventory.add(core::kItemCandyCane, 1);
                snprintf(extra, sizeof(extra), " +1 Candy Cane");
            }
            platform::playSfx(platform::Sfx::Harvest);
            break;
        case core::Decoration::WildPumpkin:
        case core::Decoration::WildSunflower:
            // Wild patches sometimes hand over a seed too, so a found
            // patch can seed a real field back home.
            if (rollPct(core::kWildPatchSeedChancePct)) {
                core::ItemId seed = kind == core::Decoration::WildPumpkin
                                        ? core::kItemPumpkinSeed
                                        : core::kItemSunflowerSeed;
                state_->inventory.add(seed, 1);
                snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[seed].name);
            }
            platform::playSfx(platform::Sfx::Harvest);
            break;
        default:
            platform::playSfx(platform::Sfx::Harvest);
            break;
    }
    if (take.vanishes) {
        // Rocks don't grow back - mined is gone. Fresh ones turn up on
        // their own now and then (see the spawn sweep in update).
        tile.decoration = core::Decoration::None;
        tile.depleted = false;
    }
    setStatus("+%d %s%s", yield, core::kItemTable[take.item].name, extra);
    awardXp(bal.skill, isTree ? core::treeXp(tile.decoTier, biome) : bal.xp[tier]);
}

bool WorldScene::tryTame(WildAnimal& wild, int64_t now) {
    // The rulebook (who tames, for what, into which home) is core data
    // in core/critters; this end runs the courtship and the fanfare.
    if (const char* line = core::untameableLine(wild.kind)) {
        setStatus("%s", line);
        return false;
    }

    const core::ItemStack& sel = selectedStack();
    const core::TameRules& rules = core::tameRulesFor(wild.kind);
    // Every color has its own palate: exactly two foods this individual
    // will tame for. A refusal pops the speech bubble with ONE of them,
    // rolled fresh per ask - the animal never shows its whole hand, so
    // asking twice may reveal the other (or repeat itself, coyly).
    const core::AnimalTaste& taste = rules.tastes[wild.variant];
    if (sel.item != taste.a && sel.item != taste.b) {
        wild.reqFood = (nextRand() % 2) ? taste.b : taste.a;
        setStatus("It fancies %s!", core::kItemTable[wild.reqFood].name);
        wild.reqT = kReqBubbleFrames;
        return false;
    }

    int herdingLv = state_->skillLevel(core::Skill::Herding);
    if (static_cast<int>(state_->animals.size()) >= core::tameCapacity(herdingLv)) {
        setStatus("Herd full - level up Herding!");
        return false;
    }
    if (herdingLv < rules.minHerding) {
        setStatus("Need Herding Lv %d for %s", rules.minHerding, rules.speciesName);
        platform::playSfx(platform::Sfx::Deny);
        return false;
    }

    // Find the nearest home building (within ~16 tiles) with room.
    core::Placed wanted = rules.home;
    int capacity = rules.capacity;
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    int32_t bestX = 0, bestY = 0;
    int32_t bestDist = INT32_MAX;
    for (int32_t sy = py - 16; sy <= py + 16; sy++) {
        for (int32_t sx = px - 16; sx <= px + 16; sx++) {
            if (state_->world.tileAt(sx, sy).placed != wanted) continue;
            int residents = 0;
            for (const core::TamedAnimal& a : state_->animals) {
                if (a.homeX == sx && a.homeY == sy) residents++;
            }
            if (residents >= capacity) continue;
            int32_t d = (sx - px) * (sx - px) + (sy - py) * (sy - py);
            if (d < bestDist) {
                bestDist = d;
                bestX = sx;
                bestY = sy;
            }
        }
    }
    if (bestDist == INT32_MAX) {
        setStatus("Need a %s nearby", rules.homeName);
        return false;
    }

    // Consume the offered food (either of its two tastes works).
    if (!state_->inventory.remove(sel.item, rules.need)) {
        setStatus("Need %d %s", rules.need, core::kItemTable[sel.item].name);
        return false;
    }

    core::TamedAnimal tamed;
    tamed.species = rules.species;
    tamed.variant = wild.variant;
    tamed.homeX = bestX;
    tamed.homeY = bestY;
    tamed.tamedAt = now; // it's a baby now; grows up on kBabyGrowSec
    tamed.lastCollectedAt = now;
    state_->animals.push_back(tamed);
    awardXp(core::Skill::Herding, core::kXpTame);
    setStatus("Tamed! The baby moved in.");
    platform::playSfx(platform::Sfx::Tame);
    emote_.sprite = atlas_emote_heart_idx;
    emote_.extra = -1;
    emote_.t = 110;
    return true;
}

// Per-animal produce: barns can mix cows, pigs, and alpacas, so the
// product and clock come from each resident, not the building. Shared
// by your own collecting and the rancher clone's.
static core::ItemId animalProduct(core::AnimalSpecies s) {
    switch (s) {
        case core::AnimalSpecies::Chicken: return core::kItemEgg;
        case core::AnimalSpecies::Cow: return core::kItemMilk;
        case core::AnimalSpecies::Pig: return core::kItemMushroom;
        case core::AnimalSpecies::Alpaca: return core::kItemHay;
        default: return core::kItemNone; // cats: company only
    }
}

static int32_t animalInterval(core::AnimalSpecies s) {
    switch (s) {
        case core::AnimalSpecies::Chicken: return core::kEggIntervalSec;
        case core::AnimalSpecies::Cow: return core::kMilkIntervalSec;
        case core::AnimalSpecies::Pig: return core::kTruffleIntervalSec;
        default: return core::kAlpacaHayIntervalSec;
    }
}

// A grown resident of the building at (tx, ty) with produce due.
static bool animalProduceDue(const core::TamedAnimal& a, int64_t now) {
    return animalProduct(a.species) != core::kItemNone &&
           core::elapsedAtLeast(a.tamedAt, now, core::kBabyGrowSec) &&
           core::elapsedAtLeast(a.lastCollectedAt, now, animalInterval(a.species));
}

void WorldScene::collectProduce(int32_t tx, int32_t ty, core::Placed building, int64_t now) {
    (void)building;
    auto productOf = animalProduct;
    auto intervalOf = animalInterval;

    int collected = 0;
    bool anyBaby = false;
    core::ItemId lastProduct = core::kItemNone;
    bool mixed = false;
    for (core::TamedAnimal& a : state_->animals) {
        if (a.homeX != tx || a.homeY != ty) continue;
        core::ItemId product = productOf(a.species);
        if (product == core::kItemNone) continue; // cats: purring is free
        if (!core::elapsedAtLeast(a.tamedAt, now, core::kBabyGrowSec)) {
            anyBaby = true; // still growing up - no produce yet
            continue;
        }
        if (core::elapsedAtLeast(a.lastCollectedAt, now, intervalOf(a.species))) {
            if (state_->inventory.add(product, 1) == 0) break; // full
            a.lastCollectedAt = now;
            if (collected > 0 && product != lastProduct) mixed = true;
            lastProduct = product;
            collected++;
        }
    }
    if (collected > 0) {
        awardXp(core::Skill::Herding, core::kXpCollect * collected);
        if (mixed) {
            setStatus("+%d collected!", collected);
        } else {
            setStatus("+%d %s", collected, core::kItemTable[lastProduct].name);
        }
        platform::playSfx(platform::Sfx::Harvest);
        // Happy herd! (premium mood icons, shown over the player's head)
        emote_.sprite = atlas_ui_happy_idx;
        emote_.extra = -1;
        emote_.t = 70;
    } else if (anyBaby) {
        setStatus("Still growing up...");
    } else {
        setStatus("Nothing to collect yet");
        emote_.sprite = atlas_ui_sad_idx;
        emote_.extra = -1;
        emote_.t = 70;
    }
}

void WorldScene::collectHoney(int32_t tx, int32_t ty, int64_t now) {
    core::HiveData* hive = state_->hiveAt(tx, ty);
    if (!hive) return;
    if (core::elapsedAtLeast(hive->lastCollectedAt, now, core::kHoneyIntervalSec)) {
        if (state_->inventory.add(core::kItemHoney, 1) == 0) {
            setStatus("Inventory full!");
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        hive->lastCollectedAt = now;
        awardXp(core::Skill::Foraging, core::kXpHoney);
        setStatus("+1 Honey");
        platform::playSfx(platform::Sfx::Harvest);
    } else {
        setStatus("The bees are still working...");
    }
}

// --- Building interiors ------------------------------------------------------

bool WorldScene::inInterior() const {
    return state_ && state_->playerPos.y > static_cast<float>(kInteriorViewY);
}

void WorldScene::updateAmbience() {
    static_assert(static_cast<int>(core::Region::Meadow) == static_cast<int>(core::Biome::Meadow) &&
                      static_cast<int>(core::Region::Birch) == static_cast<int>(core::Biome::Birch) &&
                      static_cast<int>(core::Region::Cherry) == static_cast<int>(core::Biome::Cherry) &&
                      static_cast<int>(core::Region::Pine) == static_cast<int>(core::Biome::Pine) &&
                      static_cast<int>(core::Region::Snow) == static_cast<int>(core::Biome::Snow) &&
                      static_cast<int>(core::Region::Fall) == static_cast<int>(core::Biome::Fall),
                  "Region must match Biome");
    core::AmbienceState amb;
    amb.inMine = mineFloor_ > 0;
    if (!amb.inMine) { // underground, nothing up top can be heard
        const int64_t now = core::nowSeconds();
        const int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
        const int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
        amb.indoors = inInterior();
        amb.darkness = core::darkness(now);
        amb.raining = core::weatherAt(state_->worldSeed, now) == core::Weather::Rain;
        // Rooms are stamped far south of the map: what's heard through the
        // walls is wherever the building itself stands.
        int32_t bx = px, by = py;
        if (amb.indoors) {
            if (const core::InteriorData* room = roomContaining(px, py)) {
                bx = room->bx;
                by = room->by;
            }
        }
        amb.region = static_cast<core::Region>(core::biomeAt(state_->worldSeed, bx, by));

        const int r = static_cast<int>(core::kFireHearTiles);
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (state_->world.tileAt(px + dx, py + dy).placed != core::Placed::Campfire) continue;
                float d = std::hypot(static_cast<float>(px + dx) + 0.5f - state_->playerPos.x,
                                     static_cast<float>(py + dy) + 0.5f - state_->playerPos.y);
                if (d < core::kFireHearTiles && (amb.fireDistance < 0.0f || d < amb.fireDistance))
                    amb.fireDistance = d;
            }
        }
    }
    platform::setAmbience(amb);
}

void WorldScene::enterBuilding(int32_t bx, int32_t by, core::Placed kind) {
    uint8_t wl, wr, h;
    core::interiorSizeFor(kind, &wl, &wr, &h);
    if (h == 0) return;
    core::InteriorData* room = state_->interiorAt(bx, by);
    if (!room) {
        core::InteriorData in;
        in.bx = bx;
        in.by = by;
        in.kind = static_cast<uint8_t>(kind);
        in.wl = wl;
        in.wr = wr;
        in.h = h;
        state_->interiors.push_back(in);
        room = &state_->interiors.back();
        core::stampInterior(state_->world, *room);
    } else if (room->kind != static_cast<uint8_t>(kind)) {
        // The tile was rebuilt as a different building: fresh room.
        room->kind = static_cast<uint8_t>(kind);
        room->wl = wl;
        room->wr = wr;
        room->h = h;
        core::stampInterior(state_->world, *room);
    }
    int32_t ax, ay;
    core::interiorAnchor(bx, by, &ax, &ay);
    state_->playerPos = {static_cast<float>(ax) + 0.5f,
                         static_cast<float>(ay + room->h - 2) + 0.5f};
    state_->facing = core::Facing::Up;
    riding_ = false;
    fishing_.state = 0;
    swimming_ = false;
    platform::playSfx(platform::Sfx::Chime);
    // Coops and barns hand over their produce as you step inside.
    if (kind == core::Placed::Coop || kind == core::Placed::Barn) {
        collectProduce(bx, by, kind, core::nowSeconds());
    } else {
        setStatus("Home sweet home.");
    }
}

// --- Village-house doors (step 7e) ------------------------------------------
// Find the house whose door the player stands in front of and swing it
// toward open; the last door, once the player walks off, swings shut and
// is then forgotten. Rules (distance, frames) live in core/house_art.
void WorldScene::updateHouseDoor(float dt) {
    float px = state_->playerPos.x, py = state_->playerPos.y;
    bool want = false;
    if (houseDoor_.valid) {
        core::Placed p = state_->world.tileAt(houseDoor_.tx, houseDoor_.ty).placed;
        want = core::houseDoorWantsOpen(p, px - static_cast<float>(houseDoor_.tx),
                                        py - static_cast<float>(houseDoor_.ty));
        if (!core::isVillageHouse(p)) houseDoor_.valid = false; // demolished
    }
    if (!want && mineFloor_ == 0 &&
        (!houseDoor_.valid || houseDoor_.anim.phase == core::DoorPhase::Closed)) {
        // Look for a new door: anchors sit 1..3 rows north of the player.
        int32_t pcx = static_cast<int32_t>(std::floor(px));
        int32_t pcy = static_cast<int32_t>(std::floor(py));
        for (int32_t ty = pcy - 3; ty <= pcy && !want; ty++) {
            for (int32_t tx = pcx - 2; tx <= pcx + 2; tx++) {
                core::Placed p = state_->world.tileAt(tx, ty).placed;
                if (core::houseDoorWantsOpen(p, px - static_cast<float>(tx),
                                             py - static_cast<float>(ty))) {
                    houseDoor_.valid = true;
                    houseDoor_.tx = tx;
                    houseDoor_.ty = ty;
                    houseDoor_.anim = core::DoorAnim{};
                    want = true;
                    break;
                }
            }
        }
    }
    if (!houseDoor_.valid) return;
    core::tickDoor(houseDoor_.anim, dt, want);
    if (!want && houseDoor_.anim.phase == core::DoorPhase::Closed) houseDoor_.valid = false;
}

WorldScene::TreePoof WorldScene::makeTreePoof(int32_t tx, int32_t ty, uint8_t decoTier) const {
    if (decoTier >= 2) return {tx, ty, 0.0f, 4, false}; // fruit trees, the giant
    uint8_t species = 0;
    switch (core::biomeAt(state_->worldSeed, tx, ty)) {
        case core::Biome::Birch: species = 1; break;
        case core::Biome::Cherry: species = 2; break;
        case core::Biome::Pine:
        case core::Biome::Snow: species = 3; break;
        default: species = 0; break;
    }
    return {tx, ty, 0.0f, species, decoTier == 1};
}

bool WorldScene::trunkFallPlaying(int32_t tx, int32_t ty) const {
    for (const TreePoof& p : poofs_)
        if (p.trunk && p.tx == tx && p.ty == ty) return true;
    return false;
}

int WorldScene::wildStageAt(const core::Tile& tile, int32_t tx, int32_t ty, int64_t now) const {
    if (!core::nodeReady(tile, now)) {
        // Regrowing after a pick: sprout, then half-grown, on the
        // respawn window.
        int64_t el = core::elapsedSeconds(tile.timestamp, now);
        return el * 2 >= core::kWildPatchBalance.respawnSec[0] ? 2 : 1;
    }
    // Staggered wild cycle: at any moment most plants are ripe, with a
    // scattering of younger ones working their way up.
    uint32_t ph = (static_cast<uint32_t>(now / core::kWildGrowSec) + visHash(tx, ty)) % 8;
    return ph == 0 ? 1 : ph == 1 ? 2 : 3;
}

core::InteriorData* WorldScene::roomContaining(int32_t tx, int32_t ty) const {
    return core::roomContaining(state_->interiors, tx, ty);
}

bool WorldScene::canPlaceTerrain(core::ItemId item, int32_t tx, int32_t ty) const {
    const core::Tile& tile = state_->world.tileAt(tx, ty);
    bool legal = (item == core::kItemBridge || item == core::kItemBoat)
                     ? core::canPlaceBridge(tile)
                     : core::canPlace(tile);
    if (!legal) return false;

    // No buildings-within-buildings - their rooms would nest without end.
    if (ty > kInteriorViewY &&
        (item == core::kItemCamp || item == core::kItemCoop || item == core::kItemBarn ||
         item == core::kItemCottage || item == core::kItemHut || item == core::kItemManor)) {
        return false;
    }

    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    bool walkable = item == core::kItemBridge || item == core::kItemPath ||
                    item == core::kItemPathDirt || item == core::kItemPathPlank ||
                    item == core::kItemRail || item == core::kItemRug ||
                    item == core::kItemRugLong || item == core::kItemFloor ||
                    item == core::kItemGate ||
                    item == core::kItemGateRight || item == core::kItemDoor;
    if (!walkable && tx == px && ty == py) {
        return false; // don't entomb yourself
    }
    if (item == core::rpg::kRpgSapTap) {
        // A tap goes into a living tree, so it needs one right beside it.
        static const int kN[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        bool tree = false;
        for (const auto& d : kN) {
            const core::Tile& n = state_->world.tileAt(tx + d[0], ty + d[1]);
            if (n.decoration == core::Decoration::Tree && !n.depleted) tree = true;
        }
        if (!tree) return false;
    }
    return true;
}

bool WorldScene::canPlaceGhost(core::ItemId item, int32_t tx, int32_t ty) const {
    return canPlaceTerrain(item, tx, ty) && state_->inventory.countOf(item) > 0;
}

bool WorldScene::canAffordCost(const core::BuildCost& cost) const {
    return state_->inventory.countOf(core::kItemWood) >= cost.wood &&
           state_->inventory.countOf(core::kItemStone) >= cost.stone &&
           (cost.extraCount <= 0 ||
            state_->inventory.countOf(cost.extra) >= cost.extraCount);
}

bool WorldScene::applyPlacement(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item) {
    // Placed tiles never carry a resource node, so decoTier is free to
    // store the furniture variant (facing/color/wood) - start at 0; A on
    // the placed piece cycles it.
    tile.decoTier = 0;
    switch (item) {
        case core::kItemFence: tile.placed = core::Placed::Fence; break;
        case core::kItemBridge: tile.placed = core::Placed::Bridge; break;
        case core::kItemPath: tile.terrain = core::Terrain::Path; break;
        case core::kItemPathDirt: tile.terrain = core::Terrain::PathDirt; break;
        case core::kItemPathPlank: tile.terrain = core::Terrain::PathPlank; break;
        case core::kItemRail: tile.terrain = core::Terrain::Rail; break;
        case core::kItemCamp:
            tile.placed = core::Placed::Camp;
            state_->home.set = true;
            state_->home.x = tx;
            state_->home.y = ty;
            setStatus("Home set!");
            break;
        case core::kItemCoop: tile.placed = core::Placed::Coop; break;
        case core::kItemBarn: tile.placed = core::Placed::Barn; break;
        case core::kItemChest: {
            tile.placed = core::Placed::Chest;
            core::ChestData chest;
            chest.x = tx;
            chest.y = ty;
            state_->chests.push_back(chest);
            break;
        }
        case core::kItemLamp: tile.placed = core::Placed::Lamp; break;
        case core::kItemJackOLantern: tile.placed = core::Placed::JackOLantern; break;
        case core::kItemCandle: tile.placed = core::Placed::Candle; break;
        case core::kItemGravestone: tile.placed = core::Placed::Gravestone; break;
        case core::kItemChair: tile.placed = core::Placed::Chair; break;
        case core::kItemRug: tile.placed = core::Placed::Rug; break;
        case core::kItemRugLong: tile.placed = core::Placed::RugLong; break;
        case core::kItemBed: tile.placed = core::Placed::Bed; break;
        case core::kItemWoodTable: tile.placed = core::Placed::Table; break;
        case core::kItemDresser: tile.placed = core::Placed::Dresser; break;
        case core::kItemStool: tile.placed = core::Placed::Stool; break;
        case core::kItemBench: tile.placed = core::Placed::Bench; break;
        case core::kItemWorkbench: tile.placed = core::Placed::Workbench; break;
        case core::kItemGate: tile.placed = core::Placed::Gate; break;
        case core::kItemGateRight: tile.placed = core::Placed::GateRight; break;
        case core::kItemWell: tile.placed = core::Placed::Well; break;
        case core::kItemWall: tile.placed = core::Placed::Wall; break;
        case core::kItemDoor: tile.placed = core::Placed::Door; break;
        case core::kItemRoof: tile.placed = core::Placed::Roof; break;
        case core::kItemFloor: tile.terrain = core::Terrain::Floor; break;
        case core::kItemXmasTree: tile.placed = core::Placed::XmasTree; break;
        case core::kItemBeehive: {
            tile.placed = core::Placed::Beehive;
            core::HiveData hive;
            hive.x = tx;
            hive.y = ty;
            hive.lastCollectedAt = core::nowSeconds();
            state_->hives.push_back(hive);
            break;
        }
        case core::kItemCampfire: tile.placed = core::Placed::Campfire; break;
        case core::rpg::kRpgForge: tile.placed = core::Placed::Forge; break;
        case core::rpg::kRpgCauldron: tile.placed = core::Placed::Cauldron; break;
        case core::rpg::kRpgGreenhouse: tile.placed = core::Placed::Greenhouse; break;
        case core::rpg::kRpgSpiritLantern: tile.placed = core::Placed::SpiritLantern; break;
        case core::rpg::kRpgHotSpring: tile.placed = core::Placed::HotSpring; break;
        case core::rpg::kRpgSapTap: {
            tile.placed = core::Placed::SapTap;
            core::SapTapData tap;
            tap.x = tx;
            tap.y = ty;
            tap.lastCollectedAt = core::nowSeconds();
            state_->sapTaps.push_back(tap);
            break;
        }
        case core::kItemSign: tile.placed = core::Placed::Sign; break;
        case core::kItemMailbox: tile.placed = core::Placed::Mailbox; break;
        case core::kItemMineShaft: tile.placed = core::Placed::MineShaft; break;
        case core::kItemCottage: tile.placed = core::Placed::Cottage; break;
        case core::kItemHut: tile.placed = core::Placed::Hut; break;
        case core::kItemManor: tile.placed = core::Placed::Manor; break;
        case core::kItemSnowman: tile.placed = core::Placed::Snowman; break;
        case core::kItemClone:
            // Not a tile at all: the mirror shatters and the clone steps
            // out as a living entity on this spot.
        {
            core::CloneData born;
            born.pos = {static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f};
            born.home = born.pos;
            born.lastTick = core::nowSeconds();
            state_->clones.push_back(born);
            if (state_->clones.size() == 1) {
                setStatus("The mirror shatters - your clone steps out!");
            } else {
                setStatus("The mirror shatters - clone #%d steps out!",
                          static_cast<int>(state_->clones.size()));
            }
        }
            platform::playSfx(platform::Sfx::LevelUp);
            return true;
        case core::kItemTrough: tile.placed = core::Placed::Trough; break;
        case core::kItemHayBale: tile.placed = core::Placed::HayBale; break;
        case core::kItemWaterTray:
            tile.placed = core::Placed::WaterTray;
            tile.decoTier = 2; // starts empty; a full watering can fills it
            break;
        case core::kItemBoat: tile.placed = core::Placed::Boat; break;
        case core::kItemPicnic: tile.placed = core::Placed::Picnic; break;
        case core::kItemPresent: tile.placed = core::Placed::Present; break;
        // Chest upgrade tiers: same chest storage, fancier skin (the
        // decoTier values past the 4 biome woods select silver/gold art).
        case core::kItemChestSilver:
        case core::kItemChestGold: {
            tile.placed = core::Placed::Chest;
            tile.decoTier = item == core::kItemChestSilver ? 4 : 5;
            core::ChestData chest;
            chest.x = tx;
            chest.y = ty;
            state_->chests.push_back(chest);
            break;
        }
        default: return false;
    }
    state_->world.markDirty(tx, ty);
    platform::playSfx(platform::Sfx::Place);
    return true;
}

bool WorldScene::placeSelected(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item) {
    if (!canPlaceGhost(item, tx, ty)) return false;
    if (!applyPlacement(tile, tx, ty, item)) return false;
    state_->inventory.remove(item, 1);
    return true;
}

bool WorldScene::buildFromMaterials(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item,
                                     const core::BuildCost& cost) {
    // The Clone Mirror also demands its specialty crystals (and a town
    // has room for kMaxClones clones).
    static const core::ItemId kGems[4] = {core::kItemRuby, core::kItemDiamond,
                                          core::kItemEmerald, core::kItemAmethyst};
    if (item == core::kItemClone) {
        if (static_cast<int>(state_->clones.size()) >= core::kMaxClones) {
            setStatus("No more clones - you have %d!", core::kMaxClones);
            platform::playSfx(platform::Sfx::Deny);
            return false;
        }
        for (core::ItemId gem : kGems) {
            if (state_->inventory.countOf(gem) < core::kCloneGemCount) {
                setStatus("Needs %d of EACH gem (ruby/diamond/emerald/amethyst)",
                          core::kCloneGemCount);
                platform::playSfx(platform::Sfx::Deny);
                return false;
            }
        }
    }
    if (!canPlaceTerrain(item, tx, ty) || !canAffordCost(cost)) return false;
    if (!applyPlacement(tile, tx, ty, item)) return false;
    if (cost.wood > 0) state_->inventory.remove(core::kItemWood, cost.wood);
    if (cost.stone > 0) state_->inventory.remove(core::kItemStone, cost.stone);
    if (cost.extraCount > 0) state_->inventory.remove(cost.extra, cost.extraCount);
    if (item == core::kItemJackOLantern) setStatus("You carve a jack-o'-lantern!");
    if (item == core::kItemClone) {
        for (core::ItemId gem : kGems) state_->inventory.remove(gem, core::kCloneGemCount);
    }
    // Construction teaches construction - bigger builds teach more.
    awardXp(core::Skill::Building,
            core::kXpBuildPerMaterial * (cost.wood + cost.stone + cost.extraCount));
    return true;
}

core::ActionCtxA WorldScene::buildActionCtxA(int32_t tx, int32_t ty, int64_t now,
                                             ActionAux* aux) const {
    core::ActionCtxA c;
    c.tile = state_->world.tileAt(tx, ty);
    c.now = now;
    c.selected = selectedStack().item;
    c.groundItem = state_->groundItemAt(tx, ty) != nullptr;
    c.cloneNear = cloneAt(tx, ty) >= 0;
    // First wild animal near the faced tile; ambient fish never count
    // (they'd swallow the cast when facing water).
    for (size_t i = 0; i < wild_.size(); i++) {
        if (wild_[i].kind == 3) continue;
        float dx = wild_[i].x - (static_cast<float>(tx) + 0.5f);
        float dy = wild_[i].y - (static_cast<float>(ty) + 0.5f);
        if (dx * dx + dy * dy < 1.1f) {
            c.wildNearKind = wild_[i].kind;
            if (aux) aux->wildIdx = static_cast<int>(i);
            break;
        }
    }
    c.interior = inInterior();
    if (c.interior && c.tile.placed == core::Placed::Wall) {
        if (core::InteriorData* room = roomContaining(tx, ty)) {
            core::Placed rk = static_cast<core::Placed>(room->kind);
            if (rk == core::Placed::Cottage || rk == core::Placed::Hut ||
                rk == core::Placed::Manor) {
                int32_t ax, ay;
                core::interiorAnchor(room->bx, room->by, &ax, &ay);
                c.roomEndWall = tx == ax - room->wl || tx == ax + room->wr;
            }
        }
    }
    c.bloomVisible = bloomSpriteAt(c.tile, tx, ty, now) >= 0;
    if (c.tile.decoration == core::Decoration::WildPumpkin ||
        c.tile.decoration == core::Decoration::WildSunflower) {
        c.wildPatchStage = wildStageAt(c.tile, tx, ty, now);
    }
    c.fruitPickReady = core::elapsedAtLeast(c.tile.timestamp, now, core::kFruitPickCooldownSec);
    c.benchPlaceable = canPlaceTerrain(core::kItemWorkbench, tx, ty);
    c.placeableCanPlace = c.selected != core::kItemNone &&
                          core::kItemTable[c.selected].category == core::ItemCategory::Placeable &&
                          canPlaceGhost(c.selected, tx, ty);
    for (int i = 0; i < core::kCropSpeciesCount; i++) {
        if (c.selected == core::kCropSpeciesTable[i].seedItem) {
            c.seedSpecies = i;
            break;
        }
    }
    int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
    int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
    c.standingOnRail = state_->world.tileAt(px, py).terrain == core::Terrain::Rail;
    c.canEat = canEatSelected();
    // The survival RPG: what's alive around the faced tile.
    if (!c.interior) {
        c.foeNear = nightActorNear(tx, ty, false) >= 0 ||
                    (boss_.active && std::fabs(boss_.x - (static_cast<float>(tx) + 0.5f)) <= 1.6f &&
                     std::fabs(boss_.y - (static_cast<float>(ty) + 0.5f)) <= 1.6f);
        c.ghostNear = nightActorNear(tx, ty, true) >= 0;
        c.spiritNear = spiritNear(tx, ty) >= 0;
    }
    if (c.tile.placed == core::Placed::Shrine) {
        int school = c.tile.decoTier & 3;
        c.shrineRestored = core::rpg::schoolUnlocked(state_->magic, static_cast<core::rpg::School>(school));
        c.bossReady = !boss_.active && core::rpg::canSummonBoss(state_->magic, school, now);
    }
    return c;
}

core::ActionCtxB WorldScene::buildActionCtxB(int32_t tx, int32_t ty) const {
    core::ActionCtxB c;
    c.tile = state_->world.tileAt(tx, ty);
    c.interior = inInterior();
    if (c.interior &&
        (c.tile.placed == core::Placed::Wall || c.tile.placed == core::Placed::Door)) {
        if (core::InteriorData* room = roomContaining(tx, ty)) {
            int32_t ax, ay;
            core::interiorAnchor(room->bx, room->by, &ax, &ay);
            c.roomRingWall = tx == ax - room->wl || tx == ax + room->wr || ty == ay ||
                             ty == ay + room->h - 1;
        }
    }
    if (c.tile.placed == core::Placed::Chest) {
        c.chestEmpty = true;
        if (core::ChestData* chest = state_->chestAt(tx, ty)) {
            for (int i = 0; i < core::Inventory::slotCount(); i++) {
                if (chest->items.slot(i).item != core::kItemNone) {
                    c.chestEmpty = false;
                    break;
                }
            }
        }
    }
    if (c.tile.placed == core::Placed::Coop || c.tile.placed == core::Placed::Barn) {
        for (const core::TamedAnimal& a : state_->animals) {
            if (a.homeX == tx && a.homeY == ty) {
                c.hasResidents = true;
                break;
            }
        }
    }
    return c;
}

void WorldScene::doContextualAction() {
    core::Vec2f offset = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + offset.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + offset.y));

    core::Tile& tile = state_->world.tileAt(tx, ty);
    int64_t now = core::nowSeconds();
    const core::ItemStack& selected = selectedStack();

    // WHICH action A takes is decided in core/actions - the same resolver
    // the prompt bar reads, so the label shown and the thing that happens
    // here cannot drift apart. This switch only executes: mutations,
    // messages, sounds, emotes.
    ActionAux aux;
    const core::ActionCtxA ctx = buildActionCtxA(tx, ty, now, &aux);
    const core::ActionA a = core::resolveActionA(ctx);
    switch (a) {
        case core::ActionA::None:
            return;

        // 0. A dropped item stack sitting on the faced tile: pick it up
        // first, regardless of anything else there.
        case core::ActionA::PickUpGround: {
            core::GroundItem* ground = state_->groundItemAt(tx, ty);
            if (!ground) return;
            int added = state_->inventory.add(ground->item, ground->count);
            if (added > 0) {
                setStatus("Picked up %d %s", added, core::kItemTable[ground->item].name);
                platform::playSfx(platform::Sfx::Ui);
                ground->count -= static_cast<uint16_t>(added);
                if (ground->count == 0) {
                    for (size_t i = 0; i < state_->groundItems.size(); i++) {
                        if (&state_->groundItems[i] == ground) {
                            state_->groundItems.erase(state_->groundItems.begin() +
                                                      static_cast<long>(i));
                            break;
                        }
                    }
                }
            } else {
                setStatus("Inventory full!");
                platform::playSfx(platform::Sfx::Deny);
            }
            return;
        }

        // 1. Placed-building interactions.
        case core::ActionA::Descend:
            enterMine();
            return;
        case core::ActionA::OpenChest:
            chestOpen_ = true;
            chestX_ = tx;
            chestY_ = ty;
            platform::playSfx(platform::Sfx::Ui);
            return;
        // Buildings with interiors: A steps inside (coops/barns
        // auto-collect their produce as you walk in).
        case core::ActionA::EnterBuilding:
            enterBuilding(tx, ty, tile.placed);
            return;
        case core::ActionA::CollectHoney:
            collectHoney(tx, ty, now);
            return;
        case core::ActionA::OpenCraft:
            openStation(core::rpg::Station::Workbench);
            return;
        case core::ActionA::OpenStation:
            openStation(tile.placed == core::Placed::Forge      ? core::rpg::Station::Forge
                        : tile.placed == core::Placed::Cauldron ? core::rpg::Station::Cauldron
                                                                : core::rpg::Station::Campfire);
            return;
        case core::ActionA::CollectSap:
            collectSap(tx, ty, now);
            return;
        case core::ActionA::CalmSpirit:
        case core::ActionA::TalkSpirit:
        case core::ActionA::OfferShrine:
        case core::ActionA::SummonBoss:
            spiritAction(a, tx, ty, now);
            return;

        // Sleeping: A on a Bed at night (20:00-6:00) fast-forwards the
        // world to 6am - day/night, weather, crops, respawns, and animal
        // timers all just see a later "now" (the offset persists in the
        // save, and full hearts too).
        case core::ActionA::Sleep: {
            float h = core::dayHour(now);
            float hoursLeft = h >= 20.0f ? 30.0f - h : 6.0f - h;
            state_->clockOffset +=
                static_cast<int64_t>(hoursLeft / 24.0f * static_cast<float>(core::kDayLengthSec)) + 1;
            core::setClockOffset(state_->clockOffset);
            core::rpg::applySleep(state_->survival);
            state_->hp = static_cast<uint8_t>(maxHp());
            platform::saveToDisk(*state_);
            autosaveTimer_ = 0.0f;
            setStatus("Good morning!");
            platform::playSfx(platform::Sfx::LevelUp);
            return;
        }

        // Home renovation: A on an END wall inside a Cottage/Hut/Manor
        // pushes that whole wall out one column - a serious construction
        // project (kCostExpand of raw materials per column).
        case core::ActionA::ExpandWing: {
            core::InteriorData* room = roomContaining(tx, ty);
            if (!room) return;
            int32_t ax, ay;
            core::interiorAnchor(room->bx, room->by, &ax, &ay);
            bool westEnd = tx == ax - room->wl;
            if ((westEnd ? room->wl : room->wr) >= 14) {
                setStatus("This wing can't stretch any further.");
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            if (!canAffordCost(core::kCostExpand)) {
                setStatus("Expanding takes %d Wood, %d Stone", core::kCostExpand.wood,
                          core::kCostExpand.stone);
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            state_->inventory.remove(core::kItemWood, core::kCostExpand.wood);
            state_->inventory.remove(core::kItemStone, core::kCostExpand.stone);
            if (westEnd) room->wl++;
            else room->wr++;
            core::stampInterior(state_->world, *room);
            awardXp(core::Skill::Building,
                    core::kXpBuildPerMaterial * (core::kCostExpand.wood + core::kCostExpand.stone));
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Place);
            setStatus("The %s wing grows!", westEnd ? "west" : "east");
            return;
        }

        // Checking the mail: once a day the box has a little something in
        // it (a placed tile's timestamp field is otherwise unused).
        case core::ActionA::CheckMail:
            if (core::elapsedAtLeast(tile.timestamp, now, core::kDayLengthSec)) {
                tile.timestamp = now;
                core::ItemId gift = (nextRand() % 2)
                                        ? core::ItemId{core::kItemBerries}
                                        : core::kSeedPoolT0[nextRand() % 4];
                state_->inventory.add(gift, 1);
                state_->world.markDirty(tx, ty);
                setStatus("You've got mail! +1 %s", core::kItemTable[gift].name);
            } else {
                setStatus("No mail today.");
            }
            platform::playSfx(platform::Sfx::Mail);
            return;

        // Filling costs a Hay; emptying hands it back.
        case core::ActionA::ToggleTrough:
            if (tile.decoTier == 0) {
                if (!state_->inventory.remove(core::kItemHay, 1)) {
                    setStatus("Need 1 Hay");
                    platform::playSfx(platform::Sfx::Deny);
                    return;
                }
                tile.decoTier = 1;
                setStatus("Trough filled");
            } else {
                state_->inventory.add(core::kItemHay, 1);
                tile.decoTier = 0;
                setStatus("Hay taken back");
            }
            state_->world.markDirty(tx, ty);
            platform::playSfx(platform::Sfx::Chime);
            return;

        // Furniture restyling: A on a placed piece cycles its variant
        // (stored in the tile's decoTier) - chair facing, table wood,
        // rug/bed/lamp color. Chests are excluded (A opens them).
        case core::ActionA::Restyle: {
            bool wood = tile.placed == core::Placed::Chair || tile.placed == core::Placed::Table ||
                        tile.placed == core::Placed::Dresser || tile.placed == core::Placed::Stool ||
                        tile.placed == core::Placed::Bench;
            int variants = wood ? 4 : 3;
            if (tile.placed == core::Placed::HayBale) variants = 2; // small/long bale
            if (tile.placed == core::Placed::Present) variants = 5; // wrap colors
            if (tile.placed == core::Placed::Gravestone) variants = core::kGraveVariants;
            // Overworld walls toggle tall facade <-> low interior trim
            // (the 9-slice kit) - open-roof houses look great trimmed.
            if (tile.placed == core::Placed::Wall) variants = 2;
            // Village houses (Hammer + A): the Cottage's wood/roof styles.
            if (core::isVillageHouse(tile.placed)) variants = core::houseStyleCount(tile.placed);
            tile.decoTier = static_cast<uint8_t>((tile.decoTier + 1) % variants);
            state_->world.markDirty(tx, ty);
            platform::playSfx(platform::Sfx::Chime);
            setStatus(tile.placed == core::Placed::Chair ? "Rotated" : "Restyled");
            return;
        }

        // 1.9 The clone on/next to the faced tile: cycle its orders.
        case core::ActionA::InstructClone: {
            int ci = cloneAt(tx, ty);
            if (ci < 0) return;
            core::CloneData& cl = state_->clones[static_cast<size_t>(ci)];
            cl.task = static_cast<uint8_t>((cl.task + 1) % core::kCloneTaskCount);
            // It works around wherever you give it orders.
            cl.home = cl.pos;
            cl.lastTick = core::nowSeconds();
            if (static_cast<size_t>(ci) < cloneWork_.size()) {
                CloneWork& cw = cloneWork_[static_cast<size_t>(ci)];
                if (cw.hasTarget) jobBoard_.release(cw.tx, cw.ty, static_cast<uint32_t>(ci));
                cw.hasTarget = false;
                cw.scanT = 0.0f;
            }
            static const char* kTaskNames[core::kCloneTaskCount] = {
                "Resting", "Lumberjack", "Miner", "Forager", "Farmer", "Rancher", "Fisher", "Hauler"};
            if (state_->clones.size() == 1) {
                setStatus("Clone: %s", kTaskNames[cl.task]);
            } else {
                setStatus("Clone #%d: %s", ci + 1, kTaskNames[cl.task]);
            }
            platform::playSfx(platform::Sfx::Chime);
            return;
        }

        // 2. A wild animal on/next to the faced tile: try taming.
        case core::ActionA::FeedWild:
            if (aux.wildIdx >= 0 && aux.wildIdx < static_cast<int>(wild_.size())) {
                if (tryTame(wild_[aux.wildIdx], now)) {
                    wild_.erase(wild_.begin() + aux.wildIdx);
                }
            }
            return;

        // 3. Ripe crop: harvest with anything.
        case core::ActionA::Harvest: {
            const core::CropSpecies& species = core::kCropSpeciesTable[tile.cropSpeciesId];
            core::ItemId harvested = core::harvestCrop(tile, now);
            int amount = 1 + core::yieldBonus(state_->skillLevel(core::Skill::Farming));
            state_->inventory.add(harvested, amount);
            awardXp(core::Skill::Farming, species.harvestXp);
            setStatus("+%d %s", amount, core::kItemTable[harvested].name);
            state_->world.markDirty(tx, ty);
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Harvest);
            return;
        }

        // 3.5 Loose pebble: pocket it, no tool needed.
        case core::ActionA::PocketPebble:
            state_->inventory.add(core::kItemStone, 1);
            tile.decoration = core::Decoration::None;
            state_->world.markDirty(tx, ty);
            awardXp(core::Skill::Mining, 2);
            setStatus("+1 Stone");
            platform::playSfx(platform::Sfx::Dig);
            actionTimer_ = 20;
            return;

        // 3.6 Deadfall: haul the log home, no tool needed. The mossy one
        // (same per-tile hash the draw uses) shares its mushrooms.
        case core::ActionA::HaulLog: {
            state_->inventory.add(core::kItemWood, 1);
            bool shroomy = visHash(tx, ty) % 3 == 2;
            if (shroomy) state_->inventory.add(core::kItemMushroom, 1);
            tile.decoration = core::Decoration::None;
            state_->world.markDirty(tx, ty);
            awardXp(core::Skill::Logging, 2);
            setStatus(shroomy ? "+1 Wood, +1 Mushroom" : "+1 Wood");
            platform::playSfx(platform::Sfx::Chop);
            actionTimer_ = 20;
            return;
        }

        // 4. An Axe on a picked-over bush (waiting on its regrow clock)
        // clears the stump for good - the opposite tool from what "grows"
        // it back, same idea as the Pickaxe on a tree stump below.
        case core::ActionA::ClearBushStump:
            tile.decoration = core::Decoration::None;
            tile.depleted = false;
            state_->world.markDirty(tx, ty);
            setStatus("Bush cleared");
            platform::playSfx(platform::Sfx::Demolish);
            actionTimer_ = 20;
            return;

        // Forage nodes need no tool.
        case core::ActionA::ForageBush:
            gatherAt(tile, tx, ty, core::Decoration::Bush, core::kBushBalance, now);
            return;
        case core::ActionA::ForageMushroom:
            gatherAt(tile, tx, ty, core::Decoration::Mushroom, core::kMushroomBalance, now);
            return;
        case core::ActionA::BakePie:
            if (state_->inventory.countOf(core::kItemWheat) < core::kPieWheat) {
                setStatus("A pie needs %d Wheat too", core::kPieWheat);
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            state_->inventory.remove(core::kItemPumpkin, 1);
            state_->inventory.remove(core::kItemWheat, core::kPieWheat);
            state_->inventory.add(core::kItemPumpkinPie, 1);
            awardXp(core::Skill::Farming, core::kXpBakePie);
            setStatus("Baked a Pumpkin Pie!");
            platform::playSfx(platform::Sfx::Harvest);
            actionTimer_ = 20;
            return;
        // Leftover art: winter treats at the Campfire.
        case core::ActionA::BakeGingerbread:
            if (state_->inventory.countOf(core::kItemWheat) < core::kGingerbreadWheat ||
                state_->inventory.countOf(core::kItemHoney) < core::kGingerbreadHoney) {
                setStatus("Gingerbread needs %d Wheat + %d Honey", core::kGingerbreadWheat,
                          core::kGingerbreadHoney);
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            state_->inventory.remove(core::kItemWheat, core::kGingerbreadWheat);
            state_->inventory.remove(core::kItemHoney, core::kGingerbreadHoney);
            state_->inventory.add(core::kItemGingerbread, 1);
            awardXp(core::Skill::Farming, core::kXpWinterTreat);
            setStatus("Baked Gingerbread!");
            platform::playSfx(platform::Sfx::Harvest);
            actionTimer_ = 20;
            return;
        case core::ActionA::BrewCocoa:
            if (state_->inventory.countOf(core::kItemHoney) < core::kCocoaHoney) {
                setStatus("Cocoa needs %d Honey too", core::kCocoaHoney);
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            state_->inventory.remove(core::kItemMilk, 1);
            state_->inventory.remove(core::kItemHoney, core::kCocoaHoney);
            state_->inventory.add(core::kItemCocoa, 1);
            awardXp(core::Skill::Farming, core::kXpWinterTreat);
            setStatus("Brewed Hot Cocoa!");
            platform::playSfx(platform::Sfx::Harvest);
            actionTimer_ = 20;
            return;
        case core::ActionA::ForageNest:
            gatherAt(tile, tx, ty, core::Decoration::SpiderNest, core::kSpiderNestBalance, now);
            return;
        case core::ActionA::WildPatchGrowing:
            setStatus("Still growing...");
            return;
        case core::ActionA::ForageWildPatch:
            gatherAt(tile, tx, ty, tile.decoration, core::kWildPatchBalance, now);
            return;

        // 4.5 Wild blooms: pick flowers for berries (and sometimes a seed).
        case core::ActionA::PickFlowers: {
            state_->inventory.add(core::kItemBerries, 1);
            char extra[40] = {0};
            if (rollPct(core::kBloomSeedChancePct)) {
                core::ItemId seed =
                    core::kSeedPoolT0[nextRand() % static_cast<uint32_t>(core::kSeedPoolSizes[0])];
                state_->inventory.add(seed, 1);
                snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[seed].name);
            }
            tile.timestamp = now;
            state_->world.markDirty(tx, ty);
            awardXp(core::Skill::Foraging, core::kXpBloom);
            setStatus("Wildflowers! +1 Berries%s", extra);
            platform::playSfx(platform::Sfx::Harvest);
            actionTimer_ = 20;
            return;
        }

        // 5. The Hammer bonks nodes for freebies (never depletes them)
        // instead of building; anywhere else it places the loaded ghost.
        case core::ActionA::HammerShake:
            actionTimer_ = 14;
            platform::playSfx(platform::Sfx::Chop);
            if (rollPct(20)) {
                int tier = clampTier(tile.decoTier);
                if (tier == 2) {
                    static const core::ItemId kFruit[4] = {core::kItemApple, core::kItemOrange,
                                                           core::kItemPear, core::kItemPeach};
                    core::ItemId fruit = kFruit[visHash(tx, ty) % 4];
                    state_->inventory.add(fruit, 1);
                    setStatus("You shake the tree - a %s falls!", core::kItemTable[fruit].name);
                } else {
                    state_->inventory.add(core::kItemSapling, 1);
                    setStatus("You shake the tree - a sapling falls!");
                }
            } else {
                setStatus("You shake the tree. Nothing falls.");
            }
            return;
        case core::ActionA::HammerBonk:
            actionTimer_ = 14;
            platform::playSfx(platform::Sfx::Bonk);
            if (rollPct(15)) {
                state_->inventory.add(core::kItemStone, 1);
                setStatus("Bonk! A chip of stone breaks off.");
            } else {
                setStatus("Solid rock. A Pickaxe would do better.");
            }
            return;
        case core::ActionA::HammerBuild: {
            core::ItemId ghost = kBuildables[buildGhostIdx_].item;
            const core::BuildCost& cost = kBuildables[buildGhostIdx_].cost;
            if (buildFromMaterials(tile, tx, ty, ghost, cost)) {
                actionTimer_ = 20;
            } else if (!canAffordCost(cost)) {
                char costBuf[40];
                formatBuildCost(cost, false, costBuf, sizeof(costBuf));
                setStatus("Need %s", costBuf);
            } else {
                setStatus("Can't place there");
            }
            return;
        }

        // 5.5 Toolless fruit picking off a ready fruit tree. Cooldown
        // re-uses the tile's timestamp (meaningless while the tree isn't
        // depleted) so it can't be spammed every frame.
        case core::ActionA::PickFruit:
            if (core::elapsedAtLeast(tile.timestamp, now, core::kFruitPickCooldownSec)) {
                static const core::ItemId kFruit[4] = {core::kItemApple, core::kItemOrange,
                                                        core::kItemPear, core::kItemPeach};
                core::ItemId fruit = kFruit[visHash(tx, ty) % 4];
                state_->inventory.add(fruit, 1);
                tile.timestamp = now;
                state_->world.markDirty(tx, ty);
                awardXp(core::Skill::Foraging, core::kXpFruitPick);
                setStatus("Picked a ripe %s!", core::kItemTable[fruit].name);
                platform::playSfx(platform::Sfx::Harvest);
                actionTimer_ = 20;
            } else {
                setStatus("Already picked recently - give it time.");
            }
            return;

        // 6. The Hoe works the soil (a real tool action, with the real
        // hoe swing to match). Digging a hole stays toolless on B.
        case core::ActionA::Till: {
            bool wasGrass = tile.terrain == core::Terrain::Grass;
            core::tillTile(tile);
            state_->world.markDirty(tx, ty);
            awardXp(core::Skill::Farming, core::kXpTill);
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Till);
            if (wasGrass && rollPct(core::kTillHayChancePct)) {
                state_->inventory.add(core::kItemHay, 1);
                setStatus("Tilled +1 Hay");
            }
            return;
        }

        // 7. Tool / item on the faced tile.
        case core::ActionA::ChopTree:
            gatherAt(tile, tx, ty, core::Decoration::Tree, core::kTreeBalance, now);
            return;
        case core::ActionA::AxeWrongNode:
            setStatus("An Axe won't scratch that - try a Pickaxe.");
            platform::playSfx(platform::Sfx::Deny);
            return;
        case core::ActionA::MineRock:
            gatherAt(tile, tx, ty, core::Decoration::Rock, core::kRockBalance, now);
            return;
        // A stump waiting on its regrow clock: the Pickaxe grubs it out
        // for good (opposite tool from the Axe that felled it).
        case core::ActionA::GrubStump:
            tile.decoration = core::Decoration::None;
            tile.depleted = false;
            state_->world.markDirty(tx, ty);
            setStatus("Stump cleared");
            platform::playSfx(platform::Sfx::Demolish);
            actionTimer_ = 20;
            return;
        case core::ActionA::PickaxeWrongNode:
            setStatus("A Pickaxe won't cut that - try an Axe.");
            platform::playSfx(platform::Sfx::Deny);
            return;

        // Fill from open water, or from a placed Well (the point of
        // building one at home).
        case core::ActionA::FillCan:
            state_->toolBelt.add(core::kItemWateringCanFull);
            selectItem(core::kItemWateringCanFull);
            setStatus("Watering can filled");
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Plant);
            return;
        // A placed Water Tray fills right up (the animals appreciate it).
        case core::ActionA::FillTray:
            tile.decoTier = 0;
            state_->world.markDirty(tx, ty);
            state_->toolBelt.add(core::kItemWateringCan);
            selectItem(core::kItemWateringCan);
            setStatus("Tray filled!");
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Plant);
            return;
        // Watering a crop makes it grow 1.5x faster (once per planting).
        case core::ActionA::WaterCrop:
            tile.watered = true;
            state_->world.markDirty(tx, ty);
            state_->toolBelt.add(core::kItemWateringCan);
            selectItem(core::kItemWateringCan);
            setStatus("Watered - it'll grow faster!");
            actionTimer_ = 20;
            platform::playSfx(platform::Sfx::Plant);
            return;
        case core::ActionA::PourWater:
            if (core::pourWater(tile)) {
                state_->world.markDirty(tx, ty);
                state_->toolBelt.add(core::kItemWateringCan);
                selectItem(core::kItemWateringCan);
                // Water finds its level - connected dug holes flood too.
                int spread = 0;
                static const int kD[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
                for (const auto& d : kD) spread += floodWaterFrom(tx + d[0], ty + d[1]);
                setStatus(spread > 0 ? "Poured - water spreads!" : "Poured - water!");
                actionTimer_ = 20;
                platform::playSfx(platform::Sfx::Plant);
            }
            return;

        case core::ActionA::CastLine:
            fishing_.state = 1;
            fishing_.timer = core::castBiteDelay(
                rngState_, core::weatherAt(state_->worldSeed, now) == core::Weather::Rain,
                selectedStack().item);
            setStatus("Cast... (A when it bites!)");
            platform::playSfx(platform::Sfx::Plant);
            return;

        // A pile of wood in hand builds the Workbench directly - the
        // bootstrap build that needs no Hammer (which is crafted AT the
        // bench). The ghost preview shows where it lands.
        case core::ActionA::BuildWorkbench:
            if (buildFromMaterials(tile, tx, ty, core::kItemWorkbench, core::kCostWorkbench)) {
                actionTimer_ = 20;
                setStatus("Workbench built! Press A on it to craft tools");
            } else if (!canAffordCost(core::kCostWorkbench)) {
                setStatus("A Workbench takes %d Wood", core::kCostWorkbench.wood);
            } else {
                setStatus("Can't build here");
            }
            return;

        case core::ActionA::PlantSapling:
            if (core::plantSapling(tile, now)) {
                state_->inventory.remove(core::kItemSapling, 1);
                state_->world.markDirty(tx, ty);
                setStatus("Sapling planted");
                actionTimer_ = 20;
                platform::playSfx(platform::Sfx::Plant);
            }
            return;

        // 8. Seeds - each species has its own Farming gate (see crop.cpp).
        case core::ActionA::PlantSeed: {
            const int i = ctx.seedSpecies;
            if (state_->skillLevel(core::Skill::Farming) < core::kCropSpeciesTable[i].farmingReq) {
                setStatus("Need Farming Lv %d", core::kCropSpeciesTable[i].farmingReq);
                platform::playSfx(platform::Sfx::Deny);
                return;
            }
            if (state_->inventory.remove(selected.item, 1)) {
                core::plantCrop(tile, static_cast<uint8_t>(i), now);
                state_->world.markDirty(tx, ty);
                awardXp(core::Skill::Farming, core::kXpPlant);
                actionTimer_ = 20;
                platform::playSfx(platform::Sfx::Plant);
            }
            return;
        }

        // 9. Placeables selected directly (without the Hammer).
        case core::ActionA::PlaceItem:
            placeSelected(tile, tx, ty, selected.item);
            return;

        // 10. Nothing else claimed the press and standing on a rail: hop
        // in a minecart.
        case core::ActionA::RideRail: {
            int32_t px = static_cast<int32_t>(std::floor(state_->playerPos.x));
            int32_t py = static_cast<int32_t>(std::floor(state_->playerPos.y));
            auto railTo = [&](int dx, int dy) {
                return state_->world.tileAt(px + dx, py + dy).terrain == core::Terrain::Rail;
            };
            // Set off the way you're facing if track continues there,
            // otherwise the first connected direction.
            core::Vec2f f = facingOffset();
            int fdx = static_cast<int>(f.x), fdy = static_cast<int>(f.y);
            int dx = 0, dy = 0;
            if (railTo(fdx, fdy)) {
                dx = fdx;
                dy = fdy;
            } else {
                static const int kDirs[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
                for (const auto& d : kDirs) {
                    if (railTo(d[0], d[1])) {
                        dx = d[0];
                        dy = d[1];
                        break;
                    }
                }
            }
            if (dx != 0 || dy != 0) {
                riding_ = true;
                ride_.dirX = dx;
                ride_.dirY = dy;
                ride_.decidedX = px;
                ride_.decidedY = py;
                state_->playerPos = {static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f};
                state_->facing = dx > 0 ? core::Facing::Right
                                 : dx < 0 ? core::Facing::Left
                                 : dy < 0 ? core::Facing::Up
                                          : core::Facing::Down;
                setStatus("Wheee! (A or B to hop out)");
                platform::playSfx(platform::Sfx::Ui);
            } else {
                setStatus("This track goes nowhere...");
            }
            return;
        }

        case core::ActionA::Eat:
            tryEat();
            return;
        case core::ActionA::Attack:
            overworldAttack();
            return;
    }
}

// Water finds its level: BFS from (sx,sy) through connected dug Holes,
// converting them to Water. Bounded so a mega-trench can't hitch a frame.
int WorldScene::floodWaterFrom(int32_t sx, int32_t sy) {
    struct P {
        int32_t x, y;
    };
    P queue[128];
    int head = 0, tail = 0, converted = 0;
    queue[tail++] = {sx, sy};
    while (head < tail) {
        P pt = queue[head++];
        core::Tile& t = state_->world.tileAt(pt.x, pt.y);
        if (t.terrain != core::Terrain::Hole || t.placed != core::Placed::None) continue;
        t.terrain = core::Terrain::Water;
        state_->world.markDirty(pt.x, pt.y);
        converted++;
        static const int kD[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (const auto& d : kD) {
            if (tail < 128) queue[tail++] = {pt.x + d[0], pt.y + d[1]};
        }
    }
    return converted;
}

void WorldScene::doDigAction() {
    core::Vec2f offset = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + offset.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + offset.y));
    core::Tile& tile = state_->world.tileAt(tx, ty);

    // The guards (and the dig/demolish decision itself) live in
    // core/actions, shared verbatim with the prompt bar's B label.
    switch (core::resolveActionB(buildActionCtxB(tx, ty))) {
        case core::ActionB::DemolishChestFull:
            setStatus("Chest isn't empty!");
            return;
        case core::ActionB::DemolishHasResidents:
            setStatus("Animals live here!");
            return;
        // Interior ring walls (and the exit door) are load-bearing - the
        // shovel can't demolish the room itself, only what the player
        // added.
        case core::ActionB::DemolishLoadBearing:
            setStatus("That wall holds the building up!");
            platform::playSfx(platform::Sfx::Deny);
            return;
        case core::ActionB::None:
            return;
        default:
            break; // a real dig/demolish: hand it to the shovel below
    }

    core::Placed wasPlaced = tile.placed;
    core::ShovelResult result = core::useShovel(tile);
    if (result == core::ShovelResult::Blocked) return;
    state_->world.markDirty(tx, ty);
    actionTimer_ = 20;
    // Freshly bared dirt (un-tilled bed, dug-up path, filled hole) starts
    // its heal-back-to-grass clock (see the regrow sweep in update()).
    if (result == core::ShovelResult::Untilled || result == core::ShovelResult::Filled) {
        tile.timestamp = core::nowSeconds();
    }

    if (result == core::ShovelResult::Removed) {
        if (wasPlaced == core::Placed::Chest) {
            for (size_t i = 0; i < state_->chests.size(); i++) {
                if (state_->chests[i].x == tx && state_->chests[i].y == ty) {
                    state_->chests.erase(state_->chests.begin() + static_cast<long>(i));
                    break;
                }
            }
        }
        if (wasPlaced == core::Placed::SapTap) {
            for (size_t i = 0; i < state_->sapTaps.size(); i++) {
                if (state_->sapTaps[i].x == tx && state_->sapTaps[i].y == ty) {
                    state_->sapTaps.erase(state_->sapTaps.begin() + static_cast<long>(i));
                    break;
                }
            }
        }
        if (wasPlaced == core::Placed::Beehive) {
            for (size_t i = 0; i < state_->hives.size(); i++) {
                if (state_->hives[i].x == tx && state_->hives[i].y == ty) {
                    state_->hives.erase(state_->hives.begin() + static_cast<long>(i));
                    break;
                }
            }
        }
        if (state_->home.set && state_->home.x == tx && state_->home.y == ty) {
            state_->home.set = false; // demolished the camp
        }
        setStatus("Demolished");
        platform::playSfx(platform::Sfx::Demolish);
    } else if (result == core::ShovelResult::Dug) {
        platform::playSfx(platform::Sfx::Dig);
        if (rollPct(core::kDigStoneChancePct)) {
            state_->inventory.add(core::kItemStone, 1);
            setStatus("Dug +1 Stone");
        }
        // Dig beside water and it rushes in - and floods any connected
        // trench of holes. Canals, dug the honest way.
        static const int kD[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (const auto& d : kD) {
            if (state_->world.tileAt(tx + d[0], ty + d[1]).terrain == core::Terrain::Water) {
                int n = floodWaterFrom(tx, ty);
                if (n > 0) setStatus(n > 1 ? "Water rushes through!" : "Water rushes in!");
                break;
            }
        }
    } else {
        platform::playSfx(platform::Sfx::Dig);
    }
}

// --- Wild animals -----------------------------------------------------------

void WorldScene::updateWildAnimals(float dt) {
    spawnTimer_ -= dt;
    if (spawnTimer_ <= 0.0f) {
        spawnTimer_ = 4.0f;
        // No wildlife indoors (existing critters despawn by distance).
        if (wild_.size() < 6 && !inInterior()) {
            // Spawn 7-11 tiles out at a random angle, on a walkable tile.
            float angle = static_cast<float>(nextRand() % 628) / 100.0f;
            float dist = 7.0f + static_cast<float>(nextRand() % 40) / 10.0f;
            int32_t sx = static_cast<int32_t>(std::floor(state_->playerPos.x + std::cos(angle) * dist));
            int32_t sy = static_cast<int32_t>(std::floor(state_->playerPos.y + std::sin(angle) * dist));
            bool frozenSpawn = core::biomeAt(state_->worldSeed, sx, sy) == core::Biome::Snow;
            const core::Tile& spawnTile = state_->world.tileAt(sx, sy);
            if (spawnTile.terrain == core::Terrain::Water && !frozenSpawn &&
                spawnTile.placed == core::Placed::None) {
                // Open water spawns an ambient fish cruising the pond
                // (small or medium strip art; never tameable or catchable
                // - the rod's catches are their own pools).
                WildAnimal w;
                w.kind = 3;
                // (1 in kBigFishOneIn: the big fish, circling in place.)
                w.variant = core::ambientFishVariant(nextRand());
                w.x = w.tx = static_cast<float>(sx) + 0.5f;
                w.y = w.ty = static_cast<float>(sy) + 0.5f;
                w.moveTimer = 1.0f + static_cast<float>(nextRand() % 20) / 10.0f;
                wild_.push_back(w);
            } else if (!core::blocksMovement(spawnTile, frozenSpawn)) {
                WildAnimal w;
                // Frogs only appear beside water; otherwise chicken-heavy.
                bool nearWater = false;
                for (int dy = -1; dy <= 1 && !nearWater; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (state_->world.tileAt(sx + dx, sy + dy).terrain == core::Terrain::Water) {
                            nearWater = true;
                            break;
                        }
                    }
                }
                // WHO turns up is the neighborhood register's call
                // (core/critters, host-tested).
                bool farOut = static_cast<int64_t>(sx) * sx + static_cast<int64_t>(sy) * sy >
                              60 * 60;
                core::pickWildSpawn(w, nearWater, core::biomeAt(state_->worldSeed, sx, sy),
                                    farOut, rngState_,
                                    core::darkness(core::nowSeconds()) > 0.5f);
                w.x = w.tx = static_cast<float>(sx) + 0.5f;
                w.y = w.ty = static_cast<float>(sy) + 0.5f;
                w.moveTimer = 1.0f + static_cast<float>(nextRand() % 20) / 10.0f;
                wild_.push_back(w);
            }
        }
    }

    // The scene answers step legality (world + cliff rule; fish need
    // open unfrozen water); the wander brain itself is core/critters.
    struct WildStepCtx {
        core::GameState* st;
        int64_t now;
    };
    WildStepCtx sc{state_, core::nowSeconds()};
    core::StepFn stepOk = [](const void* pv, const core::WildAnimal& w, int32_t nx,
                             int32_t ny) -> bool {
        const WildStepCtx* c = static_cast<const WildStepCtx*>(pv);
        bool frozenStep = core::biomeAt(c->st->worldSeed, nx, ny) == core::Biome::Snow;
        const core::Tile& stepTile = c->st->world.tileAt(nx, ny);
        if (w.kind == 3) {
            return stepTile.terrain == core::Terrain::Water && !frozenStep &&
                   stepTile.placed == core::Placed::None;
        }
        if (w.kind == 13) return true; // ghosts drift through anything
        return !core::blocksMovement(stepTile, frozenStep, c->now) &&
               !core::cliffBlocked(c->st->worldSeed, static_cast<int32_t>(std::floor(w.x)),
                                   static_cast<int32_t>(std::floor(w.y)), nx, ny);
    };

    for (size_t i = 0; i < wild_.size();) {
        WildAnimal& w = wild_[i];
        float pdx = w.x - state_->playerPos.x;
        float pdy = w.y - state_->playerPos.y;
        if (pdx * pdx + pdy * pdy > 18.0f * 18.0f ||
            core::ghostFadesAtDawn(w, core::darkness(sc.now) > 0.5f)) {
            wild_.erase(wild_.begin() + static_cast<long>(i));
            continue;
        }
        if (w.reqT > 0) w.reqT--;
        core::wildAnimalTick(w, dt, stepOk, &sc, rngState_);
        i++;
    }
}

// --- The Clone Mirror ---------------------------------------------------------

// The clone standing on/next to (tx, ty) - the nearest one - or -1.
int WorldScene::cloneAt(int32_t tx, int32_t ty) const {
    int best = -1;
    float bestD = 1.4f;
    for (size_t i = 0; i < state_->clones.size(); i++) {
        float dx = state_->clones[i].pos.x - (static_cast<float>(tx) + 0.5f);
        float dy = state_->clones[i].pos.y - (static_cast<float>(ty) + 0.5f);
        float d = dx * dx + dy * dy;
        if (d < bestD) {
            bestD = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// What counts as a job for this trade right now (skill levels and the
// clock; per-tile facts are filled in by cloneTileWanted).
core::CloneJobCtx WorldScene::cloneJobCtx(uint8_t task, int64_t now) const {
    core::CloneJobCtx jc;
    jc.task = task;
    jc.loggingLv = state_->skillLevel(core::Skill::Logging);
    jc.miningLv = state_->skillLevel(core::Skill::Mining);
    jc.foragingLv = state_->skillLevel(core::Skill::Foraging);
    jc.now = now;
    return jc;
}

// core/clone_brain's verdict on one live tile, with the facts only the
// scene can look up (ripeness of wild patches, produce due, shoreline).
bool WorldScene::cloneTileWanted(core::CloneJobCtx jc, const core::Tile& t, int32_t x, int32_t y,
                                 uint8_t biome, int64_t now) {
    jc.biome = biome;
    if (t.decoration == core::Decoration::WildPumpkin ||
        t.decoration == core::Decoration::WildSunflower) {
        jc.wildStage = wildStageAt(t, x, y, now);
    }
    if (jc.task == 5) jc.produceReady = cloneProduceReady(t, x, y, now);
    if (jc.task == 6) jc.shore = t.terrain == core::Terrain::Water && isShore(x, y);
    return core::cloneWants(jc, t);
}

// One chunk's jobs for a trade, from the job board: scanned at most once
// per kJobBoardTtl and shared by every clone of that trade nearby.
// nullptr when this frame's scan budget is spent (try again next frame).
const std::vector<core::JobSpot>* WorldScene::cloneChunkJobs(int32_t cx, int32_t cy, uint8_t task,
                                                             int64_t now) {
    if (const auto* hit = jobBoard_.cached(cx, cy, task, boardClock_)) return hit;
    if (!jobBoard_.takeScan()) return nullptr;
    core::CloneJobCtx jc = cloneJobCtx(task, now);
    jc.hasSeed = true; // farmers without seed skip bare soil on re-check
    std::vector<core::JobSpot> jobs;
    for (int ly = 0; ly < core::kChunkSize; ly++) {
        for (int lx = 0; lx < core::kChunkSize; lx++) {
            int32_t x = cx * core::kChunkSize + lx;
            int32_t y = cy * core::kChunkSize + ly;
            const core::Tile& t = state_->world.tileAt(x, y);
            // The biome noise only matters for tree level gates.
            uint8_t biome = t.decoration == core::Decoration::Tree
                                ? static_cast<uint8_t>(core::biomeAt(state_->worldSeed, x, y))
                                : 0;
            if (cloneTileWanted(jc, t, x, y, biome, now)) jobs.push_back({x, y, biome});
        }
    }
    jobBoard_.store(cx, cy, task, boardClock_, std::move(jobs));
    return jobBoard_.cached(cx, cy, task, boardClock_);
}

// A pile within the drop rings of ANY clone's work spot: haulers leave
// those alone unless a chest has room, or two haulers would carry each
// other's haul back and forth forever.
bool WorldScene::pileAtCloneSpot(int32_t x, int32_t y) const {
    for (const core::CloneData& c : state_->clones) {
        int32_t hx = static_cast<int32_t>(std::floor(c.home.x));
        int32_t hy = static_cast<int32_t>(std::floor(c.home.y));
        if (std::max(std::abs(x - hx), std::abs(y - hy)) <= core::kCloneHomePileRing) return true;
    }
    return false;
}

static int32_t floorDivChunk(int32_t v) {
    return v >= 0 ? v / core::kChunkSize : -((-v + core::kChunkSize - 1) / core::kChunkSize);
}

bool WorldScene::cloneFindJob(int32_t* outX, int32_t* outY) {
    const core::CloneData& cl = state_->clones[cloneCur_];
    const uint32_t me = static_cast<uint32_t>(cloneCur_);
    int64_t now = core::nowSeconds();
    int32_t hx = static_cast<int32_t>(std::floor(cl.home.x));
    int32_t hy = static_cast<int32_t>(std::floor(cl.home.y));
    float px = cl.pos.x, py = cl.pos.y;
    constexpr int R = core::kCloneWorkRadius;
    float bestD = 1e30f;
    bool found = false;
    cloneScanPending_ = false;

    // Hauler: its jobs are the ground piles, not tiles - walk the list.
    if (cl.task == 7) {
        for (const core::GroundItem& g : state_->groundItems) {
            if (std::abs(g.x - hx) > R || std::abs(g.y - hy) > R) continue;
            if (jobBoard_.takenByOther(g.x, g.y, me)) continue;
            float dx = static_cast<float>(g.x) + 0.5f - px, dy = static_cast<float>(g.y) + 0.5f - py;
            float d = dx * dx + dy * dy;
            if (d >= bestD) continue;
            bool atSpot = pileAtCloneSpot(g.x, g.y);
            if (!core::cloneWantsPile(g.x - hx, g.y - hy, R, atSpot,
                                      atSpot && cloneChestRoom(g.item))) {
                continue;
            }
            bestD = d;
            *outX = g.x;
            *outY = g.y;
            found = true;
        }
        if (found) jobBoard_.claim(*outX, *outY, me);
        return found;
    }

    // Everyone else reads the job board for the chunks under its patch,
    // skips what another clone has claimed, and re-checks the live tile
    // (lists can be up to kJobBoardTtl old) only for spots that would
    // beat the best so far.
    core::CloneJobCtx jc = cloneJobCtx(cl.task, now);
    jc.hasSeed = cl.task == 4 && cloneHasSeed();
    for (int32_t cy = floorDivChunk(hy - R); cy <= floorDivChunk(hy + R); cy++) {
        for (int32_t cx = floorDivChunk(hx - R); cx <= floorDivChunk(hx + R); cx++) {
            const std::vector<core::JobSpot>* jobs = cloneChunkJobs(cx, cy, cl.task, now);
            if (!jobs) {
                cloneScanPending_ = true;
                continue;
            }
            for (const core::JobSpot& j : *jobs) {
                if (std::abs(j.x - hx) > R || std::abs(j.y - hy) > R) continue;
                float dx = static_cast<float>(j.x) + 0.5f - px, dy = static_cast<float>(j.y) + 0.5f - py;
                float d = dx * dx + dy * dy;
                if (d >= bestD) continue;
                if (jobBoard_.takenByOther(j.x, j.y, me)) continue;
                if (!cloneTileWanted(jc, state_->world.tileAt(j.x, j.y), j.x, j.y, j.biome, now)) continue;
                bestD = d;
                *outX = j.x;
                *outY = j.y;
                found = true;
            }
        }
    }
    if (found) jobBoard_.claim(*outX, *outY, me);
    return found;
}

int WorldScene::cloneCatchUp(int actions) {
    core::CloneData& cl = state_->clones[cloneCur_];
    CloneWork& cw = cloneWork_[cloneCur_];
    const uint32_t me = static_cast<uint32_t>(cloneCur_);
    if (cw.hasTarget) jobBoard_.release(cw.tx, cw.ty, me);
    cloneSilent_ = true;
    int done = 0;
    for (int i = 0; i < actions; i++) {
        int32_t tx, ty;
        if (!cloneFindJob(&tx, &ty)) break; // nothing left until things regrow
        cl.pos = {static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f};
        cloneAct(tx, ty);
        jobBoard_.release(tx, ty, me);
        done++;
    }
    cloneSilent_ = false;
    cl.pos = cl.home;
    cw.hasTarget = false;
    return done;
}

// Every clone, once per frame: first any catch-up owed for time away
// (all of them, one status line), then the live work.
void WorldScene::updateClones(float dt) {
    if (state_->clones.empty()) return;
    auto t0 = std::chrono::steady_clock::now();
    size_t n = state_->clones.size();
    if (cloneWork_.size() != n) {
        size_t old = cloneWork_.size();
        cloneWork_.resize(n);
        // Stagger first scans across ~1 s so a crowd doesn't wake at once.
        for (size_t i = old; i < n; i++) cloneWork_[i].scanT = static_cast<float>(i % 32) / 32.0f;
    }
    boardClock_ += static_cast<double>(dt);
    int64_t now = core::nowSeconds();

    int caught = 0;
    for (size_t i = 0; i < n; i++) {
        core::CloneData& cl = state_->clones[i];
        if (cl.task == 0 || cl.lastTick <= 0) continue;
        int owed = core::cloneCatchUpActions(now - cl.lastTick);
        if (cl.task == 6) owed /= 2; // every catch waits on a bite
        if (owed <= 0) continue;
        jobBoard_.beginFrame(1 << 30); // a one-off pass: no per-frame budget
        cloneCur_ = i;
        caught += cloneCatchUp(owed);
    }
    if (caught > 0) {
        setStatus(n == 1 ? "Clone caught up: %d jobs" : "Clones caught up: %d jobs", caught);
        cloneLastCatchUp_ = caught;
        cloneLastCatchUpMs_ =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    for (core::CloneData& cl : state_->clones) cl.lastTick = now;

    jobBoard_.beginFrame(core::kJobBoardScanBudget);
    for (size_t i = 0; i < n; i++) {
        cloneCur_ = i;
        updateClone(dt);
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    clonePerfMs_ = clonePerfMs_ * 0.95 + ms * 0.05;
    if (ms > clonePerfPeakMs_) clonePerfPeakMs_ = ms;
}

void WorldScene::updateClone(float dt) {
    core::CloneData& cl = state_->clones[cloneCur_];
    CloneWork& cw = cloneWork_[cloneCur_];
    const uint32_t me = static_cast<uint32_t>(cloneCur_);
    int64_t now = core::nowSeconds();

    if (cw.cd > 0.0f) cw.cd -= dt;
    cw.moving = false;
    if (cl.task == 0) return; // resting

    // Periodically ask the job board for the nearest job around its work
    // spot. If this frame's scan budget ran out first, try again soon.
    cw.scanT -= dt;
    if (!cw.hasTarget && cw.scanT <= 0.0f) {
        cw.hasTarget = cloneFindJob(&cw.tx, &cw.ty);
        cw.scanT = cloneScanPending_ && !cw.hasTarget ? 0.05f : 1.0f;
    }

    // Out of sight (well past the edge of any view): no walking, no
    // collisions - it just gets on with the job, like catch-up does.
    // Nobody sees the shortcut, and a whole town costs next to nothing.
    float pdx = cl.pos.x - state_->playerPos.x, pdy = cl.pos.y - state_->playerPos.y;
    if (std::fabs(pdx) > kCloneLodTiles || std::fabs(pdy) > kCloneLodTiles) {
        if (!cw.hasTarget) {
            cl.pos = cl.home;
            return;
        }
        if (cw.cd > 0.0f) return;
        cw.cd = core::kCloneWorkSec + core::kCloneCatchUpTravelSec;
        if (cl.task == 6) {
            cw.cd += core::castBiteDelay(
                rngState_, core::weatherAt(state_->worldSeed, now) == core::Weather::Rain);
        }
        cl.pos = {static_cast<float>(cw.tx) + 0.5f, static_cast<float>(cw.ty) + 0.5f};
        cloneSilent_ = true;
        cloneAct(cw.tx, cw.ty);
        cloneSilent_ = false;
        jobBoard_.release(cw.tx, cw.ty, me);
        cw.hasTarget = false;
        return;
    }

    // Close enough: act (on the work cooldown). Otherwise walk toward the
    // job - or, with nothing to do, back to its spot.
    float gx = cw.hasTarget ? static_cast<float>(cw.tx) + 0.5f : cl.home.x;
    float gy = cw.hasTarget ? static_cast<float>(cw.ty) + 0.5f : cl.home.y;
    float tdx = gx - cl.pos.x;
    float tdy = gy - cl.pos.y;
    float dist2 = tdx * tdx + tdy * tdy;
    if (cw.hasTarget && dist2 < 1.3f) {
        cw.stuckT = 0.0f;
        if (cw.cd <= 0.0f) {
            cw.cd = core::kCloneWorkSec;
            // A fisher waits on the bite like you do.
            if (cl.task == 6) {
                cw.cd += core::castBiteDelay(
                    rngState_, core::weatherAt(state_->worldSeed, now) == core::Weather::Rain);
            }
            cloneAct(cw.tx, cw.ty);
            jobBoard_.release(cw.tx, cw.ty, me);
            cw.hasTarget = false;
        }
        return;
    }
    if (!cw.hasTarget && dist2 < 0.25f) return; // home, idle

    // Greedy per-axis walk (same rules as everyone else: no water, no
    // cliff-hopping). If blocked too long, give up on this target.
    int32_t ccx = static_cast<int32_t>(std::floor(cl.pos.x));
    int32_t ccy = static_cast<int32_t>(std::floor(cl.pos.y));
    float len = std::sqrt(dist2);
    float step = 2.0f * dt;
    bool frozen = core::biomeAt(state_->worldSeed, ccx, ccy) == core::Biome::Snow;
    auto tryStep = [&](float dx, float dy) {
        float nx = cl.pos.x + dx, ny = cl.pos.y + dy;
        int32_t txi = static_cast<int32_t>(std::floor(nx));
        int32_t tyi = static_cast<int32_t>(std::floor(ny));
        bool sameTile = txi == ccx && tyi == ccy;
        if (!sameTile &&
            core::blocksMovement(state_->world.tileAt(txi, tyi), frozen, now)) {
            return false;
        }
        if (core::cliffBlocked(state_->worldSeed, ccx, ccy, txi, tyi)) return false;
        cl.pos.x = nx;
        cl.pos.y = ny;
        return true;
    };
    bool movedX = std::fabs(tdx) > 0.05f && tryStep(tdx / len * step, 0.0f);
    bool movedY = std::fabs(tdy) > 0.05f && tryStep(0.0f, tdy / len * step);
    cw.moving = movedX || movedY;
    if (cw.moving) {
        cw.stuckT = 0.0f;
        if (std::fabs(tdx) > std::fabs(tdy)) {
            cw.dir = tdx > 0 ? 3 : 2; // right / left
        } else {
            cw.dir = tdy > 0 ? 0 : 1; // down / up
        }
    } else {
        cw.stuckT += dt;
        if (cw.stuckT > 3.0f) {
            cw.stuckT = 0.0f;
            if (cw.hasTarget) {
                jobBoard_.release(cw.tx, cw.ty, me);
                cw.hasTarget = false; // path's no good - pick another job
            } else {
                cl.pos = cl.home; // walled off from its spot: it's magic, it blinks back
            }
        }
    }
}

void WorldScene::cloneAct(int32_t tx, int32_t ty) {
    core::Tile& t = state_->world.tileAt(tx, ty);
    int64_t now = core::nowSeconds();
    core::CloneData& cl = state_->clones[cloneCur_];
    int tier = clampTier(t.decoTier);
    bool nearPlayer =
        !cloneSilent_ &&
        std::fabs(cl.pos.x - state_->playerPos.x) + std::fabs(cl.pos.y - state_->playerPos.y) < 12.0f;

    switch (cl.task) {
        case 1: // lumberjack - same per-variation gates as the player
            if (t.decoration == core::Decoration::FallenLog) {
                cloneDeposit(core::kItemWood, 1);
                t.decoration = core::Decoration::None;
                state_->world.markDirty(tx, ty);
                break;
            }
            if (core::gatherNode(t, core::Decoration::Tree,
                                 state_->skillLevel(core::Skill::Logging),
                                 core::treeLevelReq(
                                     t.decoTier,
                                     static_cast<int>(core::biomeAt(state_->worldSeed, tx, ty))),
                                 now) == core::GatherResult::Ok) {
                // The base take comes from the same core/gathering table
                // the player's gatherAt draws from (no skill bonus, no
                // player-exclusive fruit/sapling/seed rolls).
                core::GatherYield take =
                    core::rollGatherYield(core::Decoration::Tree, t.decoTier, rngState_);
                cloneDeposit(take.item, take.count);
                if (!cloneSilent_) poofs_.push_back(makeTreePoof(tx, ty, t.decoTier));
                state_->world.markDirty(tx, ty);
                if (nearPlayer) platform::playSfx(platform::Sfx::Chop);
            }
            break;
        case 2: // miner (rocks vanish when mined; pebbles picked up)
            if (t.decoration == core::Decoration::Pebble) {
                cloneDeposit(core::kItemStone, 1);
                t.decoration = core::Decoration::None;
                state_->world.markDirty(tx, ty);
                break;
            }
            if (core::gatherNode(t, core::Decoration::Rock,
                                 state_->skillLevel(core::Skill::Mining),
                                 core::kRockBalance.levelReq[tier], now) ==
                core::GatherResult::Ok) {
                core::GatherYield take =
                    core::rollGatherYield(core::Decoration::Rock, t.decoTier, rngState_);
                cloneDeposit(take.item, take.count);
                if (take.bonus != core::kItemNone) cloneDeposit(take.bonus, 1);
                if (take.vanishes) {
                    t.decoration = core::Decoration::None;
                    t.depleted = false;
                }
                state_->world.markDirty(tx, ty);
                if (nearPlayer) platform::playSfx(platform::Sfx::Mine);
            }
            break;
        case 3: { // forager
            core::Decoration kind = t.decoration;
            // The node's own skill: mushrooms check (and train toward)
            // Mycology, everything else Foraging.
            const core::NodeBalance* bal;
            switch (kind) {
                case core::Decoration::Bush: bal = &core::kBushBalance; break;
                case core::Decoration::Mushroom: bal = &core::kMushroomBalance; break;
                case core::Decoration::WildPumpkin:
                case core::Decoration::WildSunflower: bal = &core::kWildPatchBalance; break;
                default:
                    return;
            }
            if (core::gatherNode(t, kind, state_->skillLevel(bal->skill),
                                 bal->levelReq[tier], now) == core::GatherResult::Ok) {
                core::GatherYield take = core::rollGatherYield(kind, t.decoTier, rngState_);
                cloneDeposit(take.item, take.count);
                state_->world.markDirty(tx, ty);
                if (nearPlayer) platform::playSfx(platform::Sfx::Harvest);
            }
            break;
        }
        case 4: // farmer: harvest > water > plant-from-chest
            if (t.hasCrop && core::canHarvest(t, now)) {
                core::ItemId got = core::harvestCrop(t, now);
                cloneDeposit(got, 1);
                state_->world.markDirty(tx, ty);
                if (nearPlayer) platform::playSfx(platform::Sfx::Harvest);
            } else if (t.hasCrop && !t.watered) {
                t.watered = true;
                state_->world.markDirty(tx, ty);
                if (nearPlayer) platform::playSfx(platform::Sfx::Plant);
            } else if (t.tilled && !t.hasCrop && t.placed == core::Placed::None) {
                int species = cloneTakeSeed();
                if (species >= 0) {
                    core::plantCrop(t, static_cast<uint8_t>(species), now);
                    state_->world.markDirty(tx, ty);
                    if (nearPlayer) platform::playSfx(platform::Sfx::Plant);
                }
            }
            break;
        case 5: { // rancher: everything due in the coop/barn, or the honey
            if (t.placed == core::Placed::Beehive) {
                core::HiveData* hive = state_->hiveAt(tx, ty);
                if (hive && core::elapsedAtLeast(hive->lastCollectedAt, now, core::kHoneyIntervalSec)) {
                    hive->lastCollectedAt = now;
                    cloneDeposit(core::kItemHoney, 1);
                    if (nearPlayer) platform::playSfx(platform::Sfx::Harvest);
                }
                break;
            }
            int got = 0;
            for (core::TamedAnimal& a : state_->animals) {
                if (a.homeX != tx || a.homeY != ty || !animalProduceDue(a, now)) continue;
                a.lastCollectedAt = now;
                cloneDeposit(animalProduct(a.species), 1);
                got++;
            }
            if (got > 0 && nearPlayer) platform::playSfx(platform::Sfx::Harvest);
            break;
        }
        case 6: { // fisher: the same catch table as your rod
            if (t.terrain != core::Terrain::Water) break;
            core::CatchRoll c = core::rollCatch(state_->skillLevel(core::Skill::Fishing), rngState_);
            cloneDeposit(c.item, 1);
            if (nearPlayer) platform::playSfx(platform::Sfx::Splash);
            break;
        }
        case 7: { // hauler: carry the pile to a chest (or its spot)
            for (size_t i = 0; i < state_->groundItems.size(); i++) {
                core::GroundItem g = state_->groundItems[i];
                if (g.x != tx || g.y != ty) continue;
                state_->groundItems.erase(state_->groundItems.begin() + static_cast<long>(i));
                cloneDeposit(g.item, g.count);
                if (nearPlayer) platform::playSfx(platform::Sfx::Ui);
                break;
            }
            break;
        }
        default:
            break;
    }
}

bool WorldScene::cloneProduceReady(const core::Tile& t, int32_t x, int32_t y, int64_t now) {
    if (t.placed == core::Placed::Beehive) {
        const core::HiveData* hive = state_->hiveAt(x, y);
        return hive && core::elapsedAtLeast(hive->lastCollectedAt, now, core::kHoneyIntervalSec);
    }
    if (t.placed != core::Placed::Coop && t.placed != core::Placed::Barn) return false;
    for (const core::TamedAnimal& a : state_->animals) {
        if (a.homeX == x && a.homeY == y && animalProduceDue(a, now)) return true;
    }
    return false;
}

bool WorldScene::isShore(int32_t x, int32_t y) {
    static const int kN[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& n : kN) {
        const core::Tile& nt = state_->world.tileAt(x + n[0], y + n[1]);
        if (nt.terrain != core::Terrain::Water && nt.terrain != core::Terrain::Hole) return true;
    }
    return false;
}

bool WorldScene::cloneChestRoom(core::ItemId item) {
    const core::CloneData& cl = state_->clones[cloneCur_];
    int32_t hx = static_cast<int32_t>(std::floor(cl.home.x));
    int32_t hy = static_cast<int32_t>(std::floor(cl.home.y));
    for (const core::ChestData& c : state_->chests) {
        int64_t d = static_cast<int64_t>(c.x - hx) * (c.x - hx) + static_cast<int64_t>(c.y - hy) * (c.y - hy);
        if (d > static_cast<int64_t>(core::kCloneChestRadius) * core::kCloneChestRadius) continue;
        core::Inventory probe = c.items;
        if (probe.add(item, 1) > 0) return true;
    }
    return false;
}

void WorldScene::cloneDeposit(core::ItemId item, int count) {
    if (count <= 0) return;
    const core::CloneData& cl = state_->clones[cloneCur_];
    int32_t hx = static_cast<int32_t>(std::floor(cl.home.x));
    int32_t hy = static_cast<int32_t>(std::floor(cl.home.y));
    // Nearest chest to its work spot with room wins.
    int left = count;
    std::vector<std::pair<int64_t, core::ChestData*>> chests;
    for (core::ChestData& c : state_->chests) {
        int64_t d = static_cast<int64_t>(c.x - hx) * (c.x - hx) + static_cast<int64_t>(c.y - hy) * (c.y - hy);
        if (d <= static_cast<int64_t>(core::kCloneChestRadius) * core::kCloneChestRadius) chests.push_back({d, &c});
    }
    std::sort(chests.begin(), chests.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [d, c] : chests) {
        if (left <= 0) break;
        left -= c->items.add(item, left);
    }
    if (left <= 0) return;

    // No chest (or all full): pile it at its work spot - on a tile that's
    // free or already holds the same item, never on top of something else
    // (one pile per tile; that used to lose the haul). Piling at the spot
    // rather than at each job keeps the haul in one place to collect.
    int32_t ccx = hx;
    int32_t ccy = hy;
    int64_t depositNow = core::nowSeconds();
    for (int r = 0; r <= core::kCloneHomePileRing; r++) {
        for (int32_t y = ccy - r; y <= ccy + r; y++) {
            for (int32_t x = ccx - r; x <= ccx + r; x++) {
                if (std::max(std::abs(x - ccx), std::abs(y - ccy)) != r) continue; // ring only
                // Not in the pond, not inside a tree: somewhere you can walk to it.
                if (core::blocksMovement(state_->world.tileAt(x, y), false, depositNow)) continue;
                core::GroundItem* existing = state_->groundItemAt(x, y);
                if (existing && existing->item == item && existing->count + left <= 0xFFFF) {
                    existing->count = static_cast<uint16_t>(existing->count + left);
                    return;
                }
                if (!existing) {
                    core::GroundItem drop;
                    drop.x = x;
                    drop.y = y;
                    drop.item = item;
                    drop.count = static_cast<uint16_t>(left);
                    state_->groundItems.push_back(drop);
                    return;
                }
            }
        }
    }
    // Seven tiles' worth of other piles all around: pocket it in the
    // nearest chest regardless of distance rather than lose it.
    for (core::ChestData& c : state_->chests) {
        left -= c.items.add(item, left);
        if (left <= 0) return;
    }
    LOG("clone: no room anywhere for %d x item %d", left, static_cast<int>(item));
}

bool WorldScene::cloneHasSeed() {
    const core::CloneData& cl = state_->clones[cloneCur_];
    int32_t hx = static_cast<int32_t>(std::floor(cl.home.x));
    int32_t hy = static_cast<int32_t>(std::floor(cl.home.y));
    int farming = state_->skillLevel(core::Skill::Farming);
    for (const core::ChestData& c : state_->chests) {
        int64_t d = static_cast<int64_t>(c.x - hx) * (c.x - hx) + static_cast<int64_t>(c.y - hy) * (c.y - hy);
        if (d > static_cast<int64_t>(core::kCloneChestRadius) * core::kCloneChestRadius) continue;
        for (int i = 0; i < core::kCropSpeciesCount; i++) {
            if (farming < core::kCropSpeciesTable[i].farmingReq) continue;
            if (c.items.countOf(core::kCropSpeciesTable[i].seedItem) > 0) return true;
        }
    }
    return false;
}

int WorldScene::cloneTakeSeed() {
    const core::CloneData& cl = state_->clones[cloneCur_];
    int32_t hx = static_cast<int32_t>(std::floor(cl.home.x));
    int32_t hy = static_cast<int32_t>(std::floor(cl.home.y));
    int farming = state_->skillLevel(core::Skill::Farming);
    for (core::ChestData& c : state_->chests) {
        int64_t d = static_cast<int64_t>(c.x - hx) * (c.x - hx) + static_cast<int64_t>(c.y - hy) * (c.y - hy);
        if (d > static_cast<int64_t>(core::kCloneChestRadius) * core::kCloneChestRadius) continue;
        for (int i = 0; i < core::kCropSpeciesCount; i++) {
            // Same Farming gate as your own planting.
            if (farming < core::kCropSpeciesTable[i].farmingReq) continue;
            core::ItemId seed = core::kCropSpeciesTable[i].seedItem;
            if (c.items.countOf(seed) > 0 && c.items.remove(seed, 1)) return i;
        }
    }
    return -1;
}

// --- The Mine (Milestone 3) --------------------------------------------------

WorldScene* WorldScene::sDev_ = nullptr;

void WorldScene::devSpawnWild(uint8_t kind, uint8_t variant) {
    WildAnimal w;
    w.kind = kind;
    w.variant = variant;
    w.x = w.tx = state_->playerPos.x + 1.5f;
    w.y = w.ty = state_->playerPos.y;
    w.moveTimer = 1.0f;
    wild_.push_back(w);
}

void WorldScene::devEnterMine(int floor) {
    enterMine();
    mineFloor_ = floor < 1 ? 1 : floor;
    generateMineFloor();
}

void WorldScene::devMineTeleport(int x, int y) {
    minePos_.x = static_cast<float>(x) + 0.5f;
    minePos_.y = static_cast<float>(y) + 0.5f;
}

bool WorldScene::devMineFind(int kind, int* x, int* y) const {
    for (int ty = 0; ty < kMineH; ty++) {
        for (int tx = 0; tx < kMineW; tx++) {
            if (mine_[ty][tx] == kind) {
                *x = tx;
                *y = ty;
                return true;
            }
        }
    }
    return false;
}

void WorldScene::enterMine() {
    // The overworld position stays parked beside the shaft, so saving or
    // exiting from any depth is always safe.
    mineFloor_ = 1;
    invulnT_ = 0.0f;
    atkT_ = 0.0f;
    fishing_.state = 0;
    riding_ = false;
    generateMineFloor();
    setStatus("The mine... it's dark down here.");
    platform::playSfx(platform::Sfx::Descend);
}

void WorldScene::exitMine(const char* msg) {
    mineFloor_ = 0;
    riding_ = false;
    foes_.clear();
    setStatus("%s", msg);
    platform::playSfx(platform::Sfx::Ui);
}

void WorldScene::generateMineFloor() {
    // The carve is pure core logic (core/mine_gen, host-tested); this
    // wrapper copies the plan into the live grid and respawns the combat
    // actors from its foe specs. rngState_ rides along by reference, so
    // mine floors stay on the same gameplay RNG stream as before.
    core::MineFloorPlan plan;
    core::generateMineFloor(mineFloor_, rngState_, plan);
    memcpy(mine_, plan.cells, sizeof(mine_));
    minePos_ = {plan.spawnX, plan.spawnY};
    pKnockX_ = pKnockY_ = 0.0f;
    foes_.clear();
    for (int i = 0; i < plan.foeCount; i++) {
        foes_.push_back(core::foeFromSpawn(plan.foes[i]));
    }
    // A satchel left on this floor by a knockout: floors are carved anew
    // each visit, so it waits at the arrival point and comes back to you.
    for (size_t i = 0; i < state_->mineSatchels.size(); i++) {
        core::MineSatchel& sa = state_->mineSatchels[i];
        if (sa.floor != mineFloor_) continue;
        bool all = true;
        for (int k = 0; k < core::Inventory::slotCount(); k++) {
            const core::ItemStack& st = sa.items.slot(k);
            if (st.item == core::kItemNone) continue;
            int got = state_->inventory.add(st.item, st.count);
            sa.items.setSlot(k, got == st.count ? static_cast<core::ItemId>(core::kItemNone) : st.item,
                             static_cast<uint16_t>(st.count - got));
            if (got < st.count) all = false;
        }
        if (all) state_->mineSatchels.erase(state_->mineSatchels.begin() + static_cast<long>(i));
        setStatus(all ? "You found your satchel." : "You found your satchel, but your bag is full.");
        break;
    }
}

bool WorldScene::mineBlocked(float x, float y) const {
    int tx = static_cast<int>(std::floor(x));
    int ty = static_cast<int>(std::floor(y));
    if (tx < 0 || ty < 0 || tx >= kMineW || ty >= kMineH) return true;
    // Walls (boulder/brick), carts, ore nodes block; arch doorways pass -
    // the classifier lives beside the generator so tests walk what the
    // player walks.
    return core::mineCellBlocked(mine_[ty][tx]);
}

void WorldScene::hurtPlayer(float fromX, float fromY, int raw) {
    if (invulnT_ > 0.0f) return;
    int defense = core::rpg::totalDefense(state_->armour, state_->survival.ironskinSec > 0.0f);
    damagePlayer(core::rpg::damageTaken(raw, defense));
    invulnT_ = core::kInvulnSec;
    float dx = minePos_.x - fromX;
    float dy = minePos_.y - fromY;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len > 0.01f) {
        pKnockX_ = dx / len * 7.0f;
        pKnockY_ = dy / len * 7.0f;
    }
    platform::playSfx(platform::Sfx::Hurt);
}

void WorldScene::attackSwing() {
    if (atkT_ > 0.0f) return;
    atkT_ = core::kAttackCooldownSec;
    actionTimer_ = 14;
    platform::playSfx(platform::Sfx::Hit);

    const core::ItemStack& sel = selectedStack();
    // Weapon stats (damage, reach, swing time) are core/gear's table; a
    // weapon your Combat level can't wield swings like bare hands.
    core::ItemId held = core::rpg::canWield(sel.item, state_->skillLevel(core::Skill::Combat))
                            ? sel.item
                            : static_cast<core::ItemId>(core::kItemNone);
    const core::rpg::WeaponDef& w = core::rpg::weaponDef(held);
    atkT_ = w.cooldownSec;
    int dmg = w.damage;
    core::Vec2f off = facingOffset();
    float cx = minePos_.x + off.x * w.reach;
    float cy = minePos_.y + off.y * w.reach;

    // Hit test + knockback are core/mine_combat's math; drops, XP, and
    // the sounds stay here.
    for (size_t i = 0; i < foes_.size();) {
        MineEnemy& e = foes_[i];
        if (core::applyHit(e, cx, cy, dmg) && e.hp <= 0) {
            core::ItemId drop = core::rollFoeDrop(e.kind, rngState_);
            if (drop != core::kItemNone) state_->inventory.add(drop, 1);
            if (e.kind == 5) {
                // The golden spider always pays a little extra ore.
                state_->inventory.add(core::kItemOre, core::kGoldSpiderBonusOre);
                setStatus("The golden spider! +%d Ore", core::kGoldSpiderBonusOre);
            }
            awardXp(core::Skill::Combat, core::foeKillXp(e.kind));
            platform::playSfx(platform::Sfx::Kill);
            foes_.erase(foes_.begin() + static_cast<long>(i));
            continue;
        }
        i++;
    }
}

void WorldScene::doMineAction() {
    core::Vec2f off = facingOffset();
    int fx = static_cast<int>(std::floor(minePos_.x + off.x));
    int fy = static_cast<int>(std::floor(minePos_.y + off.y));
    if (fx < 0 || fy < 0 || fx >= kMineW || fy >= kMineH) return;
    uint8_t cell = mine_[fy][fx];

    if (cell == 3) { // exit portal: up one floor, or out
        if (mineFloor_ <= 1) {
            exitMine("Back to daylight!");
        } else {
            mineFloor_--;
            generateMineFloor();
            setStatus("Climbed up to floor %d", mineFloor_);
            platform::playSfx(platform::Sfx::Ui);
        }
        return;
    }
    if (cell == 2) { // hole down
        mineFloor_++;
        generateMineFloor();
        setStatus("Floor %d...", mineFloor_);
        platform::playSfx(platform::Sfx::Descend);
        return;
    }
    if (cell >= 10) { // ore node
        const core::MineNodeInfo& n = core::kMineNodes[cell - 10];
        if (state_->skillLevel(core::Skill::Mining) < n.levelReq) {
            setStatus("Need Mining Lv %d", n.levelReq);
            platform::playSfx(platform::Sfx::Deny);
            return;
        }
        const core::ItemStack& sel = selectedStack();
        int amount = n.dropCount + (sel.item == core::kItemPickaxe ? 1 : 0);
        state_->inventory.add(n.drop, amount);
        char extra[32] = {0};
        if (n.bonus != core::kItemNone) {
            state_->inventory.add(n.bonus, 1);
            snprintf(extra, sizeof(extra), " +1 %s", core::kItemTable[n.bonus].name);
        }
        if (nextRand() % 100 < 6) {
            state_->inventory.add(core::kItemPotion, 1);
            snprintf(extra, sizeof(extra), " +1 Potion!");
        }
        mine_[fy][fx] = 0;
        awardXp(core::Skill::Mining, n.xp);
        setStatus("+%d %s%s", amount, core::kItemTable[n.drop].name, extra);
        platform::playSfx(platform::Sfx::Mine);
        actionTimer_ = 14;
        return;
    }
    // Standing on the floor's rail run: hop in a minecart and ride it.
    int px = static_cast<int>(std::floor(minePos_.x));
    int py = static_cast<int>(std::floor(minePos_.y));
    if (px >= 0 && py >= 0 && px < kMineW && py < kMineH &&
        (mine_[py][px] == 4 || mine_[py][px] == 5)) {
        auto railTo = [&](int dx, int dy) {
            int x = px + dx, y = py + dy;
            return x >= 0 && y >= 0 && x < kMineW && y < kMineH &&
                   (mine_[y][x] == 4 || mine_[y][x] == 5);
        };
        int fdx = static_cast<int>(off.x), fdy = static_cast<int>(off.y);
        int dx = 0, dy = 0;
        if (railTo(fdx, fdy)) {
            dx = fdx;
            dy = fdy;
        } else {
            static const int kDirs[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (const auto& d : kDirs) {
                if (railTo(d[0], d[1])) {
                    dx = d[0];
                    dy = d[1];
                    break;
                }
            }
        }
        if (dx != 0 || dy != 0) {
            riding_ = true;
            ride_.dirX = dx;
            ride_.dirY = dy;
            ride_.decidedX = px;
            ride_.decidedY = py;
            minePos_ = {static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f};
            state_->facing = dx > 0 ? core::Facing::Right
                             : dx < 0 ? core::Facing::Left
                             : dy < 0 ? core::Facing::Up
                                      : core::Facing::Down;
            setStatus("All aboard! (A or B to hop out)");
            platform::playSfx(platform::Sfx::Ui);
            return;
        }
    }
    // Eating beats swinging at air when hurt and holding food.
    if (tryEat()) return;
    attackSwing();
}

void WorldScene::updateMine(float dt, const platform::InputState& input) {
    if (invulnT_ > 0.0f) invulnT_ -= dt;
    if (atkT_ > 0.0f) atkT_ -= dt;

    // Riding the floor's rail run - same track-following logic as the
    // overworld, on the mine grid. Enemies still act, so it's a joyride
    // THROUGH danger, not around it. wasRiding also swallows the dismount
    // press so it can't trigger an action (and instantly remount).
    bool wasRiding = riding_;
    if (riding_) {
        if (input.actionPressed || input.cancelPressed) {
            riding_ = false;
            setStatus("Hopped out");
        } else {
            // Same core/cart follower as the overworld, answering with
            // the mine grid's rail/cart cells.
            struct RailCtx {
                const uint8_t* cells;
            } rc{&mine_[0][0]};
            core::RailFn railAt = [](const void* pv, int32_t x, int32_t y) -> bool {
                const RailCtx* c = static_cast<const RailCtx*>(pv);
                if (x < 0 || y < 0 || x >= kMineW || y >= kMineH) return false;
                uint8_t k = c->cells[y * kMineW + x];
                return k == core::kMineCellRail || k == core::kMineCellCart;
            };
            switch (core::cartFollow(ride_, &minePos_.x, &minePos_.y, dt, railAt, &rc)) {
                case core::CartStep::Ended:
                    riding_ = false;
                    setStatus("End of the line!");
                    break;
                case core::CartStep::Crossed:
                    state_->facing = ride_.dirX > 0   ? core::Facing::Right
                                     : ride_.dirX < 0 ? core::Facing::Left
                                     : ride_.dirY < 0 ? core::Facing::Up
                                                      : core::Facing::Down;
                    break;
                case core::CartStep::Rolling:
                    break;
            }
            moving_ = true;
        }
    }

    // Movement (same feel as the surface, plus hit-knockback) - the cart
    // drives instead while riding.
    if (!wasRiding) {
        core::Vec2f delta{0.0f, 0.0f};
        switch (input.move) {
            case platform::MoveDir::Up: delta = {0.0f, -1.0f}; state_->facing = core::Facing::Up; break;
            case platform::MoveDir::Down: delta = {0.0f, 1.0f}; state_->facing = core::Facing::Down; break;
            case platform::MoveDir::Left: delta = {-1.0f, 0.0f}; state_->facing = core::Facing::Left; break;
            case platform::MoveDir::Right: delta = {1.0f, 0.0f}; state_->facing = core::Facing::Right; break;
            case platform::MoveDir::None: break;
        }
        // Sprinting works down here too - a joyride past the slimes,
        // trained as Athletics like any dry-land run.
        bool sprinting = sprintReady(input);
        float mineSpeed = kMoveTilesPerSecond * (sprinting ? core::kRunSpeedMul : 1.0f) *
                          survivalTick_.speedMul;
        float mx = delta.x * mineSpeed + pKnockX_;
        float my = delta.y * mineSpeed + pKnockY_;
        float decay = 1.0f - 6.0f * dt;
        if (decay < 0.0f) decay = 0.0f;
        pKnockX_ *= decay;
        pKnockY_ *= decay;
        if (mx != 0.0f && !mineBlocked(minePos_.x + mx * dt, minePos_.y)) minePos_.x += mx * dt;
        if (my != 0.0f && !mineBlocked(minePos_.x, minePos_.y + my * dt)) minePos_.y += my * dt;
        moving_ = std::fabs(mx) + std::fabs(my) > 0.3f;
        sprintTick(sprinting && moving_, false, dt);
    }

    if (input.lPressed) cycleHudTab(-1);
    if (input.rPressed) cycleHudTab(1);
    if (input.touchTapped) {
        switch (hudTab_) {
            case HudTab::Inventory: handleInventoryTap(input.touchX, input.touchY); break;
            case HudTab::Skills: break;
        }
    }
    if (!wasRiding) {
        if (input.actionPressed) doMineAction();
        if (input.cancelPressed) attackSwing();
    }

    // Enemies: brains and motion are core/mine_combat's; the scene
    // answers walkability and takes the hit.
    core::BlockedFn blocked = [](const void* pv, float x, float y) -> bool {
        return static_cast<const WorldScene*>(pv)->mineBlocked(x, y);
    };
    for (MineEnemy& e : foes_) {
        if (core::mineFoeTick(e, dt, minePos_.x, minePos_.y, blocked, this, rngState_)) {
            hurtPlayer(e.x, e.y);
            // Blacking out clears foes_ - bail before touching the vector.
            if (mineFloor_ == 0) return;
        }
    }
}

// Lives here with the executors (not in world_scene_draw.cpp) because it
// IS the decision surface: the same resolver call the buttons run.
void WorldScene::contextPrompts(char* aOut, size_t aN, char* bOut, size_t bN) const {
    aOut[0] = 0;
    bOut[0] = 0;
    // Scene-mode pre-empts (riding / swimming / mid-cast) belong to the
    // update loop, not the tile chain.
    if (riding_) {
        snprintf(aOut, aN, "Hop out");
        return;
    }
    if (swimming_) return;
    if (fishing_.state == 2) {
        snprintf(aOut, aN, "Reel it in!");
        return;
    }
    if (fishing_.state == 1) {
        snprintf(aOut, aN, "Wait for it...");
        return;
    }

    // Everything else is THE resolver's decision (core/actions) - the
    // exact same call doContextualAction/doDigAction execute, so these
    // labels cannot promise anything the buttons won't do.
    core::Vec2f off = facingOffset();
    int32_t tx = static_cast<int32_t>(std::floor(state_->playerPos.x + off.x));
    int32_t ty = static_cast<int32_t>(std::floor(state_->playerPos.y + off.y));
    int64_t now = core::nowSeconds();

    core::actionLabelB(core::resolveActionB(buildActionCtxB(tx, ty)), bOut, bN);
    const core::ActionCtxA ctx = buildActionCtxA(tx, ty, now);
    core::actionLabelA(core::resolveActionA(ctx), ctx, aOut, aN);
}

} // namespace scenes
