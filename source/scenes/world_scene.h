#pragma once

#include <vector>

#include "core/actions.h"
#include "core/balance.h"
#include "core/cart.h"
#include "core/clock.h"
#include "core/clone_brain.h"
#include "core/critters.h"
#include "core/game_state.h"
#include "core/house_art.h"
#include "core/job_board.h"
#include "core/mine_combat.h"
#include "core/mine_gen.h"
#include "scenes/scene.h"

namespace scenes {

struct Buildable; // world_scene_internal.h

// The one gameplay scene: an open, chunked world the player walks in any
// direction - farming, gathering (axe/pickaxe/hands), terrain editing
// (toolless dig/fill via B, watering can for ponds), building (hammer +
// ghost placement), and taming all happen here on the same map.
class WorldScene : public IScene {
public:
    void setState(core::GameState* state) {
        state_ = state;
        // Re-apply the saved bed-sleep fast-forward so "now" picks up
        // where the world left off (new games carry offset 0).
        core::setClockOffset(state ? state->clockOffset : 0);
    }

    void onEnter() override;
    void onExit() override;
    void update(float dt, const platform::InputState& input) override;
    void draw(const platform::Renderer& renderer) const override;

    // Playtest hooks for the raylib build's dev console (never reached
    // from the game UI): the live scene, a critter beside the player, and
    // a jump straight to a mine floor.
    static WorldScene* devInstance() { return sDev_; }

    // Pause menu's Quit to Title (or a finished save import): true once.
    // `*saveFirst` says whether the farm in play should be saved before
    // the title screen takes over (false after an import, which replaced
    // the save on disk).
    bool takeQuitRequest(bool* saveFirst) {
        if (!quitRequested_) return false;
        quitRequested_ = false;
        *saveFirst = quitSaves_;
        return true;
    }
    void devSpawnWild(uint8_t kind, uint8_t variant);
    void devEnterMine(int floor);
    // Dev console: a night actor right in front of you (it may wander).
    void devSpawnNight(bool ghost, int kind) {
        size_t before = night_.size();
        spawnNightActor(ghost, static_cast<uint8_t>(kind));
        if (night_.size() > before) {
            core::Vec2f off = facingOffset();
            night_.back().x = state_->playerPos.x + off.x * 1.5f;
            night_.back().y = state_->playerPos.y + off.y * 1.5f;
            night_.back().wanderT = 30.0f; // hold still for the test
        }
    }
    void devStampShrines() { stampShrines(); }
    // Mine playtest: stand on cell (x, y) of the current floor; find the
    // first cell of kind k (writes x/y, false if none).
    void devMineTeleport(int x, int y);
    bool devMineFind(int kind, int* x, int* y) const;

private:
    static WorldScene* sDev_;
    // Wild animals are transient ambience (respawn freely, wander, despawn
    // when left behind) - deliberately not part of the save file; only
    // tamed ones persist, in GameState::animals. The struct, the spawn
    // register, and the wander brain live in core/critters; the scene
    // owns placement, despawn, taming, and the drawing.
    using WildAnimal = core::WildAnimal;

    // Bottom-screen HUD tabs - inventory and skills each get their own full
    // screen. Building isn't a tab at all: it's driven entirely by having
    // the Hammer equipped and cycling its ghost preview with X/Y.
    enum class HudTab : uint8_t { Inventory, Skills };

