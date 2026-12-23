// Host-native tests for core/actions: the ONE resolver behind both the
// A/B executors and the prompt bar. The priority chain here is the
// game's button rulebook, so these tests pin rung order, the deliberate
// unifications that fixed prompt-vs-action drift, and every label.
#include "core/actions.h"

#include <cstring>

#include "core/balance.h"
#include "core/crop.h"
#include "core/daylight.h"

#include "minitest.h"

using core::ActionA;
using core::ActionB;
using core::ActionCtxA;
using core::ActionCtxB;
using core::Decoration;
using core::Placed;
using core::Terrain;

static char gLabel[32];

static const char* labelA(const ActionCtxA& c) {
    core::actionLabelA(core::resolveActionA(c), c, gLabel, sizeof(gLabel));
    return gLabel;
}

static const char* labelB(const ActionCtxB& c) {
    core::actionLabelB(core::resolveActionB(c), gLabel, sizeof(gLabel));
    return gLabel;
}

// A `now` that lands in the sleep window (20:00-6:00) and one that
// doesn't, found by scanning the real day clock rather than assuming
// its phase.
static int64_t findHour(bool night) {
    for (int64_t t = 0; t < core::kDayLengthSec; t += 30) {
        float h = core::dayHour(t);
        bool isNight = h >= 20.0f || h < 6.0f;
        if (isNight == night) return t;
    }
    return 0;
}

static void test_ground_item_trumps_everything() {
    ActionCtxA c;
    c.groundItem = true;
    c.tile.placed = Placed::Chest;      // would be OpenChest
    c.selected = core::kItemHammer;     // would be HammerBuild
    c.cloneNear = true;
    CHECK(core::resolveActionA(c) == ActionA::PickUpGround);
    CHECK_STREQ(labelA(c), "Pick up");
}

static void test_harvest_outranks_hammer() {
    // The old prompt claimed "Build" here while A actually harvested -
    // the drift that motivated the unification. One truth now.
    ActionCtxA c;
    c.selected = core::kItemHammer;
    c.tile.tilled = true;
    core::plantCrop(c.tile, 0, 0);
    c.now = 1000000; // long ripe
    CHECK(core::canHarvest(c.tile, c.now));
    CHECK(core::resolveActionA(c) == ActionA::Harvest);
    CHECK_STREQ(labelA(c), "Harvest");
    // Without the crop the Hammer builds as ever.
    ActionCtxA h;
    h.selected = core::kItemHammer;
    CHECK(core::resolveActionA(h) == ActionA::HammerBuild);
    CHECK_STREQ(labelA(h), "Build");
}

static void test_tool_falls_through_to_rail() {
    // The old executor's early return made a held Axe on a rail eat the
    // press the prompt promised to Ride. Unified: tools with no target
    // fall through.
    ActionCtxA c;
    c.selected = core::kItemAxe;
    c.standingOnRail = true;
    CHECK(core::resolveActionA(c) == ActionA::RideRail);
    CHECK_STREQ(labelA(c), "Ride");
    // Same for a fishing rod aimed at plain grass.
    c.selected = core::kItemFishingRod;
    CHECK(core::resolveActionA(c) == ActionA::RideRail);
    // But a tool WITH a target still wins over the rail underfoot.
    c.selected = core::kItemAxe;
    c.tile.decoration = Decoration::Tree;
    CHECK(core::resolveActionA(c) == ActionA::ChopTree);
}

