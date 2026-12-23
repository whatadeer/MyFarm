// Developer console for the raylib build - playtesting shortcuts, reached
// from the browser's JS console (never from the game UI):
//
//   Module.ccall('myfarm_dev', 'string', ['string'], ['tp 40 -200'])
//
//   tp X Y            teleport the player to tile (X, Y)
//   give NAME [N]     add N (default 1) of an item, by its display name
//   skill NAME LVL    set a skill's level (by name, e.g. "Logging")
//   time SECS         fast-forward the world clock (crops, regrowth, night)
//   where             print the player's tile and the biome there
//   yard              jump to the nearest graveyard (Fall biome)
//   spawn KIND [VAR]  a wild critter beside you (12 mouse, 13 ghost, ...)
//   mine FLOOR        straight down to a mine floor
//   tile X Y PLACED [TIER] [TERRAIN]  clear a tile and set its Placed number (20 Cottage,
//                     21 Hut, 22 Manor, 0 clear), decoTier and Terrain number
//                     (0 grass, 1 dirt, 4 path, 5 floor) - for staging shots
//   pond              stand on the nearest open-water shore, facing it
//   find DECO [TIER] [BIOME]  stand facing the nearest ready node of that
//                     Decoration number (1 tree, 2 rock, ...), optionally
//                     of one tier and/or biome number
//
// It edits GameState directly - the same fields a save file holds - so
// nothing here bypasses or forks game rules.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/shrine_sites.h"
#include "core/balance.h"
#include "core/chunk.h"
#include "core/clock.h"
#include "core/game_state.h"
#include "core/item_db.h"
#include "core/skills.h"
#include "core/tile.h"
#include "scenes/world_scene.h"
#include <cstdlib>

namespace platform::rl {
core::GameState* devState();
}

namespace {

bool iequals(const char* a, const char* b) {
    for (; *a && *b; a++, b++)
        if ((*a | 0x20) != (*b | 0x20)) return false;
    return *a == *b;
}

std::string gReply;

} // namespace