    void handleFieldInput(float dt, const platform::InputState& input);
    void handlePauseInput(const platform::InputState& input);
    void handleChestInput(const platform::InputState& input);
    void handleInventoryTap(float x, float y);
    // Workbench crafting menu (tools are crafted, not handed out).
    void handleCraftInput(const platform::InputState& input);
    void drawCraftUi(const platform::Renderer& renderer) const;
    void doContextualAction();
    void doDigAction(); // B button: dig/fill a hole, un-till, or demolish a placed object
    // Scene-side extras the executor needs beyond the pure decision.
    struct ActionAux {
        int wildIdx = -1; // index into wild_ of the animal FeedWild targets
    };
    // Snapshot the faced tile's surroundings into the pure decision ctx
    // (core/actions.h) - the ONE gathering point both the executor and
    // the prompt bar build from, so they see the same facts.
    core::ActionCtxA buildActionCtxA(int32_t tx, int32_t ty, int64_t now,
                                     ActionAux* aux = nullptr) const;
    core::ActionCtxB buildActionCtxB(int32_t tx, int32_t ty) const;
    // Floods connected dug Holes with Water starting at (x,y) - called
    // when a hole is dug beside water or water is poured next to holes.
    int floodWaterFrom(int32_t x, int32_t y);
    void teleportHome();

    void updateWildAnimals(float dt);
    void updateFishing(float dt, const platform::InputState& input);
    void resolveCatch();
    bool tryTame(WildAnimal& wild, int64_t now);
    void collectProduce(int32_t tx, int32_t ty, core::Placed building, int64_t now);
    void collectHoney(int32_t tx, int32_t ty, int64_t now);
    void gatherAt(core::Tile& tile, int32_t tx, int32_t ty, core::Decoration kind,
                  const core::NodeBalance& bal, int64_t now);
    bool placeSelected(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item);

    // Terrain-only legality for placing `item` at (tx,ty): tile rules +
    // "don't entomb yourself", no inventory/ownership check. Shared by the
    // Hammer's direct-from-materials build path and the ghost preview.
    bool canPlaceTerrain(core::ItemId item, int32_t tx, int32_t ty) const;

    // --- Building interiors ---------------------------------------------------
    // Room geometry, stamping, and the band layout live in
    // core/interior.h + core/chunk.h; the scene keeps the warp, sfx, and
    // produce hand-off. A on a building warps in; stepping on the Door
    // warps back out.
    static constexpr int32_t kInteriorBandY = core::kInteriorBandY;
    static constexpr int32_t kInteriorViewY = core::kInteriorViewY;
    bool inInterior() const;
    // Tells the ambience bed where the player is: biome, hour, weather,
    // mine, indoors, and how far the nearest campfire is.
    void updateAmbience();
    void enterBuilding(int32_t bx, int32_t by, core::Placed kind);
    // The registry entry whose room rect contains an interior-band tile
    // (convenience over core::roomContaining on state_->interiors).
    core::InteriorData* roomContaining(int32_t tx, int32_t ty) const;

    // --- The Clone Mirror -----------------------------------------------------
    // Crystal doubles of the player, one per mirror (up to kMaxClones).
    // Persistent state (position/task/work spot) lives in
    // GameState::clones; the transient work state below re-derives after
    // load. The job board shares scans and hands out claims so a crowd
    // spreads over the work (core/job_board.h).
    void updateClones(float dt);
    void updateClone(float dt); // clone cloneCur_
    void cloneAct(int32_t tx, int32_t ty);
    // Deposit into a chest within kCloneChestRadius, else drop on the
    // ground at/near the clone.
    void cloneDeposit(core::ItemId item, int count);
    // Pull one seed of any species from a nearby chest; returns the
    // species id or -1.
    int cloneTakeSeed();
    // Its job hunt: the nearest unclaimed job within kCloneWorkRadius of
    // its work spot (core/clone_brain decides what counts). Claims it.
    bool cloneFindJob(int32_t* outX, int32_t* outY);
    core::CloneJobCtx cloneJobCtx(uint8_t task, int64_t now) const;
    bool cloneTileWanted(core::CloneJobCtx jc, const core::Tile& t, int32_t x, int32_t y,
                         uint8_t biome, int64_t now);
    const std::vector<core::JobSpot>* cloneChunkJobs(int32_t cx, int32_t cy, uint8_t task,
                                                     int64_t now);
    bool pileAtCloneSpot(int32_t x, int32_t y) const;
    int cloneAt(int32_t tx, int32_t ty) const;
    bool cloneHasSeed();
    bool cloneProduceReady(const core::Tile& t, int32_t x, int32_t y, int64_t now);
    bool isShore(int32_t x, int32_t y);
    bool cloneChestRoom(core::ItemId item); // room for it in a chest near its spot
    // Replays up to `actions` jobs for time spent away - see updateClones.
    int cloneCatchUp(int actions);
    bool cloneSilent_ = false; // catch-up: no sounds or leaf poofs