static void test_placed_interactions() {
    ActionCtxA c;
    c.tile.placed = Placed::MineShaft;
    CHECK(core::resolveActionA(c) == ActionA::Descend);
    CHECK_STREQ(labelA(c), "Descend");
    c.tile.placed = Placed::Chest;
    CHECK_STREQ(labelA(c), "Open");
    c.tile.placed = Placed::Manor;
    CHECK(core::resolveActionA(c) == ActionA::EnterBuilding);
    // Hammer + A on a Cottage restyles it (wood/roof); houses with a
    // single style still let you in, and A without the Hammer enters.
    c.tile.placed = Placed::Cottage;
    CHECK(core::resolveActionA(c) == ActionA::EnterBuilding);
    CHECK_STREQ(labelA(c), "Enter");
    c.selected = core::kItemHammer;
    CHECK(core::resolveActionA(c) == ActionA::Restyle);
    CHECK_STREQ(labelA(c), "Restyle");
    c.tile.placed = Placed::Manor;
    CHECK(core::resolveActionA(c) == ActionA::EnterBuilding);
    c.tile.placed = Placed::Hut;
    CHECK(core::resolveActionA(c) == ActionA::EnterBuilding);
    c.selected = core::kItemNone;
    c.tile.placed = Placed::Beehive;
    CHECK_STREQ(labelA(c), "Collect");
    c.tile.placed = Placed::Workbench;
    CHECK_STREQ(labelA(c), "Craft");
    c.tile.placed = Placed::Mailbox;
    CHECK_STREQ(labelA(c), "Check mail");
    c.tile.placed = Placed::Chair;
    CHECK(core::resolveActionA(c) == ActionA::Restyle);
    CHECK_STREQ(labelA(c), "Rotate");
    c.tile.placed = Placed::Table;
    CHECK_STREQ(labelA(c), "Swap wood");
    c.tile.placed = Placed::HayBale;
    CHECK_STREQ(labelA(c), "Stack");
    c.tile.placed = Placed::Rug;
    CHECK_STREQ(labelA(c), "Restyle");
    c.tile.placed = Placed::Trough;
    CHECK(core::resolveActionA(c) == ActionA::ToggleTrough);
    CHECK_STREQ(labelA(c), "Add hay");
    c.tile.decoTier = 1;
    CHECK_STREQ(labelA(c), "Empty hay");
}

static void test_bed_sleeps_at_night_restyles_by_day() {
    ActionCtxA c;
    c.tile.placed = Placed::Bed;
    c.now = findHour(true);
    CHECK(core::resolveActionA(c) == ActionA::Sleep);
    CHECK_STREQ(labelA(c), "Sleep");
    c.now = findHour(false);
    CHECK(core::resolveActionA(c) == ActionA::Restyle);
    CHECK_STREQ(labelA(c), "Restyle");
}

static void test_interior_walls() {
    ActionCtxA c;
    c.interior = true;
    c.tile.placed = Placed::Wall;
    c.roomEndWall = true;
    CHECK(core::resolveActionA(c) == ActionA::ExpandWing);
    char want[32];
    snprintf(want, sizeof(want), "Expand (%dW %dS)", core::kCostExpand.wood,
             core::kCostExpand.stone);
    CHECK_STREQ(labelA(c), want);
    // A mid-ring interior wall claims nothing - the press falls through.
    c.roomEndWall = false;
    CHECK(core::resolveActionA(c) == ActionA::None);
    CHECK_STREQ(labelA(c), "");
    // Overworld walls restyle (facade <-> trim).
    ActionCtxA o;
    o.tile.placed = Placed::Wall;
    CHECK(core::resolveActionA(o) == ActionA::Restyle);
    CHECK_STREQ(labelA(o), "Restyle");
}

static void test_wild_feed_and_the_coy_frog() {
    ActionCtxA c;
    c.wildNearKind = 0; // chicken
    CHECK(core::resolveActionA(c) == ActionA::FeedWild);
    CHECK_STREQ(labelA(c), "Feed");
    c.wildNearKind = 2; // frog: acts (ribbits) but never advertises
    CHECK(core::resolveActionA(c) == ActionA::FeedWild);
    CHECK_STREQ(labelA(c), "");
    c.wildNearKind = 6; // wolf: the offer shows, the wolf declines
    CHECK_STREQ(labelA(c), "Feed");
}

static void test_stump_clearing_advertises() {
    // Axe on a regrowing bush stump / pickaxe on a tree stump: both act,
    // and now both say so (the old prompt showed nothing).
    ActionCtxA bush;
    bush.selected = core::kItemAxe;
    bush.tile.decoration = Decoration::Bush;
    bush.tile.depleted = true;
    bush.tile.timestamp = 1000;
    bush.now = 1001; // deep inside the regrow window
    CHECK(!core::nodeReady(bush.tile, bush.now));
    CHECK(core::resolveActionA(bush) == ActionA::ClearBushStump);
    CHECK_STREQ(labelA(bush), "Clear stump");

    ActionCtxA tree;
    tree.selected = core::kItemPickaxe;
    tree.tile.decoration = Decoration::Tree;
    tree.tile.depleted = true;
    tree.tile.timestamp = 1000;
    tree.now = 1001;
    CHECK(core::resolveActionA(tree) == ActionA::GrubStump);
    CHECK_STREQ(labelA(tree), "Clear stump");
    // A standing tree still shrugs the pickaxe off.
    tree.tile.depleted = false;
    CHECK(core::resolveActionA(tree) == ActionA::PickaxeWrongNode);
    CHECK_STREQ(labelA(tree), "");
}

