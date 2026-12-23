#include "core/house_art.h"

#include <cmath>

namespace core {

bool isVillageHouse(Placed p) {
    return p == Placed::Cottage || p == Placed::Hut || p == Placed::Manor;
}

int houseStyleCount(Placed p) { return p == Placed::Cottage ? kCottageStyles : 1; }

int houseStyle(Placed p, uint8_t decoTier) { return decoTier % houseStyleCount(p); }

bool houseGrassSkirt(Terrain ground, Biome biome) {
    return ground == Terrain::Grass && biome != Biome::Snow;
}

float houseDoorCenterX(Placed p) {
    // From the art: the doorway spans source px 32..47 of the 64px small
    // house cell drawn 48 screen px left of the anchor (2x), i.e. the
    // anchor's east edge; the Manor's lands over the anchor's middle.
    return p == Placed::Manor ? 0.53f : 0.97f;
}

bool houseDoorWantsOpen(Placed p, float dx, float dy) {
    if (!isVillageHouse(p)) return false;
    // The house is solid, so "in front" means south of the anchor row:
    // within a tile and a quarter sideways, up to ~2 tiles out.
    return std::fabs(dx - houseDoorCenterX(p)) <= 1.25f && dy >= 1.0f && dy <= 3.0f;
}

static const uint8_t kOpenSeq[] = {0, 1, 2, 3, 4};
static const uint8_t kCloseSeq[] = {3, 2, 1, 5, 6, 7, 0};
constexpr int kOpenLen = sizeof(kOpenSeq);
constexpr int kCloseLen = sizeof(kCloseSeq);

int doorFrame(const DoorAnim& d) {
    switch (d.phase) {
        case DoorPhase::Closed: return 0;
        case DoorPhase::Opening: return kOpenSeq[d.idx % kOpenLen];
        case DoorPhase::Open: return 4;
        case DoorPhase::Closing: return kCloseSeq[d.idx % kCloseLen];
    }
    return 0;
}

void tickDoor(DoorAnim& d, float dt, bool want) {
    // Direction changes first, resuming from the frame on screen.
    int f = doorFrame(d);
    if (want && (d.phase == DoorPhase::Closed || d.phase == DoorPhase::Closing)) {
        // 1..4 map straight onto the opening run; a shut door (0, or the
        // nearly-shut 5..7 bounce) starts from the top.
        d.phase = DoorPhase::Opening;
        d.idx = (f >= 1 && f <= 4) ? static_cast<uint8_t>(f) : 0;
        d.t = 0.0f;
    } else if (!want && (d.phase == DoorPhase::Open || d.phase == DoorPhase::Opening)) {
        d.phase = DoorPhase::Closing;
        d.idx = 0;
        for (int i = 0; i < kCloseLen; i++) {
            if (kCloseSeq[i] == f) {
                d.idx = static_cast<uint8_t>(i);
                break;
            }
        }
        if (f == 0) d.idx = kCloseLen - 1; // never really opened
        d.t = 0.0f;
    }

    if (d.phase == DoorPhase::Closed || d.phase == DoorPhase::Open) return;
    d.t += dt;
    while (d.t >= kDoorFrameSec) {
        d.t -= kDoorFrameSec;
        d.idx++;
        int len = d.phase == DoorPhase::Opening ? kOpenLen : kCloseLen;
        if (d.idx >= len) {
            d.phase = d.phase == DoorPhase::Opening ? DoorPhase::Open : DoorPhase::Closed;
            d.idx = 0;
            d.t = 0.0f;
            return;
        }
    }
}

} // namespace core