    // Wild-patch plant stage 1..3 (3 = ripe, the only forageable stage).
    // Untouched plants cycle on a hash-staggered clock; picked ones grow
    // back through the same stages on the respawn timer.
    int wildStageAt(const core::Tile& tile, int32_t tx, int32_t ty, int64_t now) const;
    // Legacy path: place using one already-owned crafted item (backward
    // compatible with older saves that have placeable items sitting in
    // inventory/chests; nothing crafts these anymore).
    bool canPlaceGhost(core::ItemId item, int32_t tx, int32_t ty) const;
    bool canAffordCost(const core::BuildCost& cost) const;
    // Shared tile-mutation switch for both placement paths below. Returns
    // false (no-op) if `item` isn't a recognized placeable.
    bool applyPlacement(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item);
    // The Hammer's build workflow: consumes raw Wood/Stone directly, no
    // intermediate crafted item.
    bool buildFromMaterials(core::Tile& tile, int32_t tx, int32_t ty, core::ItemId item,
                             const core::BuildCost& cost);
    void cycleHudTab(int dir);
    void cycleBuildGhost(int dir);
    bool buildModeActive() const; // Hammer is the selected/equipped item

    void awardXp(core::Skill skill, int amount);

    // Sprinting: full-rim Circle Pad = run (land, Athletics) or hard swim
    // (open water, Swimming), fueled by state_->stamina.
    float maxStamina() const;
    bool sprintReady(const platform::InputState& input) const;
    // Drains (and trickles XP) when `active`, regenerates otherwise; call
    // exactly once per simulated frame from whichever movement handler ran.
    void sprintTick(bool active, bool inWater, float dt);
    void drawStaminaBar(const platform::Renderer& renderer, int eye, float y) const;
    // While a chest is open, its contents mirror on the MAIN (top) screen
    // as a compact read-only grid; the touch screen keeps the interaction.
    void drawChestPeek(const platform::Renderer& renderer, int eye) const;
    void setStatus(const char* fmt, ...);
    bool rollPct(int pct);
    uint32_t nextRand();
    void selectItem(core::ItemId item); // move selection to wherever `item` sits
    // The currently equipped stack, or an empty one if nothing's selected.
    // Exactly one of selectedSlot_ (general grid) / selectedTool_ (tool
    // bar) is >= 0 at a time - "unequipped/empty hands" is both == -1.
    const core::ItemStack& selectedStack() const;
    void dropSelected();  // put 1 of the selected item on the ground in front of you
    void trashSelected(); // destroy 1 of the selected item, permanently

    core::Vec2f facingOffset() const;
    int playerSprite() const;
    static int spriteForCropStage(uint8_t speciesId, int stage, bool watered = false);
    static int spriteForItem(core::ItemId item);
    static float iconScaleForItem(core::ItemId item);
    static void footprintOffsetForItem(core::ItemId item, float* offX, float* offY);

    // What A and B would do right now, as short labels for the top-screen
    // prompt bar (empty string = no action / hide the prompt).
    void contextPrompts(char* aOut, size_t aN, char* bOut, size_t bN) const;
    void drawPromptBar(const platform::Renderer& renderer, int eye, const char* aLbl,
                       const char* bLbl) const;

