// Host-native tests for source/core/save.h: full round-trip through the
// byte buffer (no file I/O - that's platform/save_io.cpp, a thin sdmc
// wrapper not worth testing without a real 3DS), and rejection of anything
// that doesn't look like a well-formed save.
#include <cstring>

#include "core/crop.h"
#include "core/save.h"
#include "minitest.h"

using namespace core;

static void test_round_trip_preserves_everything() {
    GameState state = GameState::newGame(12345);
    state.playerPos = {12.5f, -3.25f};
    state.facing = Facing::Left;
    state.home.set = true;
    state.home.x = 100;
    state.home.y = -50;
    state.hasLastFieldPos = true;
    state.lastFieldPos = {7.0f, 8.0f};
    state.skillXp[static_cast<int>(Skill::Logging)] = 777;
    state.skillXp[static_cast<int>(Skill::Herding)] = 42;
    state.skillXp[static_cast<int>(Skill::Athletics)] = 55; // v12 slots
    state.skillXp[static_cast<int>(Skill::Swimming)] = 21;
    state.skillXp[static_cast<int>(Skill::Mycology)] = 12; // v13 slot
    state.clockOffset = 123456; // bed-sleep fast-forward (v7)
    state.stamina = 63.5f;      // mid-recovery sprint fuel (v12)
    core::CloneData cl; // v10, its work spot + clock (v14), many of them (v15)
    cl.pos = {20.5f, 21.5f};
    cl.task = 4;
    cl.home = {18.5f, 19.5f};
    cl.lastTick = 1700000000;
    state.clones.push_back(cl);
    cl.pos = {-3.5f, 7.5f};
    cl.task = 7;
    cl.home = {-4.5f, 7.5f};
    cl.lastTick = 1700000123;
    state.clones.push_back(cl);

    TamedAnimal hen;
    hen.species = AnimalSpecies::Chicken;
    hen.variant = 3;
    hen.homeX = 9;
    hen.homeY = -2;
    hen.tamedAt = 4200;
    hen.lastCollectedAt = 5000;
    state.animals.push_back(hen);

    ChestData chest;
    chest.x = 4;
    chest.y = 4;
    chest.items.add(kItemWood, 30);
    state.chests.push_back(chest);

    HiveData hive;
    hive.x = -7;
    hive.y = 12;
    hive.lastCollectedAt = 8888;
    state.hives.push_back(hive);

    GroundItem dropped;
    dropped.x = 15;
    dropped.y = -3;
    dropped.item = kItemDiamond;
    dropped.count = 2;
    state.groundItems.push_back(dropped);

    // Touch tiles in two different chunks so both become dirty and get saved.
    Tile& t1 = state.world.tileAt(3, 3);
    t1.decoration = Decoration::None; // worldgen may have put a node here
    tillTile(t1);
    plantCrop(t1, kCropWheat, 1000);
    state.world.markDirty(3, 3);

    Tile& t2 = state.world.tileAt(-20, 40);
    t2.decoration = Decoration::Bush;
    t2.decoTier = 2;
    t2.depleted = true;
    t2.timestamp = 2222;
    t2.placed = Placed::None;
    state.world.markDirty(-20, 40);

    std::vector<uint8_t> bytes = serializeSave(state);

    GameState loaded(0); // seed gets overwritten by deserializeSave
    CHECK(deserializeSave(bytes, &loaded));

    CHECK(loaded.worldSeed == 12345);
    CHECK(loaded.playerPos.x == 12.5f && loaded.playerPos.y == -3.25f);
    CHECK(loaded.facing == Facing::Left);
    CHECK(loaded.home.set && loaded.home.x == 100 && loaded.home.y == -50);
    CHECK(loaded.hasLastFieldPos);
    CHECK(loaded.lastFieldPos.x == 7.0f && loaded.lastFieldPos.y == 8.0f);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Logging)] == 777);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Herding)] == 42);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Athletics)] == 55);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Swimming)] == 21);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Mycology)] == 12);
    CHECK(loaded.clockOffset == 123456);
    CHECK(loaded.stamina == 63.5f);
    CHECK(loaded.clones.size() == 2);
    if (loaded.clones.size() == 2) {
        CHECK(loaded.clones[0].task == 4);
        CHECK(loaded.clones[0].pos.x == 20.5f && loaded.clones[0].pos.y == 21.5f);
        CHECK(loaded.clones[0].home.x == 18.5f && loaded.clones[0].home.y == 19.5f);
        CHECK(loaded.clones[0].lastTick == 1700000000);
        CHECK(loaded.clones[1].task == 7 && loaded.clones[1].home.x == -4.5f);
        CHECK(loaded.clones[1].lastTick == 1700000123);
    }

    // Axe-only starter kit from newGame() should have round-tripped too -
    // into the v11 tool belt, not the general grid (every other tool is
    // crafted at the Workbench now).
    CHECK(loaded.toolBelt.countOf(kItemAxe) == 1);
    CHECK(loaded.toolBelt.countOf(kItemHoe) == 0);
    CHECK(loaded.toolBelt.countOf(kItemHammer) == 0);
    CHECK(loaded.inventory.countOf(kItemWheatSeed) == 0); // no free seeds either

    CHECK(loaded.animals.size() == 1);
    CHECK(loaded.animals[0].species == AnimalSpecies::Chicken);
    CHECK(loaded.animals[0].variant == 3);
    CHECK(loaded.animals[0].homeX == 9 && loaded.animals[0].homeY == -2);
    CHECK(loaded.animals[0].tamedAt == 4200);
    CHECK(loaded.animals[0].lastCollectedAt == 5000);

    CHECK(loaded.chests.size() == 1);
    CHECK(loaded.chests[0].x == 4 && loaded.chests[0].y == 4);
    CHECK(loaded.chests[0].items.countOf(kItemWood) == 30);

    CHECK(loaded.hives.size() == 1);
    CHECK(loaded.hives[0].x == -7 && loaded.hives[0].y == 12);
    CHECK(loaded.hives[0].lastCollectedAt == 8888);

    CHECK(loaded.groundItems.size() == 1);
    CHECK(loaded.groundItems[0].x == 15 && loaded.groundItems[0].y == -3);
    CHECK(loaded.groundItems[0].item == kItemDiamond);
    CHECK(loaded.groundItems[0].count == 2);

    Tile& loadedT1 = loaded.world.tileAt(3, 3);
    CHECK(loadedT1.tilled);
    CHECK(loadedT1.hasCrop);
    CHECK(loadedT1.cropSpeciesId == kCropWheat);
    CHECK(loadedT1.timestamp == 1000);

    Tile& loadedT2 = loaded.world.tileAt(-20, 40);
    CHECK(loadedT2.decoration == Decoration::Bush);
    CHECK(loadedT2.decoTier == 2);
    CHECK(loadedT2.depleted);
    CHECK(loadedT2.timestamp == 2222);
}

