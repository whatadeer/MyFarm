#include "core/spirits.h"

#include "core/growth_timer.h"

namespace core {
namespace rpg {

namespace {

const SpiritKindDef kKinds[kSpiritKindCount] = {
    {"Farmer", 1}, {"Herder", 5}, {"Angler", 8}, {"Cook", 12},
    {"Herbalist", 18}, {"Smith", 25}, {"Elder", 50},
};

constexpr LessonType kR = LessonType::Recipe;
constexpr LessonType kB = LessonType::Blueprint;

// Lessons, in order. Every recipe marked `taught` in recipes.cpp appears in
// exactly one list (test_spirits checks it).
const Lesson kFarmerLessons[] = {
    {kB, kRpgSpiritLantern}, {kR, kRpgGardenSalad}, {kR, kRpgPumpkinSoup},
    {kR, kRpgCauliflowerGratin}};
const Lesson kHerderLessons[] = {
    {kR, kRpgPancakes}, {kR, kRpgTruffleOmelette}, {kR, kRpgFruitBowl}};
const Lesson kAnglerLessons[] = {
    {kR, kRpgFishStew}, {kR, kRpgSeaChowder}, {kR, kRpgSeafoodPlatter}};
const Lesson kCookLessons[] = {{kR, kRpgStarfruitGlaze}, {kR, kRpgHearthFeast}};
const Lesson kHerbalistLessons[] = {
    {kR, kRpgIronskinElixir}, {kR, kRpgSwiftfootDraught}, {kR, kRpgNightWard},
    {kR, kRpgGlyphFertilizer}, {kR, kRpgGreaterHealing}};
const Lesson kSmithLessons[] = {
    {kB, kRpgHotSpring},     {kR, kRpgCrystalHelm},  {kR, kRpgCrystalBoots},
    {kR, kRpgCrystalPlate},  {kR, kRpgEmeraldBlade}, {kR, kRpgDiamondBlade},
    {kR, kRpgRubyBlade},     {kR, kRpgAmethystBlade}};
const Lesson kElderLessons[] = {{kR, kRpgElixirOfReturn}, {kR, kRpgPhilosophersSap}};

struct LessonList {
    const Lesson* list;
    int count;
};
#define LL(a) {a, static_cast<int>(sizeof(a) / sizeof(a[0]))}
const LessonList kLessons[kSpiritKindCount] = {
    LL(kFarmerLessons), LL(kHerderLessons), LL(kAnglerLessons), LL(kCookLessons),
    LL(kHerbalistLessons), LL(kSmithLessons), LL(kElderLessons),
};
#undef LL

// Request pools: [kind][tier] -> {item, count} candidates. Between them
// they ask for every crop, every animal product, every fish and sea
// creature, ore, coal and every gem (rpg.md's item-use table).
struct Ask {
    ItemId item;
    uint8_t count;
};
struct Pool {
    const Ask* asks;
    int count;
};
#define P(a) {a, static_cast<int>(sizeof(a) / sizeof(a[0]))}

const Ask kFarmer0[] = {{kItemWheat, 5}, {kItemCarrot, 4}, {kItemTurnip, 3}, {kItemRadish, 4}};
const Ask kFarmer1[] = {{kItemTomato, 3}, {kItemLettuce, 3}, {kItemCucumber, 3},
                        {kItemCauliflower, 2}, {kItemBeetroot, 3}, {kItemCorn, 3}};
const Ask kFarmer2[] = {{kItemPumpkin, 2}, {kItemEggplant, 2}, {kItemStarfruit, 1},
                        {kItemSunflower, 3}};
const Ask kHerder0[] = {{kItemEgg, 3}, {kItemMilk, 2}, {kItemHay, 6}};
const Ask kHerder1[] = {{kItemHoney, 3}, {kRpgTruffle, 2}, {kRpgFriedEgg, 2}};
const Ask kHerder2[] = {{kRpgWool, 4}, {kRpgPancakes, 1}, {kRpgWoolBoots, 1}};
const Ask kAngler0[] = {{kItemFishSmall, 3}, {kItemShrimp, 2}, {kItemSnail, 3}};
const Ask kAngler1[] = {{kItemFishMed, 2}, {kItemClownfish, 2}, {kItemCrab, 2},
                        {kItemSeahorse, 1}};
const Ask kAngler2[] = {{kItemFishBig, 1}, {kItemOctopus, 1}, {kItemLobster, 1},
                        {kItemRay, 1}, {kItemTurtle, 1}};
const Ask kCook0[] = {{kRpgRoastMinnow, 2}, {kRpgToastedMushroom, 2}, {kRpgBread, 2}};
const Ask kCook1[] = {{kRpgBerryTart, 2}, {kRpgVeggieSoup, 2}, {kRpgHoneyTea, 2}};
const Ask kCook2[] = {{kRpgFishStew, 1}, {kRpgGardenSalad, 1}, {kRpgPumpkinSoup, 1},
                      {kRpgTruffleOmelette, 1}};
const Ask kHerb0[] = {{kItemBerries, 8}, {kItemMushroom, 4}, {kItemApple, 3}};
const Ask kHerb1[] = {{kItemPotion, 2}, {kRpgStaminaTonic, 1}, {kRpgWarmingBrew, 1},
                      {kRpgGlowcap, 2}, {kItemOrange, 3}};
const Ask kHerb2[] = {{kRpgSapTincture, 1}, {kRpgSkullcap, 1}, {kItemPear, 3},
                      {kItemPeach, 3}};
const Ask kSmith0[] = {{kItemStone, 20}, {kItemWood, 20}, {kItemOre, 6}, {kItemCoal, 5}};
const Ask kSmith1[] = {{kRpgCopperBar, 4}, {kRpgStoneSword, 1}, {kRpgCopperHelm, 1}};
const Ask kSmith2[] = {{kRpgGoldBar, 3}, {kItemRuby, 1}, {kItemEmerald, 1}};
const Ask kElder0[] = {{kItemDiamond, 1}, {kItemAmethyst, 1}, {kRpgSapFlask, 3}};
const Ask kElder1[] = {{kRpgGoldSword, 1}, {kRpgGreaterHealing, 1}, {kRpgNightWard, 1}};
const Ask kElder2[] = {{kRpgStarfruitGlaze, 1}, {kRpgHearthFeast, 1}, {kRpgSeaChowder, 1}};

const Pool kPools[kSpiritKindCount][3] = {
    {P(kFarmer0), P(kFarmer1), P(kFarmer2)}, {P(kHerder0), P(kHerder1), P(kHerder2)},
    {P(kAngler0), P(kAngler1), P(kAngler2)}, {P(kCook0), P(kCook1), P(kCook2)},
    {P(kHerb0), P(kHerb1), P(kHerb2)},       {P(kSmith0), P(kSmith1), P(kSmith2)},
    {P(kElder0), P(kElder1), P(kElder2)},
};
#undef P

uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    return h ? h : 1u;
}

} // namespace

const SpiritKindDef& spiritKindDef(SpiritKind k) {
    int i = static_cast<int>(k);
    return kKinds[i < kSpiritKindCount ? i : 0];
}

const Lesson* lessonsOf(SpiritKind k, int* count) {
    int i = static_cast<int>(k);
    if (i >= kSpiritKindCount) i = 0;
    if (count) *count = kLessons[i].count;
    return kLessons[i].list;
}

int spiritCapacity(int huts, int cottages, int manors) {
    return huts * kSpiritsPerHut + cottages * kSpiritsPerCottage + manors * kSpiritsPerManor;
}

SpiritKind rollWanderingSpirit(Climate c, bool nearWater, bool hollowRestored, uint32_t& rng) {
    if (static_cast<int>(rpgRand(rng) % 100) >= kWanderingSpiritPct) return SpiritKind::None;
    if (nearWater && rpgRand(rng) % 2 == 0) return SpiritKind::Angler;
    switch (c) {
        case Climate::Meadow: return SpiritKind::Farmer;
        case Climate::Birch:
        case Climate::Cherry: return SpiritKind::Herder;
        case Climate::Pine: return SpiritKind::Cook;
        case Climate::Snow: return SpiritKind::Smith;
        case Climate::Fall:
            return hollowRestored && rpgRand(rng) % 3 == 0 ? SpiritKind::Elder
                                                           : SpiritKind::Herbalist;
    }
    return SpiritKind::None;
}

CalmResult canCalm(const VillageState& v, SpiritKind k, int spiritLevel, float sap, int capacity) {
    if (spiritLevel < spiritKindDef(k).calmReq) return CalmResult::LevelTooLow;
    if (static_cast<int>(v.spirits.size()) >= capacity) return CalmResult::NoRoom;
    if (sap < kCalmSapCost) return CalmResult::NoSap;
    return CalmResult::Ok;
}

CalmResult calmSpirit(VillageState& v, SpiritKind k, int spiritLevel, float& sap, int capacity,
                      uint32_t seed, int32_t hx, int32_t hy, int64_t now) {
    CalmResult r = canCalm(v, k, spiritLevel, sap, capacity);
    if (r != CalmResult::Ok) return r;
    sap -= kCalmSapCost;
    Spirit s;
    s.kind = k;
    s.seed = seed ? seed : 1u;
    s.nextRequestAt = now;
    s.homeX = hx;
    s.homeY = hy;
    v.spirits.push_back(s);
    return r;
}

SpiritRequest currentRequest(const Spirit& s, int64_t now) {
    SpiritRequest q;
    int tier = s.trust / kTrustPerTier;
    if (tier > 2) tier = 2;
    q.tier = static_cast<uint8_t>(tier);
    const Pool& pool = kPools[static_cast<int>(s.kind) % kSpiritKindCount][tier];
    uint32_t h = mix(s.seed, s.trust);
    const Ask& a = pool.asks[h % static_cast<uint32_t>(pool.count)];
    q.item = a.item;
    q.count = a.count;
    q.ready = now >= s.nextRequestAt;
    return q;
}

RequestReward answerRequest(VillageState& v, Spirit& s, ItemBag& bag, int64_t now,
                            uint8_t schoolsUnlocked, uint32_t& rng) {
    RequestReward r;
    SpiritRequest q = currentRequest(s, now);
    if (!q.ready || !take(bag, q.item, q.count)) return r;
    r.ok = true;
    r.xp = kXpRequestBase + kXpRequestPerTier * q.tier;
    if (s.trust < 255) s.trust++;
    s.nextRequestAt = now + kSpiritRequestCooldownSec;

    int kind = static_cast<int>(s.kind) % kSpiritKindCount;
    int n = 0;
    const Lesson* lessons = lessonsOf(s.kind, &n);
    if (v.lessonsTaught[kind] < n) {
        const Lesson& l = lessons[v.lessonsTaught[kind]++];
        r.taught = true;
        r.lesson = l;
        if (l.type == LessonType::Recipe) {
            if (const Recipe* rec = recipeFor(l.item)) v.taughtRecipes = teach(v.taughtRecipes, *rec);
        } else {
            int bit = l.item == kRpgSpiritLantern ? static_cast<int>(Blueprint::SpiritLantern)
                                                  : static_cast<int>(Blueprint::HotSpring);
            v.blueprints = static_cast<BlueprintMask>(v.blueprints | (1u << bit));
        }
        return r;
    }
    // Nothing left to teach: a glyph seed of an unlocked school, else Sap.
    int unlocked[kSchoolCount];
    int nu = 0;
    for (int sc = 0; sc < kSchoolCount; sc++)
        if ((schoolsUnlocked >> sc) & 1) unlocked[nu++] = sc;
    if (nu > 0) {
        int school = unlocked[rpgRand(rng) % static_cast<uint32_t>(nu)];
        // One of the school's three non-capstone spells: capstones only
        // ever come from its boss.
        int spell = school * 4 + static_cast<int>(rpgRand(rng) % 3);
        r.gift = glyphSeedFor(static_cast<SpellId>(spell));
        r.giftCount = 1;
    } else {
        r.gift = kRpgSapFlask;
        r.giftCount = kRequestRewardSapFlasks;
    }
    r.overflow = give(bag, r.gift, r.giftCount);
    return r;
}

} // namespace rpg
} // namespace core