    void drawWorld(const platform::Renderer& renderer, int eye) const;
    void drawBuildGhost(const platform::Renderer& renderer, int eye) const;
    // With a seed (or sapling) selected: a tinted sprout preview on the
    // faced tile, green where it can be planted, red where it can't.
    void drawSeedGhost(const platform::Renderer& renderer, int eye) const;
    void drawHud(const platform::Renderer& renderer) const;
    void drawTabHeader(const platform::Renderer& renderer) const;
    void drawInventoryTab(const platform::Renderer& renderer) const;
    void drawSkillsTab(const platform::Renderer& renderer) const;
    void drawChestUi(const platform::Renderer& renderer) const;
    void drawPauseMenu(const platform::Renderer& renderer) const;

    core::GameState* state_ = nullptr;
    int selectedSlot_ = 0;  // index into state_->inventory, or -1
    int selectedTool_ = -1; // index into state_->toolBelt, or -1
    bool paused_ = false;
    int pauseSelection_ = 0;
    // The pause menu's pages: the main list, Settings, and Settings >
    // Controls (key rebinding).
    enum class PausePage : uint8_t { Main, Settings, Controls };
    PausePage pausePage_ = PausePage::Main;
    int pauseScroll_ = 0; // first visible row (Controls is taller than the view)
    enum class PauseRow : uint8_t {
        Resume, Save, TeleportHome, Settings, QuitToTitle,
        Music, Sound, Fullscreen, Controls, ExportSave, ImportSave, Back,
        Bind, ResetKeys,
    };
    struct PauseItem {
        PauseRow row;
        int arg = 0; // Bind: the platform::Action
    };
    static constexpr int kMaxPauseRows = 20;
    int pauseRows(PauseItem* out) const; // this page's rows, top to bottom
    void pauseRowText(const PauseItem& item, char* label, size_t llen, char* value, size_t vlen) const;
    int pauseVisibleRows() const;
    float pauseRowsTop(int visible) const; // view y of the first visible row
    void openPausePage(PausePage page, int selection);
    bool rebindShown_ = false; // the "press a key" status is up
    bool quitRequested_ = false;
    bool quitSaves_ = true;
    float autosaveTimer_ = 0.0f;
    void applyHotbarInput(const platform::InputState& input);

    HudTab hudTab_ = HudTab::Inventory;
    int buildGhostIdx_ = 0; // index into kBuildables[], which building the Hammer is loaded with

    // Workbench crafting menu (bottom screen modal).
    bool craftOpen_ = false;
    int craftSel_ = 0;

    // Chest-transfer UI (bottom screen) for the chest at (chestX_, chestY_).
    bool chestOpen_ = false;
    int32_t chestX_ = 0;
    int32_t chestY_ = 0;

    int animFrame_ = 0;    // free-running frame counter for water/walk cycles
    int actionTimer_ = 0;  // frames left of the tool-swing pose
    bool moving_ = false;
    bool swimming_ = false; // standing on open water (overworld): swim!
    bool exhausted_ = false; // stamina hit 0 - no sprinting until it
                             // refills to kExhaustRecoverFrac of max
    float sprintXpAcc_ = 0.0f; // fractional sprint XP awaiting a whole point
    // Emote bubble over the player's head (heart on tame, cheer on level).
    // On a level-up, `extra` carries the skill's signature tool/item
    // icon, drawn beside the cheer.
    struct Emote {
        int sprite = -1;
        int extra = -1;
        int t = 0;
    } emote_;
    // Velocity (tiles/sec) - equals the input direction on normal ground,
    // but on Snowlands ice it carries momentum: slow to steer, keeps
    // gliding when you let go. Slippy.
    float velX_ = 0.0f;
    float velY_ = 0.0f;
    // Minecart riding (overworld rails AND the mine's runs): the shared
    // core/cart follower drives; the scene owns mounting and dismount.
    bool riding_ = false;
    core::CartRide ride_;

    char statusMsg_[96] = {0};
    int statusFrames_ = 0;

    // Fishing minigame: 0 = idle, 1 = waiting for a bite, 2 = bite window.
    struct FishingRun {
        int state = 0;
        float timer = 0.0f;
    } fishing_;

