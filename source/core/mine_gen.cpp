#include "core/mine_gen.h"

#include "core/balance.h"

#include <utility>

namespace core {

// The scene's gameplay RNG (xorshift32), advanced in place so the mine
// draws from the same stream as every other gameplay roll. The call order
// below is load-bearing: identical (floor, state) must carve identical
// floors, and reordering calls would silently change every cave.
static uint32_t xorshift32(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

// Miner-tier flood from the spawn tile: everything a player who can mine
// any node in the way could stand on. Used by the completability repair
// at the end of generateMineFloor.
static void floodAsMiner(const MineFloorPlan& plan, bool reach[kMineH][kMineW]) {
    for (int y = 0; y < kMineH; y++) {
        for (int x = 0; x < kMineW; x++) reach[y][x] = false;
    }
    int stackX[kMineW * kMineH], stackY[kMineW * kMineH], top = 0;
    int sx = static_cast<int>(plan.spawnX), sy = static_cast<int>(plan.spawnY);
    reach[sy][sx] = true;
    stackX[top] = sx;
    stackY[top] = sy;
    top++;
    while (top > 0) {
        top--;
        int x = stackX[top], y = stackY[top];
        static const int kD[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& d : kD) {
            int nx = x + d[0], ny = y + d[1];
            if (nx < 0 || ny < 0 || nx >= kMineW || ny >= kMineH || reach[ny][nx]) continue;
            uint8_t c = plan.cells[ny][nx];
            if (mineCellBlocked(c) && c < kMineCellOre) continue; // ore passes: mine it
            reach[ny][nx] = true;
            stackX[top] = nx;
            stackY[top] = ny;
            top++;
        }
    }
}

void generateMineFloor(int floor, uint32_t& rngState, MineFloorPlan& plan) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

    // Solid rock, then drunken miners carve it out: snaking tunnels,
    // blasted-out chambers, branches and dead ends - a different cave
    // shape every floor, and connected by construction since every cut
    // starts from carved ground. Deeper floors are tighter and twistier.
    for (int y = 0; y < kMineH; y++) {
        for (int x = 0; x < kMineW; x++) plan.cells[y][x] = kMineCellWall;
    }
    int pct = 52 - floor * 2;
    if (pct < 34) pct = 34;
    int target = (kMineW - 2) * (kMineH - 2) * pct / 100;
    // The miner works through shuffled waypoints spanning the whole map,
    // half-biased toward the current one - so tunnels reach every region
    // and no floor ends up as one blob hugging an edge.
    int wpx[4] = {kMineW - 4, kMineW - 4, 4, kMineW / 2};
    int wpy[4] = {kMineH - 4, 3, kMineH - 4, kMineH / 2};
    if (rnd() % 2) {
        std::swap(wpx[0], wpx[1]);
        std::swap(wpy[0], wpy[1]);
    }
    if (rnd() % 2) {
        std::swap(wpx[2], wpx[3]);
        std::swap(wpy[2], wpy[3]);
    }
    int wp = 0;
    int cx = 3, cy = 3, open = 0, guard = 0;
    while (open < target && guard++ < 20000) {
        if (plan.cells[cy][cx] == kMineCellWall) {
            plan.cells[cy][cx] = kMineCellFloor;
            open++;
        }
        // The odd blast opens a small chamber around the miner.
        if (rnd() % 41 == 0) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = cx + dx, ny = cy + dy;
                    if (nx >= 1 && ny >= 1 && nx <= kMineW - 2 && ny <= kMineH - 2 &&
                        plan.cells[ny][nx] == kMineCellWall) {
                        plan.cells[ny][nx] = kMineCellFloor;
                        open++;
                    }
                }
            }
        }
        // Occasionally restart from somewhere already carved - branches.
        if (rnd() % 67 == 0) {
            for (int t = 0; t < 40; t++) {
                int rx = 1 + static_cast<int>(rnd() % (kMineW - 2));
                int ry = 1 + static_cast<int>(rnd() % (kMineH - 2));
                if (plan.cells[ry][rx] == kMineCellFloor) {
                    cx = rx;
                    cy = ry;
                    break;
                }
            }
        }
        int tx2 = wpx[wp], ty2 = wpy[wp];
        if (cx == tx2 && cy == ty2 && wp < 3) wp++;
        if (rnd() % 2 == 0) {
            // Biased step toward the current waypoint.
            if (tx2 != cx && (ty2 == cy || rnd() % 2)) {
                cx += tx2 > cx ? 1 : -1;
            } else if (ty2 != cy) {
                cy += ty2 > cy ? 1 : -1;
            }
        } else {
            int d = static_cast<int>(rnd() % 4);
            cx += (d == 0) - (d == 1);
            cy += (d == 2) - (d == 3);
        }
        if (cx < 1) cx = 1;
        if (cx > kMineW - 2) cx = kMineW - 2;
        if (cy < 1) cy = 1;
        if (cy > kMineH - 2) cy = kMineH - 2;
    }
    // Spawn corner: exit portal at (2,2), player just beside it.
    for (int y = 1; y <= 4; y++) {
        for (int x = 1; x <= 4; x++) plan.cells[y][x] = kMineCellFloor;
    }
    plan.cells[2][2] = kMineCellExitUp;
    plan.spawnX = 3.5f;
    plan.spawnY = 3.5f;

    // Hole down in the far half; if the carve never reached out there,
    // cut a corridor west from it until it meets open ground.
    bool holeDown = false;
    for (int tries = 0; tries < 200 && !holeDown; tries++) {
        int x = kMineW / 2 + static_cast<int>(rnd() % (kMineW / 2 - 2));
        int y = 2 + static_cast<int>(rnd() % (kMineH - 4));
        if (plan.cells[y][x] == kMineCellFloor) {
            plan.cells[y][x] = kMineCellHoleDown;
            holeDown = true;
        }
    }
    if (!holeDown) {
        int y = kMineH / 2, x = kMineW - 3;
        plan.cells[y][x] = kMineCellHoleDown;
        for (int cxw = x - 1; cxw >= 1 && plan.cells[y][cxw] == kMineCellWall; cxw--) {
            plan.cells[y][cxw] = kMineCellFloor;
        }
    }
    // Some floors hold a built BRICK ROOM (the old delvings): rectangular
    // grey-stone walls with a walkable arch doorway in the south face,
    // interior carved open - ores and foes may move in, making them
    // little treasure vaults.
    if (rnd() % 100 < 55) {
        int rw = 6 + static_cast<int>(rnd() % 4);
        // North AND south walls are TWO rows thick - wall-top band over
        // the brick face outside, the top band visible from inside -
        // exactly how the pack's promo assembles its rooms.
        int rh = 6 + static_cast<int>(rnd() % 3);
        int rx = 6 + static_cast<int>(rnd() % (kMineW - rw - 8));
        int ry = 1 + static_cast<int>(rnd() % (kMineH - rh - 3));
        bool okRoom = true;
        for (int y = ry; y < ry + rh && okRoom; y++) {
            for (int x = rx; x < rx + rw && okRoom; x++) {
                if ((x < 6 && y < 6) || plan.cells[y][x] == kMineCellHoleDown ||
                    plan.cells[y][x] == kMineCellExitUp) {
                    okRoom = false;
                }
            }
        }
        if (okRoom) {
            for (int y = ry; y < ry + rh; y++) {
                for (int x = rx; x < rx + rw; x++) {
                    bool ring = x == rx || x == rx + rw - 1 || y <= ry + 1 || y >= ry + rh - 2;
                    plan.cells[y][x] = ring ? kMineCellBrick : kMineCellFloor;
                }
            }
            // The doorway pierces both south rows: a dark passage inside,
            // the lantern arch on the outer face.
            int doorX = rx + rw / 2;
            plan.cells[ry + rh - 2][doorX] = kMineCellArch;
            plan.cells[ry + rh - 1][doorX] = kMineCellArch;
            // Cut a path from the door south until it meets open cave.
            for (int y = ry + rh; y < kMineH - 1; y++) {
                if (plan.cells[y][doorX] != kMineCellWall) break;
                plan.cells[y][doorX] = kMineCellFloor;
            }
        }
    }
    // A rail run with a cart, every other floor (flavor). The run bends
    // every few tiles so the corner track pieces actually see use - the
    // draw side picks straight/corner sprites from the connection mask.
    if (floor % 2 == 0) {
        int x = 4 + static_cast<int>(rnd() % (kMineW - 8));
        int y = 5 + static_cast<int>(rnd() % (kMineH - 10));
        bool horiz = rnd() % 2 == 0;
        int total = 9 + static_cast<int>(rnd() % 4);
        int leg = 3 + static_cast<int>(rnd() % 3);
        int cartX = -1, cartY = -1, laid = 0;
        for (int i = 0; i < total; i++) {
            if (x < 2 || y < 2 || x >= kMineW - 2 || y >= kMineH - 2) break;
            if (plan.cells[y][x] == kMineCellFloor) {
                plan.cells[y][x] = kMineCellRail;
                laid++;
                if (laid == total / 2) {
                    cartX = x;
                    cartY = y;
                }
            }
            if (--leg == 0) {
                horiz = !horiz;
                leg = 3 + static_cast<int>(rnd() % 3);
            }
            if (horiz) x++;
            else y++;
        }
        if (cartX >= 0 && plan.cells[cartY][cartX] == kMineCellRail) {
            plan.cells[cartY][cartX] = kMineCellCart;
        }
    }
    // Ore nodes, weighted by depth.
    int totalW = 0;
    for (const MineNodeInfo& n : kMineNodes) {
        if (floor >= n.minFloor) totalW += n.weight;
    }
    int nodeCount = 8 + (floor < 8 ? floor : 8);
    for (int placed = 0, tries = 0; placed < nodeCount && tries < 400; tries++) {
        int x = 1 + static_cast<int>(rnd() % (kMineW - 2));
        int y = 1 + static_cast<int>(rnd() % (kMineH - 2));
        if (plan.cells[y][x] != kMineCellFloor || (x < 6 && y < 6)) continue;
        int roll = static_cast<int>(rnd() % static_cast<uint32_t>(totalW));
        int kind = 0;
        for (int i = 0; i < 8; i++) {
            if (floor < kMineNodes[i].minFloor) continue;
            roll -= kMineNodes[i].weight;
            if (roll < 0) {
                kind = i;
                break;
            }
        }
        plan.cells[y][x] = static_cast<uint8_t>(kMineCellOre + kind);
        placed++;
    }
    // Enemies: slimes everywhere, bats from floor 2. Deeper = more and tougher.
    plan.foeCount = 0;
    int foeCount = 2 + floor * 2 / 3;
    if (foeCount > 8) foeCount = 8;
    int hpBonus = floor / 4;
    for (int placed = 0, tries = 0; placed < foeCount && tries < 300; tries++) {
        int x = 1 + static_cast<int>(rnd() % (kMineW - 2));
        int y = 1 + static_cast<int>(rnd() % (kMineH - 2));
        if (plan.cells[y][x] != kMineCellFloor || (x < 9 && y < 9)) continue;
        MineFoeSpawn s = {};
        s.kind = (floor >= 2 && rnd() % 10 < 4) ? 1 : 0;
        // Deep down, half the bats are the small, fast kind.
        if (s.kind == 1 && floor >= 6 && rnd() % 2 == 0) s.kind = 2;
        // Halloween foes swap in for some slimes and bats deeper down.
        // Decided by a hash of the spot, not extra RNG draws, so every
        // floor's layout stays byte-identical to before they existed.
        uint32_t h = static_cast<uint32_t>(x) * 73856093u ^ static_cast<uint32_t>(y) * 19349663u ^
                     static_cast<uint32_t>(floor) * 83492791u;
        h ^= h >> 13;
        h *= 0x5bd1e995u;
        h ^= h >> 15;
        if (s.kind == 0 && floor >= kSpiderFromFloor &&
            static_cast<int>(h % 100) < kSpiderSharePct) {
            s.kind = 3;
            s.variant = static_cast<uint8_t>((h >> 8) % 4);
            if (floor >= kGoldSpiderFromFloor &&
                static_cast<int>((h >> 12) % 100) < kGoldSpiderSharePct) {
                s.kind = 5;
            }
        } else if (s.kind == 1 && floor >= kGhostFromFloor &&
                   static_cast<int>((h >> 4) % 100) < kGhostSharePct) {
            s.kind = 4;
        }
        s.x = static_cast<float>(x) + 0.5f;
        s.y = static_cast<float>(y) + 0.5f;
        s.hp = foeBaseHp(s.kind) + hpBonus;
        s.aiT = 0.5f + static_cast<float>(rnd() % 20) / 10.0f;
        plan.foes[plan.foeCount++] = s;
        placed++;
    }
    // Completability repair. Ore pinching the only corridor is gameplay -
    // you mine your way down - but a parked cart or a brick-room ring
    // must never seal the descent outright: a floor whose hole down is
    // unreachable even for a player who mines every node in the way is a
    // dead end that silently forces climbing up to re-roll. When the
    // miner-tier flood can't touch the hole, cut an L-corridor from the
    // hole toward the spawn pocket until it meets reached ground - carts
    // demote to plain rail, walls and bricks clear, ore stays (it's a
    // minable pinch, not a seal). Draws no RNG and fires only on broken
    // floors, so every already-good floor stays byte-identical.
    bool reach[kMineH][kMineW];
    floodAsMiner(plan, reach);
    int hx = -1, hy = -1;
    for (int y = 0; y < kMineH && hx < 0; y++) {
        for (int x = 0; x < kMineW; x++) {
            if (plan.cells[y][x] == kMineCellHoleDown) {
                hx = x;
                hy = y;
                break;
            }
        }
    }
    if (hx >= 0 && !reach[hy][hx]) {
        int x = hx, y = hy;
        while (!reach[y][x] && !(x == 3 && y == 3)) {
            if (x != 3) x += x > 3 ? -1 : 1;
            else y += y > 3 ? -1 : 1;
            uint8_t& c = plan.cells[y][x];
            if (c == kMineCellCart) c = kMineCellRail;
            else if (c == kMineCellWall || c == kMineCellBrick) c = kMineCellFloor;
        }
    }
}

} // namespace core
