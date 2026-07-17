// Host-native tests for core/interior (room anchoring, stamping,
// containment) and core/chunk's cliffBlocked elevation rule.
#include "core/interior.h"

#include <vector>

#include "minitest.h"

using core::ChunkStore;
using core::Decoration;
using core::InteriorData;
using core::Placed;
using core::Terrain;
using core::Tile;

static InteriorData makeRoom(int32_t bx, int32_t by, Placed kind) {
    InteriorData in;
    in.bx = bx;
    in.by = by;
    in.kind = static_cast<uint8_t>(kind);
    core::interiorSizeFor(kind, &in.wl, &in.wr, &in.h);
    return in;
}

static void test_anchor_spacing_never_overlaps() {
    // Widest room is the Manor (wl 5 + wr 5 + anchor = 11 wide, 7 tall);
    // 48-tile spacing means even touching buildings get disjoint rooms.
    int32_t ax0, ay0, ax1, ay1;
    core::interiorAnchor(0, 0, &ax0, &ay0);
    CHECK(ax0 == 0 && ay0 == core::kInteriorBandY);
    core::interiorAnchor(1, 0, &ax1, &ay1);
    CHECK(ax1 - ax0 == 48);
    core::interiorAnchor(0, -3, &ax1, &ay1);
    CHECK(ay1 == core::kInteriorBandY - 3 * 48);
    // Two manors on horizontally adjacent building tiles.
    InteriorData a = makeRoom(4, 9, Placed::Manor);
    InteriorData b = makeRoom(5, 9, Placed::Manor);
    int32_t aa, ab, ba, bb;
    core::interiorAnchor(a.bx, a.by, &aa, &ab);
    core::interiorAnchor(b.bx, b.by, &ba, &bb);
    CHECK(aa + a.wr < ba - b.wl); // east edge of A strictly west of B
    // And the whole band sits far south of anything visible as overworld.
    CHECK(ab > core::kInteriorViewY);
}

static void test_size_table() {
    uint8_t wl, wr, h;
    core::interiorSizeFor(Placed::Manor, &wl, &wr, &h);
    CHECK(wl == 5 && wr == 5 && h == 7);
    core::interiorSizeFor(Placed::Coop, &wl, &wr, &h);
    CHECK(wl == 2 && wr == 2 && h == 5);
    // Non-buildings have no interior at all.
    core::interiorSizeFor(Placed::Chest, &wl, &wr, &h);
    CHECK(h == 0);
    core::interiorSizeFor(Placed::None, &wl, &wr, &h);
    CHECK(h == 0);
}

static void test_stamp_geometry() {
    ChunkStore world(7u);
    InteriorData room = makeRoom(2, 3, Placed::Cottage);
    core::stampInterior(world, room);
    int32_t ax, ay;
    core::interiorAnchor(2, 3, &ax, &ay);
    int32_t x0 = ax - room.wl, x1 = ax + room.wr;
    int32_t y0 = ay, y1 = ay + room.h - 1;
    for (int32_t ty = y0; ty <= y1; ty++) {
        for (int32_t tx = x0; tx <= x1; tx++) {
            const Tile& t = world.tileAt(tx, ty);
            CHECK(t.terrain == Terrain::Floor);
            CHECK(t.decoration == Decoration::None);
            bool ring = tx == x0 || tx == x1 || ty == y0 || ty == y1;
            if (tx == ax && ty == y1) {
                CHECK(t.placed == Placed::Door); // south-wall door at anchor
            } else if (ring) {
                CHECK(t.placed == Placed::Wall);
            } else {
                CHECK(t.placed == Placed::None);
            }
        }
    }
    // Stamped tiles are dirty, so the room persists in the save.
    CHECK(!world.dirtyChunks().empty());
}

static void test_restamp_preserves_furniture_but_annexes_walls() {
    ChunkStore world(7u);
    InteriorData room = makeRoom(0, 0, Placed::Cottage);
    core::stampInterior(world, room);
    int32_t ax, ay;
    core::interiorAnchor(0, 0, &ax, &ay);
    // The player furnishes the room and builds an inner partition wall.
    world.tileAt(ax, ay + 2).placed = Placed::Chair;
    world.tileAt(ax + 1, ay + 2).placed = Placed::Wall;
    core::stampInterior(world, room);
    CHECK(world.tileAt(ax, ay + 2).placed == Placed::Chair);       // furniture kept
    CHECK(world.tileAt(ax + 1, ay + 2).placed == Placed::None);    // wall annexed
}