    std::vector<WildAnimal> wild_;
    float spawnTimer_ = 0.0f;
    uint32_t rngState_ = 1;

    // Tree-chop leaf-poof effects: transient, visual only (the premium
    // tree-fall animation plays over the tile for ~0.8s after a chop).
    struct TreePoof {
        int32_t tx, ty;
        float t;
        // Which fall sheet: 0 oak, 1 birch, 2 cherry, 3 pine (Sorry pack),
        // 4 the premium pack's classic fall (fruit trees and the giant).
        uint8_t species;
        // "With trunk" cut: the art leaves a stump standing, so the tile's
        // own stump sprite waits until the animation is done.
        bool trunk;
    };
    // The fall a tree on (tx,ty) of this tier plays when felled: its
    // forest's species (the Snowlands' pines fall as pines); tier 1 keeps
    // its stump (with-trunk cut), tier 0 goes whole and regrows from a
    // sprout (no-trunk cut); fruit trees and the giant keep the classic.
    TreePoof makeTreePoof(int32_t tx, int32_t ty, uint8_t decoTier) const;
    // A with-trunk fall is still playing on this tile (its stump is drawn
    // by the animation, not the tile).
    bool trunkFallPlaying(int32_t tx, int32_t ty) const;
    std::vector<TreePoof> poofs_;

    // Village-house front door (step 7e): the one door near the player
    // swings open as they approach and shut as they leave. Only the
    // nearest house animates; every other house draws its door shut.
    struct HouseDoor {
        bool valid = false;
        int32_t tx = 0, ty = 0; // the house's anchor tile
        core::DoorAnim anim;
    };
    HouseDoor houseDoor_;
    void updateHouseDoor(float dt);

    // Clone work state (transient - rebuilt from scans after load).
    struct CloneWork {
        float cd = 0.0f;     // seconds until the next action
        float scanT = 0.0f;  // seconds until the next target scan
        float stuckT = 0.0f; // time spent failing to reach the target
        bool hasTarget = false;
        int32_t tx = 0, ty = 0;
        int dir = 0; // Facing index for the walk anim
        bool moving = false;
    };
    std::vector<CloneWork> cloneWork_; // parallel to GameState::clones
    size_t cloneCur_ = 0;              // the clone being updated
    core::JobBoard jobBoard_;
    double boardClock_ = 0.0;          // seconds of play, the board's clock
    bool cloneScanPending_ = false;    // last find ran out of scan budget
    // Clones further than this from you (either axis) skip walking.
    static constexpr float kCloneLodTiles = 28.0f;

public:
    // Dev console: average/peak ms per frame spent on clones.
    double clonePerfMs_ = 0.0;
    double clonePerfPeakMs_ = 0.0;
    int cloneLastCatchUp_ = 0;      // jobs in the last catch-up pass
    double cloneLastCatchUpMs_ = 0.0; // and how long it took

private:

    // --- The Mine (Milestone 3) ---------------------------------------------
    // Underground floors are transient roguelike rooms: regenerated fresh
    // on every descent, never saved - only what you carry out persists.
    // mineFloor_ == 0 means overworld. The overworld player position stays
    // parked at the shaft while minePos_ tracks movement below.
    // Grid size and cell kinds live in core/mine_gen.h with the
    // generator; the foe struct and combat math in core/mine_combat.
    static constexpr int kMineW = core::kMineW;
    static constexpr int kMineH = core::kMineH;
    using MineEnemy = core::MineFoe;
    int mineFloor_ = 0;
    uint8_t mine_[kMineH][kMineW] = {};
    std::vector<MineEnemy> foes_;
    core::Vec2f minePos_;
    float invulnT_ = 0.0f;
    float atkT_ = 0.0f;
    float pKnockX_ = 0.0f, pKnockY_ = 0.0f;

    void enterMine();
    void exitMine(const char* msg);
    void generateMineFloor();
    bool mineBlocked(float x, float y) const;
    void updateMine(float dt, const platform::InputState& input);
    void doMineAction();
    void attackSwing();
    void hurtPlayer(float fromX, float fromY, int raw = 1);
    void drawMine(const platform::Renderer& renderer, int eye) const;