static void test_forage_and_patches() {
    ActionCtxA c;
    c.tile.decoration = Decoration::Bush;
    CHECK(core::resolveActionA(c) == ActionA::ForageBush);
    CHECK_STREQ(labelA(c), "Forage");
    // Regrowing: still the resolved action (A explains), label hidden.
    c.tile.depleted = true;
    c.tile.timestamp = 1000;
    c.now = 1001;
    CHECK(core::resolveActionA(c) == ActionA::ForageBush);
    CHECK_STREQ(labelA(c), "");

    ActionCtxA p;
    p.tile.decoration = Decoration::WildPumpkin;
    p.wildPatchStage = 2;
    CHECK(core::resolveActionA(p) == ActionA::WildPatchGrowing);
    CHECK_STREQ(labelA(p), "");
    p.wildPatchStage = 3;
    CHECK(core::resolveActionA(p) == ActionA::ForageWildPatch);
    CHECK_STREQ(labelA(p), "Forage");
}

static void test_fruit_pick_and_chop() {
    ActionCtxA c;
    c.tile.decoration = Decoration::Tree;
    c.tile.decoTier = 2; // fruit tier
    c.fruitPickReady = true;
    CHECK(core::resolveActionA(c) == ActionA::PickFruit);
    CHECK_STREQ(labelA(c), "Pick fruit");
    c.fruitPickReady = false; // still acts (explains the cooldown), no ad
    CHECK(core::resolveActionA(c) == ActionA::PickFruit);
    CHECK_STREQ(labelA(c), "");
    // The Axe commits to felling instead.
    c.selected = core::kItemAxe;
    CHECK(core::resolveActionA(c) == ActionA::ChopTree);
    CHECK_STREQ(labelA(c), "Chop");
}

static void test_watering_can_chain() {
    ActionCtxA c;
    c.selected = core::kItemWateringCanFull;
    c.tile.placed = Placed::WaterTray;
    c.tile.decoTier = 1;
    CHECK(core::resolveActionA(c) == ActionA::FillTray);
    CHECK_STREQ(labelA(c), "Fill tray");

    ActionCtxA w;
    w.selected = core::kItemWateringCanFull;
    w.tile.tilled = true;
    core::plantCrop(w.tile, 0, 0);
    w.now = 1; // still growing - not harvestable, so watering wins
    CHECK(core::resolveActionA(w) == ActionA::WaterCrop);
    CHECK_STREQ(labelA(w), "Water");

    ActionCtxA h;
    h.selected = core::kItemWateringCanFull;
    h.tile.terrain = Terrain::Hole;
    CHECK(core::resolveActionA(h) == ActionA::PourWater);
    CHECK_STREQ(labelA(h), "Pour");

    ActionCtxA e;
    e.selected = core::kItemWateringCan;
    e.tile.terrain = Terrain::Water;
    CHECK(core::resolveActionA(e) == ActionA::FillCan);
    CHECK_STREQ(labelA(e), "Fill can");
    e.tile.terrain = Terrain::Grass;
    e.tile.placed = Placed::Well;
    CHECK(core::resolveActionA(e) == ActionA::FillCan);
}

static void test_seeds_and_placeables() {
    ActionCtxA c;
    c.seedSpecies = 0;
    c.tile.tilled = true;
    CHECK(core::resolveActionA(c) == ActionA::PlantSeed);
    CHECK_STREQ(labelA(c), "Plant");
    c.tile.tilled = false; // no soil: falls through
    CHECK(core::resolveActionA(c) == ActionA::None);

    ActionCtxA p;
    p.placeableCanPlace = true;
    CHECK(core::resolveActionA(p) == ActionA::PlaceItem);
    CHECK_STREQ(labelA(p), "Place");
}

static void test_bench_label_gated_by_placeability() {
    ActionCtxA c;
    c.selected = core::kItemWood;
    c.benchPlaceable = true;
    CHECK(core::resolveActionA(c) == ActionA::BuildWorkbench);
    CHECK_STREQ(labelA(c), "Build bench");
    c.benchPlaceable = false; // still the action (explains), label hides
    CHECK(core::resolveActionA(c) == ActionA::BuildWorkbench);
    CHECK_STREQ(labelA(c), "");
}