static void test_expansion_annexes_old_wall_line() {
    ChunkStore world(7u);
    InteriorData room = makeRoom(1, 1, Placed::Hut);
    core::stampInterior(world, room);
    int32_t ax, ay;
    core::interiorAnchor(1, 1, &ax, &ay);
    int32_t oldWest = ax - room.wl;
    // Push the west wing out one column, exactly like the A-on-end-wall
    // renovation does.
    room.wl++;
    core::stampInterior(world, room);
    CHECK(world.tileAt(oldWest, ay + 2).placed == Placed::None);       // old wall gone
    CHECK(world.tileAt(ax - room.wl, ay + 2).placed == Placed::Wall);  // new wall up
    CHECK(world.tileAt(ax, ay + room.h - 1).placed == Placed::Door);   // door stayed
}

static void test_room_containing() {
    std::vector<InteriorData> rooms;
    rooms.push_back(makeRoom(0, 0, Placed::Coop));
    rooms.push_back(makeRoom(3, 2, Placed::Barn));
    int32_t ax, ay;
    core::interiorAnchor(3, 2, &ax, &ay);
    CHECK(core::roomContaining(rooms, ax, ay) == &rooms[1]);                   // ring corner
    CHECK(core::roomContaining(rooms, ax + rooms[1].wr, ay + 1) == &rooms[1]); // east wall
    CHECK(core::roomContaining(rooms, ax, ay - 1) == nullptr);                 // just north
    core::interiorAnchor(0, 0, &ax, &ay);
    CHECK(core::roomContaining(rooms, ax - rooms[0].wl, ay) == &rooms[0]);
    CHECK(core::roomContaining(rooms, ax + 20, ay) == nullptr);
}

static void test_cliff_rule() {
    // Flat ground and the interior band never block.
    for (uint32_t seed = 1; seed <= 3; seed++) {
        bool checkedFlat = false;
        for (int32_t y = -200; y <= 200 && !checkedFlat; y++) {
            for (int32_t x = -200; x <= 200 && !checkedFlat; x++) {
                if (!core::elevAt(seed, x, y) && !core::elevAt(seed, x + 1, y)) {
                    CHECK(!core::cliffBlocked(seed, x, y, x + 1, y));
                    checkedFlat = true;
                }
            }
        }
        CHECK(checkedFlat);
    }
    CHECK(!core::cliffBlocked(1u, 5, core::kInteriorBandY, 6, core::kInteriorBandY));

    // Scan a few seeds for real plateau geometry: every rim crossing
    // blocks unless it is exactly the straight south-facing stair ramp.
    int rims = 0, ramps = 0;
    for (uint32_t seed = 1; seed <= 6; seed++) {
        for (int32_t y = -220; y <= 220; y++) {
            for (int32_t x = -220; x <= 220; x++) {
                if (!core::elevAt(seed, x, y) || core::elevAt(seed, x, y + 1)) continue;
                // (x,y) is a south rim tile; south neighbor is low.
                bool straight = core::elevAt(seed, x, y - 1) && core::elevAt(seed, x + 1, y) &&
                                core::elevAt(seed, x - 1, y);
                bool stair = straight && core::rampAt(seed, x, y);
                bool blocked = core::cliffBlocked(seed, x, y, x, y + 1);
                CHECK(blocked == !stair);
                // Ascending mirrors descending.
                CHECK(core::cliffBlocked(seed, x, y + 1, x, y) == blocked);
                if (stair) ramps++;
                else rims++;
                // Sideways rim crossings never pass, stair or not.
                if (core::elevAt(seed, x, y) != core::elevAt(seed, x + 1, y)) {
                    CHECK(core::cliffBlocked(seed, x, y, x + 1, y));
                }
            }
        }
    }
    // The scan must have exercised both outcomes or the test proves
    // nothing.
    CHECK(rims > 0);
    CHECK(ramps > 0);
}

int main() {
    printf("test_interior:\n");
    RUN(test_anchor_spacing_never_overlaps);
    RUN(test_size_table);
    RUN(test_stamp_geometry);
    RUN(test_restamp_preserves_furniture_but_annexes_walls);
    RUN(test_expansion_annexes_old_wall_line);
    RUN(test_room_containing);
    RUN(test_cliff_rule);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
