#pragma once

#include <cstdint>

#include "core/chunk.h"
#include "core/tile.h"

// Village-house art rules (step 7e): the pure, host-tested half of how a
// placed Cottage/Hut/Manor looks. The scene draws a door-less house body,
// a grass skirt when it stands on grass, a ground shadow, and the wooden
// door on top - animated by the DoorAnim state machine below.
namespace core {

bool isVillageHouse(Placed p);

// Restyle variants a house offers (the Hammer + A cycles them). Cottage:
// 0 = the classic dark wood with the blue roof (what every old save has),
// 1..3 = the light-wood cottage with blue / pink / yellow roofs.
constexpr int kCottageStyles = 4;
int houseStyleCount(Placed p);
// The style a tile's decoTier selects (out-of-range values wrap).
int houseStyle(Placed p, uint8_t decoTier);

// The *_with_grass art (tufts round the base) only on grass ground - and
// not in the Snowlands, where "grass" is drawn as snow. Dirt, paths and
// house floors get the plain sheets.
bool houseGrassSkirt(Terrain ground, Biome biome);

// --- The front door ----------------------------------------------------------
// Door center, in tiles from the anchor tile's west edge (the small houses'
// doorway sits right of the anchor; the Manor's is over it).
float houseDoorCenterX(Placed p);
// True when the player's feet (dx, dy = player position minus the anchor
// tile's NW corner, in tiles) are close in front of the door.
bool houseDoorWantsOpen(Placed p, float dx, float dy);

// Frames of wooden_door_spritesheet.png: 0 shut, 1..4 swinging open (4 =
// edge-on), 5..7 swinging back shut with a dust puff.
constexpr int kDoorFrames = 8;
constexpr float kDoorFrameSec = 0.07f;

enum class DoorPhase : uint8_t { Closed, Opening, Open, Closing };
struct DoorAnim {
    DoorPhase phase = DoorPhase::Closed;
    uint8_t idx = 0; // position within the opening/closing sequence
    float t = 0.0f;  // time in the current frame
};
// Advance by dt toward open (want) or shut. Reversing mid-swing picks up
// from the frame on screen rather than restarting.
void tickDoor(DoorAnim& d, float dt, bool want);
// The spritesheet frame (0..7) to draw now.
int doorFrame(const DoorAnim& d);

} // namespace core
