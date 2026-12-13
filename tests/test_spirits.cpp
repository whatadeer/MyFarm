// Host-native tests for core/spirits: housing, calming, deterministic
// requests, teaching and rewards (rpg.md "Spirit villagers").
#include "core/spirits.h"

#include "minitest.h"
#include "bag_helper.h"

using namespace core::rpg;

static void test_capacity() {
    CHECK(spiritCapacity(0, 0, 0) == 0);
    CHECK(spiritCapacity(1, 0, 0) == 1);
    CHECK(spiritCapacity(1, 1, 1) == 6);
    CHECK(spiritCapacity(2, 3, 2) == 14);
}

static void test_every_taught_recipe_has_exactly_one_teacher() {
    int n = 0;
    const Recipe* t = recipeTable(&n);
    int taughtCount = 0;
    for (int i = 0; i < n; i++) {
        int teachers = 0;
        for (int k = 0; k < kSpiritKindCount; k++) {
            int ln = 0;
            const Lesson* ls = lessonsOf(static_cast<SpiritKind>(k), &ln);
            for (int j = 0; j < ln; j++)
                if (ls[j].type == LessonType::Recipe && ls[j].item == t[i].out) teachers++;
        }
        if (t[i].taught) taughtCount++;
        CHECK(teachers == (t[i].taught ? 1 : 0));
    }
    CHECK(taughtCount == 25);
    // Every recipe lesson points at a real taught recipe.
    for (int k = 0; k < kSpiritKindCount; k++) {
        int ln = 0;
        const Lesson* ls = lessonsOf(static_cast<SpiritKind>(k), &ln);
        CHECK(ln >= 2);
        for (int j = 0; j < ln; j++)
            if (ls[j].type == LessonType::Recipe) CHECK(recipeFor(ls[j].item) != nullptr);
    }
}

static void test_calming() {
    VillageState v;
    float sap = 20.0f;
    CHECK(calmSpirit(v, SpiritKind::Farmer, 1, sap, 0, 7, 0, 0, 100) == CalmResult::NoRoom);
    CHECK(calmSpirit(v, SpiritKind::Smith, 24, sap, 3, 7, 0, 0, 100) == CalmResult::LevelTooLow);
    CHECK(calmSpirit(v, SpiritKind::Farmer, 1, sap, 1, 7, 5, 6, 100) == CalmResult::Ok);
    CHECK(sap == 15.0f);
    CHECK(v.spirits.size() == 1 && v.spirits[0].homeX == 5);
    CHECK(calmSpirit(v, SpiritKind::Farmer, 1, sap, 1, 8, 0, 0, 100) == CalmResult::NoRoom);
    sap = 4.0f;
    CHECK(calmSpirit(v, SpiritKind::Farmer, 1, sap, 2, 8, 0, 0, 100) == CalmResult::NoSap);
    // A fresh spirit has a request ready at once.
    CHECK(currentRequest(v.spirits[0], 100).ready);
}

static void test_wandering_spirits_by_place() {
    uint32_t rng = 11;
    int seen[kSpiritKindCount] = {};
    int none = 0;
    for (int i = 0; i < 20000; i++) {
        SpiritKind k = rollWanderingSpirit(Climate::Fall, false, false, rng);
        if (k == SpiritKind::None) none++;
        else seen[static_cast<int>(k)]++;
    }
    CHECK(none > 19000);                       // ~3%
    CHECK(seen[static_cast<int>(SpiritKind::Herbalist)] > 300);
    CHECK(seen[static_cast<int>(SpiritKind::Elder)] == 0); // Hollow Shrine still dark
    bool elder = false, angler = false;
    for (int i = 0; i < 20000; i++) {
        if (rollWanderingSpirit(Climate::Fall, false, true, rng) == SpiritKind::Elder) elder = true;
        if (rollWanderingSpirit(Climate::Meadow, true, false, rng) == SpiritKind::Angler) angler = true;
    }
    CHECK(elder && angler);
}

static void test_requests_are_stable_and_tiered() {
    Spirit s;
    s.kind = SpiritKind::Angler;
    s.seed = 1234;
    SpiritRequest a = currentRequest(s, 0);
    SpiritRequest b = currentRequest(s, 99999);
    CHECK(a.item == b.item && a.count == b.count); // same ask until answered
    CHECK(a.tier == 0);
    s.trust = 3;
    CHECK(currentRequest(s, 0).tier == 1);
    s.trust = 50;
    CHECK(currentRequest(s, 0).tier == 2);
    // Different spirits ask for different things.
    int distinct = 0;
    bool varied = false;
    Spirit t = s;
    for (uint32_t seed = 1; seed < 50; seed++) {
        t.seed = seed;
        if (currentRequest(t, 0).item != currentRequest(s, 0).item) varied = true;
        distinct++;
    }
    CHECK(varied && distinct == 49);
}