static void test_b_resolution() {
    ActionCtxB c;
    c.tile.placed = Placed::Fence;
    CHECK(core::resolveActionB(c) == ActionB::Demolish);
    CHECK_STREQ(labelB(c), "Demolish");

    c.tile.placed = Placed::Chest;
    c.chestEmpty = false;
    CHECK(core::resolveActionB(c) == ActionB::DemolishChestFull);
    CHECK_STREQ(labelB(c), "Demolish"); // still advertised; press explains
    c.chestEmpty = true;
    CHECK(core::resolveActionB(c) == ActionB::Demolish);

    c.tile.placed = Placed::Coop;
    c.hasResidents = true;
    CHECK(core::resolveActionB(c) == ActionB::DemolishHasResidents);

    ActionCtxB lb;
    lb.tile.placed = Placed::Wall;
    lb.interior = true;
    lb.roomRingWall = true;
    CHECK(core::resolveActionB(lb) == ActionB::DemolishLoadBearing);
    CHECK_STREQ(labelB(lb), ""); // structural: no prompt at all
    lb.roomRingWall = false;
    CHECK(core::resolveActionB(lb) == ActionB::Demolish);

    ActionCtxB t;
    t.tile.tilled = true;
    CHECK(core::resolveActionB(t) == ActionB::UnTill);
    CHECK_STREQ(labelB(t), "Un-till");
    t.tile.hasCrop = true; // shovel refuses under a crop
    CHECK(core::resolveActionB(t) == ActionB::None);

    ActionCtxB h;
    h.tile.terrain = Terrain::Hole;
    CHECK(core::resolveActionB(h) == ActionB::FillHole);
    CHECK_STREQ(labelB(h), "Fill");
    h.tile.terrain = Terrain::Path;
    CHECK(core::resolveActionB(h) == ActionB::DigUp);
    CHECK_STREQ(labelB(h), "Dig up");
    h.tile.terrain = Terrain::Floor;
    CHECK(core::resolveActionB(h) == ActionB::DigUp);
    h.tile.terrain = Terrain::Grass;
    CHECK(core::resolveActionB(h) == ActionB::Dig);
    CHECK_STREQ(labelB(h), "Dig");
    h.tile.terrain = Terrain::Water;
    CHECK(core::resolveActionB(h) == ActionB::None);
    h.tile.terrain = Terrain::Grass;
    h.tile.decoration = Decoration::Tree; // decorated ground: shovel says no
    CHECK(core::resolveActionB(h) == ActionB::None);
    CHECK_STREQ(labelB(h), "");
}

static void test_halloween_pieces() {
    // Spider nests: toolless "Gather silk".
    ActionCtxA n;
    n.tile.decoration = Decoration::SpiderNest;
    CHECK(core::resolveActionA(n) == ActionA::ForageNest);
    CHECK_STREQ(labelA(n), "Gather silk");
    // A Pumpkin in hand at a Campfire bakes a pie; anything else doesn't.
    ActionCtxA f;
    f.tile.placed = Placed::Campfire;
    f.selected = core::kItemPumpkin;
    CHECK(core::resolveActionA(f) == ActionA::BakePie);
    CHECK_STREQ(labelA(f), "Bake pie");
    f.selected = core::kItemWheat;
    CHECK(core::resolveActionA(f) != ActionA::BakePie);
    // Winter treats at the same fire: Wheat bakes gingerbread, Milk
    // brews cocoa; a seed does neither.
    CHECK(core::resolveActionA(f) == ActionA::BakeGingerbread);
    CHECK_STREQ(labelA(f), "Bake gingerbread");
    f.selected = core::kItemMilk;
    CHECK(core::resolveActionA(f) == ActionA::BrewCocoa);
    CHECK_STREQ(labelA(f), "Brew cocoa");
    f.selected = core::kItemWheatSeed;
    CHECK(core::resolveActionA(f) != ActionA::BakeGingerbread);
    CHECK(core::resolveActionA(f) != ActionA::BrewCocoa);
    // Candles and gravestones restyle with A; jack-o'-lanterns don't.
    ActionCtxA d;
    d.tile.placed = Placed::Candle;
    CHECK(core::resolveActionA(d) == ActionA::Restyle);
    d.tile.placed = Placed::Gravestone;
    CHECK(core::resolveActionA(d) == ActionA::Restyle);
    d.tile.placed = Placed::JackOLantern;
    CHECK(core::resolveActionA(d) != ActionA::Restyle);
    // Balance: carving takes exactly one Pumpkin and nothing else;
    // candles need beeswax (Honey); gravestones are stonework.
    CHECK(core::kCostJackOLantern.extra == core::kItemPumpkin);
    CHECK(core::kCostJackOLantern.extraCount == 1);
    CHECK(core::kCostJackOLantern.wood == 0 && core::kCostJackOLantern.stone == 0);
    CHECK(core::kCostCandle.extra == core::kItemHoney);
    CHECK(core::kCostGravestone.stone > 0 && core::kCostGravestone.extraCount == 0);
    // Older costs carry no extra ingredient.
    CHECK(core::kCostLamp.extraCount == 0 && core::kCostLamp.extra == core::kItemNone);
}

