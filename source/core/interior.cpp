#include "core/interior.h"

namespace core {

void interiorAnchor(int32_t bx, int32_t by, int32_t* ax, int32_t* ay) {
    *ax = bx * 48;
    *ay = kInteriorBandY + by * 48;
}

void interiorSizeFor(Placed kind, uint8_t* wl, uint8_t* wr, uint8_t* h) {
    switch (kind) {
        case Placed::Camp: *wl = *wr = 2; *h = 4; break;    // cozy tent
        case Placed::Coop: *wl = *wr = 2; *h = 5; break;    // 5x5
        case Placed::Barn: *wl = *wr = 3; *h = 5; break;    // 7x5
        case Placed::Hut: *wl = *wr = 3; *h = 5; break;
        case Placed::Cottage: *wl = *wr = 4; *h = 6; break; // 9x6
        case Placed::Manor: *wl = *wr = 5; *h = 7; break;   // 11x7
        default: *wl = *wr = 0; *h = 0; break;
    }
}

void stampInterior(ChunkStore& world, const InteriorData& room) {
    int32_t ax, ay;
    interiorAnchor(room.bx, room.by, &ax, &ay);
    int32_t x0 = ax - room.wl, x1 = ax + room.wr;
    int32_t y0 = ay, y1 = ay + room.h - 1;
    for (int32_t ty = y0; ty <= y1; ty++) {
        for (int32_t tx = x0; tx <= x1; tx++) {
            Tile& t = world.tileAt(tx, ty);
            t.terrain = Terrain::Floor;
            t.tilled = false;
            t.hasCrop = false;
            t.watered = false;
            t.decoration = Decoration::None;
            t.depleted = false;
            bool ring = tx == x0 || tx == x1 || ty == y0 || ty == y1;
            if (ring) {
                // Door in the south wall at the anchor column.
                t.placed = (tx == ax && ty == y1) ? Placed::Door : Placed::Wall;
                t.decoTier = 0;
            } else if (t.placed == Placed::Wall || t.placed == Placed::Door) {
                // Annexed a former wall line (room expansion) - clear it;
                // real furniture on interior tiles is left alone.
                t.placed = Placed::None;
            }
            world.markDirty(tx, ty);
        }
    }
}

InteriorData* roomContaining(std::vector<InteriorData>& interiors, int32_t tx, int32_t ty) {
    for (InteriorData& in : interiors) {
        int32_t ax, ay;
        interiorAnchor(in.bx, in.by, &ax, &ay);
        if (tx >= ax - in.wl && tx <= ax + in.wr && ty >= ay && ty <= ay + in.h - 1) {
            return &in;
        }
    }
    return nullptr;
}

} // namespace core
