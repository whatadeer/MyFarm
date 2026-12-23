#include "core/actions.h"

#include <cstdio>

#include "core/balance.h"
#include "core/crop.h"
#include "core/daylight.h"
#include "core/house_art.h"

namespace core {

// The rung order below IS the game's A-button rulebook, kept in the
// executor's historical order. Two deliberate unifications from the old
// hand-mirrored pair (world_scene's dispatcher and prompt bar, which had
// drifted): the ripe-crop harvest outranks the Hammer for the PROMPT too
// (the executor always harvested first while the prompt claimed Build),
// and a tool aimed at nothing no longer swallows the press - the chain
// falls through to the minecart rung, as the prompt always advertised.

static bool isRestylable(Placed p, bool interior) {
    switch (p) {
        case Placed::Chair:
        case Placed::Table:
        case Placed::Rug:
        case Placed::RugLong:
        case Placed::Bed:
        case Placed::Lamp:
        case Placed::Candle:
        case Placed::Gravestone:
        case Placed::Dresser:
        case Placed::Stool:
        case Placed::Bench:
        case Placed::HayBale:
        case Placed::Present:
            return true;
        case Placed::Wall:
            // Overworld walls toggle tall facade <-> low trim; interior
            // walls are structural (or the expand rung caught them).
            return !interior;
        default:
            return false;
    }
}

static bool sleepHour(int64_t now) {
    float h = dayHour(now);
    return h >= 20.0f || h < 6.0f;
}

ActionA resolveActionA(const ActionCtxA& c) {
    // -1. Something hostile in reach: fight first, tidy up later.
    if (c.foeNear) return ActionA::Attack;
    const Tile& t = c.tile;

    // 0. A dropped item stack: pick it up, regardless of anything else.
    if (c.groundItem) return ActionA::PickUpGround;

    // 1. Placed-building interactions.
    switch (t.placed) {
        case Placed::MineShaft: return ActionA::Descend;
        case Placed::Chest: return ActionA::OpenChest;
        case Placed::Coop:
        case Placed::Barn:
        case Placed::Camp:
        case Placed::Cottage:
        case Placed::Hut:
        case Placed::Manor:
            // Holding the Hammer, A renovates the outside instead of going
            // in: it cycles the house's style (decoTier), when it has more
            // than one (the Cottage's dark/light wood and roof colors).
            if (c.selected == kItemHammer && houseStyleCount(t.placed) > 1) {
                return ActionA::Restyle;
            }
            return ActionA::EnterBuilding;
        case Placed::Beehive: return ActionA::CollectHoney;
        case Placed::Workbench: return ActionA::OpenCraft;
        case Placed::Bed:
            // At night A sleeps; by day it falls through to restyling.
            if (sleepHour(c.now)) return ActionA::Sleep;
            break;
        case Placed::Mailbox: return ActionA::CheckMail;
        case Placed::Campfire:
            if (c.selected == kItemPumpkin) return ActionA::BakePie;
            if (c.selected == kItemWheat) return ActionA::BakeGingerbread;
            if (c.selected == kItemMilk) return ActionA::BrewCocoa;
            return ActionA::OpenStation; // cooking happens over the fire
        case Placed::Forge:
        case Placed::Cauldron: return ActionA::OpenStation;
        case Placed::SapTap: return ActionA::CollectSap;
        case Placed::Shrine:
            if (!c.shrineRestored) return ActionA::OfferShrine;
            if (c.bossReady) return ActionA::SummonBoss;
            break;
        case Placed::Trough: return ActionA::ToggleTrough;
        default: break;
    }
    // Home renovation: A on an END wall inside an expandable home pushes
    // the wing out. Other interior walls fall through (load-bearing - the
    // press goes unclaimed unless a later rung wants it).
    if (c.interior && t.placed == Placed::Wall && c.roomEndWall) return ActionA::ExpandWing;
    if (isRestylable(t.placed, c.interior)) return ActionA::Restyle;

    // 1.8 Spirits: calm a wandering ghost, or talk to a housed one.
    if (c.ghostNear) return ActionA::CalmSpirit;
    if (c.spiritNear) return ActionA::TalkSpirit;

    // 1.9 The clone on/next to the faced tile: cycle its orders.
    if (c.cloneNear) return ActionA::InstructClone;

    // 2. A wild animal near the faced tile: offer what you're holding.
    if (c.wildNearKind >= 0) return ActionA::FeedWild;

    // 3. Ripe crop: harvest with anything (yes, even the Hammer - this
    // outranks rung 5).
    if (canHarvest(t, c.now)) return ActionA::Harvest;

    // 3.5 / 3.6 Loose pebbles and deadfall logs: pocket, no tool.
    if (t.decoration == Decoration::Pebble) return ActionA::PocketPebble;
    if (t.decoration == Decoration::FallenLog) return ActionA::HaulLog;

    // 4. Forage nodes need no tool; the Axe clears a regrowing bush stump
    // for good instead (opposite-tool rule, mirrored by the Pickaxe on
    // tree stumps in rung 7).
    if (t.decoration == Decoration::Bush) {
        if (c.selected == kItemAxe && t.depleted && !nodeReady(t, c.now)) {
            return ActionA::ClearBushStump;
        }
        return ActionA::ForageBush;
    }
    if (t.decoration == Decoration::Mushroom) return ActionA::ForageMushroom;
    if (t.decoration == Decoration::SpiderNest) return ActionA::ForageNest;
    if (t.decoration == Decoration::WildPumpkin || t.decoration == Decoration::WildSunflower) {
        return c.wildPatchStage < 3 ? ActionA::WildPatchGrowing : ActionA::ForageWildPatch;
    }

    // 4.5 Wild blooms: pick flowers.
    if (c.bloomVisible) return ActionA::PickFlowers;

    // 5. Hammer: bonk nodes for freebies, otherwise place the ghost.
    if (c.selected == kItemHammer) {
        if (t.decoration == Decoration::Tree && nodeReady(t, c.now)) return ActionA::HammerShake;
        if (t.decoration == Decoration::Rock) return ActionA::HammerBonk;
        return ActionA::HammerBuild;
    }

    // 5.5 Toolless fruit picking off a ready fruit-tier tree (the Axe
    // commits to felling instead). The pick cooldown only shapes the
    // outcome message, so it lives with the executor.
    if (t.decoration == Decoration::Tree && t.decoTier >= kNodeTiers - 1 &&
        nodeReady(t, c.now) && c.selected != kItemAxe) {
        return ActionA::PickFruit;
    }

    // 6. The Hoe works the soil.
    if (c.selected == kItemHoe && canTill(t)) return ActionA::Till;

    // 7. Tool / material aimed at the faced tile. A tool with no valid
    // target falls THROUGH (the old executor returned early here, so a
    // held Axe on a rail tile ate the press the prompt promised to Ride).
    switch (c.selected) {
        case kItemAxe:
            if (t.decoration == Decoration::Tree) return ActionA::ChopTree;
            if (t.decoration == Decoration::Rock) return ActionA::AxeWrongNode;
            break;
        case kItemPickaxe:
            if (t.decoration == Decoration::Rock) return ActionA::MineRock;
            if (t.decoration == Decoration::Tree) {
                return (t.depleted && !nodeReady(t, c.now)) ? ActionA::GrubStump
                                                            : ActionA::PickaxeWrongNode;
            }
            break;
        case kItemWateringCan:
            if (t.terrain == Terrain::Water || t.placed == Placed::Well) return ActionA::FillCan;
            break;
        case kItemWateringCanFull:
            if (t.placed == Placed::WaterTray && t.decoTier != 0) return ActionA::FillTray;
            if (t.hasCrop && !t.watered) return ActionA::WaterCrop;
            if (t.terrain == Terrain::Hole && t.placed == Placed::None) return ActionA::PourWater;
            break;
        case kItemFishingRod:
        case kItemFishingRod2:
            if (t.terrain == Terrain::Water) return ActionA::CastLine;
            break;
        case kItemWood:
            return ActionA::BuildWorkbench;
        case kItemSapling:
            if (t.terrain == Terrain::Hole) return ActionA::PlantSapling;
            break;
        default:
            break;
    }

    // 8. Seeds - species selected and the tile takes a planting.
    if (c.seedSpecies >= 0 && canPlant(t)) return ActionA::PlantSeed;

    // 9. Legacy placeables selected directly.
    if (c.placeableCanPlace) return ActionA::PlaceItem;

    // 10. Nothing else claimed it and standing on a rail: ride.
    if (c.standingOnRail) return ActionA::RideRail;

    // 11. Food or drink in hand and nothing else wants A: eat it.
    if (c.canEat) return ActionA::Eat;

    return ActionA::None;
}

void actionLabelA(ActionA a, const ActionCtxA& c, char* out, size_t n) {
    const Tile& t = c.tile;
    out[0] = 0;
    switch (a) {
        case ActionA::None: break;
        case ActionA::PickUpGround:
        case ActionA::PocketPebble:
        case ActionA::HaulLog: snprintf(out, n, "Pick up"); break;
        case ActionA::Descend: snprintf(out, n, "Descend"); break;
        case ActionA::OpenChest: snprintf(out, n, "Open"); break;
        case ActionA::EnterBuilding: snprintf(out, n, "Enter"); break;
        case ActionA::CollectHoney: snprintf(out, n, "Collect"); break;
        case ActionA::OpenCraft: snprintf(out, n, "Craft"); break;
        case ActionA::Sleep: snprintf(out, n, "Sleep"); break;
        case ActionA::ExpandWing:
            snprintf(out, n, "Expand (%dW %dS)", kCostExpand.wood, kCostExpand.stone);
            break;
        case ActionA::CheckMail: snprintf(out, n, "Check mail"); break;
        case ActionA::ToggleTrough: snprintf(out, n, t.decoTier ? "Empty hay" : "Add hay"); break;
        case ActionA::Restyle:
            if (t.placed == Placed::Chair) snprintf(out, n, "Rotate");
            else if (t.placed == Placed::Table || t.placed == Placed::Dresser ||
                     t.placed == Placed::Stool || t.placed == Placed::Bench) {
                snprintf(out, n, "Swap wood");
            } else if (t.placed == Placed::HayBale) snprintf(out, n, "Stack");
            else snprintf(out, n, "Restyle");
            break;
        case ActionA::InstructClone: snprintf(out, n, "Instruct clone"); break;
        case ActionA::FeedWild:
            // Frogs keep their surprise: the prompt stays quiet and the
            // press explains ("free spirits"). Everything else advertises
            // the offer, tameable or not.
            if (c.wildNearKind != 2) snprintf(out, n, "Feed");
            break;
        case ActionA::Harvest: snprintf(out, n, "Harvest"); break;
        case ActionA::ClearBushStump:
        case ActionA::GrubStump: snprintf(out, n, "Clear stump"); break;
        case ActionA::BakePie: snprintf(out, n, "Bake pie"); break;
        case ActionA::BakeGingerbread: snprintf(out, n, "Bake gingerbread"); break;
        case ActionA::BrewCocoa: snprintf(out, n, "Brew cocoa"); break;
        case ActionA::ForageNest:
            if (nodeReady(t, c.now)) snprintf(out, n, "Gather silk");
            break;
        case ActionA::ForageBush:
        case ActionA::ForageMushroom:
            if (nodeReady(t, c.now)) snprintf(out, n, "Forage");
            break;
        case ActionA::ForageWildPatch:
            if (nodeReady(t, c.now)) snprintf(out, n, "Forage");
            break;
        case ActionA::WildPatchGrowing: break;
        case ActionA::PickFlowers: snprintf(out, n, "Pick flowers"); break;
        case ActionA::HammerShake: snprintf(out, n, "Shake"); break;
        case ActionA::HammerBonk: snprintf(out, n, "Bonk"); break;
        case ActionA::HammerBuild: snprintf(out, n, "Build"); break;
        case ActionA::PickFruit:
            if (c.fruitPickReady) snprintf(out, n, "Pick fruit");
            break;
        case ActionA::Till: snprintf(out, n, "Till"); break;
        case ActionA::ChopTree:
            if (nodeReady(t, c.now)) snprintf(out, n, "Chop");
            break;
        case ActionA::AxeWrongNode:
        case ActionA::PickaxeWrongNode: break; // the press explains
        case ActionA::MineRock:
            if (nodeReady(t, c.now)) snprintf(out, n, "Mine");
            break;
        case ActionA::FillCan: snprintf(out, n, "Fill can"); break;
        case ActionA::FillTray: snprintf(out, n, "Fill tray"); break;
        case ActionA::WaterCrop: snprintf(out, n, "Water"); break;
        case ActionA::PourWater: snprintf(out, n, "Pour"); break;
        case ActionA::CastLine: snprintf(out, n, "Cast"); break;
        case ActionA::BuildWorkbench:
            if (c.benchPlaceable) snprintf(out, n, "Build bench");
            break;
        case ActionA::PlantSapling:
        case ActionA::PlantSeed: snprintf(out, n, "Plant"); break;
        case ActionA::PlaceItem: snprintf(out, n, "Place"); break;
        case ActionA::RideRail: snprintf(out, n, "Ride"); break;
        case ActionA::Eat: snprintf(out, n, "Eat"); break;
        case ActionA::OpenStation:
            snprintf(out, n, "%s", t.placed == Placed::Forge      ? "Smith"
                                   : t.placed == Placed::Cauldron ? "Brew"
                                                                  : "Cook");
            break;
        case ActionA::CollectSap: snprintf(out, n, "Collect"); break;
        case ActionA::CalmSpirit: snprintf(out, n, "Calm"); break;
        case ActionA::TalkSpirit: snprintf(out, n, "Talk"); break;
        case ActionA::OfferShrine: snprintf(out, n, "Offer"); break;
        case ActionA::SummonBoss: snprintf(out, n, "Summon"); break;
        case ActionA::Attack: snprintf(out, n, "Attack"); break;
    }
}

ActionB resolveActionB(const ActionCtxB& c) {
    const Tile& t = c.tile;
    if (t.placed == Placed::Shrine) return ActionB::None; // shrines can't be dug up
    if (t.placed != Placed::None) {
        // Guards, in the executor's order; shovelPreview would say
        // Removed for all of these.
        if (t.placed == Placed::Chest && !c.chestEmpty) return ActionB::DemolishChestFull;
        if ((t.placed == Placed::Coop || t.placed == Placed::Barn) && c.hasResidents) {
            return ActionB::DemolishHasResidents;
        }
        if (c.interior && (t.placed == Placed::Wall || t.placed == Placed::Door) &&
            c.roomRingWall) {
            return ActionB::DemolishLoadBearing;
        }
        return ActionB::Demolish;
    }
    // Everything else mirrors the shovel itself.
    switch (shovelPreview(t)) {
        case ShovelResult::Untilled:
            // The shovel reuses Untilled for ripping paths/floors back to
            // dirt; the label tells them apart by what's underfoot.
            return t.tilled ? ActionB::UnTill : ActionB::DigUp;
        case ShovelResult::Filled: return ActionB::FillHole;
        case ShovelResult::Dug: return ActionB::Dig;
        case ShovelResult::Removed: // unreachable: placed handled above
        case ShovelResult::Blocked: break;
    }
    return ActionB::None;
}

void actionLabelB(ActionB b, char* out, size_t n) {
    out[0] = 0;
    switch (b) {
        case ActionB::None: break;
        case ActionB::Demolish:
        case ActionB::DemolishChestFull:
        case ActionB::DemolishHasResidents: snprintf(out, n, "Demolish"); break;
        case ActionB::DemolishLoadBearing: break; // structural: no prompt
        case ActionB::UnTill: snprintf(out, n, "Un-till"); break;
        case ActionB::FillHole: snprintf(out, n, "Fill"); break;
        case ActionB::DigUp: snprintf(out, n, "Dig up"); break;
        case ActionB::Dig: snprintf(out, n, "Dig"); break;
    }
}

} // namespace core