extern "C" const char* myfarm_dev(const char* cmd) {
    core::GameState* st = platform::rl::devState();
    if (!st) return "no game running";
    char verb[16] = {0}, arg[64] = {0};
    int n = 0, v = 0;
    double x = 0, y = 0;
    char buf[512];

    if (std::sscanf(cmd, "tp %lf %lf", &x, &y) == 2) {
        st->playerPos.x = static_cast<float>(x) + 0.5f;
        st->playerPos.y = static_cast<float>(y) + 0.5f;
        std::snprintf(buf, sizeof(buf), "teleported to %.0f,%.0f", x, y);
    } else if (std::sscanf(cmd, "give %63[^0-9] %d", arg, &n) >= 1) {
        if (n <= 0) n = 1;
        size_t len = std::strlen(arg);
        while (len && arg[len - 1] == ' ') arg[--len] = 0;
        int found = -1;
        for (int i = 0; i < core::kItemCount; i++)
            if (core::kItemTable[i].name && iequals(core::kItemTable[i].name, arg)) found = i;
        if (found < 0) {
            std::snprintf(buf, sizeof(buf), "no item named '%s'", arg);
        } else {
            st->inventory.add(static_cast<core::ItemId>(found), n);
            std::snprintf(buf, sizeof(buf), "gave %d %s", n, core::kItemTable[found].name);
        }
    } else if (std::sscanf(cmd, "skill %15s %d", verb, &n) == 2) {
        int found = -1;
        for (int i = 0; i < core::kSkillCount; i++)
            if (iequals(core::kSkillNames[i], verb)) found = i;
        if (found < 0) {
            std::snprintf(buf, sizeof(buf), "no skill named '%s'", verb);
        } else {
            uint32_t xp = 0;
            for (int l = 1; l < n; l++) xp += core::xpToNext(l);
            st->skillXp[found] = xp;
            std::snprintf(buf, sizeof(buf), "%s -> level %d", core::kSkillNames[found], core::levelForXp(xp));
        }
    } else if (std::sscanf(cmd, "time %lf", &x) == 1) {
        st->clockOffset += static_cast<int64_t>(x);
        core::setClockOffset(st->clockOffset);
        std::snprintf(buf, sizeof(buf), "clock offset now %lld s", static_cast<long long>(st->clockOffset));
    } else if (std::strncmp(cmd, "find", 4) == 0) {
        int deco = 0, tier = -1, biome = -1;
        std::sscanf(cmd, "find %d %d %d", &deco, &tier, &biome);
        int32_t px = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(st->playerPos.y));
        bool done = false;
        std::snprintf(buf, sizeof(buf), "none within 80 tiles");
        for (int r = 1; r <= 80 && !done; r++) {
            for (int32_t ty = py - r; ty <= py + r && !done; ty++) {
                for (int32_t tx = px - r; tx <= px + r && !done; tx++) {
                    if (std::abs(tx - px) != r && std::abs(ty - py) != r) continue;
                    const core::Tile& t = st->world.tileAt(tx, ty);
                    if (static_cast<int>(t.decoration) != deco || t.depleted) continue;
                    if (tier >= 0 && t.decoTier != tier) continue;
                    if (biome >= 0 && static_cast<int>(core::biomeAt(st->worldSeed, tx, ty)) != biome) continue;
                    if (core::blocksMovement(st->world.tileAt(tx, ty + 1))) continue;
                    st->playerPos.x = static_cast<float>(tx) + 0.5f;
                    st->playerPos.y = static_cast<float>(ty + 1) + 0.5f;
                    st->facing = core::Facing::Up;
                    std::snprintf(buf, sizeof(buf), "facing node at %d,%d", tx, ty);
                    done = true;
                }
            }
        }
    } else if (std::sscanf(cmd, "spawn %d %d", &n, &v) >= 1 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene::devInstance()->devSpawnWild(static_cast<uint8_t>(n), static_cast<uint8_t>(v));
        std::snprintf(buf, sizeof(buf), "spawned wild kind %d", n);
    } else if (std::sscanf(cmd, "mine %d", &n) == 1 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene::devInstance()->devEnterMine(n);
        std::snprintf(buf, sizeof(buf), "mine floor %d", n);
    } else if (std::sscanf(cmd, "shrine %d", &n) == 1) {
        // Stand in front of a school's shrine (0 Bloom, 1 Frost, 2 Ember, 3 Hollow).
        core::rpg::ShrineSite s = core::rpg::shrineSite(st->worldSeed, static_cast<core::rpg::School>(n & 3));
        if (scenes::WorldScene::devInstance()) scenes::WorldScene::devInstance()->devStampShrines();
        st->playerPos.x = static_cast<float>(s.x) + 0.5f;
        st->playerPos.y = static_cast<float>(s.y + 1) + 0.5f;
        st->facing = core::Facing::Up;
        std::snprintf(buf, sizeof(buf), "facing shrine %d at %d,%d", n & 3, s.x, s.y);
    } else if (std::sscanf(cmd, "ghost %d", &n) == 1 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene::devInstance()->devSpawnNight(true, n);
        std::snprintf(buf, sizeof(buf), "ghost kind %d", n);
    } else if (std::sscanf(cmd, "foe %d", &n) == 1 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene::devInstance()->devSpawnNight(false, n);
        std::snprintf(buf, sizeof(buf), "night foe kind %d", n);
    } else if (std::sscanf(cmd, "vitals %d %lf %lf", &n, &x, &y) == 3) {
        // Set hp, fullness and warmth directly (test setups).
        st->hp = static_cast<uint8_t>(n < 0 ? 0 : n);
        st->survival.fullness = static_cast<float>(x);
        st->survival.warmth = static_cast<float>(y);
        std::snprintf(buf, sizeof(buf), "hp %d fullness %.0f warmth %.0f", n, x, y);
    } else if (std::strncmp(cmd, "rpg", 3) == 0) {
        std::snprintf(buf, sizeof(buf), "hp %d fullness %.1f warmth %.1f sap %.1f spirits %d schools %d bosses %d recipes %llx",
                      st->hp, st->survival.fullness, st->survival.warmth, st->magic.sap,
                      static_cast<int>(st->village.spirits.size()), st->magic.schoolsUnlocked,
                      st->magic.bossesDefeated, static_cast<unsigned long long>(st->village.taughtRecipes));
    } else if (std::sscanf(cmd, "clear %d", &n) == 1) {
        // Wipe decorations and placed things around the player (test setups).
        int32_t px = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(st->playerPos.y));
        if (n < 1) n = 1;
        if (n > 20) n = 20;
        for (int32_t ty = py - n; ty <= py + n; ty++) {
            for (int32_t tx = px - n; tx <= px + n; tx++) {
                core::Tile& t = st->world.tileAt(tx, ty);
                t.decoration = core::Decoration::None;
                t.placed = core::Placed::None;
                if (t.terrain == core::Terrain::Water) t.terrain = core::Terrain::Grass;
                st->world.markDirty(tx, ty);
            }
        }
        std::snprintf(buf, sizeof(buf), "cleared radius %d", n);
    } else if (std::strncmp(cmd, "tile ", 5) == 0) {
        int tx = 0, ty = 0, placed = 0, tier = -1, terrain = -1;
        if (std::sscanf(cmd, "tile %d %d %d %d %d", &tx, &ty, &placed, &tier, &terrain) >= 3) {
            core::Tile& t = st->world.tileAt(tx, ty);
            t.placed = static_cast<core::Placed>(placed);
            t.decoration = core::Decoration::None; // a clean stage
            if (tier >= 0) t.decoTier = static_cast<uint8_t>(tier);
            if (terrain >= 0) t.terrain = static_cast<core::Terrain>(terrain);
            st->world.markDirty(tx, ty);
            std::snprintf(buf, sizeof(buf), "tile %d,%d placed=%d tier=%d terrain=%d", tx, ty,
                          placed, t.decoTier, static_cast<int>(t.terrain));
        } else {
            std::snprintf(buf, sizeof(buf), "usage: tile X Y PLACED [TIER] [TERRAIN]");
        }
    } else if (std::sscanf(cmd, "mtp %d %d", &n, &v) == 2 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene::devInstance()->devMineTeleport(n, v);
        std::snprintf(buf, sizeof(buf), "mine cell %d,%d", n, v);
    } else if (std::sscanf(cmd, "mfind %d", &n) == 1 && scenes::WorldScene::devInstance()) {
        int fx = 0, fy = 0;
        if (scenes::WorldScene::devInstance()->devMineFind(n, &fx, &fy)) {
            std::snprintf(buf, sizeof(buf), "%d %d", fx, fy);
        } else {
            std::snprintf(buf, sizeof(buf), "none");
        }
    } else if (std::strncmp(cmd, "yard", 4) == 0) {
        // Jump to the nearest graveyard's walkway (Fall biome).
        int32_t px = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(st->playerPos.y));
        std::snprintf(buf, sizeof(buf), "no graveyard within 200 tiles");
        bool done = false;
        for (int r = 0; r <= 200 && !done; r++) {
            for (int32_t ty = py - r; ty <= py + r && !done; ty++) {
                for (int32_t tx = px - r; tx <= px + r && !done; tx++) {
                    if (std::abs(tx - px) != r && std::abs(ty - py) != r) continue;
                    if (core::graveyardAt(st->worldSeed, tx, ty) != core::kYardWalkLeft) continue;
                    st->playerPos.x = static_cast<float>(tx + 4) + 0.5f;
                    st->playerPos.y = static_cast<float>(ty) + 0.5f;
                    std::snprintf(buf, sizeof(buf), "graveyard walk at %d,%d", tx, ty);
                    done = true;
                }
            }
        }
    } else if (std::strncmp(cmd, "ranch", 5) == 0) {
        // A coop with two grown hens and a full beehive, 4 tiles east.
        int32_t x = static_cast<int32_t>(std::floor(st->playerPos.x)) + 4;
        int32_t y = static_cast<int32_t>(std::floor(st->playerPos.y));
        st->world.tileAt(x, y).placed = core::Placed::Coop;
        st->world.markDirty(x, y);
        for (int i = 0; i < 2; i++) {
            core::TamedAnimal a;
            a.homeX = x;
            a.homeY = y;
            st->animals.push_back(a); // tamedAt/lastCollectedAt 0: grown, due
        }
        st->world.tileAt(x, y + 3).placed = core::Placed::Beehive;
        st->world.markDirty(x, y + 3);
        core::HiveData h;
        h.x = x;
        h.y = y + 3;
        st->hives.push_back(h);
        std::snprintf(buf, sizeof(buf), "coop at %d,%d, hive at %d,%d", x, y, x, y + 3);
    } else if (std::strncmp(cmd, "piles", 5) == 0) {
        // Ground piles within 12 tiles of you: "item x count @dx,dy".
        std::string out;
        for (const core::GroundItem& g : st->groundItems) {
            float dx = static_cast<float>(g.x) + 0.5f - st->playerPos.x;
            float dy = static_cast<float>(g.y) + 0.5f - st->playerPos.y;
            if (std::fabs(dx) > 12.0f || std::fabs(dy) > 12.0f) continue;
            char one[96];
            std::snprintf(one, sizeof(one), "%s x%d @%d,%d; ", core::kItemTable[g.item].name,
                          g.count, g.x, g.y);
            out += one;
        }
        std::snprintf(buf, sizeof(buf), "%s", out.empty() ? "no piles nearby" : out.c_str());
    } else if (std::sscanf(cmd, "clones %d %d", &n, &v) == 2) {
        // A crew of N clones on task V, spread over a grid around you
        // (every G tiles, default 6), each with its own work spot - for
        // benchmarking towns.
        int gap = 6;
        std::sscanf(cmd, "clones %*d %*d %d", &gap);
        if (gap < 1) gap = 1;
        int side = 1;
        while (side * side < n) side++;
        int made = 0;
        for (int i = 0; i < n && static_cast<int>(st->clones.size()) < core::kMaxClones; i++) {
            core::CloneData c;
            c.pos = {st->playerPos.x + static_cast<float>((i % side) * gap - side * gap / 2),
                     st->playerPos.y + static_cast<float>((i / side) * gap - side * gap / 2)};
            c.home = c.pos;
            c.task = static_cast<uint8_t>(v < 0 || v > 7 ? 0 : v);
            c.lastTick = core::nowSeconds();
            st->clones.push_back(c);
            made++;
        }
        std::snprintf(buf, sizeof(buf), "+%d clones on task %d (%d total)", made, v,
                      static_cast<int>(st->clones.size()));
    } else if (std::sscanf(cmd, "clone %d", &n) == 1) {
        // A clone right beside you, on task N, working around here.
        core::CloneData c;
        c.pos = {st->playerPos.x + 1.0f, st->playerPos.y};
        c.home = c.pos;
        c.task = static_cast<uint8_t>(n < 0 || n > 7 ? 0 : n);
        c.lastTick = core::nowSeconds();
        st->clones.push_back(c);
        std::snprintf(buf, sizeof(buf), "clone #%d on task %d", static_cast<int>(st->clones.size()), c.task);
    } else if (std::strncmp(cmd, "perf", 4) == 0 && scenes::WorldScene::devInstance()) {
        scenes::WorldScene* ws = scenes::WorldScene::devInstance();
        std::snprintf(buf, sizeof(buf),
                      "%d clones: %.3f ms/frame avg, %.3f ms peak; last catch-up %d jobs in %.1f ms",
                      static_cast<int>(st->clones.size()), ws->clonePerfMs_, ws->clonePerfPeakMs_,
                      ws->cloneLastCatchUp_, ws->cloneLastCatchUpMs_);
        ws->clonePerfPeakMs_ = 0.0;
    } else if (std::strncmp(cmd, "lake", 4) == 0) {
        // Stand on the nearest dry tile beside open water.
        int32_t px = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(st->playerPos.y));
        std::snprintf(buf, sizeof(buf), "no water within 200 tiles");
        bool done = false;
        for (int r = 1; r <= 200 && !done; r++) {
            for (int32_t ty = py - r; ty <= py + r && !done; ty++) {
                for (int32_t tx = px - r; tx <= px + r && !done; tx++) {
                    if (std::abs(tx - px) != r && std::abs(ty - py) != r) continue;
                    if (st->world.tileAt(tx, ty).terrain != core::Terrain::Water) continue;
                    const core::Tile& land = st->world.tileAt(tx, ty + 1);
                    if (land.terrain == core::Terrain::Water || land.decoration != core::Decoration::None) continue;
                    st->playerPos.x = static_cast<float>(tx) + 0.5f;
                    st->playerPos.y = static_cast<float>(ty + 1) + 0.5f;
                    std::snprintf(buf, sizeof(buf), "shore at %d,%d", tx, ty + 1);
                    done = true;
                }
            }
        }
    } else if (std::strncmp(cmd, "pond", 4) == 0) {
        // Stand on the shore of the nearest open (unfrozen) water.
        int32_t px = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t py = static_cast<int32_t>(std::floor(st->playerPos.y));
        std::snprintf(buf, sizeof(buf), "no pond within 200 tiles");
        bool done = false;
        for (int r = 0; r <= 200 && !done; r++) {
            for (int32_t ty = py - r; ty <= py + r && !done; ty++) {
                for (int32_t tx = px - r; tx <= px + r && !done; tx++) {
                    if (std::abs(tx - px) != r && std::abs(ty - py) != r) continue;
                    if (st->world.tileAt(tx, ty).terrain != core::Terrain::Water) continue;
                    if (core::biomeAt(st->worldSeed, tx, ty) == core::Biome::Snow) continue;
                    if (st->world.tileAt(tx - 1, ty).terrain == core::Terrain::Water) continue;
                    if (core::blocksMovement(st->world.tileAt(tx - 1, ty))) continue;
                    st->playerPos.x = static_cast<float>(tx - 1) + 0.5f;
                    st->playerPos.y = static_cast<float>(ty) + 0.5f;
                    st->facing = core::Facing::Right; // looking out over the water
                    std::snprintf(buf, sizeof(buf), "shore at %d,%d", tx - 1, ty);
                    done = true;
                }
            }
        }
    } else if (std::strncmp(cmd, "where", 5) == 0) {
        int32_t tx = static_cast<int32_t>(std::floor(st->playerPos.x));
        int32_t ty = static_cast<int32_t>(std::floor(st->playerPos.y));
        static const char* kBiomeNames[core::kBiomeCount] = {"meadow", "birch", "cherry",
                                                              "pine",   "snow",  "fall"};
        int b = static_cast<int>(core::biomeAt(st->worldSeed, tx, ty));
        std::snprintf(buf, sizeof(buf), "tile %d,%d biome %d (%s)", tx, ty, b, kBiomeNames[b]);
    } else {
        std::snprintf(buf, sizeof(buf), "commands: tp X Y | give NAME [N] | skill NAME LVL | time SECS | where | yard | find D [T] [B] | spawn K [V] | mine F | clone T | clones N T [G] | perf | lake | piles | ranch | clear R | vitals HP FULL WARM | shrine N | ghost K | foe K | rpg");
    }
    gReply = buf;
    return gReply.c_str();
}