static void test_unmodified_chunk_regenerates_identically() {
    GameState state = GameState::newGame(1);
    Tile original = state.world.tileAt(0, 0); // read-only touch, never marked dirty
    std::vector<uint8_t> bytes = serializeSave(state);

    GameState loaded(0);
    CHECK(deserializeSave(bytes, &loaded));

    Tile reloaded = loaded.world.tileAt(0, 0);
    CHECK(original.terrain == reloaded.terrain);
    CHECK(original.decoration == reloaded.decoration);
}

static void test_rpg_round_trip() {
    GameState state = GameState::newGame(4242);
    state.skillXp[static_cast<int>(Skill::Cooking)] = 11;
    state.skillXp[static_cast<int>(Skill::Spiritcraft)] = 1234;
    state.hp = 9;
    state.survival.fullness = 41.5f;
    state.survival.warmth = 12.0f;
    state.survival.wetSec = 3.0f;
    state.survival.preservePct = 150;
    state.survival.returnCharm = true;
    state.survival.phoenixPct = 75;
    state.armour.slot[1] = rpg::kRpgCopperMail;
    state.magic.sap = 33.0f;
    state.magic.schoolsUnlocked = 0b0011;
    state.magic.bossesDefeated = 0b0001;
    state.magic.harvests[rpg::kSpellQuicken] = 4;
    state.magic.bossLastKill[0] = 1'700'000'000;
    state.magic.stokeCharges = -2;
    state.village.lessonsTaught[2] = 3;
    state.village.taughtRecipes = 0x8000'0000'0000'0001ull;
    state.village.blueprints = 0b10;
    rpg::Spirit sp;
    sp.kind = rpg::SpiritKind::Angler;
    sp.seed = 0xDEADBEEF;
    sp.trust = 7;
    sp.nextRequestAt = 1'800'000'000;
    sp.homeX = -40;
    sp.homeY = 22;
    state.village.spirits.push_back(sp);
    state.sapTaps.push_back({5, -6, 123456});
    MineSatchel sa;
    sa.floor = 12;
    sa.x = 3;
    sa.y = 9;
    sa.items.add(kItemStone, 17);
    state.mineSatchels.push_back(sa);
    Tile& t = state.world.tileAt(4, 4);
    t.tilled = true;
    t.enchanted = true;
    t.quickened = true;
    state.world.markDirty(4, 4);

    GameState loaded(0);
    CHECK(deserializeSave(serializeSave(state), &loaded));
    CHECK(loaded.skillXp[static_cast<int>(Skill::Cooking)] == 11);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Spiritcraft)] == 1234);
    CHECK(loaded.hp == 9);
    CHECK(loaded.survival.fullness == 41.5f && loaded.survival.warmth == 12.0f);
    CHECK(loaded.survival.wetSec == 3.0f && loaded.survival.preservePct == 150);
    CHECK(loaded.survival.returnCharm && loaded.survival.phoenixPct == 75);
    CHECK(loaded.armour.slot[1] == rpg::kRpgCopperMail && loaded.armour.slot[0] == kItemNone);
    CHECK(loaded.magic.sap == 33.0f && loaded.magic.schoolsUnlocked == 0b0011);
    CHECK(loaded.magic.bossesDefeated == 1 && loaded.magic.harvests[rpg::kSpellQuicken] == 4);
    CHECK(loaded.magic.bossLastKill[0] == 1'700'000'000 && loaded.magic.stokeCharges == -2);
    CHECK(loaded.village.lessonsTaught[2] == 3);
    CHECK(loaded.village.taughtRecipes == 0x8000'0000'0000'0001ull);
    CHECK(loaded.village.blueprints == 0b10);
    CHECK(loaded.village.spirits.size() == 1);
    if (loaded.village.spirits.size() == 1) {
        const rpg::Spirit& l = loaded.village.spirits[0];
        CHECK(l.kind == rpg::SpiritKind::Angler && l.seed == 0xDEADBEEF && l.trust == 7);
        CHECK(l.nextRequestAt == 1'800'000'000 && l.homeX == -40 && l.homeY == 22);
    }
    CHECK(loaded.sapTaps.size() == 1 && loaded.sapTaps[0].y == -6 &&
          loaded.sapTaps[0].lastCollectedAt == 123456);
    CHECK(loaded.mineSatchels.size() == 1 && loaded.mineSatchels[0].floor == 12 &&
          loaded.mineSatchels[0].items.countOf(kItemStone) == 17);
    Tile lt = loaded.world.tileAt(4, 4);
    CHECK(lt.tilled && lt.enchanted && lt.quickened);
}

// A pre-RPG save is this file minus the v16 block at the end (with empty
// RPG vectors that block is a fixed 185 bytes) and version 15 in byte 4.
static void test_pre_rpg_save_loads_with_defaults() {
    GameState state = GameState::newGame(77);
    state.skillXp[static_cast<int>(Skill::Farming)] = 500;
    state.world.tileAt(2, 2).tilled = true;
    state.world.markDirty(2, 2);
    std::vector<uint8_t> bytes = serializeSave(state);
    bytes.resize(bytes.size() - 185);
    bytes[4] = 15;
    GameState loaded(0);
    CHECK(deserializeSave(bytes, &loaded));
    CHECK(loaded.skillXp[static_cast<int>(Skill::Farming)] == 500);
    CHECK(loaded.skillXp[static_cast<int>(Skill::Combat)] == 0);
    CHECK(loaded.hp == kMaxHp);
    CHECK(loaded.survival.fullness == rpg::kFullnessMax);
    CHECK(loaded.magic.sap == rpg::kSapBase && loaded.magic.schoolsUnlocked == 0);
    CHECK(loaded.village.spirits.empty() && loaded.sapTaps.empty());
    Tile lt = loaded.world.tileAt(2, 2);
    CHECK(lt.tilled && !lt.enchanted && !lt.quickened);
    // And the v16 file itself is not a truncation of something longer.
    std::vector<uint8_t> whole = serializeSave(state);
    whole.resize(whole.size() - 1);
    CHECK(!deserializeSave(whole, &loaded));
}

// v16 numbered the RPG items four lower than now. Storing an item as its
// old number and stamping the file v16 is exactly what those saves hold.
static void test_v16_item_numbers_move_up() {
    auto old = [](ItemId id) { return static_cast<ItemId>(id - 4); };
    const ItemId last = static_cast<ItemId>(kItemCount - 1);
    GameState state = GameState::newGame(77);
    state.inventory.setSlot(0, old(rpg::kRpgCopperBar), 7); // the first RPG item
    state.inventory.setSlot(1, old(last), 3);               // and the last
    state.inventory.setSlot(2, kItemPumpkinPie, 2);         // below the range: stays
    ChestData chest;
    chest.x = 1;
    chest.items.setSlot(0, old(rpg::kRpgGoldSword), 1);
    state.chests.push_back(chest);
    GroundItem g;
    g.item = old(rpg::kRpgTruffle);
    g.count = 5;
    state.groundItems.push_back(g);
    state.armour.slot[1] = old(rpg::kRpgCopperMail);
    MineSatchel sa;
    sa.items.setSlot(0, old(rpg::kRpgSapFlask), 4);
    state.mineSatchels.push_back(sa);

    std::vector<uint8_t> bytes = serializeSave(state);
    bytes[4] = 16;
    GameState loaded(0);
    CHECK(deserializeSave(bytes, &loaded));
    CHECK(loaded.inventory.slot(0).item == rpg::kRpgCopperBar && loaded.inventory.slot(0).count == 7);
    CHECK(loaded.inventory.slot(1).item == last && loaded.inventory.slot(1).count == 3);
    CHECK(loaded.inventory.slot(2).item == kItemPumpkinPie);
    CHECK(loaded.chests.size() == 1 && loaded.chests[0].items.slot(0).item == rpg::kRpgGoldSword);
    CHECK(loaded.groundItems.size() == 1 && loaded.groundItems[0].item == rpg::kRpgTruffle);
    CHECK(loaded.armour.slot[1] == rpg::kRpgCopperMail && loaded.armour.slot[0] == kItemNone);
    CHECK(loaded.mineSatchels.size() == 1 && loaded.mineSatchels[0].items.slot(0).item == rpg::kRpgSapFlask);

    // Saved again, it's current: loading a second time moves nothing.
    GameState again(0);
    CHECK(deserializeSave(serializeSave(loaded), &again));
    CHECK(again.inventory.slot(0).item == rpg::kRpgCopperBar);
    CHECK(again.armour.slot[1] == rpg::kRpgCopperMail);
}

// The winter treats and the Fine Rod had these numbers in v13 saves already.
static void test_winter_items_keep_their_numbers() {
    GameState state = GameState::newGame(77);
    state.inventory.setSlot(0, kItemCandyCane, 6);
    state.inventory.setSlot(1, kItemCocoa, 2);
    state.toolBelt.add(kItemFishingRod2);
    std::vector<uint8_t> bytes = serializeSave(state);
    bytes.resize(bytes.size() - 185); // drop the RPG block, as below v16
    bytes[4] = 15;
    GameState loaded(0);
    CHECK(deserializeSave(bytes, &loaded));
    CHECK(loaded.inventory.slot(0).item == kItemCandyCane && loaded.inventory.slot(0).count == 6);
    CHECK(loaded.inventory.slot(1).item == kItemCocoa);
    CHECK(loaded.toolBelt.holdsExactly(kItemFishingRod2));
}

static void test_bad_magic_rejected() {
    std::vector<uint8_t> bytes = serializeSave(GameState::newGame(1));
    bytes[0] = 'X';
    GameState loaded(0);
    CHECK(!deserializeSave(bytes, &loaded));
}

static void test_version_mismatch_rejected() {
    std::vector<uint8_t> bytes = serializeSave(GameState::newGame(1));
    bytes[4] = 99; // version byte immediately follows the 4-byte magic
    GameState loaded(0);
    CHECK(!deserializeSave(bytes, &loaded));
}

static void test_truncated_buffer_rejected() {
    std::vector<uint8_t> bytes = serializeSave(GameState::newGame(1));
    bytes.resize(6); // magic + version + a couple bytes of world seed, no more
    GameState loaded(0);
    CHECK(!deserializeSave(bytes, &loaded));
}

// A v14 save held at most one clone behind an exists flag; it must load
// as a one-clone list (and a v14 save without one as an empty list).
static void test_v14_single_clone_migrates() {
    GameState state = GameState::newGame(77);
    CloneData cl;
    cl.pos = {31.5f, -12.5f};
    cl.task = 2;
    cl.home = {30.5f, -12.5f};
    cl.lastTick = 1700000777;
    state.clones.push_back(cl);
    std::vector<uint8_t> v15 = serializeSave(state);
    // Find the v15 clone block: u32 count 1, then pos.x as little-endian f32.
    float fx = cl.pos.x;
    uint8_t fb[4];
    std::memcpy(fb, &fx, 4);
    const uint8_t pat[8] = {1, 0, 0, 0, fb[0], fb[1], fb[2], fb[3]};
    size_t at = 0;
    int hits = 0;
    for (size_t i = 0; i + 8 <= v15.size(); i++) {
        if (std::memcmp(&v15[i], pat, 8) == 0) {
            at = i;
            hits++;
        }
    }
    CHECK(hits == 1);
    if (hits != 1) return;
    for (int exists = 0; exists <= 1; exists++) {
        // v14: one u8 exists flag in place of the u32 count, same fields.
        std::vector<uint8_t> v14(v15.begin(), v15.begin() + static_cast<long>(at));
        v14.push_back(static_cast<uint8_t>(exists));
        v14.insert(v14.end(), v15.begin() + static_cast<long>(at) + 4, v15.end());
        v14[4] = 14;
        GameState loaded(0);
        CHECK(deserializeSave(v14, &loaded));
        if (exists) {
            CHECK(loaded.clones.size() == 1);
            if (loaded.clones.size() == 1) {
                CHECK(loaded.clones[0].task == 2 && loaded.clones[0].pos.x == 31.5f);
                CHECK(loaded.clones[0].home.x == 30.5f && loaded.clones[0].lastTick == 1700000777);
            }
        } else {
            CHECK(loaded.clones.empty());
        }
    }
}

int main() {
    printf("test_save:\n");
    RUN(test_round_trip_preserves_everything);
    RUN(test_unmodified_chunk_regenerates_identically);
    RUN(test_rpg_round_trip);
    RUN(test_pre_rpg_save_loads_with_defaults);
    RUN(test_v16_item_numbers_move_up);
    RUN(test_winter_items_keep_their_numbers);
    RUN(test_bad_magic_rejected);
    RUN(test_version_mismatch_rejected);
    RUN(test_truncated_buffer_rejected);
    RUN(test_v14_single_clone_migrates);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
