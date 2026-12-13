#include "core/mine_combat.h"

#include <cmath>

#include "core/balance.h"

namespace core {

static uint32_t xorshift32(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

bool mineFoeTick(MineFoe& e, float dt, float playerX, float playerY, BlockedFn blocked,
                 const void* ctx, uint32_t& rngState) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

    if (e.hurtT > 0.0f) e.hurtT -= dt;
    float pdx = playerX - e.x;
    float pdy = playerY - e.y;
    float pdist = std::sqrt(pdx * pdx + pdy * pdy);

    if (e.kind == 0 || e.kind == 3 || e.kind == 5) {
        // Walkers move in bursts: slimes hop at the player; spiders
        // scuttle in quicker, shorter dashes; the golden spider scuttles
        // AWAY once you get close - catch it in a corner.
        bool spider = e.kind != 0;
        e.aiT -= dt;
        if (e.hopping) {
            if (e.aiT <= 0.0f) {
                e.hopping = false;
                e.aiT = spider ? 0.3f + static_cast<float>(rnd() % 6) / 10.0f
                               : 0.6f + static_cast<float>(rnd() % 15) / 10.0f;
                e.vx = e.vy = 0.0f;
            }
        } else if (e.aiT <= 0.0f) {
            e.hopping = true;
            e.aiT = spider ? 0.35f : 0.5f;
            float tx, ty;
            if (pdist < 6.0f && pdist > 0.01f) {
                float away = (e.kind == 5 && pdist < 4.0f) ? -1.0f : 1.0f;
                tx = away * pdx / pdist;
                ty = away * pdy / pdist;
            } else {
                float ang = static_cast<float>(rnd() % 628) / 100.0f;
                tx = std::cos(ang);
                ty = std::sin(ang);
            }
            float sp = e.kind == 0 ? 2.4f : 3.4f;
            e.vx = tx * sp;
            e.vy = ty * sp;
        }
    } else if (e.kind == 4) { // ghost: a slow, steady drift through rock
        if (pdist > 0.2f) {
            e.vx += (pdx / pdist) * 2.0f * dt;
            e.vy += (pdy / pdist) * 2.0f * dt;
        }
        float mag = std::sqrt(e.vx * e.vx + e.vy * e.vy);
        if (mag > 1.6f) {
            e.vx *= 1.6f / mag;
            e.vy *= 1.6f / mag;
        }
        e.aiT += dt;
    } else { // bats: constant swoop, ignore rocks (small ones are quick)
        float sp = e.kind == 2 ? 3.7f : 2.6f;
        if (pdist > 0.2f) {
            e.vx += (pdx / pdist) * 5.0f * dt;
            e.vy += (pdy / pdist) * 5.0f * dt;
        }
        float mag = std::sqrt(e.vx * e.vx + e.vy * e.vy);
        if (mag > sp) {
            e.vx *= sp / mag;
            e.vy *= sp / mag;
        }
        e.aiT += dt;
    }

    float nx = e.x + e.vx * dt;
    float ny = e.y + e.vy * dt;
    if (e.kind == 1 || e.kind == 4) { // bats/ghosts pass over rock, stay in bounds
        if (nx > 1.2f && nx < kMineW - 1.2f) e.x = nx;
        if (ny > 1.2f && ny < kMineH - 1.2f) e.y = ny;
    } else {
        if (!blocked(ctx, nx, e.y)) e.x = nx;
        else e.vx = 0.0f;
        if (!blocked(ctx, e.x, ny)) e.y = ny;
        else e.vy = 0.0f;
    }

    return pdist < 0.55f;
}

bool applyHit(MineFoe& e, float cx, float cy, int dmg) {
    float dx = e.x - cx;
    float dy = e.y - cy;
    if (dx * dx + dy * dy >= 0.95f) return false;
    e.hp -= dmg;
    e.hurtT = 0.18f;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len > 0.01f) {
        e.vx = dx / len * 7.0f;
        e.vy = dy / len * 7.0f;
    }
    return true;
}

ItemId rollFoeDrop(uint8_t kind, uint32_t& rngState) {
    uint32_t r = xorshift32(rngState) % 100;
    if (kind == 0) { // slimes always pay out
        if (r < 12) return kItemPotion;
        if (r < 45) return kItemCoal;
        return kItemStone;
    }
    if (kind == 1) return r < 25 ? kItemMushroom : kItemNone;
    if (kind == 3) return static_cast<int>(r) < kSpiderSilkPct ? kItemSilk : kItemNone;
    if (kind == 4) return static_cast<int>(r) < kGhostCandyPct ? kItemCandy : kItemNone;
    if (kind == 5) return static_cast<int>(r) < kGoldSpiderPotionPct ? kItemPotion : kItemOre;
    return r < 40 ? kItemCoal : kItemNone; // small bat
}

int foeKillXp(uint8_t kind) {
    switch (kind) {
        case 0: return kXpKillSlime;
        case 3: return kXpKillSpider;
        case 4: return kXpKillGhost;
        case 5: return kXpKillGoldSpider;
        default: return kXpKillBat;
    }
}

int healValueOf(ItemId item) {
    switch (item) {
        case kItemBerries: return 1;
        case kItemMushroom: return 1;
        case kItemApple:
        case kItemOrange:
        case kItemPear:
        case kItemPeach: return 2;
        case kItemEgg: return 1;
        case kItemMilk: return 2;
        case kItemHoney: return 3;
        case kItemFishSmall:
        case kItemShrimp:
        case kItemClownfish:
        case kItemSnail: return 2;
        case kItemFishMed:
        case kItemCrab:
        case kItemSeahorse:
        case kItemOctopus: return 3;
        case kItemFishBig:
        case kItemLobster:
        case kItemRay:
        case kItemTurtle: return 4;
        case kItemCorn: return 2;
        case kItemPotion: return 4;
        case kItemLettuce:
        case kItemRadish:
        case kItemCucumber:
        case kItemCauliflower:
        case kItemBeetroot:
        case kItemEggplant: return 1;
        case kItemStarfruit: return 3;
        case kItemCandy: return 1;
        case kItemPumpkinPie: return 4;
        case kItemCandyCane: return kHealCandyCane;
        case kItemGingerbread: return kHealGingerbread;
        case kItemCocoa: return kHealCocoa;
        default: return 0;
    }
}

} // namespace core
