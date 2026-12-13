// Host tests for core/house_art: village-house styles, the grass-skirt
// rule, and the front door's open distance + swing animation (step 7e).
#include "core/house_art.h"

#include "minitest.h"

using core::Biome;
using core::DoorAnim;
using core::DoorPhase;
using core::Placed;
using core::Terrain;

static void test_styles() {
    CHECK(core::isVillageHouse(Placed::Cottage));
    CHECK(core::isVillageHouse(Placed::Hut));
    CHECK(core::isVillageHouse(Placed::Manor));
    CHECK(!core::isVillageHouse(Placed::Coop));
    CHECK(!core::isVillageHouse(Placed::None));
    CHECK(core::houseStyleCount(Placed::Cottage) == core::kCottageStyles);
    CHECK(core::houseStyleCount(Placed::Hut) == 1);
    CHECK(core::houseStyleCount(Placed::Manor) == 1);
    // Old saves place houses with decoTier 0: the classic cottage.
    CHECK(core::houseStyle(Placed::Cottage, 0) == 0);
    CHECK(core::houseStyle(Placed::Cottage, 3) == 3);
    CHECK(core::houseStyle(Placed::Cottage, core::kCottageStyles) == 0); // wraps
    CHECK(core::houseStyle(Placed::Hut, 2) == 0);
    CHECK(core::houseStyle(Placed::Manor, 255) == 0);
}

static void test_grass_skirt() {
    CHECK(core::houseGrassSkirt(Terrain::Grass, Biome::Meadow));
    CHECK(core::houseGrassSkirt(Terrain::Grass, Biome::Fall));
    CHECK(!core::houseGrassSkirt(Terrain::Grass, Biome::Snow)); // snow ground
    CHECK(!core::houseGrassSkirt(Terrain::Dirt, Biome::Meadow));
    CHECK(!core::houseGrassSkirt(Terrain::Path, Biome::Meadow));
    CHECK(!core::houseGrassSkirt(Terrain::PathPlank, Biome::Meadow));
    CHECK(!core::houseGrassSkirt(Terrain::Floor, Biome::Meadow));
}

static void test_door_distance() {
    // Standing right below the cottage door (tile tx+1/tx, a row south).
    CHECK(core::houseDoorWantsOpen(Placed::Cottage, 1.0f, 1.5f));
    CHECK(core::houseDoorWantsOpen(Placed::Cottage, 0.5f, 1.2f));
    CHECK(core::houseDoorWantsOpen(Placed::Cottage, 1.5f, 2.9f));
    // Too far out, too far sideways, or beside/behind the house: shut.
    CHECK(!core::houseDoorWantsOpen(Placed::Cottage, 1.0f, 3.5f));
    CHECK(!core::houseDoorWantsOpen(Placed::Cottage, -0.5f, 1.5f));
    CHECK(!core::houseDoorWantsOpen(Placed::Cottage, 1.0f, 0.5f));
    CHECK(!core::houseDoorWantsOpen(Placed::Cottage, 1.0f, -1.0f));
    // The Manor's doorway is over its anchor, a half tile further west.
    CHECK(core::houseDoorWantsOpen(Placed::Manor, -0.5f, 1.5f));
    CHECK(!core::houseDoorWantsOpen(Placed::Manor, 2.0f, 1.5f));
    CHECK(core::houseDoorWantsOpen(Placed::Hut, 1.0f, 1.5f));
    // Not a house: never.
    CHECK(!core::houseDoorWantsOpen(Placed::Coop, 1.0f, 1.5f));
}

static void step(DoorAnim& d, bool want, int frames) {
    for (int i = 0; i < frames; i++) core::tickDoor(d, core::kDoorFrameSec, want);
}

static void test_door_swings() {
    DoorAnim d;
    CHECK(core::doorFrame(d) == 0);
    step(d, false, 10); // nobody near: stays shut, no animation
    CHECK(d.phase == DoorPhase::Closed);
    CHECK(core::doorFrame(d) == 0);

    // Opening runs 0,1,2,3,4 then holds at 4.
    int want[] = {1, 2, 3, 4};
    core::tickDoor(d, 0.0f, true);
    CHECK(d.phase == DoorPhase::Opening);
    for (int f : want) {
        step(d, true, 1);
        CHECK(core::doorFrame(d) == f);
    }
    step(d, true, 1);
    CHECK(d.phase == DoorPhase::Open);
    step(d, true, 20);
    CHECK(core::doorFrame(d) == 4);

    // Closing: 3,2,1, the 5,6,7 bounce, then shut.
    int shut[] = {2, 1, 5, 6, 7, 0};
    core::tickDoor(d, 0.0f, false);
    CHECK(d.phase == DoorPhase::Closing);
    CHECK(core::doorFrame(d) == 3);
    for (int f : shut) {
        step(d, false, 1);
        CHECK(core::doorFrame(d) == f);
    }
    step(d, false, 1);
    CHECK(d.phase == DoorPhase::Closed);
    CHECK(core::doorFrame(d) == 0);
}

static void test_door_reverses_mid_swing() {
    DoorAnim d;
    core::tickDoor(d, 0.0f, true);
    step(d, true, 2); // frame 2, halfway open
    CHECK(core::doorFrame(d) == 2);
    core::tickDoor(d, 0.0f, false); // walk away: closes from 2, no jump
    CHECK(d.phase == DoorPhase::Closing);
    CHECK(core::doorFrame(d) == 2);
    step(d, false, 1);
    CHECK(core::doorFrame(d) == 1);
    core::tickDoor(d, 0.0f, true); // come back: opens from 1
    CHECK(d.phase == DoorPhase::Opening);
    CHECK(core::doorFrame(d) == 1);
    step(d, true, 1);
    CHECK(core::doorFrame(d) == 2);

    // Reversing during the shut-bounce reopens from the top.
    DoorAnim b;
    b.phase = DoorPhase::Closing;
    b.idx = 4; // frame 6
    CHECK(core::doorFrame(b) == 6);
    core::tickDoor(b, 0.0f, true);
    CHECK(b.phase == DoorPhase::Opening);
    CHECK(core::doorFrame(b) == 0);

    // A big dt (a hitch) finishes the swing instead of overrunning.
    DoorAnim h;
    core::tickDoor(h, 10.0f, true);
    CHECK(h.phase == DoorPhase::Open);
    core::tickDoor(h, 10.0f, false);
    CHECK(h.phase == DoorPhase::Closed);
    // Every reachable frame is a real sheet frame.
    for (int i = 0; i < 40; i++) {
        core::tickDoor(h, 0.031f, (i / 9) % 2 == 0);
        CHECK(core::doorFrame(h) >= 0 && core::doorFrame(h) < core::kDoorFrames);
    }
}

int main() {
    printf("test_house_art:\n");
    RUN(test_styles);
    RUN(test_grass_skirt);
    RUN(test_door_distance);
    RUN(test_door_swings);
    RUN(test_door_reverses_mid_swing);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
