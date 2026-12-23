#pragma once

#include <cstddef>
#include <cstdint>

#include "core/item_db.h"
#include "core/tile.h"

// The contextual-action decision: what would A (and B) do on the faced
// tile right now? ONE pure resolver drives both the executor
// (WorldScene::doContextualAction / doDigAction) and the top-screen
// prompt bar (contextPrompts), so the label shown and the action taken
// cannot drift apart - they are the same decision. The scene snapshots
// everything the priority chain needs into a ctx struct, the resolver
// ranks it, and the label function renders the chosen action's prompt
// ("" hides the prompt; some rungs deliberately act without advertising,
// e.g. a not-ready node explains itself when pressed).
//
// The resolver decides the ATTEMPTED action; outcome gates that only
// affect the result message (skill level, affordability, cooldown text)
// stay with the executor, which is why ctx carries no skill levels.

namespace core {

enum class ActionA : uint8_t {
    None,
    // 0. Loose items trump everything.
    PickUpGround,
    // 1. Placed-building interactions.
    Descend, OpenChest, EnterBuilding, CollectHoney, OpenCraft,
    Sleep, ExpandWing, CheckMail, ToggleTrough, Restyle,
    // 1.9 / 2. Creatures near the faced tile.
    InstructClone, FeedWild,
    // 3.x Toolless gathering.
    Harvest, PocketPebble, HaulLog,
    // 4.x Forage nodes and blooms.
    ClearBushStump, ForageBush, ForageMushroom, ForageWildPatch,
    ForageNest,
    BakePie,
    WildPatchGrowing, PickFlowers,
    // 5.x The Hammer, and toolless fruit picking.
    HammerShake, HammerBonk, HammerBuild, PickFruit,
    // 6/7. Tools and materials.
    Till, ChopTree, AxeWrongNode, MineRock, GrubStump, PickaxeWrongNode,
    FillCan, FillTray, WaterCrop, PourWater, CastLine,
    BuildWorkbench, PlantSapling,
    // 8-10. Seeds, legacy placeables, minecarts.
    PlantSeed, PlaceItem, RideRail,
    // 11. The survival RPG (appended): eat or drink what you're holding
    // when nothing on the faced tile wants A.
    Eat,
    // RPG stations and spirits (appended): open the Campfire/Forge/
    // Cauldron menu, draw sap from a tap, calm a ghost, talk to a housed
    // spirit, make a shrine offering, or wake its boss.
    OpenStation, CollectSap, CalmSpirit, TalkSpirit, OfferShrine, SummonBoss,
    // A night foe or boss in reach: swing at it (outranks everything).
    Attack,
    // Leftover art: Campfire winter treats (appended).
    BakeGingerbread, BrewCocoa,
};

// Snapshot of everything the A-priority chain needs. Plain data only -
// the resolver never reaches into scene or world state.
struct ActionCtxA {
    Tile tile;                 // the faced tile, verbatim
    int64_t now = 0;
    ItemId selected = kItemNone;
    bool groundItem = false;   // dropped stack sits on the faced tile
    bool cloneNear = false;    // clone within instruct radius
    int wildNearKind = -1;     // first wild animal near the faced tile,
                               // executor rule (ambient fish excluded);
                               // -1 = none
    bool interior = false;     // player is inside a building
    bool roomEndWall = false;  // faced tile is the E/W END wall of an
                               // expandable home (Cottage/Hut/Manor)
    bool bloomVisible = false; // wild flowers on this tile right now
    int wildPatchStage = 3;    // wildStageAt() for pumpkin/sunflower
    bool fruitPickReady = false; // fruit-pick cooldown elapsed (label gate)
    bool benchPlaceable = false; // canPlaceTerrain(Workbench) here (label gate)
    bool placeableCanPlace = false; // canPlaceGhost for a selected placeable
    int seedSpecies = -1;      // crop species index if selected is a seed
    bool standingOnRail = false; // player's own tile is Rail
    bool canEat = false;       // selected is food/drink and it would do something
    bool foeNear = false;      // a night foe or boss within swing reach
    bool ghostNear = false;    // a wandering ghost by the faced tile
    bool spiritNear = false;   // a housed spirit villager by the faced tile
    bool shrineRestored = false; // the faced Shrine's school is already lit
    bool bossReady = false;    // ...and its boss can be summoned now
};

ActionA resolveActionA(const ActionCtxA& c);

// Prompt-bar label for the resolved action. Writes "" to hide.
void actionLabelA(ActionA a, const ActionCtxA& c, char* out, size_t n);

enum class ActionB : uint8_t {
    None,
    Demolish,
    DemolishChestFull,    // guard: the chest still holds items
    DemolishHasResidents, // guard: animals live in this coop/barn
    DemolishLoadBearing,  // guard: interior ring wall / exit door
    UnTill, FillHole, DigUp, Dig,
};

struct ActionCtxB {
    Tile tile;
    bool interior = false;
    bool roomRingWall = false; // faced wall/door sits on its room's ring
    bool chestEmpty = true;    // meaningful when placed == Chest
    bool hasResidents = false; // meaningful when placed == Coop/Barn
};

ActionB resolveActionB(const ActionCtxB& c);
void actionLabelB(ActionB b, char* out, size_t n);

} // namespace core