static void test_answering_teaches_in_order() {
    VillageState v;
    float sap = 50.0f;
    calmSpirit(v, SpiritKind::Farmer, 1, sap, 1, 42, 0, 0, 1000);
    Spirit& s = v.spirits[0];
    uint32_t rng = 5;
    ItemBag bag;
    // Not holding it: nothing happens.
    RequestReward r = answerRequest(v, s, bag, 1000, 0, rng);
    CHECK(!r.ok && s.trust == 0);
    SpiritRequest q = currentRequest(s, 1000);
    give(bag, q.item, q.count);
    r = answerRequest(v, s, bag, 1000, 0, rng);
    CHECK(r.ok && s.trust == 1);
    CHECK(r.xp == kXpRequestBase);
    CHECK(r.taught && r.lesson.type == LessonType::Blueprint);
    CHECK(knowsBlueprint(v, Blueprint::SpiritLantern));
    CHECK(countOf(bag, q.item) == 0);
    // Resting: the next request waits for the cooldown (wall clock).
    CHECK(!currentRequest(s, 1000 + kSpiritRequestCooldownSec - 1).ready);
    int64_t t = 1000 + kSpiritRequestCooldownSec;
    CHECK(currentRequest(s, t).ready);
    // Answer three more: Garden Salad, Pumpkin Soup, Gratin get taught.
    for (int i = 0; i < 3; i++) {
        q = currentRequest(s, t);
        give(bag, q.item, q.count);
        r = answerRequest(v, s, bag, t, 0, rng);
        CHECK(r.ok && r.taught);
        t += kSpiritRequestCooldownSec;
    }
    CHECK(recipeKnown(*recipeFor(kRpgGardenSalad), v.taughtRecipes));
    CHECK(recipeKnown(*recipeFor(kRpgCauliflowerGratin), v.taughtRecipes));
    CHECK(!recipeKnown(*recipeFor(kRpgFishStew), v.taughtRecipes));
    // Out of lessons, no school lit: Sap Flasks.
    q = currentRequest(s, t);
    give(bag, q.item, q.count);
    r = answerRequest(v, s, bag, t, 0, rng);
    CHECK(r.ok && !r.taught && r.gift == kRpgSapFlask && r.giftCount == kRequestRewardSapFlasks);
    CHECK(countOf(bag, kRpgSapFlask) == kRequestRewardSapFlasks);
    // With Frost lit: a Frost glyph seed, never the capstone.
    for (int i = 0; i < 40; i++) {
        t += kSpiritRequestCooldownSec;
        q = currentRequest(s, t);
        give(bag, q.item, q.count);
        r = answerRequest(v, s, bag, t, 0x2, rng);
        CHECK(r.ok && isGlyphSeed(r.gift));
        SpellId sp = spellOfSeed(r.gift);
        CHECK(sp >= kSpellFrostbolt && sp <= kSpellChillWard);
    }
    // Lessons are shared by the kind: a second Farmer has nothing new.
    CHECK(v.lessonsTaught[static_cast<int>(SpiritKind::Farmer)] == 4);
}

static void test_requests_cover_the_farm() {
    // Every crop, animal product, fish and gem is asked for by someone, at
    // some tier (the item-use table in rpg.md relies on this).
    const core::ItemId mustAsk[] = {
        core::kItemWheat, core::kItemTurnip, core::kItemCarrot, core::kItemTomato,
        core::kItemPumpkin, core::kItemCauliflower, core::kItemEggplant, core::kItemLettuce,
        core::kItemRadish, core::kItemBeetroot, core::kItemStarfruit, core::kItemCucumber,
        core::kItemCorn, core::kItemSunflower, core::kItemEgg, core::kItemMilk,
        core::kItemHoney, core::kItemHay, kRpgTruffle, kRpgWool, core::kItemFishSmall,
        core::kItemFishMed, core::kItemFishBig, core::kItemShrimp, core::kItemClownfish,
        core::kItemSnail, core::kItemCrab, core::kItemSeahorse, core::kItemOctopus,
        core::kItemLobster, core::kItemRay, core::kItemTurtle, core::kItemOre,
        core::kItemCoal, core::kItemRuby, core::kItemDiamond, core::kItemEmerald,
        core::kItemAmethyst, core::kItemBerries, core::kItemMushroom, core::kItemApple,
        core::kItemOrange, core::kItemPear, core::kItemPeach,
    };
    for (core::ItemId want : mustAsk) {
        bool asked = false;
        for (int k = 0; k < kSpiritKindCount && !asked; k++) {
            Spirit s;
            s.kind = static_cast<SpiritKind>(k);
            for (uint32_t seed = 1; seed < 400 && !asked; seed++) {
                s.seed = seed;
                for (int trust = 0; trust < 9 && !asked; trust += 3) {
                    s.trust = static_cast<uint8_t>(trust);
                    if (currentRequest(s, 0).item == want) asked = true;
                }
            }
        }
        if (!asked) printf("    never requested: item %d\n", want);
        CHECK(asked);
    }
}

int main() {
    printf("test_spirits:\n");
    RUN(test_capacity);
    RUN(test_every_taught_recipe_has_exactly_one_teacher);
    RUN(test_calming);
    RUN(test_wandering_spirits_by_place);
    RUN(test_requests_are_stable_and_tiered);
    RUN(test_answering_teaches_in_order);
    RUN(test_requests_cover_the_farm);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