    // --- The survival RPG (world_scene_rpg.cpp) -----------------------------
    int maxHp() const;
    void updateSurvival(float dt);       // Fullness, Warmth, buffs, Sap; every unpaused frame
    void damagePlayer(int amount);       // HP loss from any source; knocks out at 0
    void knockOutPlayer();               // the one knockout rule, mine and overworld
    bool canEatSelected() const;         // food/drink in hand that would do something
    bool tryEat();
    void dropNear(int32_t x, int32_t y, core::ItemId item, int count); // spill onto free tiles
    // Hearts and low meters, top-left; returns the y below them.
    float drawVitals(const platform::Renderer& renderer, int eye, bool always) const;
    bool buildableUnlocked(const Buildable& b) const;
    bool toolOwned(core::ItemId item) const;
    void collectSap(int32_t tx, int32_t ty, int64_t now);
    // Station menus: Workbench (tools + bench recipes), Campfire, Forge,
    // Cauldron. Only recipes you know and have the level for are listed.
    struct CraftRow {
        int legacy = -1;                        // index into kRecipes (Workbench tools)
        const core::rpg::Recipe* rpg = nullptr; // or an RPG recipe
    };
    static constexpr int kMaxCraftRows = 48;
    int craftRows(CraftRow* out) const;
    void openStation(core::rpg::Station s);
    void spiritAction(core::ActionA a, int32_t tx, int32_t ty, int64_t now);
    core::rpg::Station craftStation_ = core::rpg::Station::Workbench;
    int craftScroll_ = 0;
    // Night: foes and wandering ghosts (transient), housed spirits, the
    // shrines and their bosses.
    struct NightActor {
        bool ghost = false;   // a calmable wandering spirit, not a foe
        uint8_t kind = 0;     // rpg::NightFoe or rpg::SpiritKind
        float x = 0.0f, y = 0.0f;
        int hp = 1;
        int xp = 0;
        float hurtT = 0.0f;   // flash after a hit
        float wanderT = 0.0f; // ghosts: seconds until a new drift heading
        float vx = 0.0f, vy = 0.0f;
        bool faceLeft = false;
    };
    struct BossFight {
        bool active = false;
        int boss = 0;         // rpg::Boss
        float x = 0.0f, y = 0.0f;
        float homeX = 0.0f, homeY = 0.0f; // the shrine it guards
        int hp = 0;
        float atkT = 0.0f;    // charge cycle
        float hurtT = 0.0f;
        bool charging = false;
        float cx = 0.0f, cy = 0.0f; // charge heading
    };
    struct LightSpot {
        int32_t x, y;
        bool lantern;
    };
    std::vector<NightActor> night_;
    std::vector<LightSpot> lights_;
    BossFight boss_;
    float nightCheckT_ = 0.0f;
    float knockX_ = 0.0f, knockY_ = 0.0f; // overworld shove from a hit
    float lightScanT_ = 0.0f;
    bool shrinesStamped_ = false;
    void updateNight(float dt);
    void scanLights();
    int tilesToLight(float x, float y, bool* lantern) const;
    bool foeBlockedAt(float x, float y) const;
    void spawnNightActor(bool ghost, uint8_t kind);
    void stampShrines();
    int nightActorNear(int32_t tx, int32_t ty, bool ghost) const; // index or -1
    int spiritNear(int32_t tx, int32_t ty) const;                 // village index or -1
    void spiritPos(int index, float* x, float* y) const;
    int spiritCapacityNow() const;
    bool homeWithRoom(int32_t* hx, int32_t* hy) const;
    void overworldAttack();
    void updateBoss(float dt);
    void drawNight(const platform::Renderer& renderer, int eye) const;
    core::rpg::SurvivalTick survivalTick_;
    bool sprintingNow_ = false;
};

} // namespace scenes
