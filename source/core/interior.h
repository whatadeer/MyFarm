#pragma once

#include <cstdint>
#include <vector>

#include "core/game_state.h"
#include "core/world.h"

// Building interiors: rooms are ordinary stamped tiles (Floor + Wall ring
// + a Door) in the reserved band kInteriorBandY tiles south of the
// overworld (see core/chunk.h for the band layout), one room per
// building, positions derived from the building's tile. Pure world/data
// logic - the scene owns only the warp, sfx, and produce hand-off.

namespace core {

// The room's anchor column / origin row for a building at (bx, by).
// 48-tile spacing per building coordinate keeps even adjacent buildings'
// rooms (max width ~31 tiles) from ever overlapping.
void interiorAnchor(int32_t bx, int32_t by, int32_t* ax, int32_t* ay);

// Initial room size for a building kind (walls included); h == 0 means
// the building has no interior.
void interiorSizeFor(Placed kind, uint8_t* wl, uint8_t* wr, uint8_t* h);

// (Re)stamps a room's tiles: Floor everywhere, Wall ring, Door at the
// anchor column of the south wall. Preserves furniture on interior tiles
// (only clears tiles that become walls or are newly annexed).
void stampInterior(ChunkStore& world, const InteriorData& room);

// The registry entry whose room rect contains an interior-band tile, or
// nullptr.
InteriorData* roomContaining(std::vector<InteriorData>& interiors, int32_t tx, int32_t ty);

} // namespace core
