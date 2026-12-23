#include "core/survival.h"

namespace core {
namespace rpg {

namespace {

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float decay(float t, float dt) { return t > dt ? t - dt : 0.0f; }

constexpr Consumable food(ItemId item, int fullness, int heal, int warmedSec = 0) {
    return Consumable{item,  static_cast<int16_t>(fullness), static_cast<int8_t>(heal),
                      static_cast<int16_t>(warmedSec), false, false, 0, false, false, false,
                      false, false, false};
}
constexpr Consumable potion(ItemId item, int heal) {
    return Consumable{item,  0,     static_cast<int8_t>(heal), 0,     false, false, 0,
                      false, false, false, false, false, false};
}

// Raw foods keep the heal values mine_combat.cpp's healValueOf already
// gives them (so nothing gets worse at merge), plus a Fullness value.
// Cooked dishes are the efficient way to eat.

const Consumable kFoods[] = {
    // Raw: forage, fruit, animal products
    food(kItemBerries, 6, 1),
    food(kItemMushroom, 4, 1),
    food(kItemApple, 12, 2),
    food(kItemOrange, 12, 2),
    food(kItemPear, 12, 2),
    food(kItemPeach, 12, 2),
    food(kItemEgg, 6, 1),
    food(kItemMilk, 10, 2),
    food(kItemHoney, 8, 3),
    // Raw: crops (wheat and sunflower aren't eaten raw)
    food(kItemCarrot, 8, 0),
    food(kItemTurnip, 8, 0),
    food(kItemTomato, 10, 0),
    food(kItemPumpkin, 15, 0),
    food(kItemCauliflower, 10, 1),
    food(kItemEggplant, 10, 1),
    food(kItemLettuce, 6, 1),
    food(kItemRadish, 6, 1),
    food(kItemBeetroot, 8, 1),
    food(kItemStarfruit, 20, 3),
    food(kItemCucumber, 8, 1),
    food(kItemCorn, 10, 2),
    // Raw: sea life
    food(kItemFishSmall, 8, 2),
    food(kItemShrimp, 6, 2),
    food(kItemClownfish, 6, 2),
    food(kItemSnail, 4, 2),
    food(kItemFishMed, 12, 3),
    food(kItemCrab, 10, 3),
    food(kItemSeahorse, 8, 3),
    food(kItemOctopus, 12, 3),
    food(kItemFishBig, 18, 4),
    food(kItemLobster, 16, 4),
    food(kItemRay, 14, 4),
    food(kItemTurtle, 16, 4),
    // Cooked dishes (recipes.cpp)
    food(kRpgRoastMinnow, 25, 2),
    food(kRpgToastedMushroom, 20, 1),
    food(kRpgFriedEgg, 20, 1),
    food(kRpgHoneyTea, 15, 1, 480),
    food(kRpgBerryTart, 35, 2),
    food(kRpgBread, 40, 1),
    food(kRpgVeggieSoup, 45, 2, 300),
    food(kRpgFishStew, 60, 3, 300),
    food(kRpgPancakes, 55, 2),
    food(kRpgGardenSalad, 50, 3),
    food(kRpgPumpkinSoup, 60, 3, 420),
    food(kRpgCauliflowerGratin, 55, 3),
    food(kRpgFruitBowl, 60, 3),
    food(kRpgSeafoodPlatter, 80, 4),
    food(kRpgStarfruitGlaze, 70, 5),
    food(kRpgHearthFeast, 100, 6, 900),
    food(kRpgTruffleOmelette, 50, 3),
    food(kRpgSeaChowder, 70, 4, 300),
    // Raw: the new forage
    food(kRpgTruffle, 6, 1),
    // Seasonal treats (heal values as in healValueOf)
    food(kItemCandy, 4, 1),
    food(kItemPumpkinPie, 35, 4),
    food(kItemCandyCane, 4, kHealCandyCane),
    food(kItemGingerbread, 30, kHealGingerbread),
    food(kItemCocoa, 15, kHealCocoa),
};

Consumable makePotions(int which) {
    Consumable c = potion(kItemNone, 0);
    switch (which) {
        case 0: c = potion(kItemPotion, 4); break;
        case 1: c = potion(kRpgStaminaTonic, 0); c.staminaRefill = true; c.staminaTonic = true; break;
        case 2: c = potion(kRpgWarmingBrew, 0); c.warmthRefill = true;
                c.warmedSec = static_cast<int16_t>(kWarmingBrewSec); break;
        case 3: c = potion(kRpgSapTincture, 0);
                c.sapRestore = static_cast<int16_t>(kSapTinctureRestore); break;
        case 4: c = potion(kRpgIronskinElixir, 0); c.ironskin = true; break;
        case 5: c = potion(kRpgSwiftfootDraught, 0); c.swiftfoot = true; break;
        case 6: c = potion(kRpgNightWard, 0); c.nightWard = true; break;
        case 7: c = potion(kRpgGreaterHealing, -1); break;
        case 8: c = potion(kRpgElixirOfReturn, 0); c.returnCharm = true; break;
        case 9: c = potion(kRpgPhilosophersSap, 0); c.maxSapBonus = true; break;
    }
    return c;
}
const Consumable kPotions[] = {
    makePotions(0), makePotions(1), makePotions(2), makePotions(3), makePotions(4),
    makePotions(5), makePotions(6), makePotions(7), makePotions(8), makePotions(9),
};

const NightFoeDef kNightFoes[kNightFoeKinds] = {
    {"Wisp", 4, 1, 1.5f, kXpKillWisp, 0.0f},
    {"Shade", 6, 1, 1.8f, kXpKillShade, 0.0f},
    {"Frostling", 8, 2, 1.4f, kXpKillFrostling, 10.0f},
    {"Gravewalker", 10, 2, 1.1f, kXpKillGravewalker, 0.0f},
};

} // namespace

float ambientCold(const Environment& env, bool wet) {
    if (env.indoors || env.inMine) return 0.0f;
    const ColdRate& r = kAmbientCold[static_cast<int>(env.climate)];
    float d = clampf(env.darkness, 0.0f, 1.0f);
    float cold = r.day + (r.night - r.day) * d;
    if (env.raining) cold += env.climate == Climate::Snow ? kSnowfallCold : kRainCold;
    if (wet) cold += kWetCold;
    return cold;
}

float heatGain(const Environment& env) {
    float heat = 0.0f;
    if (env.nearCampfire) heat += kCampfireHeatPerSec;
    if (env.nearLamp) heat += kLampHeatPerSec;
    if (env.indoors) heat += kIndoorHeatPerSec;
    return heat;
}

SurvivalTick tickSurvival(SurvivalState& s, const Environment& env, float dt) {
    SurvivalTick out;
    if (dt <= 0.0f) dt = 0.0f;

    // Buffs run down; swimming keeps you wet.
    s.warmedSec = decay(s.warmedSec, dt);
    s.chillWardSec = decay(s.chillWardSec, dt);
    s.staminaTonicSec = decay(s.staminaTonicSec, dt);
    s.ironskinSec = decay(s.ironskinSec, dt);
    s.swiftSec = decay(s.swiftSec, dt);
    s.nightWardSec = decay(s.nightWardSec, dt);
    s.preserveSec = decay(s.preserveSec, dt);
    s.wetSec = env.swimming ? kWetLingerSec : decay(s.wetSec, dt);

    // Hunger.
    float hungerMul = 1.0f;
    if (env.sprinting) hungerMul *= kSprintHungerMul;
    if (env.swimming) hungerMul *= kSwimHungerMul;
    if (s.warmth < kChilledBelow) hungerMul *= kChilledHungerMul;
    s.fullness = clampf(s.fullness - kFullnessDrainPerSec * hungerMul * dt, 0.0f, kFullnessMax);

    // Warmth.
    float base = ambientCold(env, s.wetSec > 0.0f);
    float cold = base;
    float ins = clampf(env.insulation, 0.0f, kInsulationCap);
    cold *= 1.0f - ins;
    if (s.warmedSec > 0.0f) cold *= kWarmedColdMul;
    if (s.chillWardSec > 0.0f) cold = 0.0f;
    float heat = heatGain(env);
    if (base <= 0.0f) heat += kWarmthRecoverPerSec;
    s.warmth = clampf(s.warmth + (heat - cold) * dt, 0.0f, kWarmthMax);

    // Flags.
    out.starving = s.fullness <= 0.0f;
    out.hungry = s.fullness < kHungryBelow;
    out.wellFed = s.fullness >= kWellFedAtLeast;
    out.freezing = s.warmth <= 0.0f;
    out.chilled = s.warmth < kChilledBelow;

    // HP: starving and freezing hurt on slow ticks; a fed body heals.
    if (out.starving) {
        s.starveT += dt;
        while (s.starveT >= kStarveHpEverySec) {
            s.starveT -= kStarveHpEverySec;
            out.hpDelta--;
        }
    } else {
        s.starveT = 0.0f;
    }
    if (out.freezing) {
        s.freezeT += dt;
        while (s.freezeT >= kFreezeHpEverySec) {
            s.freezeT -= kFreezeHpEverySec;
            out.hpDelta--;
        }
    } else {
        s.freezeT = 0.0f;
    }
    float period = 0.0f;
    if (!out.starving && !out.freezing) {
        if (s.fullness >= kWellFedAtLeast) period = kWellFedRegenEverySec;
        else if (s.fullness >= kRegenFedAtLeast) period = kRegenHpEverySec;
    }
    if (period > 0.0f) {
        s.regenT += dt;
        while (s.regenT >= period) {
            s.regenT -= period;
            out.hpDelta++;
        }
    } else {
        s.regenT = 0.0f;
    }

    // Multipliers.
    if (out.hungry) out.staminaRegenMul *= kHungryStaminaMul;
    if (out.chilled) out.staminaRegenMul *= kChilledStaminaMul;
    if (out.wellFed && !out.chilled) out.staminaRegenMul *= kWellFedStaminaMul;
    if (s.staminaTonicSec > 0.0f) out.staminaRegenMul *= kStaminaTonicRegenMul;
    if (out.freezing) out.speedMul *= kFreezingSpeedMul;
    if (s.swiftSec > 0.0f) out.speedMul *= kSwiftfootSpeedMul;
    return out;
}

void applySleep(SurvivalState& s) {
    s.fullness = clampf(s.fullness - kSleepFullnessCost, 0.0f, kFullnessMax);
    s.warmth = kWarmthMax;
    s.wetSec = 0.0f;
}

const Consumable* consumableOf(ItemId item) {
    if (item == kItemNone) return nullptr;
    for (const Consumable& c : kFoods)
        if (c.item == item) return &c;
    for (const Consumable& c : kPotions)
        if (c.item == item) return &c;
    return nullptr;
}

namespace {
bool isDish(ItemId item) {
    return (item >= kRpgRoastMinnow && item <= kRpgHearthFeast) || item == kRpgTruffleOmelette ||
           item == kRpgSeaChowder;
}
bool isPotion(ItemId item) {
    return item == kItemPotion || (item >= kRpgStaminaTonic && item <= kRpgPhilosophersSap);
}
void extend(float& timer, float sec) {
    if (sec > timer) timer = sec;
}
} // namespace

void castPreserve(SurvivalState& s, int pct) {
    s.preserveSec = kPreserveWindowSec;
    s.preservePct = static_cast<uint16_t>(pct < 100 ? 100 : pct);
}

ConsumeResult consume(SurvivalState& s, ItemId item, int maxHp, ConsumeMods mods) {
    ConsumeResult r;
    const Consumable* c = consumableOf(item);
    if (!c) return r;
    r.ok = true;
    float fullness = c->fullness;
    if (mods.heartyMeals && isDish(item)) fullness = fullness * kHeartyFullnessPct / 100.0f;
    s.fullness = clampf(s.fullness + fullness, 0.0f, kFullnessMax);
    r.heal = c->heal < 0 ? maxHp : c->heal;
    float mul = 1.0f;
    if (mods.distilling && isPotion(item)) mul *= kDistillingBuffPct / 100.0f;
    if (s.preserveSec > 0.0f) mul *= s.preservePct / 100.0f;
    if (c->warmedSec > 0) extend(s.warmedSec, c->warmedSec * mul);
    if (c->warmthRefill) s.warmth = kWarmthMax;
    if (c->staminaTonic) extend(s.staminaTonicSec, kStaminaTonicSec * mul);
    if (c->ironskin) extend(s.ironskinSec, kIronskinSec * mul);
    if (c->swiftfoot) extend(s.swiftSec, kSwiftfootSec * mul);
    if (c->nightWard) extend(s.nightWardSec, kNightWardSec * mul);
    if (c->returnCharm) s.returnCharm = true;
    r.staminaRefill = c->staminaRefill;
    r.sapRestore = c->sapRestore;
    r.maxSapBonus = c->maxSapBonus;
    return r;
}

bool keptOnKnockout(ItemId item) {
    if (item >= kRpgHeartShardBloom && item <= kRpgHeartShardHollow) return true;
    const ItemDef* d = anyItemDef(item);
    return d && (d->category == ItemCategory::Tool || d->category == ItemCategory::Weapon ||
                 d->category == ItemCategory::Armour);
}

KnockoutResult knockOut(SurvivalState& s, int maxHp, ItemBag& carried) {
    KnockoutResult r;
    if (s.phoenixPct > 0) {
        r.revivedInPlace = true;
        r.hpAfter = maxHp * s.phoenixPct / 100;
        if (r.hpAfter < 1) r.hpAfter = 1;
        s.phoenixPct = 0;
        return r;
    }
    r.sendHome = true;
    r.hpAfter = maxHp * kKnockoutHpPct / 100;
    if (r.hpAfter < 1) r.hpAfter = 1;
    if (s.fullness < kKnockoutMinFullness) s.fullness = kKnockoutMinFullness;
    if (s.warmth < kKnockoutMinWarmth) s.warmth = kKnockoutMinWarmth;
    s.wetSec = 0.0f;
    s.starveT = s.freezeT = s.regenT = 0.0f;
    if (s.returnCharm) {
        s.returnCharm = false;
        return r;
    }
    for (int i = 0; i < Inventory::slotCount(); i++) {
        ItemStack st = carried.slot(i);
        if (st.item == kItemNone || st.count == 0 || keptOnKnockout(st.item)) continue;
        int lose = (st.count + 1) / 2;
        r.dropped.push_back({st.item, static_cast<uint16_t>(lose)});
        int left = st.count - lose;
        carried.setSlot(i, left > 0 ? st.item : kItemNone, static_cast<uint16_t>(left));
    }
    return r;
}

const NightFoeDef& nightFoeDef(NightFoe kind) { return kNightFoes[static_cast<int>(kind)]; }

bool inSafeLight(int tilesToLight, int tilesToLantern) {
    return tilesToLight <= kNightLightSafeRadius || tilesToLantern <= kSpiritLanternSafeRadius;
}

int nightSpawnChancePct(const SurvivalState& s, const NightSpot& at, float darkness,
                        int activeFoes) {
    if (darkness < kNightThreatDarkness) return 0;
    if (s.nightWardSec > 0.0f || at.indoors) return 0;
    if (activeFoes >= kNightMaxFoes) return 0;
    if (inSafeLight(at.tilesToLight, at.tilesToLantern)) return 0;
    if (at.tilesToCamp <= kNightCampSafeRadius) return 0;
    int dist = at.tilesFromSpawn < 0 ? -at.tilesFromSpawn : at.tilesFromSpawn;
    bool heartland = at.climate == Climate::Meadow || at.climate == Climate::Birch ||
                     at.climate == Climate::Cherry;
    if (heartland && dist < kNightQuietCoreTiles) return 0;
    int pct = kNightSpawnBasePct + dist / kNightSpawnTilesPerPct;
    if (pct > kNightSpawnMaxPct) pct = kNightSpawnMaxPct;
    if (at.biomeRestored) pct = pct * kRestoredNightSpawnPct / 100;
    return pct;
}

NightFoe rollNightFoe(Climate c, uint32_t& rng) {
    switch (c) {
        case Climate::Snow: return NightFoe::Frostling;
        case Climate::Fall: return NightFoe::Gravewalker;
        case Climate::Pine: return NightFoe::Shade;
        default: return rpgRand(rng) % 4 == 0 ? NightFoe::Shade : NightFoe::Wisp;
    }
}

namespace {
int bonusHp(int tilesFromSpawn) {
    if (tilesFromSpawn < 0) tilesFromSpawn = -tilesFromSpawn;
    int b = tilesFromSpawn / kNightFoeTilesPerHp;
    return b > kNightFoeMaxBonusHp ? kNightFoeMaxBonusHp : b;
}
} // namespace

int nightFoeHp(NightFoe kind, int tilesFromSpawn) {
    return nightFoeDef(kind).hp + bonusHp(tilesFromSpawn);
}
int nightFoeXp(NightFoe kind, int tilesFromSpawn) {
    return nightFoeDef(kind).xp + kNightFoeXpPerBonusHp * bonusHp(tilesFromSpawn);
}

} // namespace rpg
} // namespace core