static void test_eat_is_the_last_resort() {
    ActionCtxA c;
    c.canEat = true;
    CHECK(core::resolveActionA(c) == ActionA::Eat);
    CHECK_STREQ(labelA(c), "Eat");
    // Anything the faced tile wants comes first, a rail underfoot too.
    c.standingOnRail = true;
    CHECK(core::resolveActionA(c) == ActionA::RideRail);
    c.standingOnRail = false;
    c.groundItem = true;
    CHECK(core::resolveActionA(c) == ActionA::PickUpGround);
}

static void test_rpg_stations_and_spirits() {
    ActionCtxA c;
    c.tile.placed = Placed::Campfire;
    CHECK(core::resolveActionA(c) == ActionA::OpenStation);
    CHECK_STREQ(labelA(c), "Cook");
    c.selected = core::kItemPumpkin;
    CHECK(core::resolveActionA(c) == ActionA::BakePie);
    c.selected = core::kItemNone;
    c.tile.placed = Placed::Forge;
    CHECK_STREQ(labelA(c), "Smith");
    c.tile.placed = Placed::Cauldron;
    CHECK_STREQ(labelA(c), "Brew");
    c.tile.placed = Placed::SapTap;
    CHECK(core::resolveActionA(c) == ActionA::CollectSap);
    c.tile.placed = Placed::Shrine;
    CHECK(core::resolveActionA(c) == ActionA::OfferShrine);
    c.shrineRestored = true;
    CHECK(core::resolveActionA(c) == ActionA::None);
    c.bossReady = true;
    CHECK(core::resolveActionA(c) == ActionA::SummonBoss);
    ActionCtxA g;
    g.ghostNear = true;
    g.spiritNear = true;
    g.cloneNear = true;
    CHECK(core::resolveActionA(g) == ActionA::CalmSpirit);
    g.ghostNear = false;
    CHECK(core::resolveActionA(g) == ActionA::TalkSpirit);
    // A foe in reach beats even a ground item.
    g.foeNear = true;
    g.groundItem = true;
    CHECK(core::resolveActionA(g) == ActionA::Attack);
}

static void test_every_action_has_a_label_path() {
    // Sweep the whole enum with a benign ctx: no label call may read out
    // of bounds or leave the buffer unterminated (it may legitimately be
    // empty).
    ActionCtxA c;
    for (int a = 0; a <= static_cast<int>(ActionA::Attack); a++) {
        char buf[24];
        memset(buf, 0x7f, sizeof(buf));
        core::actionLabelA(static_cast<ActionA>(a), c, buf, sizeof(buf));
        CHECK(memchr(buf, 0, sizeof(buf)) != nullptr);
    }
    for (int b = 0; b <= static_cast<int>(ActionB::Dig); b++) {
        char buf[24];
        memset(buf, 0x7f, sizeof(buf));
        core::actionLabelB(static_cast<ActionB>(b), buf, sizeof(buf));
        CHECK(memchr(buf, 0, sizeof(buf)) != nullptr);
    }
}

int main() {
    printf("test_actions:\n");
    RUN(test_ground_item_trumps_everything);
    RUN(test_eat_is_the_last_resort);
    RUN(test_rpg_stations_and_spirits);
    RUN(test_harvest_outranks_hammer);
    RUN(test_tool_falls_through_to_rail);
    RUN(test_placed_interactions);
    RUN(test_bed_sleeps_at_night_restyles_by_day);
    RUN(test_interior_walls);
    RUN(test_wild_feed_and_the_coy_frog);
    RUN(test_stump_clearing_advertises);
    RUN(test_forage_and_patches);
    RUN(test_fruit_pick_and_chop);
    RUN(test_watering_can_chain);
    RUN(test_seeds_and_placeables);
    RUN(test_bench_label_gated_by_placeability);
    RUN(test_b_resolution);
    RUN(test_halloween_pieces);
    RUN(test_every_action_has_a_label_path);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
